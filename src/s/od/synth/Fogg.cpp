#include <od/synth/Fogg.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

namespace fog
{
  // ------------------------------------------------------------------ parametri

  static const Info infos[Params] = {
      {"POSITION", 0, 1, 0, 0.01f}, {"SCAN", -2, 2, 1, 0.05f}, {"START", 0, 1, 0, 0.01f}, {"END", 0, 1, 1, 0.01f},
      {"SIZE", 0.002f, 1, 0.08f, 0}, {"DENSITY", 0.5f, 400, 40, 0}, {"SYNC", 0, 12, 0, 1}, {"SHAPE", 0, 1, 0, 0.01f},
      {"AT THE END", 0, 2, 0, 1}, {"KEYS PLAY", 0, 1, 0, 1}, {"ROOT", 0, 127, 60, 1}, {"KEYS TO CROSS", 2, 64, 16, 1},
      {"NOTES START", 0, 1, 0, 1}, {"TUNE", -36, 36, 0, 1}, {"FINE TUNE", -100, 100, 0, 1}, {"GLIDE", 0, 1, 0, 0.01f},
      {"POSITION +-", 0, 1, 0.13f, 0.01f}, {"TIME +-", 0, 1, 0.3f, 0.01f}, {"SIZE +-", 0, 1, 0, 0.01f}, {"LEVEL +-", 0, 1, 0, 0.01f},
      {"PITCH +-", 0, 24, 0, 0.1f}, {"PITCH GOES TO", 0, 3, 0, 1}, {"REVERSE", 0, 1, 0, 0.01f}, {"WIDTH", 0, 1, 0.5f, 0.01f},
      {"ATTACK", 0, 1, 0.1f, 0.01f}, {"DECAY", 0, 1, 0.5f, 0.01f}, {"SUSTAIN", 0, 1, 1, 0.01f}, {"RELEASE", 0, 1, 0.3f, 0.01f},
      {"ATTACK CURVE", 0, 2, 1, 0.02f}, {"DECAY CURVE", 0, 2, 0, 0.02f}, {"RELEASE CURVE", 0, 2, 0, 0.02f}, {"VEL > LEVEL", 0, 1, 1, 0.01f},
      {"FILTER", 0, 3, 0, 1}, {"CUTOFF", 0, 1, 1, 0.01f}, {"RESONANCE", 0, 1, 0, 0.01f}, {"ENV > CUTOFF", -1, 1, 0, 0.01f},
      {"F ATTACK", 0, 1, 0, 0.01f}, {"F DECAY", 0, 1, 0.5f, 0.01f}, {"F SUSTAIN", 0, 1, 0, 0.01f}, {"F RELEASE", 0, 1, 0.3f, 0.01f},
      {"LFO SHAPE", 0, 5, 1, 1}, {"LFO RATE", 0.02f, 30, 0.3f, 0}, {"LFO SYNC", 0, 13, 0, 1}, {"LFO > LEVEL", 0, 1, 0, 0.01f},
      {"LFO > POSITION", -1, 1, 0, 0.01f}, {"LFO > PITCH", -24, 24, 0, 0.1f}, {"LFO > CUTOFF", -1, 1, 0, 0.01f}, {"LFO > SIZE", -1, 1, 0, 0.01f},
      {"VEL > POSITION", -1, 1, 0, 0.01f}, {"VEL > CUTOFF", -1, 1, 0, 0.01f}, {"VEL > SIZE", -1, 1, 0, 0.01f}, {"BEND RANGE", 0, 48, 2, 1},
      {"VOLUME", -70, 12, 0, 0.5f}, {"POLY", 1, Voices, 6, 1}, {"GOES TO", 0, smp::Buses, 0, 1}, {"PITCH BEND", 0, 1, 0.5f, 0.01f}};
  static const Info none = {"-", 0, 1, 0, 1};
  // Un grano ogni... in quarti: 1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T, 1/64, 1/64T, 1/128
  static const float every[] = {0, 2, 1.0f, 2 / 3.0f, 0.5f, 1 / 3.0f, 0.25f, 1 / 6.0f, 0.125f, 1 / 12.0f, 0.0625f, 1 / 24.0f, 0.03125f};
  static const char *everyName[] = {"FREE", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "1/64", "1/64T", "1/128"};
  static bool logs(int p) { return p == Size || p == Density || p == LfoRate; }
  const Info &info(int p) { return p >= 0 && p < Params ? infos[p] : none; }
  bool stepped(int p) { return p == Sync || p == AtEnd || p == KeyMode || p == Root || p == Spread || p == Follow || p == Tune || p == PitchTo || p == Filter || p == LfoShape || p == LfoSync || p == BendRange || p == Poly || p == Out; }
  bool automatable(int p) { return p >= 0 && p < Params && (!stepped(p) || p == Sync || p == Tune); }
  bool ofSample(int p) { return p == Position || p == Start || p == End || p == Root || p == Out || p == BendNow; }
  float real(int p, float u)
  {
    const Info &q = info(p);
    if (logs(p)) return q.lo * powf(q.hi / q.lo, u);
    const float x = q.lo + u * (q.hi - q.lo);
    return stepped(p) ? roundf(x) : x;
  }
  float unit(int p, float x)
  {
    const Info &q = info(p);
    x = std::min(std::max(x, q.lo), q.hi);
    return logs(p) ? logf(x / q.lo) / logf(q.hi / q.lo) : (x - q.lo) / (q.hi - q.lo);
  }
  static float spray(float x) { return x * x * x * 2; }              // secondi, in piu' o in meno
  static std::string timed(float s)
  {
    char a[32];
    snprintf(a, sizeof a, s <= 0 ? "0" : s < 0.0995f ? "%.1f ms" : s < 1 ? "%.0f ms" : "%.2f s", s < 1 ? s * 1000 : s);
    return a;
  }
  std::string text(int p, float v)
  {
    static const char *ends[] = {"LOOP", "BACK AND FORTH", "STAY THERE"}, *filters[] = {"OFF", "LOW PASS", "BAND PASS", "HIGH PASS"}, *to[] = {"FREE", "SEMITONES", "OCTAVES", "OCT + FIFTHS"};
    static const char *shapes[] = {"TRIANGLE", "SINE", "SAW UP", "SAW DOWN", "SQUARE", "RANDOM"}, *lfos[] = {"FREE", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
    static const char *notes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char a[32];
    const int i = (int)lrintf(v);
    switch (p)
    {
    case Scan: if (fabsf(v) < 0.0005f) return "FROZEN"; snprintf(a, sizeof a, "%.1f%%", v * 100); return a;
    case Position: case Start: case End: snprintf(a, sizeof a, "%.1f%%", v * 100); return a;
    case Size: return timed(v);
    case Density: snprintf(a, sizeof a, v < 10 ? "%.1f / s" : "%.0f / s", v); return a;
    case Sync: return everyName[std::min(std::max(i, 0), 12)];
    case AtEnd: return ends[std::min(std::max(i, 0), 2)];
    case KeyMode: return i ? "POSITION" : "PITCH";
    case Root: snprintf(a, sizeof a, "%s%d", notes[i % 12], i / 12 - 1); return a;
    case Spread: return std::to_string(i) + " KEYS";
    case Follow: return i ? "TOGETHER" : "AT POSITION";
    case Tune: snprintf(a, sizeof a, i ? "%+d st" : "0", i); return a;
    case Cents: snprintf(a, sizeof a, i ? "%+d ct" : "0", i); return a;
    case Spray: return timed(spray(v));
    case PitchRand: case LfoPitch: if (fabsf(v) < 0.005f) return "0"; snprintf(a, sizeof a, p == PitchRand ? "%.2f st" : "%+.2f st", v); return a;
    case PitchTo: return to[std::min(std::max(i, 0), 3)];
    case Attack: case Decay: case Release: case FAttack: case FDecay: case FRelease: case Glide: return timed(smp::seconds(v));
    case CurveA: case CurveD: case CurveR: { const int n = (int)lrintf(v * 50); snprintf(a, sizeof a, n == 50 ? "50  LINEAR" : n < 50 ? "%d  EXP" : "%d  LOG", n); return a; }
    case Filter: return filters[std::min(std::max(i, 0), 3)];
    case Cutoff: { const float f = smp::cutoffHz(v); snprintf(a, sizeof a, f < 1000 ? "%.0f Hz" : "%.1f kHz", f < 1000 ? f : f / 1000); return a; }
    case LfoShape: return shapes[std::min(std::max(i, 0), 5)];
    case LfoRate: snprintf(a, sizeof a, "%.2f Hz", v); return a;
    case LfoSync: return lfos[std::min(std::max(i, 0), 13)];
    case BendRange: return std::to_string(i) + " st";
    case Volume: if (v <= -70) return "OFF"; snprintf(a, sizeof a, fabsf(v) < .05f ? "0 dB" : "%+.1f dB", v); return a;
    case Poly: return i < 2 ? "MONO" : std::to_string(i);
    }
    snprintf(a, sizeof a, info(p).lo < 0 && v > 0.004f ? "+%d%%" : "%d%%", (int)lrintf(v * 100));
    return a;
  }

  // Sale con mezzo coseno, scende con l'altro mezzo: shape sposta la punta verso l'inizio e affretta la discesa
  float window(float shape, float t)
  {
    if (t <= 0 || t >= 1) return 0;
    const float up = 0.5f * powf(0.03f, shape);
    const float x = t < up ? 1 - t / up : (t - up) / (1 - up), c = cosf(x * 1.5707963f), y = c * c;
    return t < up ? y : powf(y, 1 + 2 * shape);
  }
  enum { Shapes = 32, Points = 256, Phases = 512 };
  static struct Tables
  {
    float window[Shapes + 1][Points + 2], tap[Phases][4];
    Tables()
    {
      for (int s = 0; s <= Shapes; s++) for (int i = 0; i < Points + 2; i++) window[s][i] = fog::window(s / (float)Shapes, i / (float)Points);
      for (int i = 0; i < Phases; i++)              // quattro punti, curva di Hermite
      {
        const float x = (i + 0.5f) / Phases, x2 = x * x, x3 = x2 * x;
        tap[i][0] = -0.5f * x3 + x2 - 0.5f * x, tap[i][1] = 1.5f * x3 - 2.5f * x2 + 1, tap[i][2] = -1.5f * x3 + 2 * x2 + 0.5f * x, tap[i][3] = 0.5f * x3 - 0.5f * x2;
      }
    }
  } tables;

  // ------------------------------------------------------------------ suoni

  Sound::Sound() { for (int p = 0; p < Params; p++) v[p] = infos[p].def; }
  std::string Sound::write() const
  {
    std::string o;
    char b[48];
    for (int p = 0; p < Params; p++) if (p != Out && p != BendNow && v[p] != infos[p].def) snprintf(b, sizeof b, "%d=%.7g ", p, v[p]), o += b;
    return o;
  }
  bool Sound::read(const std::string &t)
  {
    for (int p = 0; p < Params; p++) v[p] = infos[p].def;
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
      if (p >= 0 && p < Params && fabsf(x) < 1e6f) { v[p] = std::min(std::max(x, infos[p].lo), infos[p].hi); if (stepped((int)p)) v[p] = roundf(v[p]); }
    }
    return true;
  }

  Synth::Synth()
  {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a), pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT), pthread_mutex_init(&mutex_, &a);
    memset((void *)voice_, 0, sizeof voice_), memset((void *)live_, 0, sizeof live_), memset(used_, 0, sizeof used_), memset(bus_, 0, sizeof bus_);
    for (int i = 0; i < Programs; i++)
    {
      last_[i] = head[i] = -1, shared_[i] = 0, source_[i] = 0, dots[i] = 0;
      for (int k = 0; k < Dots; k++) dot[i][k] = 0;
      for (int c = 0; c < 2; c++) level[i][c] = 0;
      for (int p = 0; p < Params; p++) over_[i][p] = -1;
    }
    events_.reserve(1024);
    clear();
    dirty = false;
  }
  void Synth::set(int g, int p, float x) { v[g][p] = std::min(std::max(x, info(p).lo), info(p).hi); dirty = true; }
  Sound Synth::get(int g) const { Sound s; for (int p = 0; p < Params; p++) s.v[p] = v[g][p]; s.name = label[g]; return s; }
  void Synth::put(int g, const Sound &s, bool all)
  {
    for (int p = 0; p < Params; p++) if (all || !ofSample(p)) v[g][p] = s.v[p];
    label[g] = s.name;
    dirty = true;
  }
  void Synth::clear() { for (int i = 0; i < Programs; i++) put(i, Sound(), true); }
  bool Synth::save(const std::string &file)
  {
    std::string o = "FOGG 1\n";
    for (int i = 0; i < Programs; i++)
    {
      const Sound s = get(i);
      const std::string t = s.write();
      if (t.empty() && s.name.empty() && !s.v[Out]) continue;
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
    static char line[4096];
    int at = -1;
    bool ok = false;
    while (fgets(line, sizeof line, f))
    {
      line[strcspn(line, "\r\n")] = 0;
      int i, out, n = 0;
      if (!strncmp(line, "FOGG ", 5)) ok = true;
      else if (!ok) break;
      else if (sscanf(line, "program %d %d%n", &i, &out, &n) == 2 && i >= 0 && i < Programs) at = i, v[i][Out] = std::min(std::max(out, 0), (int)smp::Buses), label[i] = line[n] ? line + n + 1 : "";
      else if (!strncmp(line, "sound ", 6) && at >= 0) { Sound s; s.read(line + 6), s.name = label[at], s.v[Out] = v[at][Out], put(at, s, true), at = -1; }
    }
    fclose(f);
    return ok;
  }
  void Synth::source(int g, const smp::Data *d)
  {
    pthread_mutex_lock(&mutex_);
    source_[g] = d && d->frames >= 8 ? d : 0;
    pthread_mutex_unlock(&mutex_);
  }
  // "data" cambia solo sotto il lucchetto; "playing" lo segue appena chi suona arriva al suo evento, e da li' il sample di prima non serve piu'
  bool Synth::busy(const smp::Data *d)
  {
    pthread_mutex_lock(&mutex_);
    bool yes = false;
    for (auto &x : source_) yes |= x == d;
    for (const Voice &q : voice_) yes |= q.on && (q.data == d || q.playing == d);
    pthread_mutex_unlock(&mutex_);
    return yes;
  }

  // ------------------------------------------------------------------ thread audio: decidere

  static_assert((int)BendNow == (int)seq::FoggBend, "la rotella arriva da Groove::bendTarget");
  void Synth::automate(const seq::ParamHit *h, int n)
  {
    for (int i = 0; i < n; i++)
    {
      const int p = h[i].target - seq::FoggParam, g = h[i].program - seq::FirstFogg;
      if (g >= 0 && g < Programs && automatable(p)) over_[g][p] = h[i].value;
    }
  }
  void Synth::wake(int g)
  {
    Live &l = live_[g];
    if (l.on) return;
    l.on = true;
    for (int p = 0; p < Params; p++) l.p[p] = value(g, p);
    if (l.p[Start] > l.p[End]) std::swap(l.p[Start], l.p[End]);
    l.head = shared_[g];
  }
  void Synth::drop(int i, int frame)
  {
    Voice &q = voice_[i];
    if (q.choking) return;
    q.gate = false, q.choking = true;
    events_.push_back({frame, i, Choke, q.program, 0, 0, 0, 0, 0});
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
      if (first >= 0) voice_[first].gate = false, events_.push_back({frame, first, Let, h.program, 0, 0, 0, 0, 0});
      return;
    }
    const smp::Data *d = source_[h.program];
    if (!d) return;
    const float from = last_[h.program], key = h.pad + h.bend;
    last_[h.program] = key;
    bool alone = true;
    for (const Voice &q : voice_) alone &= !(q.on && !q.choking && q.program == h.program);
    if (alone) shared_[h.program] = 0;                // il punto comune riparte quando torna il silenzio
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
    room(h.program, std::min(std::max((int)value(h.program, Poly), 1), (int)Voices));
    room(-1, Voices);
    int at = -1;
    for (int i = 0; i < Slots && at < 0; i++) if (!voice_[i].on) at = i;
    for (int i = 0; i < Slots; i++) if (voice_[i].on && voice_[i].choking && (at < 0 || (voice_[at].on && (int32_t)(voice_[i].age - voice_[at].age) < 0))) at = i;
    if (at < 0) return;
    Voice &q = voice_[at];
    q.on = q.gate = true, q.choking = false, q.program = h.program, q.id = h.pad, q.key = key, q.age = ++clock_, q.heard = 2, q.data = d;
    events_.push_back({frame, at, Begin, h.program, key, h.vel, from, clock_ * 2654435761u ^ 0x9E3779B9u, d});
  }
  int Synth::plan(const seq::DrumHit *hits, int count, int n)
  {
    n_ = std::min(n, (int)MaxFrames);
    events_.clear();
    for (Live &l : live_) l.on = false;
    pthread_mutex_lock(&mutex_);
    for (Voice &q : voice_) if (q.on && q.done) q.on = q.gate = q.choking = false;
    for (int i = 0; i < Slots; i++) if (voice_[i].on && voice_[i].data != source_[voice_[i].program]) drop(i, 0);      // il sample e' cambiato sotto la nota
    int at = 0;
    for (int i = 0; i < count; i++) at = std::min(std::max(hits[i].frame, at), n_ - 1), hit(hits[i], at);
    pthread_mutex_unlock(&mutex_);
    jobs_ = 0;
    int on = 0;
    bool any[Programs] = {false};
    for (int i = 0; i < Slots; i++)
    {
      partOf_[i][0] = partOf_[i][1] = -1;
      if (!voice_[i].on) continue;
      job_[jobs_++] = i;
      on += !voice_[i].choking, any[voice_[i].program] = true;
      wake(voice_[i].program);
      if (voice_[i].sounding) wake(voice_[i].prog);
    }
    budget_ = std::min((int)Most, Grains / std::max(on, 1));
    for (int g = 0; g < Programs; g++)
      if (any[g]) { const smp::Data *d = source_[g]; if (d) shared_[g] += (double)live_[g].p[Scan] * d->rate / sr_ * n_; }
      else if (head[g].load(std::memory_order_relaxed) >= 0) head[g].store(-1, std::memory_order_relaxed);
    if (on > peak_) peak_ = on;
    return jobs_;
  }

  // ------------------------------------------------------------------ suonare

  static inline uint32_t roll(uint32_t &x) { x ^= x << 13, x ^= x >> 17, x ^= x << 5; return x; }
  static inline float rnd(uint32_t &x) { return (roll(x) >> 8) / 16777216.0f; }      // 0..1
  static inline float both(uint32_t &x) { return rnd(x) * 2 - 1; }

  void Synth::apply(Voice &q, const Event &e)
  {
    if (e.kind == Begin)
    {
      const float *p = live_[e.program].p;
      q.sounding = true, q.done = false, q.prog = e.program, q.pitch = e.key, q.vel = e.vel, q.fade = 1, q.fadeBy = 0, q.amp = 0, q.grains = 0;
      q.playing = e.data, q.seed = e.seed ? e.seed : 1, q.head = 0, q.next = 0, q.lfo = 0, q.held = both(q.seed), q.cut = -1;
      const float glide = smp::seconds(p[Glide]);
      q.slide = glide > 0.0005f && e.from >= 0 ? e.from - e.key : 0, q.slideBy = q.slide ? -q.slide / (glide * (float)sr_) : 0;
      memset(&q.env, 0, sizeof q.env), memset(&q.fenv, 0, sizeof q.fenv), memset(q.z, 0, sizeof q.z);
      const float a = smp::seconds(p[Attack]), f = smp::seconds(p[FAttack]);
      if (a > 0.0005f) q.env.go(1, a, p[CurveA], true, sr_); else q.env.v = 1;
      if (f > 0.0005f) q.fenv.go(1, f, smp::Linear, true, sr_); else q.fenv.v = 1;
    }
    else if (e.kind == Choke) q.fadeBy = -1 / (0.005f * (float)sr_);
    else
    {
      const float *p = live_[q.prog].p;
      q.env.stage = 3, q.env.go(0, smp::seconds(p[Release]), p[CurveR], false, sr_);
      q.fenv.stage = 3, q.fenv.go(0, smp::seconds(p[FRelease]), smp::Expo, false, sr_);
    }
  }

  void Synth::spawn(Voice &q, const Live &l, const smp::Data &d, int frame, float lfo, float every)
  {
    const float *p = l.p;
    uint32_t &r = q.seed;
    // Il caso si tira sempre, anche quando non serve: muovere una manopola non cambia il resto
    const float r1 = both(r), r2 = both(r), r3 = rnd(r), r4 = both(r), r5 = rnd(r), r6 = both(r), r7 = rnd(r);
    if (q.grains >= std::min(budget_, (int)Most)) return;
    // Dove
    const double zone = std::max((double)(p[End] - p[Start]) * d.frames, 1.0);
    double x = std::min(p[Position], 0.99999f);
    if (p[KeyMode]) { const int n = (int)p[Spread], k = ((int)lrintf(q.pitch) - (int)p[Root]) % n; x += (k < 0 ? k + n : k) / (double)n; }
    x += p[VelPosition] * q.vel + p[LfoPosition] * lfo;
    x = x * zone + q.head;
    auto fold = [&](double y) {
      if (p[AtEnd] == Hold) return std::min(std::max(y, 0.0), zone);
      if (p[AtEnd] == Loop) return y - floor(y / zone) * zone;
      y -= floor(y / (2 * zone)) * 2 * zone;
      return y > zone ? 2 * zone - y : y;
    };
    head[q.prog].store((float)((p[Start] * (double)d.frames + fold(x)) / d.frames), std::memory_order_relaxed);
    x = p[Start] * (double)d.frames + fold(x + r1 * spray(p[Spray]) * d.rate);
    // Quanto alto
    float st = (p[KeyMode] ? 0 : q.pitch + q.slide - p[Root]) + p[Tune] + p[Cents] / 100 + (p[BendNow] * 2 - 1) * p[BendRange] + p[LfoPitch] * lfo;
    if (p[PitchTo] == ToFree) st += r2 * p[PitchRand];
    else if (p[PitchTo] == ToSemis) st += roundf(r2 * p[PitchRand]);
    else
    {
      float set[9]; int n = 0;
      for (int o = -24; o <= 24; o += 12) for (int k = 0; k <= (p[PitchTo] == ToFifths ? 7 : 0); k += 7) if (abs(o + k) <= p[PitchRand] + 0.01f && n < 9) set[n++] = o + k;
      st += set[std::min((int)((r2 + 1) * 0.5f * n), n - 1)];
    }
    const double speed = std::min(exp2f(std::min(std::max(st, -72.0f), 60.0f) / 12) * d.rate / sr_, (d.frames - 2) / 8.0);     // in un sample minuscolo ci stanno comunque otto campioni
    // Quanto lungo: un grano resta sempre dentro il sample
    const float size = p[Size] * exp2f(3 * (p[LfoSize] * lfo + p[VelSize] * q.vel)) * exp2f(2 * p[SizeRand] * r4);
    int len = (int)(std::min(std::max(size, 0.001f), 4.0f) * sr_);
    len = std::max(std::min(len, (int)std::min((d.frames - 2) / speed, 1e9)), 1);
    const double span = len * speed;
    x = std::min(std::max(x, 0.0), std::max(d.frames - 1 - span, 0.0));
    const bool back = r3 < p[Reverse];
    Grain &g = q.grain[q.grains++];
    g.pos = (int64_t)((back ? x + span : x) * 4294967296.0), g.step = (int64_t)((back ? -speed : speed) * 4294967296.0);
    g.bend = (p[BendNow] * 2 - 1) * p[BendRange], g.flat = (back ? -speed : speed) * exp2f(-g.bend / 12);
    g.from = frame, g.left = g.total = len;
    g.window = tables.window[(int)lrintf(p[Shape] * Shapes)];
    // Tanti grani insieme, ognuno piu' piano: se sono tutti uguali si sommano di piu'
    const float over = std::max(len / every, 1.0f), alike = 1 - std::min(spray(p[Spray]) / 0.01f, 1.0f);
    const float loud = powf(over, -(0.5f + 0.25f * alike)) * (1 - p[LevelRand] * r5), pan = r6 * p[Width];
    g.gain[0] = loud * std::min(1 - pan, 1.0f), g.gain[1] = loud * std::min(1 + pan, 1.0f);
    const uint32_t mark = (uint32_t)std::min(x / d.frames * 65535, 65535.0) | (uint32_t)((pan + 1) * 127) << 16 | (uint32_t)(std::min((1 - p[LevelRand] * r5) * q.amp * 2, 1.0f) * 255) << 24;
    dot[q.prog][dots[q.prog].fetch_add(1, std::memory_order_relaxed) % Dots].store(mark, std::memory_order_relaxed);
    (void)r7;
  }

  // Un grano, sommato nella nota. Il volume va dritto fra un punto e l'altro, ogni otto campioni
  template <int Ch> static inline void pour(const float *raw, int64_t &pos, int64_t step, float *l, float *r, int n, float w, float by, const float *gain)
  {
    for (int i = 0; i < n; i++)
    {
      const float *t = tables.tap[(uint32_t)pos >> 23], *s = raw + ((int)(pos >> 32) - 1) * Ch;
      float a, b;
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
      const float32x4_t c = vld1q_f32(t);
      if (Ch == 1)
      {
        const float32x4_t m = vmulq_f32(vld1q_f32(s), c);
        const float32x2_t h = vadd_f32(vget_low_f32(m), vget_high_f32(m));
        a = b = vget_lane_f32(vpadd_f32(h, h), 0);
      }
      else
      {
        const float32x4x2_t q = vld2q_f32(s);
        const float32x4_t m = vmulq_f32(q.val[0], c), k = vmulq_f32(q.val[1], c);
        const float32x2_t h = vpadd_f32(vadd_f32(vget_low_f32(m), vget_high_f32(m)), vadd_f32(vget_low_f32(k), vget_high_f32(k)));
        a = vget_lane_f32(h, 0), b = vget_lane_f32(h, 1);
      }
#else
      a = s[0] * t[0] + s[Ch] * t[1] + s[2 * Ch] * t[2] + s[3 * Ch] * t[3];
      b = Ch == 1 ? a : s[1] * t[0] + s[Ch + 1] * t[1] + s[2 * Ch + 1] * t[2] + s[3 * Ch + 1] * t[3];
#endif
      l[i] += a * w * gain[0], r[i] += b * w * gain[1];
      w += by, pos += step;
    }
  }

  void Synth::run(Voice &q, float (*to)[MaxFrames], int a, int b)
  {
    enum { Chunk = 16 };
    const Live &l = live_[q.prog];
    const float *p = l.p;
    const smp::Data &d = *q.playing.load();
    const double speed = (double)p[Scan] * d.rate / sr_;
    float amp[MaxFrames / Chunk + 2], cut[MaxFrames / Chunk + 2];
    int chunks = 0;
    amp[0] = q.amp;
    const float beats = every[(int)p[Sync]], bpm = std::max(bpm_.load(std::memory_order_relaxed), 20.0f);
    const float volume = p[Volume] <= -70 ? 0 : 0.9f * powf(10, p[Volume] / 20) * (1 - p[Velocity] + p[Velocity] * q.vel);
    const float turn = (smp::lfoBeats[(int)p[LfoSync]] > 0 ? bpm / 60 / smp::lfoBeats[(int)p[LfoSync]] : p[LfoRate]) / (float)sr_;
    if (p[Follow]) q.head = l.head + speed * a;
    for (int f = a; f < b; f += Chunk)
    {
      const int len = std::min((int)Chunk, b - f);
      const float lfo = smp::lfoWave((int)p[LfoShape], (float)q.lfo, q.held);
      q.lfo += turn * len;
      if (q.lfo >= 1) q.lfo -= floor(q.lfo), q.held = both(q.seed);
      q.env.walk(len, p[Sustain], smp::seconds(p[Decay]), p[CurveD], sr_, false);
      if (q.env.stage == 2 && !q.env.left) q.env.v += (p[Sustain] - q.env.v) * 0.05f;
      q.fenv.walk(len, p[FSustain], smp::seconds(p[FDecay]), smp::Expo, sr_, false);
      if (q.slide) { const float was = q.slide; q.slide += q.slideBy * len; if (was * q.slide <= 0) q.slide = 0; }
      q.fade = std::max(q.fade + q.fadeBy * len, 0.0f);
      amp[chunks + 1] = q.env.v * volume * q.fade * (1 - p[LfoLevel] * (0.5f - 0.5f * lfo));
      // Quanto spesso: mai piu' grani di quelli che la nota puo' tenere
      const float size = p[Size] * exp2f(3 * (p[LfoSize] * lfo + p[VelSize] * q.vel)) * (float)sr_;
      const float gap = std::max(beats > 0 ? 60 / bpm * beats * (float)sr_ : (float)sr_ / p[Density], std::max(size * (1 + p[SizeRand] * 0.6f) / budget_, 16.0f));
      while (q.next < len)
      {
        const double was = q.head;
        q.head += speed * q.next;
        q.amp = amp[chunks + 1];
        spawn(q, l, d, f + (int)q.next, lfo, gap);
        q.head = was;
        q.next += std::max(gap * (1 + 0.95f * p[TimeRand] * both(q.seed)), 8.0f);
      }
      q.next = std::min(q.next, (double)len + gap * 2);           // se la densita' e' salita non si aspetta quella di prima
      q.next -= len, q.head += speed * len;
      if (p[Filter])
      {
        const float want = std::min(std::max(p[Cutoff] + p[EnvAmount] * q.fenv.v + p[LfoCutoff] * lfo * 0.5f + p[VelCutoff] * q.vel, 0.0f), 1.0f);
        q.cut = q.cut < 0 ? want : q.cut + (want - q.cut) * 0.35f;
        cut[chunks] = q.cut;
      }
      chunks++;
    }
    float s[2][MaxFrames];
    memset(s[0] + a, 0, sizeof(float) * (b - a)), memset(s[1] + a, 0, sizeof(float) * (b - a));
    const float *raw = d.at(0), bend = (p[BendNow] * 2 - 1) * p[BendRange];
    for (int k = q.grains; k-- > 0;)
    {
      Grain &g = q.grain[k];
      int f = std::max(g.from, a);
      const float per = (float)Points / g.total;
      if (g.bend != bend && g.left)                  // la rotella piega anche i grani gia' nati, mai oltre i bordi del sample
      {
        g.bend = bend;
        const double one = 4294967296.0, to = g.flat * exp2f(bend / 12), at = g.pos / one;
        g.step = (int64_t)(std::min(std::max(to, -std::max(at, 0.0) / g.left), std::max(d.frames - 1 - at, 0.0) / g.left) * one);
      }
      while (f < b && g.left)
      {
        const int n = std::min(8, std::min(b - f, g.left));
        auto w = [&](int at) { const float x = at * per; const int i = (int)x; return g.window[i] + (g.window[i + 1] - g.window[i]) * (x - i); };
        const float w0 = w(g.total - g.left), w1 = w(g.total - g.left + n);
        if (d.channels > 1) pour<2>(raw, g.pos, g.step, s[0] + f, s[1] + f, n, w0, (w1 - w0) / n, g.gain);
        else pour<1>(raw, g.pos, g.step, s[0] + f, s[1] + f, n, w0, (w1 - w0) / n, g.gain);
        f += n, g.left -= n;
      }
      g.from = 0;                                    // dal prossimo blocco suona dall'inizio
      if (!g.left) g = q.grain[--q.grains];
    }
    const float k = 2 - 1.96f * p[Reso];
    const int kind = (int)p[Filter];
    for (int c = 0; c < chunks; c++)
    {
      const int f = a + c * Chunk, len = std::min((int)Chunk, b - f);
      const float by = (amp[c + 1] - amp[c]) / len;
      float a1 = 0, a2 = 0, a3 = 0;
      if (kind)
      {
        const float t = tanf(3.14159265f * std::min(smp::cutoffHz(cut[c]), (float)(sr_ * 0.45)) / (float)sr_);
        a1 = 1 / (1 + t * (t + k)), a2 = t * a1, a3 = t * a2;
      }
      for (int j = 0; j < 2; j++)
      {
        float g = amp[c], *x = s[j] + f, *o = to[j] + f;
        if (kind)
        {
          float s1 = q.z[j][0], s2 = q.z[j][1];
          for (int i = 0; i < len; i++)
          {
            const float v0 = x[i], v3 = v0 - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2 * v1 - s1, s2 = 2 * v2 - s2;
            x[i] = kind == smp::LowPass ? v2 : kind == smp::BandPass ? v1 * k : v0 - k * v1 - v2;
          }
          q.z[j][0] = s1, q.z[j][1] = s2;
        }
        for (int i = 0; i < len; i++) o[i] += x[i] * g, g += by;
      }
    }
    q.amp = amp[chunks];
  }

  void Synth::render(int job)
  {
    const int slot = job_[job];
    Voice &q = voice_[slot];
    int part = -1;
    auto open = [&] { if (part < 1 && (part < 0 || partOf_[slot][part] != q.prog)) partOf_[slot][++part] = q.prog, memset(part_[slot][part], 0, sizeof part_[slot][part]); };
    if (q.sounding) open();
    int at = 0;
    for (const Event &e : events_)
    {
      if (e.slot != slot) continue;
      if (q.sounding && e.frame > at) run(q, part_[slot][part], at, e.frame);
      at = e.frame;
      if (e.kind != Begin && !q.sounding) continue;
      apply(q, e);
      if (e.kind == Begin) open();
    }
    if (q.sounding && at < n_) run(q, part_[slot][part], at, n_);
    if (!q.sounding) { q.done = true; return; }
    q.heard = q.amp;
    const bool over = (q.env.stage == 3 && !q.env.left) || (q.env.stage == 2 && q.env.v < 1e-5f && !live_[q.prog].p[Sustain]) || q.fade <= 0;
    bool bad = false;
    for (float x : {q.z[0][0], q.z[0][1], q.z[1][0], q.z[1][1]}) { uint32_t u; memcpy(&u, &x, 4); bad |= (u & 0x7F800000) == 0x7F800000; }
    if (bad) memset(q.z, 0, sizeof q.z), memset(part_[slot][part], 0, sizeof part_[slot][part]);
    if (over) q.sounding = false, q.done = true;
  }

  void Synth::finish()
  {
    memset(used_, 0, sizeof used_);
    int grains = 0;
    for (int j = 0; j < jobs_; j++)
    {
      const int s = job_[j];
      grains += voice_[s].grains;
      for (int i = 0; i < 2 && partOf_[s][i] >= 0; i++)
      {
        const int p = partOf_[s][i];
        for (int c = 0; c < 2; c++)
          if (!used_[p]) memcpy(bus_[p][c], part_[s][i][c], sizeof(float) * n_);
          else for (int k = 0; k < n_; k++) bus_[p][c][k] += part_[s][i][c][k];
        used_[p] = true;
      }
    }
    if (grains > peakGrains_) peakGrains_ = grains;
    for (int p = 0; p < Programs; p++)
      if (used_[p])
        for (int c = 0; c < 2; c++)
        {
          float m = level[p][c].load(std::memory_order_relaxed);
          for (int s = 0; s < n_; s++) m = fmaxf(m, fabsf(bus_[p][c][s]));
          level[p][c].store(m, std::memory_order_relaxed);
        }
  }

  // Suoni di fabbrica: numero del parametro = valore. Valgono per qualsiasi sample
  const Preset presets[] = {
      {"INIT", ""},
      {"TIME STRETCH", "1=0.5 4=0.09 5=45 16=0.12 17=0.2 23=0.15"},
      {"FROZEN FOG", "1=0 4=0.25 5=60 16=0.35 17=0.6 23=0.8 24=0.35 27=0.55"},
      {"SLOW CLOUD", "1=0.1 4=0.4 5=40 8=1 12=1 16=0.4 17=0.7 18=0.4 23=1 24=0.42 27=0.62"},
      {"SHIMMER", "1=0.15 4=0.18 5=50 16=0.3 17=0.6 20=12 21=3 23=0.9 24=0.3 27=0.6 32=3 33=0.35"},
      {"RAIN", "1=0.2 4=0.03 5=26 7=0.9 16=0.55 17=1 19=0.8 20=12 21=2 23=1 27=0.45"},
      {"STUTTER 1/16", "1=0 4=0.11 6=6 7=0.35 16=0 17=0 23=0 24=0 27=0.15"},
      {"SLICE KEYS", "1=1 4=0.06 5=60 9=1 8=2 16=0.08 17=0.2 23=0.1 24=0 27=0.15"},
      {"REVERSE GHOST", "1=-0.3 4=0.35 5=30 16=0.3 17=0.5 22=1 23=0.7 24=0.4 27=0.6 32=1 33=0.72"},
      {"GRAIN BUZZ", "1=0.05 4=0.012 5=110 7=0.3 16=0 17=0 23=0 24=0.05 27=0.25 32=1 33=0.8 34=0.3"},
      {"SWARM", "1=0.3 4=0.12 5=90 16=0.45 17=1 18=0.6 20=0.35 23=1 24=0.3 27=0.5 41=0.15 44=0.2"},
      {"BROKEN TAPE", "1=0.9 4=0.14 5=24 7=0.2 16=0.25 17=0.5 19=0.4 20=0.6 22=0.15 23=0.4 32=1 33=0.7 40=5 41=3 45=0.4"}};
  const int nPresets = sizeof presets / sizeof *presets;
}
