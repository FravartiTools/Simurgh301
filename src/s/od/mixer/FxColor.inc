  // Seconda tappa: limiter, distorsione, degrader, chorus/vibrato/flanger, phaser. Incluso da Fx.cpp

  // ------------------------------------------------------------------ limiter
  // Guarda avanti: il guadagno arriva al punto giusto prima del picco, mai dopo. Solo sul master, dove il ritardo e' uguale per tutti
  enum { TpDelay = 6, TpTaps = 12 };
  static int ahead(double rate) { return std::min((int)(rate * 0.0015 + .5), 200); }
  int latency(int type, double rate) { return type == Limit ? ahead(rate) + TpDelay : 0; }

  class LimitUnit : public Unit
  {
  public:
    explicit LimitUnit(double r) : Unit(Limit), rate_(r), L_(ahead(r)), D_(L_ + TpDelay), M_(L_ + 2)
    {
      for (int p = 0; p < 3; p++)                    // i punti a 1/4, 2/4, 3/4 fra due campioni
        for (int j = 0; j < TpTaps; j++)
        {
          const double d = 6 - j - (p + 1) / 4.0;
          h_[p][j] = (float)(fabs(d) < 1e-9 ? 1 : sin(M_PI * d) / (M_PI * d) * (.66 + .34 * cos(M_PI * d / 6.5)));
        }
      reset();
    }
    void reset()
    {
      memset(x_, 0, sizeof x_);
      t_ = 0, head_ = tail_ = 0, env_ = slow_ = 0, sum_ = 0;
      for (float &b : box_) b = 0;                   // si ragiona in "quanto togliere": 0 = niente
    }
    void set(const float *v, bool now) { g_.set(Limit, v, now); if (now) jump_ = true; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      float in = in_;
      if (g_.moving)
      {
        g_.step(Limit, n, rate_);
        auto p = [&](int i) { return real(Limit, i, g_.at[i]); };
        in = lin(p(LimIn)), top_ = lin(p(LimTop)), auto_ = p(LimAuto) > .5f, tp_ = p(LimTrue) > .5f;
        const double rel = p(LimRelease) / 1000;
        rel_ = (float)(1 - exp(-1 / (rate_ * (auto_ ? rel * .5 : rel))));
        up_ = (float)(1 - exp(-1 / (rate_ * .2))), down_ = (float)(1 - exp(-1 / (rate_ * rel * 6)));
        if (jump_) in_ = in, jump_ = false;
      }
      const float d = (in - in_) / n;
      float most = 0;
      for (int k = 0; k < n; k++, t_++)
      {
        in_ += d;
        const float a = l[k] * in_, b = r[k] * in_;
        const uint32_t w = t_ & Mask;
        x_[0][w] = x_[0][w + Size] = a, x_[1][w] = x_[1][w + Size] = b;
        // Il picco vero attorno al campione di sei passi fa
        const float *pl = x_[0] + w + Size, *pr = x_[1] + w + Size;
        float peak = std::max(std::max(fabsf(pl[-6]), fabsf(pr[-6])), std::max(fabsf(pl[-5]), fabsf(pr[-5])));
        if (tp_ && peak > top_ * .6f)                // sotto, fra due campioni non puo' arrivare alla soglia
          for (int p = 0; p < 3; p++)
          {
            float y = 0, z = 0;
            for (int j = 0; j < TpTaps; j++) y += pl[-j] * h_[p][j], z += pr[-j] * h_[p][j];
            peak = std::max(peak, std::max(fabsf(y), fabsf(z)));
          }
        const float cut = peak > top_ ? 1 - top_ / peak : 0;
        // Il massimo degli ultimi M campioni
        while (tail_ != head_ && qv_[(tail_ - 1) & Mask] <= cut) tail_--;
        qv_[tail_ & Mask] = cut, qt_[tail_ & Mask] = t_, tail_++;
        while (t_ - qt_[head_ & Mask] >= (uint32_t)M_) head_++;
        const float want = qv_[head_ & Mask];
        if (auto_)
        {
          slow_ += (want - slow_) * (want > slow_ ? up_ : down_);
          const float floor = std::max(want, std::min(slow_, env_));
          env_ = want > env_ ? want : env_ + (floor - env_) * rel_;
        }
        else env_ = want > env_ ? want : env_ + (want - env_) * rel_;
        // Media sul tempo di anticipo: scende dolce e finisce di scendere esattamente sul picco
        const int at = t_ % L_;
        sum_ += env_ - box_[at], box_[at] = env_;
        if (at == L_ - 1) { double s = 0; for (int i = 0; i < L_; i++) s += box_[i]; sum_ = s; }
        const float less = (float)(sum_ / L_), g = 1 - less;
        most = std::max(most, less);
        l[k] = std::min(std::max(pl[-D_] * g, -top_), top_), r[k] = std::min(std::max(pr[-D_] * g, -top_), top_);
      }
      in_ = in;
      if (most > 1e-4f) lost(-6.0206f * log2f_(std::max(1 - most, 1e-6f)));
    }
  private:
    enum { Size = 512, Mask = Size - 1 };
    double rate_;
    const int L_, D_, M_;
    Glide g_;
    bool jump_ = true, auto_ = true, tp_ = true;
    float in_ = 1, top_ = 1, rel_ = 0, up_ = 0, down_ = 0, env_, slow_, h_[3][TpTaps];
    float x_[2][Size * 2], qv_[Size], box_[256];
    uint32_t qt_[Size], t_, head_, tail_;
    double sum_;
  };

  // ------------------------------------------------------------------ distorsione

  static inline float drive0(float x, float b) { return tanh_(x + b) - tanh_(b); }                      // overdrive: morbido, sbilanciato dal BIAS
  static inline float drive1(float x, float b) { x += b * .6f; const float q = x * x; return x / sqrtf(sqrtf(1 + q * q)) - b * .5f; }      // diodi
  static inline float drive2(float x, float b)       // fuzz: quasi quadro, la meta' sotto piu' corta, un filo d'ottava
  {
    const float y = tanh_(2.5f * (x + (.15f + b) * fabsf(x)));
    return y < 0 ? y * .65f : y;
  }
  float driveShape(int style, float x, float bias) { return style == 0 ? drive0(x, bias) : style == 1 ? drive1(x, bias) : drive2(x, bias); }

  struct Cascade                                     // filtri in fila, due canali
  {
    Bi c[2];
    Real z[2][2][2];
    void reset() { memset(z, 0, sizeof z); }
    void run(float *l, float *r, int n, int stages)
    {
      float *x[2] = {l, r};
      for (int i = 0; i < stages; i++)
        for (int s = 0; s < 2; s++)
        {
          const Bi q = c[i];
          Real a = z[i][s][0], b = z[i][s][1];
          for (int k = 0; k < n; k++)
          {
            const Real in = x[s][k] + Tiny, y = q.b0 * in + a;
            a = q.b1 * in - q.a1 * y + b, b = q.b2 * in - q.a2 * y;
            x[s][k] = (float)y;
          }
          z[i][s][0] = a, z[i][s][1] = b;
        }
    }
  };

  class DriveUnit : public Unit
  {
  public:
    explicit DriveUnit(double r) : Unit(Drive), rate_(r), a_(2 * (.25 - 20000 / (r * 2))), b_(2 * (.25 - 20000 / (r * 4))) { dc_.c[0] = design(HighPass, 12, 0, .7071, r); reset(); }
    void reset() { a_.reset(), b_.reset(), low_.reset(), tone_.reset(), dc_.reset(); }
    void set(const float *v, bool now) { g_.set(Drive, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      if (g_.moving)
      {
        g_.step(Drive, n, rate_);
        auto p = [&](int i) { return real(Drive, i, g_.at[i]); };
        style_ = (int)p(DrStyle), over_ = (int)p(DrOver), hp_ = p(DrLow) > 20.5f;
        to_[0] = lin(p(DrGain)), to_[1] = p(DrBias) / 100, to_[2] = p(DrMix) / 100, to_[3] = lin(p(DrOut)) * Level;
        if (hp_) low_.c[0] = design(HighPass, p(DrLow), 0, .7071, rate_);
        tone_.c[0] = design(LowPass, p(DrTone), 0, .7071, rate_);
        if (jump_) memcpy(now_, to_, sizeof now_), jump_ = false;
      }
      float w[2][Frames], u[2][Frames * 2], v[2][Frames * 4];
      memcpy(w[0], l, sizeof(float) * n), memcpy(w[1], r, sizeof(float) * n);
      if (hp_) low_.run(w[0], w[1], n, 1);
      if (!over_) shape(w[0], n), shape(w[1], n);
      else
      {
        a_.up(w[0], w[1], u[0], u[1], n);
        if (over_ > 1) b_.up(u[0], u[1], v[0], v[1], n * 2), shape(v[0], n * 4), shape(v[1], n * 4), b_.down(v[0], v[1], u[0], u[1], n * 2);
        else shape(u[0], n * 2), shape(u[1], n * 2);
        a_.down(u[0], u[1], w[0], w[1], n);
      }
      dc_.run(w[0], w[1], n, 1), tone_.run(w[0], w[1], n, 1);
      const float dm = (to_[2] - now_[2]) / n, dg = (to_[3] - now_[3]) / n;
      for (int k = 0; k < n; k++)
      {
        const float m = now_[2] + dm * (k + 1), g = (now_[3] + dg * (k + 1)) * m;
        l[k] = l[k] * (1 - m) + w[0][k] * g, r[k] = r[k] * (1 - m) + w[1][k] * g;
      }
      memcpy(now_, to_, sizeof now_);
    }
  private:
    static constexpr float Level = .35f;             // al massimo della spinta si resta vicino al livello di un suono normale
    template <class F> void shaped(float *p, int n, F f)
    {
      const float g = now_[0], dg = (to_[0] - g) / n, b = now_[1], db = (to_[1] - b) / n;
      for (int k = 0; k < n; k++) p[k] = f(p[k] * (g + dg * (k + 1)) * (1 / Level), b + db * (k + 1));
    }
    void shape(float *p, int n)
    {
      if (style_ == 0) shaped(p, n, [](float x, float b) { return drive0(x, b); });
      else if (style_ == 1) shaped(p, n, [](float x, float b) { return drive1(x, b); });
      else shaped(p, n, [](float x, float b) { return drive2(x, b); });
    }
    double rate_;
    Glide g_;
    Half<8> a_;
    Half<4> b_;
    Cascade low_, tone_, dc_;
    bool jump_ = true, hp_ = false;
    int style_ = 0, over_ = 1;
    float to_[4] = {1, 0, 1, 1}, now_[4] = {1, 0, 1, 1};
  };

  // ------------------------------------------------------------------ degrader

  static inline float quant(float x, float q, bool mu)
  {
    x = std::min(std::max(x, -1.0f), 1.0f);
    if (!mu) return floorf(x * q + .5f) / q;
    // A 8 bit logaritmici: i passi sono fini dove il suono e' piano
    const float y = floorf(log2f_(1 + 255 * fabsf(x)) * .125f * q + .5f) / q, z = (exp2f_(y * 8) - 1) / 255;
    return x < 0 ? -z : z;
  }
  float crushShape(int coding, float bits, float x) { return quant(x, exp2f_(bits - 1), coding == 1); }

  class CrushUnit : public Unit
  {
  public:
    explicit CrushUnit(double r) : Unit(Crush), rate_(r) { reset(); }
    void reset() { pre_.reset(), post_.reset(), held_[0] = held_[1] = last_[0] = last_[1] = 0, phase_ = 0; }
    void set(const float *v, bool now) { g_.set(Crush, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      if (g_.moving)
      {
        g_.step(Crush, n, rate_);
        auto p = [&](int i) { return real(Crush, i, g_.at[i]); };
        const double hz = p(CrRate);
        q_ = exp2f_(p(CrBits) - 1), step_ = hz > rate_ * .999 ? 1 : (float)(hz / rate_), mu_ = p(CrCode) > .5f, jit_ = p(CrJitter) / 100;
        whole_ = p(CrBits) > 15.95f && !mu_;
        const int f = hz < rate_ * .84 ? (int)p(CrFilter) : 0;
        before_ = f & 1, after_ = f & 2;
        if (f) pre_.c[0] = post_.c[0] = design(LowPass, hz * .45, 0, .5412, rate_), pre_.c[1] = post_.c[1] = design(LowPass, hz * .45, 0, 1.3066, rate_);
        to_[0] = lin(p(CrIn)), to_[1] = p(CrMix) / 100, to_[2] = lin(p(CrOut));
        if (jump_) memcpy(now_, to_, sizeof now_), jump_ = false;
      }
      float w[2][Frames];
      const float di = (to_[0] - now_[0]) / n, dm = (to_[1] - now_[1]) / n, dg = (to_[2] - now_[2]) / n;
      for (int k = 0; k < n; k++) { const float g = now_[0] + di * (k + 1); w[0][k] = l[k] * g, w[1][k] = r[k] * g; }
      if (before_) pre_.run(w[0], w[1], n, 2);
      float *x[2] = {w[0], w[1]};
      for (int k = 0; k < n; k++)
      {
        float step = step_;
        if (jit_ > 0)
        {
          seed_ = seed_ * 1664525 + 1013904223;
          step *= 1 + jit_ * .9f * ((int32_t)seed_ * (1 / 2147483648.0f));
        }
        phase_ += step;
        if (step_ >= 1) for (int s = 0; s < 2; s++) x[s][k] = whole_ ? std::min(std::max(x[s][k], -1.0f), 1.0f) : quant(x[s][k], q_, mu_);
        else if (phase_ >= 1)
        {
          // L'istante giusto cade fra due campioni: lo scalino si divide fra i due, senza aggiungere altro sporco
          phase_ -= (int)phase_;
          const float f = std::min(phase_ / step, 1.0f);
          for (int s = 0; s < 2; s++)
          {
            const float in = x[s][k], at = in + (last_[s] - in) * f, was = held_[s];
            last_[s] = in;
            held_[s] = whole_ ? std::min(std::max(at, -1.0f), 1.0f) : quant(at, q_, mu_);
            x[s][k] = was + (held_[s] - was) * f;
          }
        }
        else
          for (int s = 0; s < 2; s++) last_[s] = x[s][k], x[s][k] = held_[s];
      }
      if (after_) post_.run(w[0], w[1], n, 2);
      for (int k = 0; k < n; k++)
      {
        const float m = now_[1] + dm * (k + 1), g = (now_[2] + dg * (k + 1));
        l[k] = (l[k] * (1 - m) + w[0][k] * m) * g, r[k] = (r[k] * (1 - m) + w[1][k] * m) * g;
      }
      memcpy(now_, to_, sizeof now_);
    }
  private:
    double rate_;
    Glide g_;
    Cascade pre_, post_;
    bool jump_ = true, mu_ = false, whole_ = false, before_ = false, after_ = false;
    uint32_t seed_ = 1;
    float q_ = 2048, step_ = 1, jit_ = 0, phase_, held_[2], last_[2], to_[3] = {1, 1, 1}, now_[3] = {1, 1, 1};
  };

  // ------------------------------------------------------------------ modulazioni

  static const float beatsOf[] = {0, 32, 16, 8, 4, 2, 1, .5f, 1 / 3.0f, .25f};
  float lfoHz(int sync, float hz) { return sync > 0 && sync < 10 ? Rack::bpm / 60 / beatsOf[sync] : hz; }
  static inline float wave(float p)                  // seno, p in giri
  {
    p -= floorf(p);
    const float x = p < .5f ? p : p - 1, y = 8 * x - 16 * x * fabsf(x);          // parabola, poi corretta: errore 0,1%
    return y * (.775f + .225f * fabsf(y));
  }
  static const int Step16 = 16;

  class ChorusUnit : public Unit
  {
  public:
    explicit ChorusUnit(double r) : Unit(Chorus), rate_(r) { reset(); }
    void reset() { memset(z_, 0, sizeof z_), w_ = 0, a_ = b_ = 0, back_[0] = back_[1] = 0, first_ = true; }
    void set(const float *v, bool now) { g_.set(Chorus, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      if (g_.moving)
      {
        g_.step(Chorus, n, rate_);
        auto p = [&](int i) { return real(Chorus, i, g_.at[i]); };
        const int mode = (int)p(ChMode);
        first_ |= mode != mode_, mode_ = mode;     // un altro modo riparte dai ritardi suoi
        hz_ = p(ChRate), sync_ = (int)p(ChSync), depth_ = p(ChDepth) / 100, delay_ = p(ChDelay) / 1000, wide_ = p(ChWidth) / 100;
        to_[0] = mode_ == 1 ? 0 : p(ChBack) / 100, to_[1] = mode_ == 1 ? 1 : p(ChMix) / 100;
        if (jump_) memcpy(now_, to_, sizeof now_), jump_ = false;
      }
      const float hz = lfoHz(sync_, hz_), sr = (float)rate_;
      const bool two = mode_ == 0;
      const float even = two ? .70710678f : 1;
      for (int i = 0; i < n; i += Step16)
      {
        const int m = std::min((int)Step16, n - i);
        a_ += hz * m / sr, b_ += hz * .73f * m / sr;
        a_ -= floorf(a_), b_ -= floorf(b_);
        float goal[2][2];
        for (int s = 0; s < 2; s++)
        {
          const float off = s * wide_ * (mode_ == 0 ? .25f : .5f);
          goal[s][0] = std::max(reach(wave(a_ + off), hz, 1) * sr, 1.0f), goal[s][1] = two ? std::max(reach(wave(b_ + off + .5f), hz, 1.37f) * sr, 1.0f) : 0;
          if (first_) at_[s][0] = goal[s][0], at_[s][1] = goal[s][1];
        }
        first_ = false;
        for (int s = 0; s < 2; s++)
        {
          float *x = s ? r : l;
          const float d0 = (goal[s][0] - at_[s][0]) / m, d1 = (goal[s][1] - at_[s][1]) / m;
          uint32_t w = w_;
          for (int k = i; k < i + m; k++, w++)
          {
            const float c = (k + 1) / (float)n, fb = now_[0] + (to_[0] - now_[0]) * c, mix = now_[1] + (to_[1] - now_[1]) * c;
            z_[s][w & Mask] = x[k] + std::min(std::max(back_[s] * fb, -4.0f), 4.0f) + 1e-18f;
            at_[s][0] += d0;
            float y = tap(z_[s], w, at_[s][0]);
            if (two) at_[s][1] += d1, y = (y + tap(z_[s], w, at_[s][1])) * even;
            back_[s] = y;
            const float dry = 1 - mix;
            x[k] = (x[k] * dry + y * mix) * (two ? 1 / sqrtf(dry * dry + mix * mix) : 1);
          }
        }
        w_ += m;
      }
      memcpy(now_, to_, sizeof now_);
    }
  private:
    enum { Size = 8192, Mask = Size - 1 };
    // Ritardo in secondi. DEPTH e' in intonazione, cosi' vale lo stesso a ogni velocita'; il flanger spazza invece tutto il ritardo
    float reach(float o, float hz, float k) const
    {
      if (mode_ == 2) return delay_ * (1 - depth_ * .95f * (.5f - .5f * o));
      const float s = std::min((mode_ == 1 ? .06f : .03f) * depth_ / (6.2831853f * std::max(hz, .02f)), std::min(delay_ * .9f, .006f));
      return delay_ * k + s * o;
    }
    static inline float tap(const float *z, uint32_t w, float d)       // interpolazione cubica
    {
      const int i = (int)d;
      const float f = d - i, a = z[(w - i + 1) & Mask] * (i > 0), b = z[(w - i) & Mask], c = z[(w - i - 1) & Mask], e = z[(w - i - 2) & Mask];
      return b + .5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
    double rate_;
    Glide g_;
    bool jump_ = true, first_ = true;
    int mode_ = 0, sync_ = 0;
    float hz_ = 1, depth_ = 0, delay_ = .01f, wide_ = 0, a_, b_, back_[2], at_[2][2], to_[2] = {0, 0}, now_[2] = {0, 0};
    uint32_t w_;
    float z_[2][Size];
  };

  static const int stagesOf[] = {4, 6, 8, 12};
  class PhaserUnit : public Unit
  {
  public:
    explicit PhaserUnit(double r) : Unit(Phaser), rate_(r) { reset(); }
    void reset() { memset(x_, 0, sizeof x_), memset(y_, 0, sizeof y_), back_[0] = back_[1] = 0, a_ = 0, first_ = true; }
    void set(const float *v, bool now) { g_.set(Phaser, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      if (g_.moving)
      {
        g_.step(Phaser, n, rate_);
        auto p = [&](int i) { return real(Phaser, i, g_.at[i]); };
        hz_ = p(PhRate), sync_ = (int)p(PhSync), depth_ = p(PhDepth) / 100, at_ = p(PhCenter), wide_ = p(PhWidth) / 100, stages_ = stagesOf[(int)p(PhStages)];
        to_[0] = p(PhBack) / 100, to_[1] = p(PhMix) / 100;
        if (jump_) memcpy(now_, to_, sizeof now_), jump_ = false;
      }
      const float hz = lfoHz(sync_, hz_);
      for (int i = 0; i < n; i += Step16)
      {
        const int m = std::min((int)Step16, n - i);
        a_ += hz * m / (float)rate_, a_ -= floorf(a_);
        for (int s = 0; s < 2; s++)
        {
          const float f = std::min(std::max(at_ * exp2f_(2 * depth_ * wave(a_ + s * wide_ * .5f)), 30.0f), (float)rate_ * .4f);
          const float t = tanf(3.14159265f * f / (float)rate_), goal = (t - 1) / (t + 1);
          if (first_) c_[s] = goal;
          float c = c_[s], *x = s ? r : l, fb = back_[s];
          const float d = (goal - c) / m;
          for (int k = i; k < i + m; k++)
          {
            c += d;
            const float q = (k + 1) / (float)n, mix = now_[1] + (to_[1] - now_[1]) * q;
            float v = x[k] + std::min(std::max(fb * (now_[0] + (to_[0] - now_[0]) * q), -4.0f), 4.0f) + 1e-18f;
            for (int j = 0; j < stages_; j++) { const float o = c * (v - y_[s][j]) + x_[s][j]; x_[s][j] = v, y_[s][j] = o, v = o; }
            fb = v;
            x[k] = x[k] * (1 - mix) + v * mix;
          }
          c_[s] = goal, back_[s] = fb;
        }
        first_ = false;
      }
      memcpy(now_, to_, sizeof now_);
    }
  private:
    double rate_;
    Glide g_;
    bool jump_ = true, first_ = true;
    int stages_ = 4, sync_ = 0;
    float hz_ = 1, depth_ = 0, at_ = 800, wide_ = 0, a_, c_[2], back_[2], x_[2][12], y_[2][12], to_[2] = {0, 0}, now_[2] = {0, 0};
  };
  float phaserDb(const float *v, double hz, double rate, double lfo)
  {
    const double f = std::min(std::max(real(Phaser, PhCenter, v[PhCenter]) * pow(2, 2 * real(Phaser, PhDepth, v[PhDepth]) / 100 * lfo), 30.0), rate * .4);
    const double t = tan(M_PI * f / rate), c = (t - 1) / (t + 1), w = 2 * M_PI * hz / rate, m = real(Phaser, PhMix, v[PhMix]) / 100, fb = real(Phaser, PhBack, v[PhBack]) / 100;
    const std::complex<double> z = std::polar(1.0, -w), a = std::pow((c + z) / (1.0 + c * z), stagesOf[(int)real(Phaser, PhStages, v[PhStages])]);
    return (float)(20 * log10(std::abs((1 - m) + m * a / (1.0 - fb * a * z)) + 1e-9));
  }
