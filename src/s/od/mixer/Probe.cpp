#include <od/mixer/Probe.h>
#include <algorithm>
#include <math.h>
#include <string.h>

namespace fx
{
  Probe &Probe::get() { static Probe p; return p; }
  void Probe::watch(const Slot *s)
  {
    if (s == slot) return;
    if (s && !ready_)
    {
      ring_.assign((size_t)Ring * 4, 0), low_.assign(Blocks * 2, 0), high_.assign(Blocks * 2, 0);
      ready_.store(true, std::memory_order_release);
    }
    slot = 0;
    hold = false, mark_.beat = -1;
    from_ = in_.load();                              // cio' che c'era prima e' di un altro
    slot = s;
  }

  void Probe::push(const float *il, const float *ir, const float *ol, const float *or_, int n, double beat, double bpm)
  {
    if (!ready_.load(std::memory_order_acquire) || hold.load(std::memory_order_relaxed)) return;
    if (busy_.exchange(true, std::memory_order_acquire)) return;      // appena cambiato slot, un altro core sta finendo il suo
    const uint32_t w = in_.load(std::memory_order_relaxed);
    for (int i = 0; i < n; i++)
    {
      const uint32_t at = w + i;
      float *d = &ring_[(at & (Ring - 1)) * 4];
      d[0] = il[i], d[1] = ir[i], d[2] = ol[i], d[3] = or_[i];
      for (int c = 0; c < 2; c++)
      {
        const float x = d[2 + c];
        if (at % Block == 0) lo_[c] = hi_[c] = x;
        else lo_[c] = std::min(lo_[c], x), hi_[c] = std::max(hi_[c], x);
        if (at % Block == Block - 1) { const int k = (at / Block & (Blocks - 1)) * 2 + c; low_[k] = lo_[c], high_[k] = hi_[c]; }
      }
    }
    mark_.beat = beat < 0 ? -1.0f : (float)fmod(beat, 64), mark_.bpm = (float)bpm, mark_.at = w;
    in_.store(w + n, std::memory_order_release);
    busy_.store(false, std::memory_order_release);
  }

  void Probe::range(uint32_t a, uint32_t b, int c, float &lo, float &hi) const
  {
    lo = 1e9f, hi = -1e9f;
    if ((int32_t)(b - a) <= 0) b = a + 1;
    auto add = [&](float l, float h) { lo = std::min(lo, l), hi = std::max(hi, h); };
    while (a != b)
    {
      if (a % Block == 0 && b - a >= Block) { const int k = (a / Block & (Blocks - 1)) * 2 + c; add(low_[k], high_[k]), a += Block; }
      else { const float x = out(a, c); add(x, x), a++; }
    }
  }
  bool Probe::period(double beats, double rate, uint32_t &start, double &length) const
  {
    const float beat = mark_.beat, bpm = mark_.bpm;
    if (beat < 0 || bpm < 1) return false;
    length = beats * 60 / bpm * rate;
    const double ahead = (double)(int32_t)(end() - mark_.at) / length;       // il blocco appena arrivato comincia a mark_.at
    const double now = beat / beats + ahead;
    start = end() - (uint32_t)((now - floor(now)) * length);
    return length < Ring / 2;
  }
  float Probe::peak(int n, int c) const
  {
    n = std::min<uint32_t>(n, have());
    if (n < 1) return 0;
    float lo, hi;
    range(end() - n, end(), c, lo, hi);
    return std::max(-lo, hi);
  }
  double Probe::trigger(int n, bool rising, float level) const
  {
    const uint32_t e = end(), last = e - n;
    const int search = std::min<int64_t>(9600, (int64_t)have() - n - 1);
    if (search < 8) return last;
    // Comanda il canale piu' forte
    float lo[2], hi[2];
    for (int c = 0; c < 2; c++) range(last - search, last, c, lo[c], hi[c]);
    const int c = std::max(-lo[1], hi[1]) > std::max(-lo[0], hi[0]) * 1.01f;
    const float top = std::max(-lo[c], hi[c]), s = rising ? 1 : -1, at = level * top, gap = top * .08f;
    if (top < 1e-5f) return last;
    bool armed = false;
    double found = -1;
    float was = out(last - search, c) * s;
    for (int i = 1; i <= search; i++)
    {
      const float x = out(last - search + i, c) * s;
      if (x < at - gap) armed = true;
      else if (armed && x >= at) armed = false, found = i - (x > was ? (x - at) / (x - was) : 0);
      was = x;
    }
    return found < 0 ? (double)last : (double)(uint32_t)(last - search) + found;
  }

  Spectrum::Spectrum()
  {
    win_.resize(Fft), re_.resize(Fft), im_.resize(Fft), cs_.resize(Fft / 2), sn_.resize(Fft / 2), rev_.resize(Fft);
    for (int i = 0; i < Fft; i++)
    {
      win_[i] = (float)((.5 - .5 * cos(2 * M_PI * i / Fft)) * 4 / Fft);
      int r = 0;
      for (int b = 0; b < 12; b++) r |= (i >> b & 1) << (11 - b);
      rev_[i] = r;
    }
    for (int i = 0; i < Fft / 2; i++) cs_[i] = (float)cos(2 * M_PI * i / Fft), sn_[i] = (float)-sin(2 * M_PI * i / Fft);
    clear();
  }
  void Spectrum::clear() { for (int i = 0; i < Cols; i++) before[i] = after[i] = -140; still_ = 0; }
  void Spectrum::step(const Probe &p, double rate)
  {
    const uint32_t e = p.end();
    still_ = e == seen_ ? still_ + 1 : 0;
    seen_ = e;
    float *to = turn_ ? before : after;
    const bool first = turn_;
    turn_ = !turn_;
    if (p.have() < Fft || still_ > 4) { for (int i = 0; i < Cols; i++) to[i] = std::max(to[i] - 3, -140.0f); return; }
    // Un canale nella parte reale e uno in quella immaginaria: una trasformata sola per due
    for (int i = 0; i < Fft; i++)
    {
      const uint32_t k = e - Fft + i;
      re_[rev_[i]] = (first ? p.in(k, 0) : p.out(k, 0)) * win_[i], im_[rev_[i]] = (first ? p.in(k, 1) : p.out(k, 1)) * win_[i];
    }
    for (int half = 1, skip = Fft / 2; half < Fft; half *= 2, skip /= 2)
      for (int a = 0; a < Fft; a += half * 2)
        for (int k = 0; k < half; k++)
        {
          const float c = cs_[k * skip], s = sn_[k * skip];
          float *x = &re_[a + k], *y = &im_[a + k];
          const float u = x[half] * c - y[half] * s, v = x[half] * s + y[half] * c;
          x[half] = x[0] - u, y[half] = y[0] - v, x[0] += u, y[0] += v;
        }
    auto power = [&](int k) { const int j = Fft - k; return (re_[k] * re_[k] + im_[k] * im_[k] + re_[j] * re_[j] + im_[j] * im_[j]) * .25f; };
    for (int i = 0; i < Cols; i++)
    {
      const double b0 = 20 * pow(1000, i / (double)Cols) * Fft / rate, b1 = 20 * pow(1000, (i + 1.0) / Cols) * Fft / rate;
      float x = 0;
      if (b1 - b0 < 1.5)                             // in basso le colonne sono piu' strette di una riga: si raccorda
      {
        const double b = (b0 + b1) / 2;
        const int k = std::max((int)b, 1);
        const float f = (float)std::min(std::max(b - k, 0.0), 1.0);
        x = power(k) * (1 - f) + power(k + 1) * f;
      }
      else for (int k = std::max((int)ceil(b0), 1); k <= std::min((int)b1, Fft / 2 - 1); k++) x = std::max(x, power(k));
      const float d = std::max(10 * log10f(x + 1e-20f), -140.0f);
      to[i] += (d - to[i]) * (d > to[i] ? .7f : .18f);
    }
  }
}
