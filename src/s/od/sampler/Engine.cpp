#include <od/sampler/Engine.h>
#include <od/mixer/Mixer.h>
#include <algorithm>
#include <math.h>
#include <string.h>

namespace smp
{
  const float lfoBeats[LfoSyncs] = {0, 16, 8, 4, 2, 1.5f, 1, 2 / 3.0f, 0.75f, 0.5f, 1 / 3.0f, 0.25f, 1 / 6.0f, 0.125f};
  static const float Curved = 5;                     // quanto sono curve le curve

  const ParamInfo params[NParams] = {
      {"LEVEL", 0, 1, 0.8f, 0.01f}, {"PAN", -1, 1, 0, 0.02f}, {"TUNE", -36, 36, 0, 1}, {"FINE", -100, 100, 0, 1},
      {"ATTACK", 0, 1, 0, 0.01f}, {"DECAY", 0, 1, 0.5f, 0.01f}, {"SUSTAIN", 0, 1, 1, 0.01f}, {"RELEASE", 0, 1, 0.12f, 0.01f},
      {"FILTER", 0, 3, 0, 1}, {"CUTOFF", 0, 1, 1, 0.01f}, {"RESONANCE", 0, 1, 0, 0.01f}, {"VEL > LEVEL", 0, 1, 1, 0.01f},
      {"PLAY MODE", 0, 1, 0, 1}, {"MUTE GROUP", 0, 32, 0, 1}, {"VOICES", 0, 8, 1, 1}, {"OUT", 0, Buses, 0, 1}, {"REVERSE", 0, 1, 0, 1},
      {"ATTACK CURVE", 0, 2, 1, 0.02f}, {"DECAY CURVE", 0, 2, 0, 0.02f}, {"RELEASE CURVE", 0, 2, 0, 0.02f},
      {"ENV AMOUNT", -1, 1, 0, 0.01f}, {"ATTACK", 0, 1, 0, 0.01f}, {"DECAY", 0, 1, 0.4f, 0.01f}, {"SUSTAIN", 0, 1, 0, 0.01f}, {"RELEASE", 0, 1, 0.12f, 0.01f},
      {"ATTACK CURVE", 0, 2, 1, 0.02f}, {"DECAY CURVE", 0, 2, 0, 0.02f}, {"RELEASE CURVE", 0, 2, 0, 0.02f}, {"VEL > CUTOFF", -1, 1, 0, 0.01f},
      {"LAYERS PLAY", 0, 4, 0, 1}, {"MORPH", 0, 1, 0, 0.01f}, {"VEL > MORPH", -1, 1, 0, 0.01f},
      {"WAVE", 0, 5, 0, 1}, {"SPEED", 0, 1, 0.5f, 0.01f}, {"SYNC", 0, LfoSyncs - 1, 0, 1}, {"START", 0, 1, 0, 1}, {"FADE IN", 0, 1, 0, 0.01f},
      {"> LEVEL", -1, 1, 0, 0.01f}, {"> PITCH", -1, 1, 0, 0.01f}, {"> FILTER", -1, 1, 0, 0.01f}, {"> PAN", -1, 1, 0, 0.01f}, {"> MORPH", -1, 1, 0, 0.01f},
      {"LOW KEY", 0, 127, 0, 1}, {"HIGH KEY", 0, 127, 127, 1}, {"ROOT KEY", 0, 127, 60, 1}, {"KEYS > CUTOFF", 0, 1, 0, 0.01f}, {"ON RELEASE", 0, 1, 0, 1},
      {"ENV AMOUNT", -1, 1, 0, 0.01f}, {"VEL > AMOUNT", 0, 1, 0, 0.01f}, {"ATTACK", 0, 1, 0, 0.01f}, {"DECAY", 0, 1, 0.2f, 0.01f}, {"SUSTAIN", 0, 1, 0, 0.01f}, {"RELEASE", 0, 1, 0.12f, 0.01f},
      {"ATTACK CURVE", 0, 2, 1, 0.02f}, {"DECAY CURVE", 0, 2, 0, 0.02f}, {"RELEASE CURVE", 0, 2, 0, 0.02f}};
  bool automatable(int p)
  {
    switch (p) { case Mode: case MuteGroup: case VoiceCount: case Out: case LayerPick: case LfoStart: case KeyLow: case KeyHigh: case KeyRoot: case LoopOut: return false; }
    return p >= 0 && p < NParams;
  }
  bool stepped(int p) { return p >= 0 && p < NParams && params[p].step == 1 && p != Fine; }
  void put(Play &o, int p, float v)
  {
    switch (p)
    {
    case Level: case Pan: case Tune: case Fine: o.own[p] = v; break;
    case Attack: o.attack = seconds(v); break;
    case Decay: o.decay = seconds(v); break;
    case Sustain: o.sustain = v; break;
    case Release: o.release = seconds(v); break;
    case Filter: o.filter = (int)v; break;
    case Cutoff: o.cutoff = v; break;
    case Reso: o.reso = v; break;
    case Velocity: o.velocity = v; break;
    case MuteGroup: o.mute = (int)v; break;
    case VoiceCount: o.voices = (int)v; break;
    case Reverse: o.reverse = v > 0.5f; break;
    case CurveA: o.curveA = v; break;
    case CurveD: o.curveD = v; break;
    case CurveR: o.curveR = v; break;
    case EnvAmount: o.envAmount = v; break;
    case FAttack: o.fAttack = seconds(v); break;
    case FDecay: o.fDecay = seconds(v); break;
    case FSustain: o.fSustain = v; break;
    case FRelease: o.fRelease = seconds(v); break;
    case FCurveA: o.fCurveA = v; break;
    case FCurveD: o.fCurveD = v; break;
    case FCurveR: o.fCurveR = v; break;
    case VelCutoff: o.velCutoff = v; break;
    case LayerPick: o.layerMode = (int)v; break;
    case Morph: o.morph = v; break;
    case VelMorph: o.velMorph = v; break;
    case LfoShapeP: o.lfoShape = (int)v; break;
    case LfoRate: o.lfoRate = 0.05f * powf(600, v); break;
    case LfoSync: o.lfoSync = (int)v; break;
    case LfoStart: o.lfoFree = v > 0.5f; break;
    case LfoFade: o.lfoFade = seconds(v); break;
    case LfoLevel: o.lfoLevel = v; break;
    case LfoPitch: o.lfoPitch = v; break;
    case LfoFilter: o.lfoFilter = v; break;
    case LfoPan: o.lfoPan = v; break;
    case LfoMorph: o.lfoMorph = v; break;
    case KeyCutoff: o.keyCutoff = v; break;
    case LoopOut: o.loopOut = v > 0.5f; break;
    case PitchAmount: o.pitchEnv = v * fabsf(v) * 48; break;
    case VelPitch: o.velPitch = v; break;
    case PAttack: o.pAttack = seconds(v); break;
    case PDecay: o.pDecay = seconds(v); break;
    case PSustain: o.pSustain = v; break;
    case PRelease: o.pRelease = seconds(v); break;
    case PCurveA: o.pCurveA = v; break;
    case PCurveD: o.pCurveD = v; break;
    case PCurveR: o.pCurveR = v; break;
    case seq::GlideTime: o.glide = seconds(v); break;
    }
  }
  void settle(Play &o, float boost, float pan, float tune)
  {
    const float level = mix::Mixer::gain(o.own[Level]) * boost;
    pan += o.own[Pan], tune += o.own[Tune] + o.own[Fine] / 100;
    for (int l = 0; l < Layers; l++)
    {
      Part &q = o.part(l);
      if (!q.data) continue;
      q.level = level * q.mine[0];
      q.pan = std::min(std::max(pan + q.mine[1], -1.0f), 1.0f);
      q.tune = tune + q.mine[2];
    }
  }

  // Le automazioni coprono i valori del program senza toccarli: tolte loro, tutto torna com'era
  void Engine::automate(const seq::ParamHit *h, int n)
  {
    if (!n)
      return;
    Lock l(mutex_);
    for (int i = 0; i < n; i++)
    {
      const int t = h[i].target - seq::SamplerParam, program = h[i].program - seq::FirstDrum, pad = t >> 8, param = t & 255;
      if (t < 0 || program < 0 || program >= Programs || pad > seq::AllPads)
        continue;
      int k = 0;
      while (k < nOver_ && (over_[k].program != program || over_[k].pad != pad || over_[k].param != param)) k++;
      if (h[i].value < 0)
      {
        if (k < nOver_) over_[k] = over_[--nOver_], overs_[program]--;
        continue;
      }
      if (k == nOver_)
      {
        if (nOver_ == MaxOver) continue;
        nOver_++, overs_[program]++;
        over_[k].program = program, over_[k].pad = pad, over_[k].param = param;
      }
      over_[k].value = h[i].value;
    }
  }
  const Play &Engine::play(int program, int pad, Play &o) const
  {
    if (!overs_[program])
      return play_[program][pad];
    o = play_[program][pad];
    // Sul program intero livello, pan e intonazione si sommano a quelli dei pad: le differenze tra i pad restano
    float boost = 1, pan = 0, tune = 0;
    bool parts = false;
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < nOver_; i++)
      {
        const Over &x = over_[i];
        if (x.program != program || x.pad != (pass ? pad : (int)seq::AllPads))
          continue;
        if (x.param == seq::Bend) { tune += (x.value * 2 - 1) * 2, parts = true; continue; }
        if (x.param == seq::GlideTime) { put(o, x.param, x.value); continue; }
        if (!automatable(x.param))
          continue;
        const ParamInfo &q = params[x.param];
        float v = q.lo + x.value * (q.hi - q.lo);
        if (stepped(x.param)) v = roundf(v);
        if (x.param > Fine) { put(o, x.param, v); continue; }
        parts = true;
        if (pass) put(o, x.param, v);
        else if (x.param == Level) boost = mix::Mixer::gain(v);
        else if (x.param == Pan) pan = v;
        else tune += x.param == Tune ? v : v / 100;
      }
    if (parts)
      settle(o, boost, pan, tune);
    return o;
  }

  float cutoffHz(float x) { return 20 * exp2f(9.9657843f * x); }
  static float bend(float curve, bool rising) { const float k = Curved * (1 - curve) * (rising ? 1 : -1); return fabsf(k) < 0.01f ? 0 : k; }
  float shape(float curve, bool rising, float t)
  {
    const float k = bend(curve, rising);
    return k ? expm1f(k * t) / expm1f(k) : t;
  }
  void Env::go(float target, float seconds, float curve, bool rising, double sr)
  {
    from = v, to = target;
    left = total = std::max(1, (int)(seconds * sr));
    k = bend(curve, rising);
    scale = k ? 1 / expm1f(k) : 0;
    next();
  }
  float Env::at(int done) const
  {
    if (done >= total)
      return to;
    const float t = (float)done / total;
    return from + (to - from) * (k ? expm1f(k * t) * scale : t);
  }
  void Env::next()
  {
    piece = std::min(left, std::min(16, std::max(1, total / 24)));
    by = (at(total - left + piece) - v) / piece;
  }
  void Env::walk(int n, float sustain, float decay, float curve, double sr, bool mute)
  {
    while (n > 0)
    {
      const int d = std::min(n, left);
      n -= d, left -= d;
      if (left)
      {
        if (!mute) v = at(total - left);
        return;
      }
      if (d) v = to;
      if (stage >= 2)
        return;
      if (++stage == 1)
        go(sustain, decay, curve, false, sr);
    }
  }
  float lfoWave(int shape, float t, float held)
  {
    switch (shape)
    {
    case Triangle: return t < 0.25f ? 4 * t : t < 0.75f ? 2 - 4 * t : 4 * t - 4;
    case Sine: { const float x = t < 0.5f ? t : t - 0.5f, y = 16 * x * (0.5f - x); return (t < 0.5f ? 1 : -1) * y * (0.775f + 0.225f * y); }
    case SawUp: return 2 * t - 1;
    case SawDown: return 1 - 2 * t;
    case Square: return t < 0.5f ? 1 : -1;
    }
    return held;
  }
  static uint32_t roll(uint32_t &s) { s ^= s << 13, s ^= s >> 17, s ^= s << 5; return s; }

  Engine::Engine() : sr_(48000), blockTime_(0), blockLen_(128), clock_(0), dice_(0x9E3779B9), peak_(0), samples_(0), bpm_(120)
  {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
    pthread_mutex_init(&mutex_, &a);
    memset(play_, 0, sizeof play_);
    memset(voice_, 0, sizeof voice_);
    memset(bus_, 0, sizeof bus_);
    forget();
    memset(used_, 0, sizeof used_);
    memset(turn_, 0, sizeof turn_);
  }
  void Engine::setRate(double sr) { Lock l(mutex_); sr_ = sr; for (Voice &v : voice_) v.on = false; }
  void Engine::setProgram(int p, const Play *pads) { Lock l(mutex_); memcpy(play_[p], pads, sizeof play_[p]); }
  void Engine::silence() { Lock l(mutex_); forget(); for (Voice &v : voice_) if (v.on) choke(v); }
  void Engine::drop(const Data *d) { Lock l(mutex_); for (Voice &v : voice_) if (v.on && v.a.data == d) v.on = false; }
  bool Engine::busy(const Data *d) { Lock l(mutex_); for (Voice &v : voice_) if (v.on && v.a.data == d) return true; return false; }
  int Engine::sounding() { Lock l(mutex_); int n = 0; for (Voice &v : voice_) n += v.on; return n; }
  int Engine::peak() { Lock l(mutex_); const int n = peak_; peak_ = 0; return n; }
  void Engine::tap(int program, int pad, float vel) { Lock l(mutex_); seq::DrumHit h = {0, program, pad, vel}; hit(h); }
  bool Engine::toggle(int program, int pad, float vel)
  {
    Lock l(mutex_);
    bool was = false;
    for (Voice &v : voice_)
      if (v.on && !v.choking && v.program == program && v.pad == pad)
        choke(v), was = true;
    if (!was)
      hit({0, program, pad, vel});
    return !was;
  }
  void Engine::follow(int program)
  {
    Lock l(mutex_);
    for (Voice &v : voice_)
      if (v.on && v.a.loop && v.program == program)
      {
        const Part &p = play_[program][v.pad].part(v.layer);
        if (!p.loop || p.data != v.a.data || p.end <= p.start)
        {
          choke(v);
          continue;
        }
        v.a = p;
        const int64_t a = (int64_t)p.start << 32, b = (int64_t)p.end << 32;
        if (v.pos < a) v.pos = a;
        else if (v.pos >= b) v.pos = a + (v.pos - a) % (b - a);
      }
  }
  void Engine::stop(int program) { Lock l(mutex_); for (Voice &v : voice_) if (v.on && !v.choking && v.program == program) choke(v); }
  int Engine::loopingPad(int program) { Lock l(mutex_); for (Voice &v : voice_) if (v.on && !v.choking && v.a.loop && v.program == program) return v.pad; return -1; }
  void Engine::stopPreview() { Lock l(mutex_); for (Voice &v : voice_) if (v.on && v.program == -2) choke(v); }
  void Engine::preview(const Play &p, float vel)
  {
    Lock l(mutex_);
    for (Voice &v : voice_)
      if (v.on && v.program == -2)
        choke(v);
    start(-2, 0, p, vel);
  }

  const Engine::Voice *Engine::newest(const Data *d) const
  {
    const Voice *n = 0;
    for (const Voice &v : voice_)
      if (v.on && !v.choking && v.a.data == d && (!n || (int32_t)(v.age - n->age) > 0))
        n = &v;
    return n;
  }
  double Engine::position(const Data *d)
  {
    Lock l(mutex_);
    const Voice *v = newest(d);
    return v ? v->pos / 4294967296.0 : -1;
  }
  double Engine::heard(const Data *d, int latency)
  {
    Lock l(mutex_);
    const Voice *v = newest(d);
    if (!v)
      return -1;
    double ahead = (seq::Groove::now() - blockTime_) * sr_ - blockLen_ - latency;
    return std::min(std::max((v->pos + v->step * ahead) / 4294967296.0, (double)v->a.start), (double)v->a.end - 1);
  }

  void Engine::release(Voice &v)
  {
    v.gate = false;
    v.env.stage = v.fenv.stage = 3;
    v.env.go(0, v.p.release, v.p.curveR, false, sr_);
    v.fenv.go(0, v.p.fRelease, v.p.fCurveR, false, sr_);
    v.penv.stage = 3;
    v.penv.go(0, v.p.pRelease, v.p.pCurveR, false, sr_);
    v.leaving = v.p.loopOut && v.a.loop;
  }
  void Engine::choke(Voice &v)
  {
    v.gate = false;
    v.choking = true;
    v.env.stage = 3;
    v.env.go(0, 0.005f, Expo, false, sr_);           // 5 ms fino al silenzio, senza scatto
  }

  double Engine::lfoStep(const Play &p) const
  {
    const float beats = lfoBeats[std::min(std::max(p.lfoSync, 0), LfoSyncs - 1)];
    return (beats > 0 ? bpm_ / 60 / beats : p.lfoRate) / sr_;
  }

  // Restano sempre alcuni posti liberi: le voci in piu' si spengono in 5 ms invece di sparire di colpo
  void Engine::room()
  {
    while (true)
    {
      int n = 0;
      Voice *worst = 0;
      for (Voice &v : voice_)
        if (v.on && !v.choking)
        {
          n++;
          if (!worst || v.gate < worst->gate || (v.gate == worst->gate && (int32_t)(v.age - worst->age) < 0))
            worst = &v;
        }
      if (n <= MaxVoices - 2 * Layers)
        return;
      choke(*worst);
    }
  }

  // Keygroup: suonano tutte le zone che comprendono la nota, come un colpo solo
  // Portamento: si parte dall'altezza "from" e si arriva alla nota
  void Engine::glide(Voice &v, const Play &p, float from)
  {
    v.slide = from - v.key;
    const float t = p.glide * (p.glideSpeed ? fabsf(v.slide) / 12 : 1) * (float)sr_;
    if (t < 1) v.slide = 0;
    else v.slideBy = -v.slide / t;
  }
  void Engine::chord(int program, int id, float vel, float pitch)
  {
    const int note = std::min(std::max((int)lrintf(pitch), 0), 127);   // le zone si scelgono per altezza, non per numero di tasto
    aim_ = pitch;
    const Play *z = play_[program], *how = 0;
    int hits = 0, voices = 0;
    for (int i = 0; i < Pads; i++)
      if (note >= z[i].low && note <= z[i].high)
        for (int l = 0; l < Layers; l++)
          if (z[i].part(l).data) { hits++, voices = z[i].voices, how = &z[i]; break; }
    if (!hits)
      return;
    Play first, tmp;
    how = &play(program, (int)(how - z), first);
    // La nota da cui si scivola: quella che suona, a meta' strada se si stava gia' muovendo, o l'ultima
    Voice *before = 0;
    for (Voice &v : voice_)
      if (v.on && !v.choking && v.program == program && (!before || (int32_t)(v.age - before->age) > 0))
        before = &v;
    const bool tied = before && before->gate;
    const float from = before ? before->key + before->slide : last_[program];
    last_[program] = pitch;
    if (tied && voices == 1 && how->glideWhen == GlideSlide)
    {
      const uint32_t same = before->age;
      for (Voice &v : voice_)
        if (v.on && !v.choking && v.program == program && v.age == same)
          v.note = id, v.key = pitch, glide(v, *how, from);
      return;
    }
    const bool slides = how->glide > 0 && from >= 0 && (tied || how->glideWhen == GlideAlways);
    while (voices)
    {
      // Si cede prima una nota gia' lasciata, poi la piu' vecchia
      int n = 0;
      const Voice *worst = 0;
      for (Voice &v : voice_)
        if (v.on && !v.choking && v.lead && v.program == program)
        {
          n++;
          if (!worst || v.gate < worst->gate || (v.gate == worst->gate && (int32_t)(v.age - worst->age) < 0))
            worst = &v;
        }
      if (n < voices || !worst)
        break;
      const uint32_t old = worst->age;
      for (Voice &v : voice_)
        if (v.on && !v.choking && v.age == old)
          choke(v);
    }
    const uint32_t age = ++clock_;
    bool lead = true;
    for (int i = 0; i < Pads; i++)
      if (note >= z[i].low && note <= z[i].high)
      {
        bool any = false;
        for (int l = 0; l < Layers; l++)
          any |= z[i].part(l).data != 0;
        if (!any)
          continue;
        layers(program, i, id, play(program, i, tmp), vel, age, lead);
        for (Voice &v : voice_)
          if (v.on && v.age == age)
            lead = false;                            // con le soglie di velocity una zona puo' tacere
      }
    if (slides)
      for (Voice &v : voice_)
        if (v.on && v.age == age)
          glide(v, *how, from);
    room();
  }

  void Engine::start(int program, int pad, const Play &p, float vel)
  {
    bool any = false;
    for (int i = 0; i < Layers; i++)
      any |= p.part(i).data && p.part(i).end > p.part(i).start;
    if (!any)
      return;
    // Polifonia e gruppi di muto contano i colpi, non i layer
    int same = 0;
    const Voice *oldest = 0;
    for (Voice &v : voice_)
    {
      if (!v.on || v.choking || v.program != program)
        continue;
      if (v.pad == pad)
      {
        same += v.lead;
        if (!oldest || (int32_t)(v.age - oldest->age) < 0)
          oldest = &v;
      }
      else if (p.mute && v.p.mute == p.mute)
        choke(v);
    }
    if (p.voices && same >= p.voices && oldest)
    {
      const uint32_t old = oldest->age;
      for (Voice &v : voice_)
        if (v.on && !v.choking && v.age == old)
          choke(v);
    }
    layers(program, pad, -1, p, vel, ++clock_, true);
    room();
  }

  // Quali layer suonano per questo colpo
  void Engine::layers(int program, int pad, int note, const Play &p, float vel, uint32_t age, bool lead)
  {
    int full[Layers], n = 0;
    for (int i = 0; i < Layers; i++)
      if (p.part(i).data && p.part(i).end > p.part(i).start)
        full[n++] = i;
    if (!n)
      return;
    if (p.layerMode >= Together)
    {
      for (int i = 0; i < n; i++)
        begin(program, pad, note, p, vel, full[i], i, n, age, lead && i == 0);
      return;
    }
    int k = 0;
    uint8_t &last = turn_[program < 0 ? 0 : program][pad];
    if (p.layerMode == ByVelocity)
    {
      bool set = false;
      for (int i = 0; i < n; i++)
        set |= p.part(full[i]).velFrom > 0;
      if (!set)
        k = std::min(n - 1, (int)(vel * n * 0.99999f));
      else
      {
        float top = -1;
        for (int i = 0; i < n; i++)
          if (p.part(full[i]).velFrom <= vel + 1e-4f && p.part(full[i]).velFrom > top)
            top = p.part(full[i]).velFrom, k = i;
        if (top < 0)
          return;                                    // piu' piano della soglia piu' bassa: niente
      }
    }
    else if (n > 1)
    {
      if (p.layerMode == RoundRobin)
        k = last % n, last = (k + 1) % n;
      else
      {
        k = roll(dice_) % (n > 2 ? n - 1 : n);       // con tre o piu' layer mai due volte lo stesso di fila
        if (n > 2 && k >= last % n)
          k++;
        last = k;
      }
    }
    begin(program, pad, note, p, vel, full[k], 0, 1, age, lead);
  }

  void Engine::begin(int program, int pad, int note, const Play &p, float vel, int layer, int slot, int slots, uint32_t age, bool lead)
  {
    // Posto libero; altrimenti la voce gia' in chiusura, o la piu' vecchia
    Voice *n = 0;
    for (Voice &v : voice_)
      if (!v.on) { n = &v; break; }
      else if (!n || (v.choking && !n->choking) || (v.choking == n->choking && (int32_t)(v.age - n->age) < 0)) n = &v;
    Voice &v = *n;
    memset(&v, 0, sizeof v);
    v.on = v.gate = v.fresh = true;
    v.lead = lead;
    v.program = program, v.pad = pad, v.note = note, v.key = aim_, v.layer = layer, v.slot = slot, v.slots = slots;
    v.age = age;
    v.vel = vel;
    v.a = p.part(layer);
    v.soft[0][0] = v.soft[0][1] = v.a.level, v.soft[1][0] = v.soft[1][1] = v.a.pan;
    v.p = p;
    v.base = v.a.data->rate / sr_;
    v.back = p.reverse;
    v.pos = (int64_t)(p.reverse ? v.a.end - 1 : v.a.start) << 32;
    // Senza attacco il primo campione esce intero; se si parte in mezzo al suono bastano 16 campioni
    if (p.attack > 0.0005f)
      v.env.go(1, p.attack, p.curveA, true, sr_);
    else if (v.a.start || p.reverse)
      v.env.go(1, 16 / (float)sr_, Linear, true, sr_);
    else
      v.env.v = 1;
    if (p.fAttack > 0.0005f)
      v.fenv.go(1, p.fAttack, p.fCurveA, true, sr_);
    else
      v.fenv.v = 1;
    if (p.pAttack > 0.0005f)
      v.penv.go(1, p.pAttack, p.pCurveA, true, sr_);
    else
      v.penv.v = 1;
    v.seed = age * 2654435761u | 1;                  // stesso colpo, stessi gradini in tutti i layer
    v.held = (roll(v.seed) >> 8) / 8388608.0f - 1;
    if (p.lfoFree)
    {
      const double t = samples_ * lfoStep(p);
      v.phase = t - floor(t);
    }
  }

  void Engine::hit(const seq::DrumHit &h)
  {
    if (h.program < 0)
    {
      forget();
      for (Voice &v : voice_)
        if (v.on)
          choke(v);
      return;
    }
    if (h.vel > 0 && keygroup(h.program))
    {
      chord(h.program, h.pad, h.vel, h.pad + h.bend);
      return;
    }
    if (h.vel > 0)
    {
      Play tmp;
      start(h.program, h.pad, play(h.program, h.pad, tmp), h.vel);
      return;
    }
    const Voice *first = 0;                          // rilascio: la nota tenuta da piu' tempo su quel pad
    for (Voice &v : voice_)
      if (v.on && v.gate && !v.p.oneShot && v.program == h.program && (v.note >= 0 ? v.note : v.pad) == h.pad && (!first || (int32_t)(v.age - first->age) < 0))
        first = &v;
    if (!first)
      return;
    const uint32_t age = first->age;
    for (Voice &v : voice_)
      if (v.on && v.gate && v.age == age)
        release(v);
  }

  static inline float cubic(const float *q, int ch, float t)
  {
    const float a = q[-ch], f = q[0], h = q[ch], r = q[2 * ch];
    const float c1 = 0.5f * (h - a), c2 = a - 2.5f * f + 2 * h - 0.5f * r, c3 = 0.5f * (r - a) + 1.5f * (f - h);
    return ((c3 * t + c2) * t + c1) * t + f;
  }
  void Engine::render(Voice &v, int from, int to)
  {
    const Data &d = *v.a.data;
    const Play &p = v.p;
    const int ch = d.channels, first = v.a.start;
    int last = v.a.end, home = std::min(std::max(v.a.loopAt, first), last - 1);
    const int64_t one = (int64_t)1 << 32;
    const bool lfo = p.lfoLevel || p.lfoPitch || p.lfoFilter || p.lfoPan || p.lfoMorph;
    const double turn = lfo ? lfoStep(p) : 0;
    const float ms = 1 / (float)(sr_ * 0.001);
    float tmp[2][MaxFrames];
    const int b = p.bus;
    if (!used_[b])
    {
      used_[b] = true;
      memset(bus_[b], 0, sizeof bus_[b]);
    }
    bool dirty = true;                               // almeno una volta per blocco: i valori si muovono dallo schermo
    for (int at = from; at < to && v.on;)
    {
      const int n = std::min((int)Chunk, to - at);
      float w = 0;
      if (lfo)
      {
        w = lfoWave(p.lfoShape, (float)v.phase, v.held);
        if (p.lfoFade > 0.0005f && v.since < p.lfoFade)
          w *= v.since / p.lfoFade;
        v.since += n / (float)sr_;
        v.phase += turn * n;
        if (v.phase >= 1)
          v.phase -= floor(v.phase), v.held = (roll(v.seed) >> 8) / 8388608.0f - 1;
      }
      float target[2] = {v.gain[0], v.gain[1]};
      const bool moving = v.slide != 0;
      const float bent = p.glideSteps ? roundf(v.slide) : v.slide;
      if (dirty || lfo || moving || p.pitchEnv)
      {
        float g = v.a.level * (1 - p.velocity + p.velocity * v.vel);
        if (p.lfoLevel)
          g *= 1 - 0.5f * (fabsf(p.lfoLevel) - p.lfoLevel * w);
        if (p.layerMode == Morphing && v.slots > 1)
        {
          const float x = std::min(std::max(p.morph + p.velMorph * v.vel + 0.5f * p.lfoMorph * w, 0.0f), 1.0f) * (v.slots - 1), far = fabsf(x - v.slot);
          g *= far < 1 ? cosf(far * 1.5707963f) : 0;
        }
        const float pan = std::min(std::max(v.a.pan + p.lfoPan * w, -1.0f), 1.0f);
        if (ch > 1)
          target[0] = g * (pan > 0 ? 1 - pan : 1), target[1] = g * (pan < 0 ? 1 + pan : 1);
        else                                         // al centro il mono suona come uno stereo con i lati uguali
          target[0] = g * std::min(1.0f, 1.41421356f * cosf((pan + 1) * 0.78539816f)), target[1] = g * std::min(1.0f, 1.41421356f * sinf((pan + 1) * 0.78539816f));
        if (dirty || p.lfoPitch || moving || p.pitchEnv)
        {
          const float now = bpm_.load(std::memory_order_relaxed);
          const float semis = v.a.tune + (v.a.beat > 0 && now > 0 ? 12 * log2f(now / v.a.beat) : 0) + (v.note >= 0 ? v.key - p.root + bent : 0) + p.lfoPitch * fabsf(p.lfoPitch) * 12 * w + p.pitchEnv * (1 - p.velPitch + p.velPitch * v.vel) * v.penv.v;
          const double r = semis ? v.base * exp2f(semis / 12) : v.base;
          v.step = std::max<int64_t>(1, (int64_t)(r * 4294967296.0 + 0.5));
          v.tail = ms / (float)r;                    // l'ultimo millisecondo sfuma: niente scatto a fine slice
        }
      }
      if (v.fresh)
        v.gain[0] = target[0], v.gain[1] = target[1];
      if (p.filter && (dirty || p.envAmount || p.lfoFilter || (moving && p.keyCutoff)))
      {
        const float x = std::min(std::max(p.cutoff + p.envAmount * v.fenv.v + p.velCutoff * v.vel + (v.note >= 0 ? p.keyCutoff * (v.key + bent - 60) / 119.589f : 0) + 0.5f * p.lfoFilter * w, 0.0f), 1.0f);
        const float t = tanf(3.14159265f * std::min(cutoffHz(x), (float)(sr_ * 0.45)) / (float)sr_);
        v.k = 1 / (0.707f + p.reso * p.reso * 14);
        v.a1 = 1 / (1 + t * (t + v.k));
        v.a2 = t * v.a1;
        v.a3 = t * v.a2;
      }
      v.fresh = dirty = false;
      v.penv.walk(n, p.pSustain, p.pDecay, p.pCurveD, sr_, !p.pitchEnv);
      if (moving)
      {
        const float was = v.slide;
        v.slide += v.slideBy * n;
        if (was * v.slide <= 0)
          v.slide = 0, dirty = true;                 // arrivata: l'altezza esatta dal prossimo tratto
      }

      // Uscita dal giro: mai in mezzo alla dissolvenza, e andando in avanti
      const int now = (int)(v.pos >> 32), fadeAt = v.a.loop == Forward && v.a.fade ? last - v.a.fade : last;
      auto leave = [&] { v.a.loop = NoLoop, v.leaving = false, v.a.fade = 0; if (!p.reverse) last = v.a.end = d.frames; };
      if (v.leaving && now < fadeAt && (!v.back || p.reverse))
        leave();
      const int64_t step = v.back ? -v.step : v.step;
      int64_t pos = v.pos, go = step;
      int i = at;
      for (; i < at + n; i++)
      {
        int k = (int)(pos >> 32);
        if (k >= last || k < (v.a.loop && v.back ? home : first))
        {
          if (!v.a.loop)
            break;
          const int64_t lo = (int64_t)home << 32, hi = (int64_t)last << 32, len = hi - lo;
          if (v.a.loop == PingPong && len > 2 * one)
          {
            // Si rimbalza sull'ultimo campione valido, senza ripeterlo
            int64_t x = go > 0 ? pos - lo : lo - pos;
            const int64_t span = len - one;
            if (go > 0) { x = (x - span) % (2 * span); if (x < 0) x += 2 * span; pos = x < span ? lo + span - x : lo + x - span; if (x < span) go = -go; }
            else { x = x % (2 * span); pos = x < span ? lo + x : lo + 2 * span - x; if (x < span) go = -go; }
          }
          else
          {
            int64_t x = (pos - lo) % len;
            pos = lo + (x < 0 ? x + len : x);
            if (v.leaving && !p.reverse)
              leave();                               // qui il suono e' gia' quello dell'inizio del giro
          }
          k = (int)(pos >> 32);
        }
        const float ahead = (go > 0 ? last - k : k - first + 1) * v.tail, e = ahead < 1 && !v.a.loop ? v.env.v * ahead : v.env.v;
        v.env.tick();
        if (!v.env.left && v.env.stage != 2)
        {
          if (v.env.stage == 0) v.env.stage = 1, v.env.go(p.sustain, p.decay, p.curveD, false, sr_);
          else if (v.env.stage == 1) v.env.stage = 2;
          else v.on = false;                         // rilascio finito
        }
        if (v.env.stage == 2 && v.env.v < 1e-4f)
          v.on = false;
        const float *q = d.at(k);
        if (v.a.fade && k >= last - v.a.fade && v.a.loop == Forward)
        {
          // Verso la fine del giro entra cio' che precede il suo inizio: al salto i due suoni coincidono.
          // La somma tiene conto di quanto si somigliano, cosi' il volume resta fermo
          const float t = (float)(uint32_t)pos * 2.3283064e-10f, y = (k - (last - v.a.fade) + t) / v.a.fade, x = 1 - y;
          const float even = e / sqrtf(x * x + y * y + 2 * x * y * v.a.alike);
          const float *o = d.at(k - (last - home));
          for (int c = 0; c < ch; c++)
            tmp[c][i] = (cubic(q + c, ch, t) * x + cubic(o + c, ch, t) * y) * even;
        }
        else if (go == one)
          for (int c = 0; c < ch; c++)
            tmp[c][i] = q[c] * e;
        else
        {
          const float t = (float)(uint32_t)pos * 2.3283064e-10f;
          for (int c = 0; c < ch; c++)
            tmp[c][i] = cubic(q + c, ch, t) * e;
        }
        pos += go;
        if (!v.on) { i++; break; }
      }
      v.pos = pos;
      v.back = go < 0;
      if (i < at + n)
        v.on = false;
      if (p.filter)
      {
        for (int c = 0; c < ch; c++)
        {
          float s1 = v.z[c][0], s2 = v.z[c][1];
          for (int j = at; j < i; j++)
          {
            const float x = tmp[c][j], v3 = x - s2, v1 = v.a1 * s1 + v.a2 * v3, v2 = s2 + v.a2 * s1 + v.a3 * v3;
            s1 = 2 * v1 - s1;
            s2 = 2 * v2 - s2;
            tmp[c][j] = p.filter == LowPass ? v2 : p.filter == BandPass ? v.k * v1 : x - v.k * v1 - v2;
          }
          v.z[c][0] = s1;
          v.z[c][1] = s2;
        }
        v.fenv.walk(n, p.fSustain, p.fDecay, p.fCurveD, sr_, !p.envAmount);
      }
      for (int s = 0; s < 2; s++)
      {
        const float *__restrict__ x = tmp[ch > 1 ? s : 0];
        float *__restrict__ o = bus_[b][s];
        const float g = v.gain[s], dg = (target[s] - g) / n;
        for (int j = at; j < i; j++)
          o[j] += x[j] * (g + dg * (j - at));
        v.gain[s] = target[s];
      }
      at += n;
    }
  }

  void Engine::process(const seq::DrumHit *hits, int count, int n)
  {
    n = std::min(n, (int)MaxFrames);
    double now = seq::Groove::now();
    Lock l(mutex_);
    blockTime_ = now;
    blockLen_ = n;
    memset(used_, 0, sizeof used_);
    const float k4 = 1 - expf(-n / (0.004f * (float)sr_));
    auto ease = [k4](float *s, float to, bool now) {
      if (now) return s[0] = s[1] = to;
      s[0] += (to - s[0]) * k4, s[1] += (s[0] - s[1]) * k4;
      if (fabsf(to - s[0]) < 1e-5f && fabsf(to - s[1]) < 1e-5f) s[0] = s[1] = to;
      return s[1];
    };
    // Cio' che si muove dallo schermo vale anche per le voci gia' in corso; l'audio e i suoi punti no
    for (Voice &v : voice_)
      if (v.on && v.program >= 0)
      {
        Play tmp;
        const Play &p = play(v.program, v.pad, tmp);
        const Part &q = p.part(v.layer);
        if (q.data != v.a.data)
          continue;
        const int bus = v.p.bus;
        const bool one = v.p.oneShot;
        v.p = p;
        v.p.bus = bus, v.p.oneShot = one;
        v.a.level = ease(v.soft[0], q.level, v.fresh), v.a.pan = ease(v.soft[1], q.pan, v.fresh), v.a.tune = q.tune, v.a.beat = q.beat;
      }
    int at = 0;
    for (int i = 0; i <= count; i++)
    {
      const int to = i < count ? std::min(std::max(hits[i].frame, at), n) : n;
      if (to > at)
        for (Voice &v : voice_)
          if (v.on)
            render(v, at, to);
      at = to;
      if (i < count)
        hit(hits[i]);
    }
    samples_ += n;
    int on = 0;
    for (const Voice &v : voice_)
      on += v.on;
    peak_ = std::max(peak_, on);
  }
}
