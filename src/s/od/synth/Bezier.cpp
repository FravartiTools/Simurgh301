#include <od/synth/Bezier.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace bez
{
  // ------------------------------------------------------------------ parametri

  static const Info ops[OpParams] = {
      {"RATIO", 0, 24, 1, 0.5f}, {"FINE", -100, 100, 0, 1}, {"BP", 0.01f, 0.99f, 0.5f, 0.01f}, {"X1", 0, 1, 0.5f, 0.01f}, {"X2", 0, 1, 0.5f, 0.01f}, {"W", 0.05f, 20, 1.6f, 0.1f},
      {"FEEDBACK", 0, 1, 0, 0.01f}, {"GAIN", -70, 30, 0, 0.5f}, {"VEL > LEVEL", 0, 1, 1, 0.01f},
      {"ATTACK", 0, 1, 0, 0.01f}, {"DECAY", 0, 1, 0.39f, 0.01f}, {"SUSTAIN", 0, 1, 0, 0.01f}, {"RELEASE", 0, 1, 0.17f, 0.01f},
      {"ATTACK CURVE", 0, 2, 1, 0.02f}, {"DECAY CURVE", 0, 2, 0, 0.02f}, {"RELEASE CURVE", 0, 2, 0, 0.02f}, {"OUT LEFT", 0, 1, 0, 0.01f}, {"OUT RIGHT", 0, 1, 0, 0.01f}};
  static const Info one = {"", 0, 1, 0, 0.01f}, none = {"-", 0, 1, 0, 1};
  static const Info whole[] = {{"VOLUME", -70, 6, 0, 0.5f}, {"POLY", 1, Voices, 8, 1}, {"GLIDE", 0, 1, 0, 0.01f}, {"GLIDE WHEN", 0, 2, 0, 1}, {"BEND RANGE", 0, 48, 2, 1}, {"TUNE", -36, 36, 0, 1}, {"FINE", -100, 100, 0, 1}, {"GOES TO", 0, smp::Buses, 0, 1}, {"PITCH BEND", 0, 1, 0.5f, 0.01f}};
  const Info &info(int p) { return isOp(p) ? ops[p % Stride] : isCell(p) ? one : p >= Volume && p < Params ? whole[p - Volume] : none; }
  std::string name(int p)
  {
    static const char *kinds[] = {"PHASE", "BP", "X1", "X2"};
    char b[64];
    if (isOp(p)) snprintf(b, sizeof b, "OP %d  %s", p / Stride + 1, info(p).name);
    else if (isCell(p)) { const int c = p - FirstMatrix; snprintf(b, sizeof b, "OP %d > OP %d  %s", c % 4 + 1, c / 4 % 4 + 1, kinds[c / 16]); }
    else snprintf(b, sizeof b, "%s", p == Cents ? "FINE TUNE" : info(p).name);
    return b;
  }
  bool stepped(int p) { return p == Poly || p == GlideWhen || p == BendRange || p == Tune || p == Out; }
  bool automatable(int p) { return exists(p) && p != Out && p != Poly && p != GlideWhen && p != BendRange; }
  float real(int p, float u)
  {
    const Info &q = info(p);
    if (isOp(p) && p % Stride == W) return q.lo * powf(q.hi / q.lo, u);
    const float x = q.lo + u * (q.hi - q.lo);
    return stepped(p) ? roundf(x) : x;
  }
  float unit(int p, float x)
  {
    const Info &q = info(p);
    x = std::min(std::max(x, q.lo), q.hi);
    if (isOp(p) && p % Stride == W) return logf(x / q.lo) / logf(q.hi / q.lo);
    return (x - q.lo) / (q.hi - q.lo);
  }
  static std::string timed(float x)
  {
    char a[32];
    const float s = smp::seconds(x);
    snprintf(a, sizeof a, !x ? "0" : s < 0.0995f ? "%.1f ms" : s < 1 ? "%.0f ms" : "%.2f s", s < 1 ? s * 1000 : s);
    return a;
  }
  std::string text(int p, float v)
  {
    char a[32];
    static const char *when[] = {"ALWAYS", "LEGATO", "SLIDE"};
    const int k = isOp(p) ? p % Stride : -1;
    if (k == Ratio) { snprintf(a, sizeof a, "%.3f", v); std::string t = a; while (t.back() == '0') t.erase(t.size() - 1); if (t.back() == '.') t.erase(t.size() - 1); return t; }
    if (k == Fine || p == Cents) { snprintf(a, sizeof a, lrintf(v) ? "%+.0f ct" : "0", v); return a; }
    if (k == Bp || k == X1 || k == X2 || k == Feedback || isCell(p) || k == Left || k == Right) { snprintf(a, sizeof a, "%.3f", v); std::string t = a; if (t.back() == '0') t.erase(t.size() - 1); return t; }
    if (k == W) { snprintf(a, sizeof a, v < 10 ? "%.2f" : "%.1f", v); return a; }
    if (k == Gain || p == Volume) { if (v <= -70) return "OFF"; snprintf(a, sizeof a, fabsf(v) < .05f ? "0 dB" : "%+.1f dB", v); return a; }
    if (k == Attack || k == Decay || k == Release || p == GlideTime) return timed(v);
    if (k >= CurveA && k <= CurveR) { const int n = (int)lrintf(v * 50); snprintf(a, sizeof a, n == 50 ? "50  LINEAR" : n < 50 ? "%d  EXP" : "%d  LOG", n); return a; }
    if (p == GlideWhen) return when[std::min(std::max((int)v, 0), 2)];
    if (p == Poly) return v < 1.5f ? "MONO" : std::to_string((int)v);
    if (p == BendRange) return std::to_string((int)v) + " st";
    if (p == Tune) { snprintf(a, sizeof a, v ? "%+d st" : "0", (int)v); return a; }
    snprintf(a, sizeof a, "%d%%", (int)lrintf(v * 100));
    return a;
  }

  // Due gobbe, ognuna una curva di Bezier razionale da zero a zero: a = dove sta la punta, w = quanto la curva le va vicino. L'altezza e' sempre 1
  float wave(float ph, float bp, float x1, float x2, float w)
  {
    bp = std::min(std::max(bp, 0.01f), 0.99f);
    const bool second = ph > bp;
    const float a = std::min(std::max(second ? x2 : x1, 0.001f), 0.999f), x = second ? (ph - bp) / (1 - bp) : ph / bp;
    const float d = w * (x - a), s = w * a - (w - 1) * x + sqrtf(d * d + x * (1 - x)), q = x * (s - x);
    const float y = 2 * (w + 1) * q / (s * s + 2 * (w - 1) * q);
    return second ? -y : y;
  }
  // Media di una gobba: dipende solo da w. Serve a far partire il filtro della continua gia' al suo posto
  static float hump(float w) { float m = 0; for (int i = 0; i < 16; i++) m += wave((i + 0.5f) / 32, 0.5f, 0.5f, 0.5f, w); return m / 16; }

  // ------------------------------------------------------------------ suoni

  Sound::Sound()
  {
    for (int p = 0; p < Params; p++) v[p] = info(p).def;
    v[op(0, Sustain)] = 1, v[op(0, Left)] = v[op(0, Right)] = 0.7f;
    v[BendNow] = 0.5f;
  }
  std::string Sound::write() const
  {
    static const Sound base;
    std::string o;
    char b[48];
    for (int p = 0; p < Params; p++)
      if (exists(p) && p != Out && p != BendNow && v[p] != base.v[p]) snprintf(b, sizeof b, "%d=%.6g ", p, v[p]), o += b;
    return o;
  }
  bool Sound::read(const std::string &t)
  {
    const std::string keep = name;
    *this = Sound();
    name = keep;
    const char *c = t.c_str();
    while (*c)
    {
      while (*c == ' ') c++;
      if (!*c || *c == '\n' || *c == '\r') break;
      char *e;
      const long p = strtol(c, &e, 10);
      if (e == c || *e != '=') return false;
      c = e + 1;
      const float x = strtof(c, &e);
      if (e == c) return false;
      c = e;
      if (exists((int)p) && x == x) { const Info &q = info((int)p); v[p] = std::min(std::max(x, q.lo), q.hi); if (stepped((int)p)) v[p] = roundf(v[p]); }
    }
    return true;
  }

  Synth::Synth()
  {
    memset(voice_, 0, sizeof voice_), memset(live_, 0, sizeof live_), memset(used_, 0, sizeof used_), memset(bus_, 0, sizeof bus_);
    for (int i = 0; i < Programs; i++)
    {
      last_[i] = -1;
      for (int c = 0; c < 2; c++) level[i][c] = 0;
      for (int k = 0; k < Ops; k++) shown[i][k] = 0;
      for (int p = 0; p < Params; p++) over_[i][p] = -1;
    }
    events_.reserve(1024);
    clear();
    dirty = false;
  }
  void Synth::set(int g, int p, float x)
  {
    const Info &q = info(p);
    v[g][p] = std::min(std::max(x, q.lo), q.hi);
    dirty = true;
  }
  Sound Synth::get(int g) const { Sound s; for (int p = 0; p < Params; p++) s.v[p] = v[g][p]; s.name = label[g]; return s; }
  void Synth::put(int g, const Sound &s, bool keepOut)
  {
    for (int p = 0; p < Params; p++) if (p != Out || !keepOut) v[g][p] = s.v[p];
    label[g] = s.name;
    dirty = true;
  }
  void Synth::clear() { for (int i = 0; i < Programs; i++) put(i, Sound(), false); }
  bool Synth::save(const std::string &file)
  {
    std::string o = "BEZIER 1\n";
    static const std::string plain = Sound().write();
    for (int i = 0; i < Programs; i++)
    {
      const Sound s = get(i);
      const std::string t = s.write();
      if (t == plain && s.name.empty() && !s.v[Out]) continue;
      o += "program " + std::to_string(i) + " " + std::to_string((int)s.v[Out]) + " " + s.name + "\nsound " + t + "\n";
    }
    o += "end\n";
    const std::string tmp = file + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    bool ok = f && fwrite(o.data(), 1, o.size(), f) == o.size();
    if (f) ok = !fclose(f) && ok;
    ok = ok && !::rename(tmp.c_str(), file.c_str());
    if (ok) dirty = false;
    return ok;
  }
  bool Synth::load(const std::string &file)
  {
    clear();
    FILE *f = fopen(file.c_str(), "rb");
    if (!f) return false;
    static char line[8192];
    int at = -1;
    bool ok = false;
    while (fgets(line, sizeof line, f))
    {
      line[strcspn(line, "\r\n")] = 0;
      int i, out, n = 0;
      if (!strncmp(line, "BEZIER ", 7)) ok = true;
      else if (!ok) break;
      else if (sscanf(line, "program %d %d%n", &i, &out, &n) == 2 && i >= 0 && i < Programs) at = i, v[i][Out] = std::min(std::max(out, 0), (int)smp::Buses), label[i] = line[n] ? line + n + 1 : "";
      else if (!strncmp(line, "sound ", 6) && at >= 0) { Sound s; s.read(line + 6), s.name = label[at], put(at, s), at = -1; }
    }
    fclose(f);
    return ok;
  }

  // ------------------------------------------------------------------ thread audio: decidere

  static_assert((int)BendNow == (int)seq::SynthBend, "la rotella arriva da Groove::bendTarget");
  void Synth::automate(const seq::ParamHit *h, int n)
  {
    for (int i = 0; i < n; i++)
    {
      const int p = h[i].target - seq::SynthParam, g = h[i].program - seq::FirstSynth;
      if (g >= 0 && g < Programs && automatable(p)) over_[g][p] = h[i].value;
    }
  }
  void Synth::patch(int g, Patch &o, Live &l) const
  {
    auto dB = [](float x) { return x <= -70 ? 0.0f : powf(10, x / 20); };
    const float volume = dB(value(g, Volume)) * 0.35f, tune = value(g, Tune) + value(g, Cents) / 100;
    o.bend = (value(g, BendNow) * 2 - 1) * value(g, BendRange) + tune;
    for (int k = 0; k < Ops; k++)
    {
      const float ratio = value(g, op(k, Ratio)) * exp2f(value(g, op(k, Fine)) / 1200);
      o.tune[k] = ratio;
      o.bp[k] = value(g, op(k, Bp)), o.x1[k] = value(g, op(k, X1)), o.x2[k] = value(g, op(k, X2)), o.w[k] = value(g, op(k, W));
      o.fb[k] = value(g, op(k, Feedback)), o.gain[k] = dB(value(g, op(k, Gain)));
      o.l[k] = value(g, op(k, Left)) * volume, o.r[k] = value(g, op(k, Right)) * volume;
      Shape &e = l.env[k];
      e.a = smp::seconds(value(g, op(k, Attack))), e.d = smp::seconds(value(g, op(k, Decay))), e.s = value(g, op(k, Sustain)), e.r = smp::seconds(value(g, op(k, Release)));
      e.ca = value(g, op(k, CurveA)), e.cd = value(g, op(k, CurveD)), e.cr = value(g, op(k, CurveR)), e.vel = value(g, op(k, Velocity));
      for (int t = 0; t < Kinds; t++) for (int j = 0; j < Ops; j++) o.m[t][k][j] = value(g, cell(t, k, j));
    }
  }
  // Il program e' in uso in questo blocco: i valori vanno dolcemente da dov'erano a dove devono andare
  void Synth::wake(int g)
  {
    Live &l = live_[g];
    if (l.on) return;
    l.on = true;
    static_assert(sizeof(Patch) % sizeof(float) == 0, "solo numeri");
    Patch want;
    patch(g, want, l);
    bool quiet = true;
    for (const Voice &q : voice_) quiet &= !(q.sounding && q.playing == g);
    if (quiet) l.from = l.to = want;
    else
    {
      l.from = l.to;
      float *a = (float *)&l.to; const float *b = (const float *)&want;
      for (size_t i = 0; i < sizeof(Patch) / sizeof(float); i++) a[i] = fabsf(b[i] - a[i]) < 1e-5f ? b[i] : a[i] + (b[i] - a[i]) * 0.4f;
    }
    for (int t = 0; t < Kinds; t++)
      for (int k = 0; k < Ops; k++)
      {
        l.uses[t][k] = 0;
        for (int j = 0; j < Ops; j++) if (l.from.m[t][k][j] || l.to.m[t][k][j]) l.uses[t][k] |= 1u << j;
      }
    for (int k = 0; k < Ops; k++) l.audible[k] = l.from.l[k] || l.from.r[k] || l.to.l[k] || l.to.r[k];
  }
  void Synth::drop(int i, int frame)
  {
    Voice &q = voice_[i];
    if (q.choking) return;
    q.gate = false, q.choking = true;
    events_.push_back({frame, i, Choke, q.program, 0, 0, 0});
  }
  void Synth::hit(const seq::DrumHit &h, int frame)
  {
    if (events_.size() > 1000) return;
    if (h.program < 0)
    {
      for (float &x : last_) x = -1;
      for (int i = 0; i < Slots; i++) if (voice_[i].on) drop(i, frame);
      return;
    }
    if (h.program >= Programs) return;
    if (h.vel <= 0)
    {
      int first = -1;
      for (int i = 0; i < Slots; i++)
        if (voice_[i].on && voice_[i].gate && voice_[i].program == h.program && voice_[i].id == h.pad && (first < 0 || (int32_t)(voice_[i].age - voice_[first].age) < 0)) first = i;
      if (first >= 0) voice_[first].gate = false, events_.push_back({frame, first, Let, h.program, 0, 0, 0});
      return;
    }
    const float key = h.pad + h.bend;
    const int poly = std::min(std::max((int)value(h.program, Poly), 1), (int)Voices), when = (int)value(h.program, GlideWhen);
    const float glide = smp::seconds(value(h.program, GlideTime));
    int before = -1;
    for (int i = 0; i < Slots; i++)
      if (voice_[i].on && !voice_[i].choking && voice_[i].program == h.program && (before < 0 || (int32_t)(voice_[i].age - voice_[before].age) > 0)) before = i;
    const bool tied = before >= 0 && voice_[before].gate;
    const float from = before >= 0 ? voice_[before].key : last_[h.program];
    last_[h.program] = key;
    const float slide = glide > 0.0005f && from >= 0 && (tied || when == smp::GlideAlways) ? glide * (float)sr_ : 0;
    if (tied && poly == 1 && when == smp::GlideSlide)
    {
      voice_[before].id = h.pad, voice_[before].key = key;
      events_.push_back({frame, before, Slide, h.program, key, 0, slide});
      return;
    }
    // Si cede prima chi e' gia' stato lasciato, poi il piu' debole, poi il piu' vecchio
    auto room = [&](int program, int limit) {
      while (true)
      {
        int n = 0, worst = -1;
        for (int i = 0; i < Slots; i++)
        {
          const Voice &q = voice_[i];
          if (!q.on || q.choking || (program >= 0 && q.program != program)) continue;
          n++;
          if (worst < 0) { worst = i; continue; }
          const Voice &w = voice_[worst];
          if (q.gate != w.gate ? !q.gate : q.heard < w.heard * 0.98f || (q.heard <= w.heard * 1.02f && (int32_t)(q.age - w.age) < 0)) worst = i;
        }
        if (n < limit || worst < 0) return;
        drop(worst, frame);
      }
    };
    room(h.program, poly);
    room(-1, Voices);
    int at = -1;
    for (int i = 0; i < Slots && at < 0; i++) if (!voice_[i].on) at = i;
    for (int i = 0; i < Slots; i++) if (voice_[i].on && voice_[i].choking && (at < 0 || (voice_[at].on && (int32_t)(voice_[i].age - voice_[at].age) < 0))) at = i;      // tutti occupati: il primo di quelli che stanno finendo
    if (at < 0) return;
    Voice &q = voice_[at];
    q.on = q.gate = true, q.choking = false, q.program = h.program, q.id = h.pad, q.key = key, q.vel = h.vel, q.age = ++clock_, q.heard = 2;       // appena nata: non e' lei a cedere
    events_.push_back({frame, at, Start, h.program, key, h.vel, slide ? from : -1000});
    if (slide) events_.push_back({frame, at, Slide, h.program, key, 1, slide});
  }
  int Synth::plan(const seq::DrumHit *hits, int count, int n)
  {
    n_ = std::min(n, (int)MaxFrames);
    events_.clear();
    for (Live &l : live_) l.on = false;
    for (Voice &q : voice_) if (q.on && q.done) q.on = q.gate = q.choking = false;
    int at = 0;
    for (int i = 0; i < count; i++) at = std::min(std::max(hits[i].frame, at), n_ - 1), hit(hits[i], at);
    // Le voci vive, a quattro a quattro, quelle dello stesso program vicine
    int order[Slots], m = 0;
    for (int i = 0; i < Slots; i++) if (voice_[i].on) order[m++] = i;
    std::sort(order, order + m, [&](int a, int b) { return voice_[a].program != voice_[b].program ? voice_[a].program < voice_[b].program : a < b; });
    for (int i = 0; i < m; i++) { wake(voice_[order[i]].program); if (voice_[order[i]].sounding) wake(voice_[order[i]].playing); }
    groups_ = (m + 3) / 4;
    for (int k = 0; k < groups_ * 4; k++) group_[k / 4][k % 4] = k < m ? order[k] : -1;
    int on = 0;
    for (const Voice &q : voice_) on += q.on && !q.choking;
    if (on > peak_) peak_ = on;
    return groups_;
  }

  // ------------------------------------------------------------------ suonare

  void Synth::apply(Voice &q, const Event &e)
  {
    if (e.kind == Start)
    {
      const Live &l = live_[e.program];
      q.sounding = true, q.done = false, q.playing = e.program, q.pitch = e.key, q.slide = 0, q.slideBy = 0, q.fade = 1, q.fadeBy = 0, q.velocity = e.vel;
      if (e.slide > -999) q.slide = e.slide - e.key;
      for (int k = 0; k < Ops; k++)
      {
        memset(&q.env[k], 0, sizeof q.env[k]);
        const Shape &s = l.env[k];
        if (s.a > 0.0005f) q.env[k].go(1, s.a, s.ca, true, sr_); else q.env[k].v = 1;
        q.phase[k] = q.y[k] = q.out[k] = 0;
        q.low[k] = hump(l.to.w[k]) * (2 * l.to.bp[k] - 1);
        q.amp[k] = q.env[k].v * l.to.gain[k] * (1 - s.vel + s.vel * e.vel);
      }
    }
    else if (e.kind == Let || e.kind == Choke)
    {
      const Live &l = live_[q.playing];
      if (e.kind == Choke) q.fadeBy = -1 / (0.005f * (float)sr_);        // 5 ms fino al silenzio, senza scatto
      else for (int k = 0; k < Ops; k++) q.env[k].stage = 3, q.env[k].go(0, l.env[k].r, l.env[k].cr, false, sr_);
    }
    else
    {
      if (!e.vel) q.slide += q.pitch - e.key;        // la nota cambia sotto lo stesso suono; dopo uno Start lo scarto c'e' gia'
      q.pitch = e.key;
      if (e.slide < 1) q.slide = 0; else q.slideBy = -q.slide / e.slide;
    }
  }

  typedef float V __attribute__((vector_size(16)));
  typedef int32_t I __attribute__((vector_size(16)));
  static inline V all(float x) { return (V){x, x, x, x}; }
  static inline V pick(I m, V a, V b) { return (V)((m & (I)a) | (~m & (I)b)); }
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
  static inline V inverse(V x) { float32x4_t r = vrecpeq_f32(x); r = vmulq_f32(vrecpsq_f32(x, r), r); return vmulq_f32(vrecpsq_f32(x, r), r); }
  static inline V root(V x) { float32x4_t r = vrsqrteq_f32(x); r = vmulq_f32(vrsqrtsq_f32(vmulq_f32(x, r), r), r); r = vmulq_f32(vrsqrtsq_f32(vmulq_f32(x, r), r), r); return vmulq_f32(x, r); }
  static inline V whole4(V x) { return vcvtq_f32_s32(vcvtq_s32_f32(x)); }
  static inline V clip(V x, V a, V b) { return vminq_f32(vmaxq_f32(x, a), b); }
#else
  static inline V inverse(V x) { return 1.0f / x; }
  static inline V root(V x) { return _mm_sqrt_ps(x); }
  static inline V whole4(V x) { return _mm_cvtepi32_ps(_mm_cvttps_epi32(x)); }
  static inline V clip(V x, V a, V b) { return _mm_min_ps(_mm_max_ps(x, a), b); }
#endif

  void Synth::render(int g)
  {
    static const int Chunk = 16;
    int used = 0;
    Voice *lane[4];
    int prog[4];
    for (int i = 0; i < 4; i++) lane[i] = group_[g][i] < 0 ? 0 : &voice_[group_[g][i]], partOf_[g][i] = -1, prog[i] = -1;
    // Un pezzo d'uscita per ogni program: chi ruba il posto a un altro program cambia pezzo
    auto part = [&](int program) {
      for (int i = 0; i < used; i++) if (partOf_[g][i] == program) return i;
      if (used == 4) return -1;
      partOf_[g][used] = program;
      memset(part_[g][used], 0, sizeof part_[g][used]);
      return used++;
    };
    V ph[Ops], y[Ops], out[Ops], low[Ops], amp[Ops];
    auto load = [&](int i) { for (int k = 0; k < Ops; k++) ph[k][i] = lane[i] ? lane[i]->phase[k] : 0, y[k][i] = lane[i] ? lane[i]->y[k] : 0, out[k][i] = lane[i] ? lane[i]->out[k] : 0, low[k][i] = lane[i] ? lane[i]->low[k] : 0, amp[k][i] = lane[i] ? lane[i]->amp[k] : 0; };
    for (int k = 0; k < Ops; k++) ph[k] = y[k] = out[k] = low[k] = amp[k] = all(0);
    for (int i = 0; i < 4; i++) load(i);
    size_t next = 0;
    const V zero = all(0), unity = all(1), lowBy = all(1 - expf(-2 * 3.14159265f * 8 / (float)sr_));
    for (int frame = 0; frame < n_;)
    {
      int to = std::min(frame + Chunk, n_);
      for (; next < events_.size() && events_[next].frame <= frame; next++)
        for (int i = 0; i < 4; i++)
          if (lane[i] && &voice_[events_[next].slot] == lane[i])
          {
            const bool start = events_[next].kind == Start;
            if (!start && !lane[i]->sounding) continue;
            apply(*lane[i], events_[next]);
            if (start) load(i);
          }
      if (next < events_.size()) to = std::min(to, events_[next].frame);
      const int len = to - frame;
      const float t = (frame + len * 0.5f) / n_, per = 1.0f / len;
      V step[Ops], bp[Ops], x1[Ops], x2[Ops], w[Ops], fb[Ops], ampBy[Ops], l[Ops], r[Ops], sum[2][Chunk];
      struct Wire { int8_t kind, to, from; V by; } wire[64];
      uint32_t uses[Kinds][Ops] = {{0}};
      bool audible[Ops] = {false}, any = false;
      for (int k = 0; k < Ops; k++) step[k] = x1[k] = x2[k] = fb[k] = ampBy[k] = l[k] = r[k] = zero, bp[k] = all(0.5f), w[k] = unity;
      for (int i = 0; i < 4; i++)
      {
        Voice *q = lane[i];
        prog[i] = -1;
        if (!q || !q->sounding) { for (int k = 0; k < Ops; k++) amp[k][i] = 0; continue; }
        const Live &p = live_[q->playing];
        any = true;
        prog[i] = q->playing;
        const Patch &a = p.from, &b = p.to;
        auto mid = [&](const float &x) { const float z = *(const float *)((const char *)&b + ((const char *)&x - (const char *)&a)); return x + (z - x) * t; };
        const float pitch = q->pitch + q->slide + mid(a.bend), hz = 440 * exp2f((pitch - 69) / 12) / (float)sr_;
        if (q->slide)
        {
          const float was = q->slide;
          q->slide += q->slideBy * len;
          if (was * q->slide <= 0 || !q->slideBy) q->slide = 0;
        }
        const float fade = q->fade = std::max(q->fade + q->fadeBy * len, 0.0f);
        for (int k = 0; k < Ops; k++)
        {
          const Shape &s = p.env[k];
          smp::Env &e = q->env[k];
          e.walk(len, s.s, s.d, s.cd, sr_, false);
          if (e.stage == 2 && !e.left) e.v += (s.s - e.v) * 0.05f;       // il sustain si muove anche a nota tenuta
          const float want = e.v * mid(a.gain[k]) * (1 - s.vel + s.vel * q->velocity) * fade;
          ampBy[k][i] = (want - amp[k][i]) * per;
          step[k][i] = std::min(hz * mid(a.tune[k]), 0.49f);
          bp[k][i] = mid(a.bp[k]), x1[k][i] = mid(a.x1[k]), x2[k][i] = mid(a.x2[k]), w[k][i] = mid(a.w[k]), fb[k][i] = mid(a.fb[k]);
          l[k][i] = mid(a.l[k]), r[k][i] = mid(a.r[k]);
          audible[k] |= p.audible[k];
          for (int z = 0; z < Kinds; z++) uses[z][k] |= p.uses[z][k];
        }
      }
      if (!any) { frame = to; continue; }
      int wires = 0;
      for (int z = 0; z < Kinds; z++)
        for (int k = 0; k < Ops; k++)
          for (int j = 0; j < Ops; j++)
            if (uses[z][k] >> j & 1)
            {
              Wire &c = wire[wires++];
              c.kind = z, c.to = k, c.from = j, c.by = zero;
              for (int i = 0; i < 4; i++) if (prog[i] >= 0) { const Live &p = live_[prog[i]]; c.by[i] = p.from.m[z][k][j] + (p.to.m[z][k][j] - p.from.m[z][k][j]) * t; }
            }
      const V low01 = all(0.01f), high99 = all(0.99f), aLow = all(0.001f), aHigh = all(0.999f), tiny = all(1e-12f);
      V w1[Ops], w2[Ops], w3[Ops];
      for (int k = 0; k < Ops; k++) w1[k] = w[k] - unity, w2[k] = 2 * (w[k] + unity), w3[k] = 2 * w1[k];
      for (int s = 0; s < len; s++)
      {
        V in[Kinds][Ops];
        for (int k = 0; k < Ops; k++) in[ToPhase][k] = y[k] * fb[k], in[ToBp][k] = bp[k], in[ToX1][k] = x1[k], in[ToX2][k] = x2[k];
        for (int c = 0; c < wires; c++) in[wire[c].kind][wire[c].to] += wire[c].by * out[wire[c].from];       // cio' che gli altri facevano un campione fa
        V left = zero, right = zero;
        for (int k = 0; k < Ops; k++)
        {
          V p = ph[k] + step[k];
          p -= (V)((p >= unity) & (I)unity);
          ph[k] = p;
          p += in[ToPhase][k];
          p -= whole4(p);
          p += (V)((p < zero) & (I)unity);
          const V b = clip(in[ToBp][k], low01, high99);
          const I second = p > b;
          const V a = clip(pick(second, in[ToX2][k], in[ToX1][k]), aLow, aHigh);
          const V x = pick(second, p - b, p) * inverse(pick(second, unity - b, b));
          const V d = w[k] * (x - a), e = w[k] * a - w1[k] * x + root(d * d + x * (unity - x) + tiny), q = x * (e - x);
          V z = w2[k] * q * inverse(e * e + w3[k] * q + tiny);
          z = (V)((I)z ^ (second & (I)all(-0.0f)));
          y[k] = z;
          amp[k] += ampBy[k];
          out[k] = z * amp[k];
          if (audible[k])
          {
            low[k] += lowBy * (z - low[k]);
            const V h = (z - low[k]) * amp[k];
            left += h * l[k], right += h * r[k];
          }
        }
        sum[0][s] = left, sum[1][s] = right;
      }
      for (int i = 0; i < 4; i++)
      {
        const int at = prog[i] < 0 ? -1 : part(prog[i]);
        if (at < 0) continue;
        for (int c = 0; c < 2; c++) { float *o = part_[g][at][c] + frame; for (int s = 0; s < len; s++) o[s] += sum[c][s][i]; }
      }
      frame = to;
    }
    for (int i = 0; i < 4; i++)
    {
      Voice *q = lane[i];
      if (!q || !q->sounding) { if (q) q->done = true; continue; }
      const Live &p = live_[q->playing];
      bool bad = false, over = true, heard = false;
      float loud = 0;
      for (int k = 0; k < Ops; k++)
      {
        q->phase[k] = ph[k][i], q->y[k] = y[k][i], q->out[k] = out[k][i], q->low[k] = low[k][i], q->amp[k] = amp[k][i];
        for (float x : {q->phase[k], q->y[k], q->out[k], q->low[k]}) { uint32_t u; memcpy(&u, &x, 4); bad |= (u & 0x7F800000) == 0x7F800000; }
        const bool ended = q->env[k].stage == 3 && !q->env[k].left;
        if (p.audible[k]) heard = true, over &= ended || (q->env[k].stage == 2 && q->env[k].v < 1e-5f && !p.env[k].s), loud = std::max(loud, fabsf(q->amp[k]) * std::max(p.to.l[k], p.to.r[k]));
        shown[q->playing][k].store(q->env[k].v, std::memory_order_relaxed);
      }
      if (!heard) { over = true; for (int k = 0; k < Ops; k++) over &= q->env[k].stage == 3 && !q->env[k].left; }
      if (bad) for (int k = 0; k < Ops; k++) q->phase[k] = q->y[k] = q->out[k] = q->low[k] = 0;
      q->heard = loud;
      if (over || q->fade <= 0) q->sounding = false, q->done = true;
    }
    if (g < Groups) for (int i = 0; i < used; i++)
      for (int c = 0; c < 2; c++)
        for (int s = 0; s < n_; s++) { uint32_t u; memcpy(&u, &part_[g][i][c][s], 4); if ((u & 0x7F800000) == 0x7F800000) part_[g][i][c][s] = 0; }
  }

  void Synth::finish()
  {
    memset(used_, 0, sizeof used_);
    for (int g = 0; g < groups_; g++)
      for (int i = 0; i < 4 && partOf_[g][i] >= 0; i++)
      {
        const int p = partOf_[g][i];
        for (int c = 0; c < 2; c++)
        {
          if (!used_[p]) memcpy(bus_[p][c], part_[g][i][c], sizeof(float) * n_);
          else for (int s = 0; s < n_; s++) bus_[p][c][s] += part_[g][i][c][s];
        }
        used_[p] = true;
      }
    for (int p = 0; p < Programs; p++)
      if (used_[p])
        for (int c = 0; c < 2; c++)
        {
          float m = level[p][c].load(std::memory_order_relaxed);
          for (int s = 0; s < n_; s++) m = fmaxf(m, fabsf(bus_[p][c][s]));
          level[p][c].store(m, std::memory_order_relaxed);
        }
  }
}
