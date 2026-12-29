#include <od/mixer/Meter.h>
#include <algorithm>
#include <math.h>
#include <string.h>
#include <unistd.h>

namespace meter
{
  static float dB(double x) { return x > 1e-20 ? (float)(10 * log10(x)) : (float)None; }
  static float lufs(double e) { return e > 1e-10 ? (float)(-0.691 + 10 * log10(e)) : (float)None; }

  // ------------------------------------------------------------------ volume

  Loudness::Loudness(double rate) : rate_(rate), gate_(Bins), short_(Bins), energy_(Bins)
  {
    // I due filtri della norma, ricalcolati per qualunque frequenza
    const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196, K = tan(M_PI * f0 / rate), Vh = pow(10, G / 20), Vb = pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
    b_[0][0] = (Vh + Vb * K / Q + K * K) / a0, b_[0][1] = 2 * (K * K - Vh) / a0, b_[0][2] = (Vh - Vb * K / Q + K * K) / a0;
    a_[0][0] = 2 * (K * K - 1) / a0, a_[0][1] = (1 - K / Q + K * K) / a0;
    const double f1 = 38.13547087602444, Q1 = 0.5003270373238773, K1 = tan(M_PI * f1 / rate), c0 = 1 + K1 / Q1 + K1 * K1;
    b_[1][0] = 1, b_[1][1] = -2, b_[1][2] = 1;
    a_[1][0] = 2 * (K1 * K1 - 1) / c0, a_[1][1] = (1 - K1 / Q1 + K1 * K1) / c0;
    for (int p = 0; p < 3; p++)
      for (int j = 0; j < 12; j++)
      {
        const double d = 6 - j - (p + 1) / 4.0;
        h_[p][j] = (float)(sin(M_PI * d) / (M_PI * d) * (.66 + .34 * cos(M_PI * d / 6.5)));
      }
    step_ = (int)(rate / 10);
    reset();
  }
  void Loudness::reset()
  {
    memset(z_, 0, sizeof z_), memset(past_, 0, sizeof past_), memset(last_, 0, sizeof last_);
    tp_ = sp_ = 0, m_ = s_ = topM_ = topS_ = None;
    at_ = inStep_ = steps_ = 0, sum_ = 0, count_ = 0;
    std::fill(gate_.begin(), gate_.end(), 0), std::fill(short_.begin(), short_.end(), 0), std::fill(energy_.begin(), energy_.end(), 0);
  }
  void Loudness::add(const float *l, const float *r, int n)
  {
    const float *x[2] = {l, r};
    count_ += n;
    // Prima il picco: fra un campione e l'altro si guarda solo dove puo' superare il massimo visto finora
    for (int k = 0; k < n; k++)
    {
      for (int c = 0; c < 2; c++)
      {
        const float v = x[c][k], a = fabsf(v);
        past_[c][at_] = past_[c][at_ + 12] = v;
        if (a > sp_) sp_ = a;
        const float *p = past_[c] + at_ + 12;
        if (std::max(fabsf(p[-6]), fabsf(p[-5])) > tp_ * .55f)
          for (int q = 0; q < 3; q++)
          {
            float y = 0;
            for (int j = 0; j < 12; j++) y += p[-j] * h_[q][j];
            if (fabsf(y) > tp_) tp_ = fabsf(y);
          }
      }
      at_ = at_ == 11 ? 0 : at_ + 1;
    }
    if (sp_ > tp_) tp_ = sp_;
    for (int i = 0; i < n;)
    {
      const int m = std::min(n - i, step_ - inStep_);
      for (int c = 0; c < 2; c++)
      {
        double u0 = z_[c][0][0], u1 = z_[c][0][1], w0 = z_[c][1][0], w1 = z_[c][1][1], e = 0;
        for (int k = i; k < i + m; k++)
        {
          const double in = x[c][k] + 1e-20, y = b_[0][0] * in + u0;
          u0 = b_[0][1] * in - a_[0][0] * y + u1, u1 = b_[0][2] * in - a_[0][1] * y;
          const double o = y + w0;
          w0 = -2 * y - a_[1][0] * o + w1, w1 = y - a_[1][1] * o;
          e += o * o;
        }
        z_[c][0][0] = u0, z_[c][0][1] = u1, z_[c][1][0] = w0, z_[c][1][1] = w1;
        sum_ += e;
      }
      i += m, inStep_ += m;
      if (inStep_ == step_) block();
    }
  }
  void Loudness::block()
  {
    memmove(last_ + 1, last_, sizeof last_ - sizeof *last_);
    last_[0] = sum_ / step_, sum_ = 0, inStep_ = 0, steps_++;
    double e = 0;
    for (int i = 0; i < 4; i++) e += last_[i];
    e /= 4;
    if (steps_ >= 4)
    {
      m_ = lufs(e), topM_ = std::max(topM_, m_);
      if (m_ > -70) { const int b = std::min(std::max((int)((m_ + 80) * 10), 0), Bins - 1); gate_[b]++, energy_[b] += e; }
    }
    e = 0;
    const int have = std::min(steps_, 30);
    for (int i = 0; i < have; i++) e += last_[i];
    s_ = lufs(e / 30);
    if (steps_ >= 30)
    {
      topS_ = std::max(topS_, s_);
      if (s_ > -70) short_[std::min(std::max((int)((s_ + 80) * 10), 0), Bins - 1)]++;
    }
  }
  float Loudness::integrated() const
  {
    double e = 0;
    int64_t n = 0;
    for (int i = 0; i < Bins; i++) e += energy_[i], n += gate_[i];
    if (!n) return None;
    const float gate = lufs(e / n) - 10;
    const int from = std::max((int)ceilf((gate + 80) * 10 - 1e-3f), 0);
    e = 0, n = 0;
    for (int i = from; i < Bins; i++) e += energy_[i], n += gate_[i];
    return n ? lufs(e / n) : (float)None;
  }
  float Loudness::range() const
  {
    double e = 0;
    int64_t n = 0;
    for (int i = 0; i < Bins; i++) e += short_[i] * pow(10, ((i + .5) / 10 - 80) / 10), n += short_[i];
    if (!n) return 0;
    const int from = std::max((int)((10 * log10(e / n) - 20 + 80) * 10), 0);
    n = 0;
    for (int i = from; i < Bins; i++) n += short_[i];
    if (!n) return 0;
    const int64_t lo = (int64_t)((n - 1) * .1 + .5), hi = (int64_t)((n - 1) * .95 + .5);
    int a = from, b = from;
    int64_t seen = 0;
    for (int i = from; i < Bins; i++)
    {
      if (seen <= lo) a = i;
      if (seen <= hi) b = i;
      seen += short_[i];
      if (seen > hi) break;
    }
    return (b - a) / 10.0f;
  }
  float Loudness::truePeak() const { return dB((double)tp_ * tp_); }
  float Loudness::samplePeak() const { return dB((double)sp_ * sp_); }

  // ------------------------------------------------------------------ analizzatore

  Analyzer::~Analyzer()
  {
    if (on_) quit_ = true, pthread_join(thread_, 0);
  }
  void Analyzer::start(double rate)
  {
    if (on_) return;
    rate_ = rate;
    ring_.assign(Ring * 2, 0);
    win_.resize(Fft), re_.resize(Fft), im_.resize(Fft), cs_.resize(Fft / 2), sn_.resize(Fft / 2), rev_.resize(Fft);
    for (int i = 0; i < Fft; i++)
    {
      win_[i] = (float)((.5 - .5 * cos(2 * M_PI * i / Fft)) * 4 / Fft);      // un seno a fondo scala vale 1
      int r = 0;
      for (int b = 0; b < 13; b++) r |= (i >> b & 1) << (12 - b);
      rev_[i] = r;
    }
    for (int i = 0; i < Fft / 2; i++) cs_[i] = (float)cos(2 * M_PI * i / Fft), sn_[i] = (float)-sin(2 * M_PI * i / Fft);
    memset(&now_, 0, sizeof now_);
    for (int i = 0; i < Reading::Cols; i++) now_.spec[i] = now_.hold[i] = None;
    now_.m = now_.s = now_.i = now_.maxM = now_.maxS = now_.tp = now_.sp = None, now_.every = .5f;
    if (pthread_create(&thread_, 0, run, this)) return;
    on_ = true;
  }
  void Analyzer::push(const float *l, const float *r, int n, bool played)
  {
    if (!on_.load(std::memory_order_acquire)) return;
    const uint32_t w = in_.load(std::memory_order_relaxed);
    if (played && onPlay) mark_ = w, marked_ = true;
    if (w - out_.load(std::memory_order_acquire) + n > Ring) return;       // l'analisi e' indietro: si salta, l'audio non aspetta
    for (int i = 0; i < n; i++)
    {
      float *d = &ring_[((w + i) & (Ring - 1)) * 2];
      d[0] = l[i], d[1] = r[i];
    }
    in_.store(w + n, std::memory_order_release);
  }
  void Analyzer::read(Reading &r)
  {
    pthread_mutex_lock(&lock_);
    r = now_;
    pthread_mutex_unlock(&lock_);
  }
  void *Analyzer::run(void *p) { ((Analyzer *)p)->work(); return 0; }

  void Analyzer::spectrum(const float *l, const float *r, uint32_t end)
  {
    // Sinistra nella parte reale, destra in quella immaginaria: una trasformata sola per due canali
    for (int i = 0; i < Fft; i++)
    {
      const uint32_t k = (end - Fft + i) & (Ring - 1);
      re_[rev_[i]] = l[k] * win_[i], im_[rev_[i]] = r[k] * win_[i];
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
    auto power = [&](int k) { const int j = Fft - k; return (re_[k] * re_[k] + im_[k] * im_[k] + re_[j] * re_[j] + im_[j] * im_[j]) * .25f; };    // media dei due canali
    for (int i = 0; i < Reading::Cols; i++)
    {
      const double f0 = 20 * pow(1000, i / (double)Reading::Cols), f1 = 20 * pow(1000, (i + 1.0) / Reading::Cols), b0 = f0 * Fft / rate_, b1 = f1 * Fft / rate_;
      float p = 0;
      if (b1 - b0 < 1.5)                             // in basso le colonne sono piu' strette di una riga: si raccorda
      {
        const double b = (b0 + b1) / 2;
        const int k = std::max((int)b, 1);
        const float f = (float)std::min(std::max(b - k, 0.0), 1.0);
        p = power(k) * (1 - f) + power(k + 1) * f;
      }
      else
        for (int k = std::max((int)ceil(b0), 1); k <= std::min((int)b1, Fft / 2 - 1); k++) p = std::max(p, power(k));
      const float d = std::max(dB(p), -140.0f), was = now_.spec[i];
      now_.spec[i] = d > was ? d : was + (d - was) * .22f;
      now_.hold[i] = std::max(now_.hold[i], d);
    }
  }

  void Analyzer::work()
  {
    Loudness loud(rate_);
    std::vector<float> l(Ring), r(Ring);             // le stesse posizioni dell'anello, un canale alla volta
    uint32_t next = Hop;
    double pl = 0, pr = 0, x = 0;
    int nextLine = 1, seen = 0;
    float gain = 1;
    auto clear = [&] {
      loud.reset();
      pthread_mutex_lock(&lock_);
      for (float &h : now_.hold) h = None;
      now_.past = 0, now_.every = .5f;
      pthread_mutex_unlock(&lock_);
      nextLine = 1;
    };
    while (!quit_)
    {
      if (reset_.exchange(false)) clear();
      if (point != seen) seen = point, clear();      // un altro punto e' un'altra misura
      uint32_t o = out_.load(std::memory_order_relaxed);
      int n = (int)std::min<uint32_t>(in_.load(std::memory_order_acquire) - o, 1024);
      if (marked_ && (int32_t)(mark_ - o) <= 0) marked_ = false, clear();
      if (!n) { usleep(8000); continue; }
      float a[1024], b[1024];
      const double fade = exp(-n / (.3 * rate_));
      double sl = 0, sr = 0, sx = 0;
      for (int i = 0; i < n; i++)
      {
        const float *d = &ring_[((o + i) & (Ring - 1)) * 2];
        a[i] = l[(o + i) & (Ring - 1)] = d[0], b[i] = r[(o + i) & (Ring - 1)] = d[1];
        sl += a[i] * (double)a[i], sr += b[i] * (double)b[i], sx += a[i] * (double)b[i];
      }
      out_.store(o += n, std::memory_order_release);
      pl = pl * fade + sl, pr = pr * fade + sr, x = x * fade + sx;
      loud.add(a, b, n);
      if ((int32_t)(o - next) < 0 && n == 1024) continue;
      pthread_mutex_lock(&lock_);
      now_.m = loud.momentary(), now_.s = loud.shortTerm(), now_.maxM = loud.maxMomentary(), now_.maxS = loud.maxShort(), now_.tp = loud.truePeak(), now_.sp = loud.samplePeak();
      now_.i = loud.integrated(), now_.range = loud.range(), now_.seconds = loud.seconds();
      const double both = sqrt(pl * pr);
      now_.corr = pl + pr < 1e-7 ? 0 : both < 1e-9 * (pl + pr) ? 0 : (float)std::min(std::max(x / both, -1.0), 1.0);
      now_.balance = pl + pr < 1e-7 ? 0 : std::min(std::max(dB(pr / std::max(pl, 1e-12)), -24.0f), 24.0f);
      if ((int32_t)(o - next) >= 0)
      {
        next = o + Hop;
        spectrum(l.data(), r.data(), o);
        float top = 1e-3f;
        for (int i = 0; i < Reading::Dots; i++)
        {
          const uint32_t k = (o - 1 - i * 4) & (Ring - 1);
          now_.x[i] = (r[k] - l[k]) * .5f, now_.y[i] = (l[k] + r[k]) * .5f;
          top = std::max(top, std::max(fabsf(now_.x[i]), fabsf(now_.y[i])));
        }
        const float want = std::min(.9f / top, 60.0f);            // si ingrandisce da solo quando il suono e' piano
        gain += (want - gain) * (want < gain ? .5f : .06f);
        for (int i = 0; i < Reading::Dots; i++) now_.x[i] = std::min(std::max(now_.x[i] * gain, -1.0f), 1.0f), now_.y[i] = std::min(std::max(now_.y[i] * gain, -1.0f), 1.0f);
      }
      while (loud.seconds() >= nextLine * (double)now_.every)
      {
        if (now_.past == Reading::Past)              // piena: un punto ogni due, e si va avanti piu' larghi
        {
          for (int i = 0; i < Reading::Past / 2; i++) now_.line[i] = std::max(now_.line[i * 2], now_.line[i * 2 + 1]);
          now_.past /= 2, now_.every *= 2, nextLine = now_.past + 1;
          continue;
        }
        now_.line[now_.past++] = now_.s, nextLine++;
      }
      pthread_mutex_unlock(&lock_);
    }
  }
}
