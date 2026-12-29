#include <od/sampler/Bounce.h>
#include <od/mixer/Meter.h>
#include <algorithm>
#include <math.h>
#include <string.h>
#include <unistd.h>

namespace smp
{
  static const int64_t MaxFrames = (0x7FFFFFFFLL - 1024) / 6;        // due GB, piu' di due ore: oltre, qui, i file non arrivano
  static const float Silence = 3e-4f;                                // circa -70 dB

  bool Bounce::header(int64_t frames)
  {
    uint8_t h[44];
    const uint32_t len = (uint32_t)(frames * 6);
    auto put = [&](int at, uint32_t v, int n) { for (int i = 0; i < n; i++) h[at + i] = v >> (8 * i); };
    memcpy(h, "RIFF", 4), put(4, 36 + len, 4), memcpy(h + 8, "WAVEfmt ", 8), put(16, 16, 4), put(20, 1, 2), put(22, 2, 2);
    put(24, rate_, 4), put(28, rate_ * 6, 4), put(32, 6, 2), put(34, 24, 2), memcpy(h + 36, "data", 4), put(40, len, 4);
    return !fseek(file_, 0, SEEK_SET) && fwrite(h, 1, 44, file_) == 44;
  }

  bool Bounce::open(const std::string &path, int rate, int tail, bool quiet, int late)
  {
    if (state_ != Idle)
      return false;
    path_ = path, rate_ = rate, tail_ = tail, quiet_ = quiet;
    why_ = None, frames_ = 0, in_ = out_ = 0, enough_ = drop_ = false, peak_ = 0;
    left_ = tail, silent_ = 0, late_ = late, from_ = to_ = -1;
    ring_.assign((size_t)Ring * 2, 0);               // le pagine si toccano qui, non nel thread audio
    file_ = fopen((path_ + ".tmp").c_str(), "wb");
    if (!file_ || !header(0))
    {
      if (file_)
        fclose(file_), remove((path_ + ".tmp").c_str());
      file_ = 0;
      why_ = NoFile, state_ = Failed;
      return false;
    }
    state_ = Ready;
    joined_ = pthread_create(&thread_, 0, run, this) != 0;
    if (joined_)
    {
      fclose(file_), file_ = 0;
      remove((path_ + ".tmp").c_str());
      why_ = NoFile, state_ = Failed;
      return false;
    }
    return true;
  }
  void Bounce::join()
  {
    if (!joined_)
      pthread_join(thread_, 0);
    joined_ = true;
  }
  void Bounce::cancel()
  {
    drop_ = true;
    close();
  }
  void Bounce::close()
  {
    if (state_ != Done && state_ != Failed && !drop_)
      return;
    join();
    state_ = Idle;
    while (busy_)                                    // un blocco audio ancora in corso
      usleep(200);
    std::vector<float>().swap(ring_);
  }

  // ---- thread audio
  bool Bounce::put(const float *l, const float *r, int a, int b)
  {
    if (b <= a)
      return true;
    uint32_t w = in_.load(std::memory_order_relaxed);
    if (w - out_.load(std::memory_order_acquire) + (b - a) > Ring || frames_ + (b - a) > MaxFrames)
    {
      why_ = frames_ + (b - a) > MaxFrames ? TooLong : DiskSlow;
      return false;
    }
    float m[2] = {0, 0};
    for (int i = a; i < b; i++, w++)
    {
      float *d = &ring_[(size_t)(w & (Ring - 1)) * 2];
      d[0] = l[i], d[1] = r[i];
      m[0] = std::max(m[0], fabsf(l[i])), m[1] = std::max(m[1], fabsf(r[i]));
    }
    for (int c = 0; c < 2; c++)
    {
      if (m[c] > level_[c]) level_[c] = m[c];
      if (m[c] > peak_) peak_ = m[c];
    }
    silent_ = std::max(m[0], m[1]) < Silence ? silent_ + b - a : 0;
    in_.store(w, std::memory_order_release);
    frames_ = frames_ + (b - a);
    return true;
  }
  void Bounce::process(const float *l, const float *r, int n, int from, int to, bool on)
  {
    busy_ = true;
    int st = state_, at = 0;
    if (late_ > 0)                                   // partenza e fine arrivano piu' tardi, magari in un altro blocco
    {
      if (from >= 0) from_ = from + late_;
      if (to >= 0) to_ = to + late_;
      from = from_ >= 0 && from_ < n ? from_ : -1, to = to_ >= 0 && to_ < n ? to_ : -1;
      on = on || (to_ >= 0 && to < 0);
      from_ = from_ >= n ? from_ - n : -1, to_ = to_ >= n ? to_ - n : -1;
    }
    if (st == Ready && from >= 0)
      state_ = st = Rolling, at = from;
    bool ok = true;
    if (st == Rolling)
    {
      const int end = to >= 0 ? std::max(at, to) : on ? n : at;       // fermato a mano: il blocco e' gia' coda
      ok = put(l, r, at, end);
      at = end;
      if (to >= 0 || !on)
        state_ = st = Tail, silent_ = 0;
    }
    if (st == Tail && ok)
    {
      const int m = std::min(n - at, left_);
      ok = put(l, r, at, at + m);
      left_ -= m;
      if (left_ <= 0 || enough_ || (quiet_ && silent_ > rate_ / 2))
        state_ = Closing;
    }
    if (!ok)
      state_ = Closing;                              // si tiene cio' che c'e'
    busy_ = false;
  }

  // ---- thread del disco
  void *Bounce::run(void *p)
  {
    ((Bounce *)p)->write();
    return 0;
  }
  void Bounce::write()
  {
    std::vector<uint8_t> buf(8192 * 6);
    std::vector<float> l(8192), t(8192);
    meter::Loudness loud(rate_);
    bool ok = true;
    int64_t done = 0;
    while (!drop_)
    {
      const bool last = state_ == Closing;           // prima lo stato, poi la coda: niente resta indietro
      const uint32_t r = out_.load(std::memory_order_relaxed), have = in_.load(std::memory_order_acquire) - r;
      const int n = std::min<uint32_t>(have, 8192);
      if (n && (n == 8192 || last))
      {
        for (int i = 0; i < n * 2; i++)
        {
          const int v = (int)lrintf(std::min(std::max(ring_[(size_t)((r + i / 2) & (Ring - 1)) * 2 + (i & 1)], -1.0f), 8388607 / 8388608.0f) * 8388608.0f);
          buf[i * 3] = v, buf[i * 3 + 1] = v >> 8, buf[i * 3 + 2] = v >> 16;
        }
        if (fwrite(buf.data(), 6, n, file_) != (size_t)n)
        {
          ok = false;
          break;
        }
        for (int i = 0; i < n; i++) l[i] = ring_[(size_t)((r + i) & (Ring - 1)) * 2], t[i] = ring_[(size_t)((r + i) & (Ring - 1)) * 2 + 1];
        loud.add(l.data(), t.data(), n);             // prima di restituire il posto al thread audio
        done += n;
        out_.store(r + n, std::memory_order_release);
      }
      else if (last)
        break;
      else
        usleep(20000);
    }
    lufs_ = loud.integrated(), true_ = loud.truePeak();
    const std::string tmp = path_ + ".tmp";
    ok = !drop_ && ok && done > 0 && header(done) && !fflush(file_) && !fsync(fileno(file_));
    ok = !fclose(file_) && ok;
    file_ = 0;
    ok = ok && !rename(tmp.c_str(), path_.c_str());
    if (!ok)
    {
      remove(tmp.c_str());
      if (why_ == None)
        why_ = DiskFull;
    }
    state_ = ok ? Done : Failed;
  }
}
