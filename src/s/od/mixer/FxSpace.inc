  // Terza tappa: eco a nastro e riverbero. Incluso da Fx.cpp

  // ------------------------------------------------------------------ eco a nastro

  static const float echoBeats[] = {0, .125f, 1 / 6.0f, .25f, 1 / 3.0f, .375f, .5f, 2 / 3.0f, .75f, 1, 4 / 3.0f, 1.5f, 2, 4};
  float echoMs(int sync, float ms) { return std::min(sync > 0 && sync < 14 ? echoBeats[sync] * 60000 / std::max((float)Rack::bpm, 20.0f) : ms, 4000.0f); }

  class TapeUnit : public Unit
  {
  public:
    explicit TapeUnit(double r) : Unit(Tape), rate_(r), z_(Size * 2, 0.0f) { reset(); }
    // Il nastro e' lungo: invece di cancellarlo si ricorda quanto e' stato scritto
    void reset() { valid_ = 0, loop_.reset(), first_ = true, env_ = 0, hold_ = 0, a_ = b_ = 0, drift_ = drift2_ = 0; }
    bool light() const { return false; }
    int tail() const { return (int)(goal_ * 1.1f) + 4800; }
    void set(const float *v, bool now) { g_.set(Tape, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      if (g_.moving)
      {
        g_.step(Tape, n, rate_);
        auto p = [&](int i) { return real(Tape, i, g_.at[i]); };
        ms_ = p(TaTime), sync_ = (int)p(TaSync), wow_ = p(TaWow) / 100, heads_ = (int)p(TaHeads) + 1, ping_ = p(TaMode) > .5f, duck_ = p(TaDuck) / 100, frozen_ = p(TaHold) > .5f;
        to_[0] = p(TaBack) / 100, to_[1] = p(TaMix) / 100, to_[2] = .4f + 3 * p(TaDrive) / 100;
        loop_.c[0] = design(HighPass, p(TaLow), 0, .6, rate_), loop_.c[1] = design(LowPass, p(TaHigh), 0, .6, rate_);
        if (jump_) memcpy(now_, to_, sizeof now_), jump_ = false;
      }
      goal_ = std::max(echoMs(sync_, ms_), 20.0f) * .001f * (float)rate_;
      if (first_) at_ = goal_, first_ = false;
      const float sr = (float)rate_, slide = 1 - expf(-Step16 / (.12f * sr));
      float w[2][Frames], fb[2][Frames];
      const float even = heads_ == 1 ? 1 : heads_ == 2 ? .8f : .7f;
      for (int i = 0; i < n; i += Step16)
      {
        // Il motore: cambiare tempo tira il nastro, e la velocita' non e' mai perfetta
        const int m = std::min((int)Step16, n - i);
        a_ += .61f * m / sr, b_ += 6.3f * m / sr;
        a_ -= floorf(a_), b_ -= floorf(b_);
        seed_ = seed_ * 1664525 + 1013904223;
        drift_ += ((int32_t)seed_ * (1 / 2147483648.0f) - drift_) * .004f, drift2_ += (drift_ - drift2_) * .004f;
        at_ += (goal_ - at_) * slide;
        const float shake = wow_ * sr * (.0028f * wave(a_) + .00009f * wave(b_) + .05f * drift2_), from = first2_ ? at_ + shake : was_;
        const float d = (at_ + shake - from) / m;
        first2_ = false, was_ = at_ + shake;
        for (int s = 0; s < 2; s++)
          for (int k = 0; k < m; k++)
          {
            const float t = std::max(from + d * (k + 1), (float)n + 4);
            const uint32_t at = w_ + i + k;
            const float y = read(s, at, t);
            float o = y;
            for (int h = 1; h < heads_; h++) o += read(s, at, std::max(t * h / heads_, (float)n + 4));
            fb[s][i + k] = y, w[s][i + k] = o * even;
          }
      }
      // Le ripetizioni passano dal nastro: filtri e saturazione a ogni giro. HOLD lo chiude ad anello
      const float hold = frozen_ ? 1 : 0;
      if (hold_ < 1 || hold < 1) loop_.run(fb[0], fb[1], n, 2);
      const float *z0 = fb[0], *z1 = fb[1];
      float *t0 = &z_[0], *t1 = &z_[Size];
      const float db = (to_[0] - now_[0]) / n, dg = (to_[2] - now_[2]) / n, dm = (to_[1] - now_[1]) / n, dh = (hold - hold_) / n;
      for (int k = 0; k < n; k++)
      {
        const float back = now_[0] + db * (k + 1), g = now_[2] + dg * (k + 1), mix = now_[1] + dm * (k + 1), h = hold_ + dh * (k + 1);
        const uint32_t at = (w_ + k) & Mask;
        float a = l[k], b = r[k], c = z0[k] * back, e = z1[k] * back;
        if (ping_) a = (a + b) * .70710678f, b = 0, std::swap(c, e);
        a = tanh_((a + c) * g) / g, b = tanh_((b + e) * g) / g;
        if (h > 0) a += (read(0, w_ + k, floorf(std::max(goal_, (float)n + 4))) - a) * h, b += (read(1, w_ + k, floorf(std::max(goal_, (float)n + 4))) - b) * h;
        t0[at] = a + 1e-18f, t1[at] = b + 1e-18f;
        const float in = std::max(fabsf(l[k]), fabsf(r[k]));
        env_ += (in - env_) * (in > env_ ? .004f : .00008f);
        const float q = mix * (1 - duck_ * std::min(env_ * 5, 1.0f)), dry = std::min(2 - 2 * mix, 1.0f);      // fino a meta' il suono diretto resta intero
        const float up = std::min(2 * q, 1.0f);
        l[k] = l[k] * dry + w[0][k] * up, r[k] = r[k] * dry + w[1][k] * up;
      }
      w_ += n, valid_ = std::min(valid_ + n, (int)Size - 8);
      hold_ = hold;
      memcpy(now_, to_, sizeof now_);
    }
  private:
    enum { Size = 1 << 18, Mask = Size - 1 };        // cinque secondi e mezzo
    inline float read(int s, uint32_t w, float d) const
    {
      const int i = (int)d;
      if (i + 2 - (int)(w - w_) >= valid_) return 0;
      const float *z = &z_[s * Size], f = d - i, a = z[(w - i + 1) & Mask], b = z[(w - i) & Mask], c = z[(w - i - 1) & Mask], e = z[(w - i - 2) & Mask];
      return b + .5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
    double rate_;
    Glide g_;
    Cascade loop_;
    std::vector<float> z_;
    bool jump_ = true, first_ = true, first2_ = true, ping_ = false, frozen_ = false;
    int sync_ = 0, heads_ = 1, valid_ = 0;
    uint32_t w_ = 0, seed_ = 7;
    float ms_ = 375, wow_ = 0, duck_ = 0, goal_ = 18000, at_ = 18000, was_ = 0, env_ = 0, hold_ = 0, a_ = 0, b_ = 0, drift_ = 0, drift2_ = 0, to_[3] = {0, 0, 1}, now_[3] = {0, 0, 1};
  };

  // ------------------------------------------------------------------ riverbero
  // Otto linee di ritardo che si scambiano tutto a ogni giro, dopo quattro diffusori per lato

  static const float lineMs[3][8] = {{19.1f, 23.3f, 27.7f, 31.1f, 35.9f, 39.7f, 43.1f, 47.9f}, {31.3f, 37.1f, 41.9f, 47.3f, 53.9f, 59.3f, 67.1f, 73.7f}, {59.9f, 68.3f, 77.9f, 86.3f, 95.1f, 104.9f, 113.7f, 127.3f}};
  static const float diffMs[2][4] = {{4.77f, 3.59f, 12.73f, 9.31f}, {5.13f, 3.89f, 11.89f, 9.97f}};
  static const float earlyMs[2][6] = {{7.1f, 13.9f, 19.7f, 29.3f, 37.1f, 49.9f}, {5.3f, 11.7f, 23.1f, 31.9f, 41.3f, 53.7f}}, earlyGain[6] = {.8f, -.7f, .6f, -.5f, .42f, -.34f};
  static const int shimmerOf[] = {12, 7, 19, 24, -12, 5};
  float reverbLineMs(int type, int i) { return lineMs[type][i]; }

  typedef int32_t VI __attribute__((vector_size(16), aligned(8)));
  class ReverbUnit : public Unit
  {
  public:
    explicit ReverbUnit(double r) : Unit(Reverb), rate_(r), mem_(Total, 0.0f) { reset(); }
    void reset()
    {
      if (!clean_) std::fill(mem_.begin(), mem_.end(), 0.0f);
      clean_ = true;                                 // appena creato e' gia' vuoto: non si ricancella nel thread audio
      memset(low_, 0, sizeof low_), in_.reset(), back_.reset();
      first_ = true, phase_ = 0, spin_[0] = 0, spin_[1] = .5f, shim_[0] = shim_[1] = 0;
      for (int i = 0; i < 8; i++) lfo_[i] = i * .125f;
    }
    bool light() const { return false; }
    int tail() const { return (int)(rate_ * .5); }
    void set(const float *v, bool now) { g_.set(Reverb, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      if (g_.moving)
      {
        g_.step(Reverb, n, rate_);
        auto p = [&](int i) { return real(Reverb, i, g_.at[i]); };
        const int type = (int)p(ReType);
        const float sr = (float)rate_, size = .45f + .85f * p(ReSize) / 100, decay = p(ReDecay);
        frozen_ = p(ReFreeze) > .5f;
        mod_ = frozen_ ? 0 : p(ReMod) / 100, wide_ = p(ReWidth) / 100, step_ = powf(2, shimmerOf[(int)p(RePitch)] / 12.0f);
        pre_ = p(RePre) * .001f * sr + 1;
        float power = 0;
        for (int i = 0; i < 8; i++)
        {
          len_[i] = std::min(lineMs[type][i] * size * .001f * sr, (float)Line - 400);
          to_[4 + i] = frozen_ ? 1 : exp2f_(-9.9657843f * len_[i] / (sr * decay));
          power += to_[4 + i] * to_[4 + i] / 8;
        }
        // Una coda piu' lunga porta piu' energia: se ne compensa una parte
        const float calm = powf(std::max(1 - std::min(power, .9995f), .0005f), .36f);
        if (!frozen_) level_ = 1.8f * calm;
        to_[0] = p(ReMix) / 100, to_[1] = frozen_ ? 0 : 1, to_[2] = level_, to_[3] = frozen_ ? 0 : p(ReShimmer) / 100 * calm * 1.5f;
        damp_ = frozen_ ? 1 : 1 - expf(-6.2831853f * p(ReDamp) / sr);
        early_ = type == 0 ? .3f : type == 2 ? .1f : 0;
        spread_ = size;
        diff_ = type == 0 ? .6f : .7f;
        in_.c[0] = design(HighPass, p(ReLow), 0, .7071, rate_);
        back_.c[0] = design(HighPass, 180, 0, .7071, rate_), back_.c[1] = design(LowPass, std::min(p(ReDamp) * 1.4f, 9000.0f), 0, .7071, rate_);
        for (int s = 0; s < 2; s++)
        {
          for (int i = 0; i < 4; i++) dl_[s][i] = (int)(diffMs[s][i] * (.7f + .3f * size) * .001f * sr);
          for (int i = 0; i < 6; i++) el_[s][i] = (int)(earlyMs[s][i] * size * .001f * sr);
        }
        if (jump_) memcpy(now_, to_, sizeof now_), jump_ = false;
      }
      clean_ = false;
      if (first_) { fresh_ = true; for (int i = 0; i < 8; i++) at_[i] = len_[i]; preAt_ = pre_; first_ = false; }
      const float sr = (float)rate_;
      float w[2][Frames], sh[2][Frames];
      memcpy(w[0], l, sizeof(float) * n), memcpy(w[1], r, sizeof(float) * n);
      in_.run(w[0], w[1], n, 1);

      // Shimmer: la coda, trasposta, rientra. Due testine che si danno il cambio in ogni lato
      const bool shine = now_[3] > 0 || to_[3] > 0;
      if (shine)
      {
        const float ds = (1 - step_) / Window;
        for (int s = 0; s < 2; s++)
        {
          float *z = &mem_[Shift + s * Turn], ph = spin_[s];
          for (int k = 0; k < n; k++)
          {
            ph += ds;
            ph -= floorf(ph);
            const float q = ph < .5f ? ph + .5f : ph - .5f, ga = 1 - fabsf(2 * ph - 1), sa = ga * ga * (3 - 2 * ga);
            const uint32_t t = t_ + k;
            sh[s][k] = near(z, t, 2 + ph * Window) * sa + near(z, t, 2 + q * Window) * (1 - sa);
          }
          spin_[s] = ph;
        }
        back_.run(sh[0], sh[1], n, 2);
      }

      float step[8], d[8];
      const float glide = 1 - expf(-n / (.08f * sr));
      for (int i = 0; i < 8; i++)
      {
        lfo_[i] += (.31f + .083f * i) * n / sr, lfo_[i] -= floorf(lfo_[i]);
        const float goal = frozen_ ? floorf(at_[i] + .5f) : at_[i] + (len_[i] - at_[i]) * glide + 0;
        if (!frozen_) at_[i] = goal;
        const float to = goal + mod_ * sr * .00045f * wave(lfo_[i]);
        if (fresh_) cur_[i] = to;
        d[i] = cur_[i], step[i] = (to - cur_[i]) / n, cur_[i] = to;
      }
      fresh_ = false;
      preAt_ += (pre_ - preAt_) * glide;
      const int pre = std::min((int)preAt_, (int)Pre - 8000);
      float inc[12];
      for (int i = 0; i < 12; i++) inc[i] = (to_[i] - now_[i]) / n;
      V gv[2], iv[2], lv[2];
      VI fv[2], jv[2];
      const VI Low = {131071, 131071, 131071, 131071};
      int32_t at[8], by[8];
      const float *lines = &mem_[Lines];
      for (int i = 0; i < 8; i++) at[i] = fv[i / 4][i & 3] = (int32_t)(d[i] * 131072), by[i] = jv[i / 4][i & 3] = (int32_t)lrintf(step[i] * 131072), gv[i / 4][i & 3] = now_[4 + i] + inc[4 + i], iv[i / 4][i & 3] = inc[4 + i], lv[i / 4][i & 3] = low_[i];
      float *P[2] = {&mem_[PreL], &mem_[PreL + Pre]};
      for (int k = 0; k < n; k++, t_++)
      {
        for (int i = 0; i < 4; i++) now_[i] += inc[i];
        const float open = now_[1];
        float x[2], early[2] = {0, 0};
        for (int s = 0; s < 2; s++)
        {
          P[s][t_ & (Pre - 1)] = w[s][k] * open + 1e-18f;
          float v = P[s][(t_ - pre) & (Pre - 1)];
          if (early_ > 0)
            for (int i = 0; i < 6; i++) early[s] += P[s][(t_ - pre - el_[s][i]) & (Pre - 1)] * earlyGain[i];
          if (shine) v += sh[s][k] * now_[3] * open;
          for (int i = 0; i < 4; i++)
          {
            float *z = &mem_[Diff + (s * 4 + i) * Short];
            const float g = i < 2 ? diff_ + .05f : diff_ - .1f, o = z[(t_ - dl_[s][i]) & (Short - 1)], q = v - g * o;
            z[t_ & (Short - 1)] = q, v = o + g * q;
          }
          x[s] = v;
        }
        // Le otto uscite, smorzate in alto a ogni giro
        V yv[2];
        for (int h = 0; h < 2; h++)
        {
          // Quattro linee alla volta. La posizione e' in virgola fissa e vive due volte: qui per gli indici, li' per le frazioni
          fv[h] += jv[h];
          const V f = __builtin_convertvector(fv[h] & Low, V) * (1 / 131072.0f);
          V p, q, u, v;
          for (int j = 0; j < 4; j++)
          {
            at[h * 4 + j] += by[h * 4 + j];
            const float *z = lines + (h * 4 + j) * Line;
            const uint32_t w = t_ - (at[h * 4 + j] >> 17);
            p[j] = z[(w + 1) & (Line - 1)], q[j] = z[w & (Line - 1)], u[j] = z[(w - 1) & (Line - 1)], v[j] = z[(w - 2) & (Line - 1)];
          }
          const V o = (q + .5f * f * (u - p + f * (2.0f * p - 5.0f * q + 4.0f * u - v + f * (3.0f * (q - u) + v - p)))) * gv[h];
          gv[h] += iv[h];
          yv[h] = lv[h] += (o - lv[h]) * damp_;
        }
        const V both = yv[0] + yv[1];
        const float *y = (const float *)yv, sum = (both[0] + both[1] + both[2] + both[3]) * .25f;                                 // scambio di Householder: non aggiunge e non toglie energia
        for (int i = 0; i < 8; i++) mem_[Lines + i * Line + (t_ & (Line - 1))] = y[i] - sum + (i & 1 ? x[1] : x[0]) * (i & 2 ? -.35f : .35f) + 1e-18f;
        float a = (y[0] - y[2] + y[4] - y[6]) * .6f + (y[1] - y[5]) * .25f, b = (y[1] - y[3] + y[5] - y[7]) * .6f + (y[2] - y[4]) * .25f;
        mem_[Shift + (t_ & (Turn - 1))] = std::min(std::max(a, -3.0f), 3.0f), mem_[Shift + Turn + (t_ & (Turn - 1))] = std::min(std::max(b, -3.0f), 3.0f);
        a = a * now_[2] + early[0] * early_, b = b * now_[2] + early[1] * early_;
        const float mid = (a + b) * .5f, side = (a - b) * .5f * wide_, mix = now_[0];
        const float dry = std::min(2 - 2 * mix, 1.0f), wet = std::min(2 * mix, 1.0f);
        l[k] = l[k] * dry + (mid + side) * wet, r[k] = r[k] * dry + (mid - side) * wet;
      }
      memcpy(now_, to_, sizeof now_), memcpy(low_, lv, sizeof low_);
    }
  private:
    enum { Line = 16384, Pre = 32768, Short = 1024, Turn = 8192, Window = 4096, Lines = 0, PreL = Lines + 8 * Line, Diff = PreL + 2 * Pre, Shift = Diff + 8 * Short, Total = Shift + 2 * Turn };
    static inline float near(const float *z, uint32_t w, float d)
    {
      const int i = (int)d;
      const float f = d - i, a = z[(w - i) & (Turn - 1)];
      return a + (z[(w - i - 1) & (Turn - 1)] - a) * f;
    }
    double rate_;
    Glide g_;
    Cascade in_, back_;
    std::vector<float> mem_;
    bool clean_ = true, jump_ = true, first_ = true, fresh_ = true, frozen_ = false;
    int dl_[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}}, el_[2][6] = {{0}};
    uint32_t t_ = 0;
    float low_[8], lfo_[8], len_[8] = {0}, at_[8] = {0}, cur_[8] = {0}, shim_[2], spin_[2];
    float mod_ = 0, wide_ = 1, step_ = 2, pre_ = 1, preAt_ = 1, damp_ = 1, early_ = 0, spread_ = 1, diff_ = .7f, level_ = 0, phase_;
    float to_[12] = {0}, now_[12] = {0};             // mix, ingresso, livello, shimmer, otto guadagni
  };
