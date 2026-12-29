#include <od/sampler/Recorder.h>
#include <algorithm>
#include <math.h>
#include <new>
#include <string.h>

namespace smp
{
  Recorder::Recorder() : beforeAt_(0), beforeHave_(0), start_(0), bars_(0), rate_(48000), limit_(0), exact_(0), threshold_(0), lastBar_(0), mono_(false),
                         lo_((size_t)MaxChunks * ChunkFrames / Bin + 1), hi_(lo_.size())
  {
    for (auto &c : chunk_)
      c = nullptr;
    memset(before_, 0, sizeof before_);
  }
  Recorder::~Recorder() { release(); }
  void Recorder::release()
  {
    for (auto &c : chunk_)
      delete[] c.exchange(nullptr);
    ready_ = 0;
  }

  bool Recorder::arm(int start, float threshold, int bars, bool asMono, int rate, int maxSeconds, int exact)
  {
    if (state_ != Idle)
      return false;
    release();
    start_ = start, threshold_ = threshold, bars_ = bars, rate_ = rate;
    mono_ = asMono || mono(source);
    limit_ = std::min((int64_t)maxSeconds * rate, (int64_t)MaxChunks * ChunkFrames);
    exact_ = exact;
    frames_ = 0, left_ = bars, stop_ = false, cut_ = false;
    beforeAt_ = beforeHave_ = 0;
    lastBar_ = 1;                                    // un impulso gia' alto non e' una battuta nuova
    service();
    if (!ready_ || limit_ < 1)
      return false;
    state_ = Waiting;
    return true;
  }
  void Recorder::service()
  {
    const int want = std::min(frames_ / ChunkFrames + Ahead, std::min((int)MaxChunks, limit_ / ChunkFrames + 1));
    const int st = state_;
    if (st == Done || (st == Idle && ready_ > 0))
      return;
    while (ready_ < want)
    {
      float *c = new (std::nothrow) float[(size_t)ChunkFrames * (mono_ ? 1 : 2)];
      if (!c)
        break;
      memset(c, 0, sizeof(float) * ChunkFrames * (mono_ ? 1 : 2));   // le pagine si toccano qui, non nel thread audio
      chunk_[ready_] = c;
      ready_++;
    }
  }
  void Recorder::stop() { stop_ = true; }

  bool Recorder::put(float l, float r)
  {
    const int f = frames_.load(std::memory_order_relaxed), k = f / ChunkFrames, i = f % ChunkFrames;
    if (f >= limit_ || k >= ready_.load(std::memory_order_acquire))
    {
      cut_ = true;
      return false;
    }
    float *c = chunk_[k].load(std::memory_order_relaxed);
    if (mono_)
      c[i] = l = r = mono(source) ? l : 0.5f * (l + r);
    else
      c[i * 2] = l, c[i * 2 + 1] = r;
    const int b = f / Bin;
    const float a = std::min(l, r), z = std::max(l, r);
    if (f % Bin == 0) lo_[b] = a, hi_[b] = z;
    else lo_[b] = std::min(lo_[b], a), hi_[b] = std::max(hi_[b], z);
    frames_.store(f + 1, std::memory_order_release);
    return true;
  }
  void Recorder::begin(bool withBefore)
  {
    state_ = Recording;
    if (withBefore)                                  // un decimo di secondo prima della soglia: l'attacco non si perde
      for (int i = beforeHave_; i > 0; i--)
      {
        const int k = (beforeAt_ - i + Before) % Before;
        put(before_[0][k], before_[1][k]);
      }
  }

  void Recorder::process(const float *l, const float *r, const float *bar, int n)
  {
    const int st = state_;
    if (st != Waiting && st != Recording && !watching)
      return;
    const float g = physical(source) ? gain.load() : 1.0f;
    float a = 0, b = 0;
    for (int i = 0; i < n; i++)
      a = std::max(a, fabsf(l[i])), b = std::max(b, fabsf(r[i]));
    if (a * g > peakL) peakL = a * g;
    if (b * g > peakR) peakR = b * g;
    if (st != Waiting && st != Recording)
      return;
    if (stop_)
    {
      state_ = st == Recording && frames_ > 0 ? Done : Idle;
      return;
    }
    for (int i = 0; i < n; i++)
    {
      const float x = l[i] * g, y = r[i] * g;
      const bool edge = bar[i] > 0.5f && lastBar_ <= 0.5f;
      lastBar_ = bar[i];
      if (state_ == Waiting)
      {
        if (start_ == Now || (start_ == OnBar && edge))
          begin(false);
        else if (start_ == OnLevel && std::max(fabsf(x), fabsf(y)) >= threshold_)
          begin(true);
        else
        {
          before_[0][beforeAt_] = x, before_[1][beforeAt_] = y;
          beforeAt_ = (beforeAt_ + 1) % Before;
          beforeHave_ = std::min(beforeHave_ + 1, (int)Before);
          continue;
        }
      }
      else if (edge && bars_ > 0 && frames_ > 0)
      {
        // La lunghezza in battute conta dal primo impulso dopo l'inizio
        left_--;
        if (left_ <= 0) { state_ = Done; return; }
      }
      if (exact_ > 0 && frames_ >= exact_) { state_ = Done; return; }
      if (!put(x, y)) { state_ = frames_ > 0 ? Done : Idle; return; }
    }
  }

  std::shared_ptr<Data> Recorder::take()
  {
    std::shared_ptr<Data> d;
    if (state_ != Done)
      return d;
    const int n = frames_, ch = mono_ ? 1 : 2;
    try
    {
      d.reset(new Data(ch, rate_, n));
      for (int i = 0; i < n; i += ChunkFrames)
      {
        memcpy(d->at(i), chunk_[i / ChunkFrames].load(), sizeof(float) * ch * std::min((int)ChunkFrames, n - i));
        delete[] chunk_[i / ChunkFrames].exchange(nullptr);
      }
      d->measure();
    }
    catch (const std::bad_alloc &) { d.reset(); return d; }   // resta Done: si puo' riprovare dopo aver liberato memoria
    release();
    state_ = Idle;
    return d;
  }

  void Recorder::shape(int c, int columns, int total, float &lo, float &hi) const
  {
    const int64_t from = (int64_t)total * c / columns, to = std::max(from + 1, (int64_t)total * (c + 1) / columns);
    const int have = frames_.load(std::memory_order_acquire);
    lo = hi = 0;
    if (from >= have)
      return;
    for (int64_t b = from / Bin; b <= (std::min<int64_t>(to, have) - 1) / Bin; b++)
      lo = std::min(lo, lo_[b]), hi = std::max(hi, hi_[b]);
  }
}
