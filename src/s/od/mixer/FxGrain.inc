  // Quarta tappa: granulatore. L'idea dei comandi viene da Clouds di Mutable Instruments (MIT); il codice e' nostro. Incluso da Fx.cpp

  static const float grainBeats[] = {0, 4, 2, 1, .5f, 1 / 3.0f, .25f, 1 / 6.0f, .125f, .0625f};
  static const signed char grainSteps[7][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}, {0, 12, 0, -12}, {0, 7, 12, -5}, {0, 3, 7, 12}, {0, 4, 7, 12}, {0, 0, 0, 0}};

  static const float wanderOf[] = {8, 4, 2, 1, .5f, 16, 8, 4, 2, 1, .5f, .25f};      // le prime cinque in secondi, poi in quarti
  class GrainUnit : public Unit
  {
  public:
    explicit GrainUnit(double r) : Unit(Grain), rate_(r), z_(Size * 2, 0.0f), diff_(8 * Short, 0.0f) { reset(); }
    void reset()
    {
      seen_.store(0, std::memory_order_relaxed), valid_ = heard_ = 0, still_ = false, due_ = 0, gate_ = 1, thin_ = 1, first_ = true;
      for (G &g : g_) g.left = 0;
      for (auto &s : shown_) s = 0;
      if (!clean_) std::fill(diff_.begin(), diff_.end(), 0.0f);
      clean_ = true;
      back_[0] = back_[1] = 0, cut_.reset();
      memset(echo_, 0, sizeof echo_);
    }
    bool light() const { return false; }
    int tail() const { return (int)(pos_ + 2 * size_ + roam_ * 2.5f * (float)rate_) + 4800; }
    int show(int i, float &x, float &y, float &w) const
    {
      if (i < 0) { x = now_pos_.load(std::memory_order_relaxed), y = 0, w = 1; return 1; }       // dove sta andando POSITION
      if (i >= Grains) return 0;
      w = shown_[i].load(std::memory_order_relaxed), x = sx_[i].load(std::memory_order_relaxed), y = sy_[i].load(std::memory_order_relaxed);
      return 1;
    }
    // La forma d'onda della memoria: un minimo e un massimo ogni 512 campioni (circa 10 ms), scritti mentre si registra
    bool shape(float a, float b, float &lo, float &hi) const
    {
      const uint32_t w = drawn_.load(std::memory_order_acquire);
      const int valid = std::min(seen_.load(std::memory_order_relaxed), (int)Size - Bin * 2), from = (int)(a * rate_), to = std::min((int)(b * rate_), valid);
      if (from >= to) return false;
      const uint32_t first = (w - (uint32_t)to) / Bin, last = (w - 1 - (uint32_t)from) / Bin;
      lo = 1, hi = -1;
      for (uint32_t k = first; k - first <= last - first && k - first < Bins; k++)
        lo = std::min(lo, low_[k % Bins].load(std::memory_order_relaxed)), hi = std::max(hi, high_[k % Bins].load(std::memory_order_relaxed));
      return hi >= lo;
    }
    void set(const float *v, bool now) { k_.set(Grain, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      const float sr = (float)rate_;
      if (k_.moving)
      {
        k_.step(Grain, n, rate_);
        auto p = [&](int i) { return real(Grain, i, k_.at[i]); };
        pos_ = p(GrPos) * .001f * sr, size_ = p(GrSize) * .001f * sr, pitch_ = p(GrPitch), per_ = p(GrDensity), spray_ = p(GrSpray) / 100, shape_ = p(GrTexture) / 100, wide_ = p(GrSpread) / 100;
        scatter_ = (int)p(GrScatter), reverse_ = p(GrReverse) / 100, frozen_ = p(GrFreeze) > .5f, loose_ = p(GrTiming) / 100, sync_ = (int)p(GrSync), roam_ = p(GrWander) / 100, every_ = (int)p(GrEvery);
        to_[0] = p(GrMix) / 100, to_[1] = p(GrBack) / 100;
        if (jump_) memcpy(now_, to_, sizeof now_), jump_ = false;
        cut_.c[0] = design(HighPass, 60, 0, .7071, rate_);
      }
      clean_ = false;
      float w[2][Frames];
      memset(w[0], 0, sizeof(float) * n), memset(w[1], 0, sizeof(float) * n);

      // Registra, tranne in FREEZE. Il giunto fra vecchio e nuovo sfuma, cosi' un grano ci passa sopra senza scatti
      // Acceso gia' in FREEZE (un preset, un progetto): prima si aspetta un suono e se ne registra abbastanza
      if (heard_ > 0 || fabsf(l[0]) + fabsf(r[0]) + fabsf(l[n / 2]) + fabsf(r[n / 2]) > 1e-4f) heard_ = std::min(heard_ + n, (int)Size);
      const bool still = frozen_ && heard_ >= std::min((int)(pos_ + 1.5f * size_), (int)Size - 512);
      const float open = still ? 0 : 1;
      still_ = still;
      if (still && gate_ > 0)                      // la testina si ferma: chi le andava incontro chiude prima, sfumando
        for (G &g : g_)
          if (g.left > 0 && g.step > 0)
          {
            const int gap = (int)((float)(int32_t)(w_ - g.at) / g.step) - 4;
            if (gap >= g.left) continue;
            if (g.t < .5f) g.t = 1 - g.t;
            g.left = std::max(gap, 1), g.dt = (1 - g.t) / g.left;
          }
      if (open > 0 || gate_ > 0)
      {
        const float dg = (open - gate_) / n, df = (to_[1] - now_[1]) / n;
        for (int k = 0; k < n; k++)
        {
          const float g = gate_ + dg * (k + 1), f = now_[1] + df * (k + 1);
          const uint32_t at = (w_ + k) & Mask;
          z_[at] = tanhSoft(l[k] + echo_[0][k] * f) * g + 1e-18f, z_[Size + at] = tanhSoft(r[k] + echo_[1][k] * f) * g + 1e-18f;
          if (at % Bin == 0) tall_[0] = 1, tall_[1] = -1;
          const float v = (z_[at] + z_[Size + at]) * .5f;
          tall_[0] = std::min(tall_[0], v), tall_[1] = std::max(tall_[1], v);
          if (at % Bin == Bin - 1 || k == n - 1) low_[at / Bin].store(tall_[0], std::memory_order_relaxed), high_[at / Bin].store(tall_[1], std::memory_order_relaxed);
        }
        w_ += n, valid_ = std::min(valid_ + n, (int)Size - 256);
      }
      gate_ = open;
      seen_.store(valid_, std::memory_order_relaxed), drawn_.store(w_, std::memory_order_release);

      // Quando nasce il prossimo grano
      const double beat = Rack::beat, beats = n * Rack::bpm / 60.0 / sr;
      // WANDER sposta tutta la finestra. In secondi scivola da un punto all'altro; in battute salta sulla griglia, di sedicesimi interi
      if (every_ < 5)
      {
        far_ += n / (sr * wanderOf[every_]);
        if (far_ >= 1) far_ -= floorf(far_), from_ = goal_, goal_ = noise();
        const float c = far_ * far_ * (3 - 2 * far_);
        away_ = (from_ + (goal_ - from_) * c) * roam_ * 1.5f * sr;
      }
      else
      {
        const double len = wanderOf[every_];
        const long at = beat >= 0 ? (long)floor((beat + beats - 1e-9) / len) : (long)floor((idle_ += beats) / len) + (1L << 20);
        if (at != turn_) turn_ = at, goal_ = noise();
        const float step = 15 / Rack::bpm * sr;
        away_ = std::min(floorf(fabsf(goal_) * roam_ * 16.99f), floorf(2.5f * sr / step)) * step;
      }
      here_ = pos_ + away_;
      if (here_ < 0) here_ = -here_;                 // al bordo rimbalza
      now_pos_.store(here_ / sr, std::memory_order_relaxed);
      if (sync_ > 0 && beat >= 0)
      {
        const double every = grainBeats[sync_];
        for (double next = ceil(beat / every - 1e-9) * every; next < beat + beats - 1e-12; next += every)
        {
          const int at = std::min(std::max((int)((next - beat) / beats * n), 0), n - 1);
          if (since_ + at < every * 30 / Rack::bpm * sr) continue;       // lo stesso istante visto da due blocchi
          birth(at, n), since_ = -at;
        }
        since_ += n, due_ = 0;
      }
      else
      {
        const float gap = sync_ > 0 ? (float)(grainBeats[sync_] * 60 / Rack::bpm * sr) : sr / per_;
        while (due_ < n)
        {
          birth((int)due_, n);
          due_ += std::max(gap * (1 + loose_ * .95f * noise()), 24.0f);
        }
        due_ -= n;
      }

      // Tanti grani sovrapposti, meno livello: se sono copie uguali si sommano di piu'
      const float rate = sync_ > 0 ? (float)(Rack::bpm / 60 / grainBeats[sync_]) : per_, over = rate * size_ / sr * (1 - .45f * shape_);
      const float same = std::max(0.0f, 1 - (spray_ * 40 + (scatter_ ? 1 : 0) + fabsf(pitch_)));
      const float thin = 1.15f / powf(std::max(std::min(over, (float)Grains), 1.0f), .5f + .45f * same);
      if (first_) thin_ = thin, first_ = false;
      const float dt = (thin - thin_) * .1f / n;
      for (int i = 0; i < Grains; i++)
      {
        G &g = g_[i];
        if (g.left <= 0) { shown_[i].store(0, std::memory_order_relaxed); continue; }
        const int a = g.wait, m = std::min(n - a, g.left);
        g.wait = 0;
        const float *z0 = &z_[0], *z1 = &z_[Size];
        // La posizione e' assoluta: intero piu' frazione, senza perdere precisione
        // Posizione in virgola fissa 32.32, e tutto in variabili locali: e' il ciclo piu' caldo
        uint64_t pos = (uint64_t)g.at << 32 | g.frac;
        const int64_t by = (int64_t)((double)g.step * 4294967296.0);
        const float dt1 = g.dt, slope = g.slope, round = g.round, ll = g.ll, rl = g.rl, rr = g.rr, lr = g.lr;
        float t = g.t, *o0 = w[0] + a, *o1 = w[1] + a;
        for (int k = 0; k < m; k++)
        {
          const float up = 1 - fabsf(2 * t - 1);     // triangolo, poi piu' squadrato o piu' tondo
          float e = std::min(up * slope, 1.0f);
          e += round * (e * e * (3 - 2 * e) - e);
          const uint32_t whole = (uint32_t)(pos >> 32), j = whole & Mask, j1 = (whole + 1) & Mask;
          const float f = (float)(int32_t)((uint32_t)pos >> 8) * (1 / 16777216.0f);
          const float x = (z0[j] + (z0[j1] - z0[j]) * f) * e, y = (z1[j] + (z1[j1] - z1[j]) * f) * e;
          o0[k] += x * ll + y * rl, o1[k] += y * rr + x * lr;
          t += dt1, pos += by;
        }
        g.t = t, g.at = (uint32_t)(pos >> 32), g.frac = (uint32_t)pos;
        g.left -= m;
        shown_[i].store(g.left > 0 ? g.t < .5f ? 2 * g.t : 2 - 2 * g.t : 0, std::memory_order_relaxed);
        sx_[i].store((float)(int32_t)(w_ - g.at) / sr, std::memory_order_relaxed), sy_[i].store(g.semi, std::memory_order_relaxed);
      }
      // TEXTURE alta: i grani si sciolgono uno nell'altro
      const float melt = std::max(0.0f, shape_ - .7f) * 2.2f;
      for (int s = 0; s < 2; s++)
        for (int k = 0; k < n; k++)
        {
          float v = w[s][k] * (thin_ + dt * (k + 1));
          if (melt > 0 || wasMelt_ > 0)
          {
            const float c = wasMelt_ + (melt - wasMelt_) * (k + 1) / n;
            for (int i = 0; i < 4; i++)
            {
              float *z = &diff_[(s * 4 + i) * Short];
              const uint32_t at = t_ + k;
              const float o = z[(at - taps[s][i]) & (Short - 1)], q = v - c * o;
              z[at & (Short - 1)] = q + 1e-18f, v = o + c * q;
            }
          }
          w[s][k] = v;
        }
      thin_ += dt * n, wasMelt_ = melt, t_ += n;
      memcpy(echo_[0], w[0], sizeof(float) * n), memcpy(echo_[1], w[1], sizeof(float) * n);
      cut_.run(echo_[0], echo_[1], n, 1);
      const float dm = (to_[0] - now_[0]) / n;
      for (int k = 0; k < n; k++)
      {
        const float mix = now_[0] + dm * (k + 1), dry = std::min(2 - 2 * mix, 1.0f), wet = std::min(2 * mix, 1.0f);
        l[k] = l[k] * dry + w[0][k] * wet, r[k] = r[k] * dry + w[1][k] * wet;
      }
      memcpy(now_, to_, sizeof now_);
    }
  private:
    enum { Size = 1 << 18, Mask = Size - 1, Grains = 32, Short = 2048, Bin = 512, Bins = Size / Bin };
    static constexpr int taps[2][4] = {{241, 389, 631, 1021}, {263, 421, 587, 1087}};
    struct G { int left = 0, wait = 0; uint32_t at = 0, frac = 0; float step = 1, t = 0, dt = 0, slope = 1, round = 0, ll = 1, rl = 0, lr = 0, rr = 1, semi = 0; };
    float noise() { seed_ = seed_ * 1664525 + 1013904223; return (int32_t)seed_ * (1 / 2147483648.0f); }           // -1..1
    static float tanhSoft(float x) { return fabsf(x) < 1 ? x : x < 0 ? -2 + 1 / -x : 2 - 1 / x; }                  // pulito fino a 0 dB, poi si piega
    void birth(int frame, int n)
    {
      G *g = 0;
      for (G &q : g_) if (q.left <= 0) { g = &q; break; }
      if (!g || valid_ < 2048) return;               // tutti occupati, o niente da leggere
      float semi = pitch_ + grainSteps[scatter_][(int)((noise() * .5f + .5f) * 3.999f)];
      if (scatter_ == 1) semi += .18f * noise();
      if (scatter_ == 6) semi += 12 * noise();
      const bool back = noise() * .5f + .5f < reverse_;
      const float p = exp2f_(semi / 12), room = (float)valid_ - 64;
      float len = std::min(size_, room * .45f / std::max(p, 1.0f));
      // Il grano non deve mai raggiungere la testina che scrive, ne' uscire da quello che c'e' in memoria
      const float moves = still_ ? 0 : 1, eats = back ? 0 : std::max(p - moves, 0.0f) * len, grows = back ? (p + moves) * len : std::max(moves - p, 0.0f) * len;
      float d = here_ + spray_ * fabsf(noise()) * sr4() + 4;
      if (back && d < 8) d = 8;
      d = std::min(std::max(d, eats + n + 8), room - grows - 8);
      if (d < eats + 8) return;
      g->at = w_ - (uint32_t)d - (uint32_t)(n - frame) * (still_ ? 0 : 1), g->frac = 0;      // parte da un campione intero: senza trasposizione il suono resta intatto
      g->step = back ? -p : p, g->left = std::max((int)len, 32), g->wait = frame, g->t = 0, g->dt = 1.0f / g->left;
      g->slope = 1 / std::max(shape_ * 1.6f, .04f), g->round = std::min(shape_ * 1.6f, 1.0f), g->semi = semi;
      if (g->slope < 1) g->slope = 1;
      const float pan = wide_ * noise();             // sposta e restringe, senza buttare un lato
      g->ll = pan > 0 ? 1 - pan : 1, g->rl = pan < 0 ? -pan * .7f : 0, g->rr = pan < 0 ? 1 + pan : 1, g->lr = pan > 0 ? pan * .7f : 0;
    }
    float sr4() const { return 2.0f * (float)rate_; }
    double rate_;
    Glide k_;
    Cascade cut_;
    std::vector<float> z_, diff_;
    G g_[Grains];
    std::atomic<float> low_[Bins], high_[Bins];
    std::atomic<uint32_t> drawn_{0};
    std::atomic<int> seen_{0};
    float tall_[2] = {1, -1};
    std::atomic<float> now_pos_{0}, shown_[Grains], sx_[Grains], sy_[Grains];
    bool clean_ = true, jump_ = true, first_ = true, frozen_ = false, still_ = false;
    int scatter_ = 0, sync_ = 0, valid_ = 0, heard_ = 0;
    uint32_t w_ = 0, t_ = 0, seed_ = 99;
    int every_ = 1;
    long turn_ = -1;
    double idle_ = 0;
    float roam_ = 0, far_ = 0, from_ = 0, goal_ = 0, away_ = 0, here_ = 0;
    float pos_ = 0, size_ = 4800, pitch_ = 0, per_ = 10, spray_ = 0, shape_ = .5f, wide_ = 0, reverse_ = 0, loose_ = 0, due_ = 0, since_ = 1e9f, gate_ = 1, thin_ = 1, wasMelt_ = 0, back_[2], echo_[2][Frames], to_[2] = {0, 0}, now_[2] = {0, 0};
  };
  constexpr int GrainUnit::taps[2][4];
