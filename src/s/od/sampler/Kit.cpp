#include <od/sampler/Home.h>
#include <od/sampler/Kit.h>
#include <od/sampler/Import.h>
#include <od/mixer/Mixer.h>
#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <set>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>

namespace smp
{
  const ParamInfo layerParams[NLayerParams] = {
      {"LEVEL", 0, 1, 0.8f, 0.01f}, {"PAN", -1, 1, 0, 0.02f}, {"TUNE", -36, 36, 0, 1}, {"FINE", -100, 100, 0, 1}, {"FROM VEL", 0, 127, 0, 1}, {"LOOP", 0, 2, 0, 1}, {"LOOP XFADE", 0, 1, 0, 0.01f}};
  enum { JLoad, JSave };
  static const size_t MaxMemory = 700u << 20;

  template <class T> static T clampTo(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }

  Layer::Layer() : sample(0), slice(0), start(0), end(-1), loopAt(0) { for (int i = 0; i < NLayerParams; i++) v[i] = layerParams[i].def; }
  Pad::Pad() { for (int i = 0; i < NParams; i++) v[i] = params[i].def; }

  State Kit::empty()
  {
    State s;
    s.next = 1;
    memset(s.grain, 0, sizeof s.grain);
    s.programs.resize(Programs);
    for (int i = 0; i < Programs; i++)
    {
      char b[16];
      snprintf(b, sizeof b, keygroup(i) ? "Keys%02d" : "Drum%02d", keygroup(i) ? i - Drums + 1 : i + 1);
      s.programs[i].name = b;
      s.programs[i].poly = 16, s.programs[i].map = true;
      s.programs[i].out = 0;                         // il canale si assegna quando arriva il primo sample
    }
    return s;
  }

  Kit::Kit(Engine &e) : engine_(e), s_(empty()), undoKey_(0), undoAt_(0), pending_(0), saving_(0), stop_(false), working_(false)
  {
    pthread_mutex_init(&mutex_, 0);
    pthread_cond_init(&wake_, 0);
    pthread_cond_init(&idle_, 0);
    pthread_create(&thread_, 0, run, this);
  }
  Kit::~Kit()
  {
    pthread_mutex_lock(&mutex_);
    stop_ = true;
    pthread_cond_signal(&wake_);
    pthread_mutex_unlock(&mutex_);
    pthread_join(thread_, 0);
    engine_.silence();
  }

  // ---------------------------------------------------------------- lettura

  bool Kit::region(int program, int pad, int &a, int &b, int l) const
  {
    const Layer &p = layer(program, pad, l);
    const Sample *s = sample(p.sample);
    a = b = 0;
    if (!s || !s->data)
      return false;
    const int n = s->data->frames;
    a = p.start, b = p.end;
    if (p.slice > 0 && p.slice <= (int)s->slices.size())
      a = s->slices[p.slice - 1].start, b = s->slices[p.slice - 1].end;
    a = clampTo(a, 0, n - 1);
    b = b < 0 ? n : clampTo(b, a + 1, n);
    return true;
  }
  bool Kit::sampleRegion(int id, int &a, int &b) const
  {
    const Sample *s = sample(id);
    a = b = 0;
    if (!s || !s->data)
      return false;
    const int n = s->data->frames;
    a = clampTo(s->start, 0, n - 1);
    b = s->end < 0 ? n : clampTo(s->end, a + 1, n);
    return true;
  }
  Play Kit::playSample(int id) const
  {
    Play p;
    memset(&p, 0, sizeof p);
    if (!sampleRegion(id, p.start, p.end))
      return p;
    p.data = sample(id)->data.get(), p.beat = sample(id)->beat;
    p.level = 1, p.sustain = 1, p.decay = 1, p.oneShot = true, p.bus = ToMaster;
    return p;
  }
  int Kit::foggsWith(int id) const { int n = 0; for (int x : s_.grain) n += x == id; return n; }
  void Kit::feed()
  {
    for (int i = 0; reader_ && i < seq::FoggPrograms; i++) { const Sample *q = sample(s_.grain[i]); reader_->source(i, q ? q->data.get() : 0); }
  }
  void Kit::setGrain(int i, int id)
  {
    if (s_.grain[i] == id || (id && !sample(id))) return;
    begin();
    s_.grain[i] = id;
    feed();
    changed();
  }
  int Kit::padsWith(int id) const
  {
    int n = 0;
    for (const Program &g : s_.programs)
      for (const Pad &p : g.pad)
        n += p.uses(id);
    return n;
  }
  std::vector<int> Kit::ids() const
  {
    std::vector<int> v;
    for (auto &i : s_.samples)
      v.push_back(i.first);
    return v;
  }
  bool Kit::used(int program) const
  {
    for (const Pad &p : s_.programs[program].pad)
      if (!p.empty())
        return true;
    return false;
  }
  int Kit::zoneAt(int program, int note, int after) const
  {
    for (int i = 1; i <= Pads; i++)
    {
      const int k = (after + i) % Pads;
      const Pad &p = pad(program, k);
      if (!p.empty() && note >= p.v[KeyLow] && note <= p.v[KeyHigh])
        return k;
    }
    return -1;
  }
  static int fadeOf(int b, int at, float amount, bool *cut)
  {
    const int want = (int)((b - at) * 0.95f * amount), room = at;   // serve suono prima del loop, anche prima di START
    if (cut) *cut = want > room;
    return std::min(want, room);
  }
  // Quanto si somigliano le due parti che si dissolvono: 1 = uguali, 0 = niente in comune
  static float likeness(const Data &d, int a, int b, int n)
  {
    double xy = 0, xx = 1e-9, yy = 1e-9;
    const int hop = std::max(1, n / 512);
    for (int i = 0; i < n; i += hop)
    {
      const float x = d.sum(a + i), y = d.sum(b + i);
      xy += x * y, xx += x * x, yy += y * y;
    }
    return clampTo((float)(xy / sqrt(xx * yy)), -0.3f, 1.0f);
  }
  int Kit::fadeFor(int end, int at, float amount, bool *cut) { return fadeOf(end, at, amount, cut); }
  int Kit::fadeFrames(int program, int k, int l, bool *cut) const
  {
    int a, b;
    const Layer &y = layer(program, k, l);
    if (cut) *cut = false;
    return region(program, k, a, b, l) && y.v[LLoop] == Forward ? fadeOf(b, clampTo(y.loopAt, a, b - 1), y.v[LFade], cut) : 0;
  }
  int Kit::freeProgram(bool keys) const
  {
    for (int i = keys ? Drums : 0; i < (keys ? Programs : Drums); i++)
      if (!used(i))
        return i;
    return -1;
  }
  bool Kit::feeds(int channel) const
  {
    if (fedAt_ != version)
    {
      fedAt_ = version;
      fed_ = 0;
      for (const Program &g : s_.programs)
        for (const Pad &p : g.pad)
          if (!p.empty())
          {
            const int o = (int)p.v[Out] ? (int)p.v[Out] : g.out;
            if (o >= 1 && o <= ToMaster)
              fed_ |= 1ull << (o - 1);
          }
    }
    return fed_ >> channel & 1;
  }
  int Kit::feeder(int channel, int *more) const
  {
    int first = -1, n = 0;
    if (feeds(channel))
      for (int g = 0; g < Programs; g++)
        for (const Pad &p : s_.programs[g].pad)
          if (!p.empty() && ((int)p.v[Out] ? (int)p.v[Out] : s_.programs[g].out) == channel + 1)
          {
            if (first < 0) first = g;
            n++;
            break;
          }
    if (more) *more = std::max(0, n - 1);
    return first;
  }
  // I primi cinque canali hanno gia' ER-301 e ingressi
  int Kit::freeChannel(uint64_t also) const
  {
    uint64_t busy = taken | also | 31;
    for (int g = 0; g < Programs; g++)
      if (used(g))
      {
        if (s_.programs[g].out >= 1 && s_.programs[g].out <= ToMaster)
          busy |= 1ull << (s_.programs[g].out - 1);
        for (const Pad &p : s_.programs[g].pad)
          if (!p.empty() && p.v[Out] >= 1 && p.v[Out] <= ToMaster)
            busy |= 1ull << ((int)p.v[Out] - 1);
      }
    for (int c = 0; c < ToMaster; c++)
      if (!(busy >> c & 1))
        return c + 1;
    return 1 + ToMaster;                             // tutti occupati: al master
  }
  Play Kit::play(int program, int k) const
  {
    const Pad &p = pad(program, k);
    Play o;
    memset(&o, 0, sizeof o);
    const float *v = p.v;
    for (int l = 0; l < Layers; l++)
    {
      const Layer &y = p.layer[l];
      Part &q = o.part(l);
      if (!region(program, k, q.start, q.end, l))
        continue;
      q.data = sample(y.sample)->data.get(), q.beat = sample(y.sample)->beat;
      q.mine[0] = mix::Mixer::gain(y.v[LLevel]), q.mine[1] = y.v[LPan], q.mine[2] = y.v[LTune] + y.v[LFine] / 100;
      q.loop = (int)y.v[LLoop];
      q.loopAt = clampTo(y.loopAt, q.start, q.end - 1);
      q.velFrom = y.v[LVelFrom] / 127;
      if (q.loop == Forward && y.v[LFade] > 0)
      {
        q.fade = fadeOf(q.end, q.loopAt, y.v[LFade], 0);
        q.alike = likeness(*q.data, q.end - q.fade, q.loopAt - q.fade, q.fade);
      }
      if (q.loop)
        o.oneShot = true;                            // qui solo un segno: con un loop il pad va tenuto
    }
    const bool looped = o.oneShot;
    for (int i = 0; i < NParams; i++)
      put(o, i, v[i]);
    settle(o);
    o.oneShot = v[Mode] < 0.5f && !looped;
    if (keygroup(program))
    {
      o.low = (int)v[KeyLow], o.high = (int)v[KeyHigh], o.root = (int)v[KeyRoot];
      o.oneShot = false, o.mute = 0, o.voices = s_.programs[program].poly;
      const Program &g = s_.programs[program];
      o.glide = seconds(g.glide), o.glideWhen = g.glideWhen, o.glideSpeed = g.glideSpeed, o.glideSteps = g.glideSteps;
    }
    const int out = (int)v[Out] ? (int)v[Out] : s_.programs[program].out;
    o.bus = clampTo(out, 1, NOuts - 1) - 1;
    return o;
  }

  // ---------------------------------------------------------------- undo

  void Kit::begin(int key)
  {
    const double now = seq::Groove::now();
    if (together && key) key = 1;
    const bool same = key && key == undoKey_ && now - undoAt_ < 1.0 && !undo_.empty();
    undoKey_ = key;
    undoAt_ = now;
    redo_.clear();
    if (same)
      return;
    undo_.push_back(s_);
    if (undo_.size() > 24)
      undo_.erase(undo_.begin());
  }
  void Kit::changed() { dirty = true; version++; }
  void Kit::push(int program)
  {
    if (!s_.programs[program].out && used(program))
      prog(program).out = freeChannel();
    Play p[Pads];
    for (int i = 0; i < Pads; i++)
      p[i] = play(program, i);
    engine_.setProgram(program, p);
  }
  void Kit::pushAll() { for (int i = 0; i < Programs; i++) push(i); feed(); }
  bool Kit::undo()
  {
    if (undo_.empty())
      return false;
    redo_.push_back(s_);
    s_ = undo_.back();
    undo_.pop_back();
    undoKey_ = 0;
    pushAll();
    changed();
    return true;
  }
  bool Kit::redo()
  {
    if (redo_.empty())
      return false;
    undo_.push_back(s_);
    s_ = redo_.back();
    redo_.pop_back();
    undoKey_ = 0;
    pushAll();
    changed();
    return true;
  }

  // L'audio tolto dal progetto resta in memoria finche' una voce lo suona o un UNDO puo' riprenderlo
  void Kit::keep(const DataRef &d)
  {
    if (d && std::find(alive_.begin(), alive_.end(), d) == alive_.end())
      alive_.push_back(d);
  }
  void Kit::sweep()
  {
    for (size_t i = alive_.size(); i-- > 0;)
      if (alive_[i].use_count() == 1 && !engine_.busy(alive_[i].get()) && !(reader_ && reader_->busy(alive_[i].get())))
        alive_.erase(alive_.begin() + i);
    size_t all = 0;
    for (const DataRef &d : alive_)
      all += d->bytes();
    while (all > MaxMemory && !undo_.empty())        // memoria piena: si accorcia l'UNDO
    {
      undo_.erase(undo_.begin());
      redo_.clear();
      size_t left = 0;
      for (const DataRef &d : alive_)
        left += d.use_count() > 1 ? d->bytes() : 0;
      all = left;
    }
  }

  // ------------------------------------------------------------- pad e program

  void Kit::set(int program, int k, int what, float value, bool all)
  {
    value = clampTo(value, params[what].lo, params[what].hi);
    if (!all && pad(program, k).v[what] == value)
      return;
    if (what >= KeyLow && what <= KeyRoot)
      all = false;                                   // ogni zona ha i suoi tasti
    begin(1000 + what + 100 * k + 10000 * program);
    for (int i = all ? 0 : k; i < (all ? (int)Pads : k + 1); i++)
      prog(program).pad[i].v[what] = value;
    float *v = prog(program).pad[k].v;
    if (what == KeyLow || what == KeyHigh) prog(program).map = false;   // da qui i tasti li decide chi suona
    if (what == KeyRoot) remap(program);
    if (what == KeyLow) v[KeyHigh] = std::max(v[KeyHigh], value);
    if (what == KeyHigh) v[KeyLow] = std::min(v[KeyLow], value);
    push(program);
    changed();
  }
  void Kit::setLayer(int program, int k, int l, int what, float value, bool all)
  {
    value = clampTo(value, layerParams[what].lo, layerParams[what].hi);
    if (!all && layer(program, k, l).v[what] == value)
      return;
    begin(2000000 + what + 10 * l + 100 * k + 10000 * program);
    for (int i = all ? 0 : k; i < (all ? (int)Pads : k + 1); i++)
    {
      Layer &y = prog(program).pad[i].layer[l];
      if (what == LLoop && !y.v[LLoop] && value)
      {
        int a, b;
        if (region(program, i, a, b, l) && (y.loopAt < a || y.loopAt >= b))
          y.loopAt = a;                              // acceso la prima volta: tutta la parte
      }
      y.v[what] = value;
    }
    push(program);
    changed();
  }
  // Il primo che arriva in fondo ferma tutti: cosi' i rapporti restano quelli
  static float room(float by, float v, const ParamInfo &q) { return by > 0 ? std::min(by, q.hi - v) : std::max(by, q.lo - v); }
  void Kit::nudge(int program, int what, float by)
  {
    for (const Pad &q : s_.programs[program].pad)
      if (!q.empty()) by = room(by, q.v[what], params[what]);
    if (!by)
      return;
    begin(3000000 + what + 10000 * program);
    for (Pad &q : prog(program).pad)
      if (!q.empty()) q.v[what] = clampTo(q.v[what] + by, params[what].lo, params[what].hi);
    push(program);
    changed();
  }
  void Kit::nudgeLayer(int program, int l, int what, float by)
  {
    for (const Pad &q : s_.programs[program].pad)
      if (q.layer[l].sample) by = room(by, q.layer[l].v[what], layerParams[what]);
    if (!by)
      return;
    begin(4000000 + what + 10 * l + 10000 * program);
    for (Pad &q : prog(program).pad)
      if (q.layer[l].sample) q.layer[l].v[what] = clampTo(q.layer[l].v[what] + by, layerParams[what].lo, layerParams[what].hi);
    push(program);
    changed();
  }
  void Kit::setLoopAt(int program, int k, int l, int at)
  {
    int a, b;
    if (!region(program, k, a, b, l))
      return;
    begin(7 + 10 * l + 100 * k + 10000 * program);
    prog(program).pad[k].layer[l].loopAt = clampTo(at, a, b - 1);
    push(program);
    changed();
  }
  void Kit::setSampleLoop(int id, int kind, int at, float fade)
  {
    int a, b;
    if (!sampleRegion(id, a, b))
      return;
    begin(8 + 10 * id);
    s_.samples[id].loop = clampTo(kind, 0, 2);
    s_.samples[id].fade = clampTo(fade, 0.0f, 1.0f);
    s_.samples[id].loopAt = clampTo(at, a, b - 1);
    changed();
  }
  void Kit::setSample(int program, int k, int id, int l)
  {
    if (layer(program, k, l).sample == id)
      return;
    begin(1 + 10 * l + 100 * k + 10000 * program);
    const bool blank = pad(program, k).empty();
    Layer &p = prog(program).pad[k].layer[l];
    const Sample *s = sample(id);
    p.put(id, 0, s ? s->start : 0, s ? s->end : -1);
    if (s)
      p.v[LLoop] = s->loop, p.v[LFade] = s->fade, p.loopAt = s->loopAt;
    if (s && keygroup(program))
      adopt(program, k, l, blank);
    remap(program);
    push(program);
    changed();
  }
  void Kit::setSampleRegion(int id, int a, int b)
  {
    const Sample *s = sample(id);
    if (!s || !s->data)
      return;
    begin(6 + 10 * id);
    Sample &q = s_.samples[id];
    q.start = clampTo(a, 0, s->data->frames - 1);
    q.end = clampTo(b, q.start + 1, s->data->frames);
    changed();
  }
  // Un solo numero per sample: pad, layer e slice che lo usano cambiano altezza tutti insieme
  void Kit::lockTempo(int id, float beats, int from, int to)
  {
    const Sample *q = sample(id);
    if (!q || (beats > 0 && (!q->data || to <= from))) return;
    begin();
    Sample &s = s_.samples[id];
    s.beats = beats > 0 ? beats : 0;
    s.beat = beats > 0 ? (float)(60.0 * beats * q->data->rate / (to - from)) : 0;
    pushAll();
    changed();
  }
  void Kit::renameSample(int id, const std::string &n) { if (sample(id) && !n.empty()) { begin(); s_.samples[id].name = n; changed(); } }
  void Kit::removeSample(int id)
  {
    const Sample *s = sample(id);
    if (!s)
      return;
    begin();
    keep(s->data);
    for (Program &g : s_.programs)
      for (Pad &q : g.pad)
        for (Layer &p : q.layer)
          if (p.sample == id)
            p.put(0);
    for (int &x : s_.grain) if (x == id) x = 0;
    s_.samples.erase(id);
    pushAll();
    changed();
  }
  void Kit::setSlice(int program, int k, int n, int l)
  {
    const Sample *s = of(program, k, l);
    n = clampTo(n, 0, s ? (int)s->slices.size() : 0);
    if (n == layer(program, k, l).slice)
      return;
    begin(2 + 10 * l + 100 * k + 10000 * program);
    prog(program).pad[k].layer[l].slice = n;
    push(program);
    changed();
  }
  void Kit::setRegion(int program, int k, int a, int b, int l)
  {
    const Layer &p = layer(program, k, l);
    const Sample *s = of(program, k, l);
    if (!s || !s->data)
      return;
    if (p.slice > 0 && p.slice <= (int)s->slices.size())
    {
      setSliceRange(p.sample, p.slice, a, b, false);
      return;
    }
    begin(3 + 10 * l + 100 * k + 10000 * program);
    Layer &q = prog(program).pad[k].layer[l];
    q.start = clampTo(a, 0, s->data->frames - 1);
    q.end = clampTo(b, q.start + 1, s->data->frames);
    push(program);
    changed();
  }
  void Kit::setPad(int program, int k, const Pad &p) { begin(); prog(program).pad[k] = p; for (Layer &l : prog(program).pad[k].layer) if (!sample(l.sample)) l.put(0); remap(program); push(program); changed(); }
  void Kit::clearPad(int program, int k) { setPad(program, k, Pad()); }
  void Kit::copyPad(int program, int from, int to) { setPad(program, to, pad(program, from)); }
  void Kit::setOut(int program, int out)
  {
    out = clampTo(out, 1, NOuts - 1);
    if (out == s_.programs[program].out)
      return;
    begin(4 + 10000 * program);
    prog(program).out = out;
    push(program);
    changed();
  }
  void Kit::setGlide(int program, float time, int when, bool speed, bool steps)
  {
    time = clampTo(time, 0.0f, 1.0f), when = clampTo(when, 0, 2);
    const Program &p = s_.programs[program];
    if (time == p.glide && when == p.glideWhen && speed == p.glideSpeed && steps == p.glideSteps)
      return;
    begin(6 + 10000 * program);
    Program &q = prog(program);
    q.glide = time, q.glideWhen = when, q.glideSpeed = speed, q.glideSteps = steps;
    push(program);
    changed();
  }
  void Kit::setPoly(int program, int n)
  {
    n = clampTo(n, 0, 32);
    if (n == s_.programs[program].poly)
      return;
    begin(5 + 10000 * program);
    prog(program).poly = n;
    push(program);
    changed();
  }

  // ------------------------------------------------------------------ zone

  int noteIn(const std::string &n)
  {
    static const int step[] = {9, 11, 0, 2, 4, 5, 7};
    auto word = [&](size_t i) { return i < n.size() && isalnum((unsigned char)n[i]); };
    int found = -1;
    for (size_t i = 0; i < n.size(); i++)
    {
      const char c = n[i] & ~32;
      if (c < 'A' || c > 'G' || (i && word(i - 1)))
        continue;
      size_t k = i + 1;
      int note = step[c - 'A'];
      if (k < n.size() && (n[k] == '#' || n[k] == 's')) note++, k++;
      else if (k < n.size() && n[k] == 'b') note--, k++;
      const bool minus = k + 1 < n.size() && n[k] == '-' && (n[k + 1] == '1' || n[k + 1] == '2');
      if (minus) k++;
      if (k >= n.size() || n[k] < '0' || n[k] > '9')
        continue;
      const int octave = minus ? '0' - n[k] : n[k] - '0';
      k++;
      if (word(k) && n[k] != 'v' && n[k] != 'V')     // "C3v2": nota e strato di velocity
        continue;
      note += (octave + 1) * 12;
      if (note >= 0 && note < 128)
        found = note;
    }
    return found;
  }

  // Nota e loop scritti nel file. Nel nome l'ottava puo' seguire un altro uso (C3 = 60): se la nota e' la stessa vale il file
  void Kit::adopt(int program, int zone, int l, bool root)
  {
    Pad &p = prog(program).pad[zone];
    Layer &y = p.layer[l];
    const Sample *s = sample(y.sample);
    if (!s)
      return;
    if (root)
    {
      int note = noteIn(s->name);
      const int told = s->data ? s->data->root : -1;
      if (told >= 0 && (note < 0 || (told - note) % 12 == 0))
        note = told;
      p.v[KeyRoot] = note < 0 ? 60 : note;
    }
    if (!s->data)
    {
      fresh_.insert(y.sample);
      if (root) rootless_.insert(program * Pads + zone);
      return;
    }
    if (s->data->loopTo > 0 && !y.slice && !y.v[LLoop] && s->start == 0 && s->end < 0)
      y.v[LLoop] = s->data->loopKind, y.start = 0, y.end = s->data->loopTo, y.loopAt = s->data->loopFrom;
  }
  // Una nota di AUTOSAMPLE in una zona
  void Kit::lay(int program, int zone, const std::string &name, const AutoPlan &plan, const AutoTake &t)
  {
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    Pad &p = prog(program).pad[zone];
    Sample n;
    std::string id = name + " " + names[t.note % 12] + std::to_string(t.note / 12 - 1);
    if (plan.velocities > 1) id += " v" + std::to_string(t.layer + 1);
    bool taken = false;
    for (auto &i : s_.samples) taken |= i.second.name == id;
    n.name = taken ? freeName(id) : id;
    n.data = t.data, n.edited = true;
    keep(t.data);
    const int k = s_.next++;
    s_.samples[k] = n;
    Layer &y = p.layer[t.layer];
    y.put(k), y.v[LLevel] = params[Level].def;
    if (t.loopAt >= 0)
    {
      y.end = t.loopEnd, y.loopAt = t.loopAt, y.v[LLoop] = Forward;
      y.v[LFade] = clampTo(t.fade / std::max(1.0f, (t.loopEnd - t.loopAt) * 0.95f), 0.0f, 1.0f);
    }
  }
  // Ogni layer comincia dove finisce quello prima; il piu' piano che c'e' prende anche tutto cio' che sta sotto
  static void layers(Pad &p, const AutoPlan &plan)
  {
    bool first = true;
    for (int l = 0; l < Layers; l++)
      if (p.layer[l].sample) p.layer[l].v[LVelFrom] = first || !l ? 0 : (float)(plan.velocity(l - 1) + 1), first = false;
  }
  int Kit::build(const std::string &name, const AutoPlan &plan, const std::vector<AutoTake> &takes)
  {
    const int to = freeProgram(true);
    if (to < 0) { error = "ALL THE KEYGROUPS ARE IN USE"; return -1; }
    begin();
    Program &g = prog(to);
    const std::string was = g.name;
    g = empty().programs[to];
    g.name = name.empty() ? was : name, g.map = true;
    // Il rilascio: quello sentito, in mezzo fra tutte le note
    std::vector<float> r;
    for (const AutoTake &t : takes) if (t.data) r.push_back(t.release);
    std::sort(r.begin(), r.end());
    const float release = r.empty() ? 0.2f : r[r.size() / 2];
    std::map<int, int> zone;
    for (const AutoTake &t : takes)
    {
      if (!t.data || t.layer < 0 || t.layer >= Layers) continue;
      if (!zone.count(t.note))
      {
        const int k = (int)zone.size();
        if (k >= Pads) break;
        zone[t.note] = k;
        Pad &p = g.pad[k];
        p.v[KeyRoot] = t.note, p.v[Release] = clampTo(cbrtf(release / 10), 0.0f, 1.0f), p.v[LayerPick] = ByVelocity;
        if (plan.velocities > 1) p.v[Velocity] = 0;   // piano e forte li ha gia' fatti lo strumento
      }
      lay(to, zone[t.note], g.name, plan, t);
    }
    for (auto &z : zone) layers(g.pad[z.second], plan);
    remap(to);
    push(to);
    changed();
    return to;
  }
  bool Kit::replace(int program, const std::string &name, const AutoPlan &plan, const AutoTake &t)
  {
    if (!keygroup(program) || !t.data) return false;
    int at = -1, free = -1;
    for (int k = 0; k < Pads; k++)
      if (pad(program, k).empty()) { if (free < 0) free = k; }
      else if (at < 0 && (int)pad(program, k).v[KeyRoot] == t.note) at = k;
    if (at < 0 && free < 0) return false;
    begin();
    if (at < 0)                                      // prima era muta: una zona nuova, col suono delle altre
    {
      at = free;
      Pad p;
      for (int k = 0; k < Pads; k++) if (!pad(program, k).empty()) { p = pad(program, k); break; }
      for (Layer &l : p.layer) l = Layer();
      p.v[KeyRoot] = t.note;
      prog(program).pad[at] = p;
    }
    const int old = layer(program, at, t.layer).sample;
    prog(program).pad[at].layer[t.layer].put(0);
    if (old && !padsWith(old) && !foggsWith(old)) { keep(s_.samples[old].data); s_.samples.erase(old); }
    lay(program, at, name, plan, t);
    layers(prog(program).pad[at], plan);
    remap(program);
    push(program);
    changed();
    return true;
  }
  int Kit::addZone(int program, int like)
  {
    for (int i = 0; i < Pads; i++)
      if (pad(program, i).empty())
      {
        begin();
        Pad p = like >= 0 ? pad(program, like) : Pad();
        for (Layer &l : p.layer)
          l = Layer();
        p.v[KeyLow] = 0, p.v[KeyHigh] = 127, p.v[KeyRoot] = 60;
        prog(program).pad[i] = p;
        push(program);
        changed();
        return i;
      }
    return -1;
  }
  static void spread(Program &g)
  {
    std::vector<int> z, roots;
    for (int i = 0; i < Pads; i++)
      if (!g.pad[i].empty())
        z.push_back(i), roots.push_back((int)g.pad[i].v[KeyRoot]);
    std::sort(roots.begin(), roots.end());
    roots.erase(std::unique(roots.begin(), roots.end()), roots.end());
    for (int i : z)
    {
      const int n = (int)(std::lower_bound(roots.begin(), roots.end(), (int)g.pad[i].v[KeyRoot]) - roots.begin());
      // Tra due note originali: meta' ciascuna; quella in mezzo si abbassa, che suona meglio di alzarla
      g.pad[i].v[KeyLow] = n ? (roots[n - 1] + roots[n] - 1) / 2 + 1 : 0;
      g.pad[i].v[KeyHigh] = n + 1 < (int)roots.size() ? (roots[n] + roots[n + 1] - 1) / 2 : 127;
    }
  }
  void Kit::remap(int program) { if (keygroup(program) && prog(program).map) spread(prog(program)); }
  void Kit::setMap(int program, bool on) { begin(); prog(program).map = on; remap(program); push(program); changed(); }
  void Kit::shiftRoots(int program, int by)
  {
    for (const Pad &p : s_.programs[program].pad)
      if (!p.empty() && (p.v[KeyRoot] + by < 0 || p.v[KeyRoot] + by > 127))
        return;
    begin();
    for (Pad &p : prog(program).pad)
      if (!p.empty())
        for (int k : {KeyLow, KeyHigh, KeyRoot})
          if (k == KeyRoot || (p.v[k] != 0 && p.v[k] != 127))
            p.v[k] = clampTo(p.v[k] + by, 0.0f, 127.0f);
    push(program);
    changed();
  }

  int Kit::rename(int program, const std::string &n)
  {
    if (n.empty()) return 0;
    begin();
    const std::string old = prog(program).name + " ";
    int moved = 0;
    if (keygroup(program) && n + " " != old)
    {
      std::set<int> mine;
      for (const Pad &p : prog(program).pad) for (const Layer &l : p.layer) if (l.sample) mine.insert(l.sample);
      for (int id : mine)
      {
        Sample &q = s_.samples[id];
        bool others = foggsWith(id) > 0;             // chi serve anche altrove tiene il suo nome
        for (int g = 0; g < Programs && !others; g++) if (g != program) for (const Pad &p : s_.programs[g].pad) others |= p.uses(id);
        if (!others && !q.name.compare(0, old.size(), old) && noteIn(q.name) >= 0) q.name = n + q.name.substr(old.size() - 1), moved++;
      }
    }
    prog(program).name = n;
    changed();
    return moved;
  }
  bool Kit::named(const std::string &n) const
  {
    for (int g = Drums; g < Programs; g++) if (s_.programs[g].name == n && used(g)) return true;
    for (auto &i : s_.samples)                       // "Moog C3", ma non "Moog Bass C3" ne' "Moog 2 C3"
      if (i.second.name.size() > n.size() + 1 && !i.second.name.compare(0, n.size() + 1, n + " "))
      {
        const char *c = i.second.name.c_str() + n.size() + 1;
        if (*c < 'A' || *c > 'G') continue;
        if (*++c == '#') c++;
        if (*c == '-') c++;
        if (*c >= '0' && *c <= '9') return true;
      }
    return false;
  }
  void Kit::clearProgram(int program)
  {
    begin();
    prog(program) = empty().programs[program];
    push(program);
    changed();
  }

  // ------------------------------------------------------------------- slice

  // Le slice cambiano: i pad che ne suonavano una oltre "keep" diventano normali, con la stessa parte di audio
  void Kit::bake(int id, const std::vector<Slice> &old, int keep)
  {
    for (Program &g : s_.programs)
      for (Pad &q : g.pad)
        for (Layer &p : q.layer)
          if (p.sample == id && p.slice > keep)
          {
            if (p.slice <= (int)old.size())
              p.start = old[p.slice - 1].start, p.end = old[p.slice - 1].end;
            p.slice = 0;
          }
  }
  void Kit::setMarks(int id, const std::vector<int> &starts, int end)
  {
    Sample &s = s_.samples[id];
    std::vector<Slice> n;
    for (size_t i = 0; i < starts.size() && n.size() < MaxSlices; i++)
    {
      const int b = i + 1 < starts.size() ? starts[i + 1] : end;
      if (b > starts[i])
        n.push_back({starts[i], b});
    }
    begin();
    bake(id, s.slices, (int)n.size());
    s.slices.swap(n);
    pushAll();
    changed();
  }
  int Kit::chopEqual(int id, int from, int to, int parts)
  {
    const Sample *s = sample(id);
    if (!s || !s->data)
      return 0;
    from = clampTo(from, 0, s->data->frames - 1), to = clampTo(to, from + 1, s->data->frames);
    parts = clampTo(parts, 1, std::min((int)MaxSlices, to - from));
    std::vector<int> m;
    for (int i = 0; i < parts; i++)
      m.push_back(from + (int)((int64_t)(to - from) * i / parts));
    setMarks(id, m, to);
    return parts;
  }
  int Kit::chopHits(int id, int from, int to, float sense)
  {
    const Sample *s = sample(id);
    if (!s || !s->data)
      return 0;
    const Data &d = *s->data;
    from = clampTo(from, 0, d.frames - 1), to = clampTo(to, from + 1, d.frames);
    // Energia (delle parti acute e di tutto il segnale) in finestre di 3 ms: un colpo e' una salita netta sul passato recente
    const int W = std::max(16, d.rate * 3 / 1000), n = (to - from) / W;
    std::vector<float> e(n);
    float before = 0, top = 1e-9f;
    for (int i = 0; i < n; i++)
    {
      float a = 0, b = 0;
      for (int k = 0; k < W; k++)
      {
        const float x = d.sum(from + i * W + k), h = x - before;
        before = x;
        a += x * x;
        b += h * h;
      }
      e[i] = a / W + 4 * b / W;
      top = std::max(top, e[i]);
    }
    for (float &x : e)
      x = logf(x / top + 1e-5f);
    std::vector<float> rise(n);
    for (int i = 0; i < n; i++)
    {
      float past = 0;
      int c = 0;
      for (int k = std::max(0, i - 8); k < i; k++)
        past += e[k], c++;
      rise[i] = c ? e[i] - past / c : 0;
    }
    const float need = 3.2f - 2.7f * clampTo(sense, 0.0f, 1.0f);
    const int gap = std::max(1, d.rate * 50 / 1000 / W);
    std::vector<int> m(1, from);
    for (int i = 1; i < n; i++)
    {
      if (rise[i] < need)
        continue;
      bool best = true;
      for (int k = std::max(0, i - gap / 2); k <= std::min(n - 1, i + gap / 2) && best; k++)
        best = rise[k] < rise[i] || k == i || (rise[k] == rise[i] && k > i);
      if (!best)
        continue;
      // Il taglio va appena prima che il suono cominci a salire
      float peak = 0;
      for (int k = 0; k < 2 * W && from + i * W + k < to; k++)
        peak = std::max(peak, fabsf(d.sum(from + i * W + k)));
      int at = from + i * W;
      const int low = std::max(m.back(), at - W);
      for (int k = at - W < low ? low : at - W; k < at + 2 * W && k < to; k++)
        if (fabsf(d.sum(k)) > peak * 0.12f) { at = k; break; }
      at = std::max(low, at - d.rate / 2000);
      if (at - m.back() < gap * W)
      {
        if (m.size() == 1 && at - from < gap * W)    // il primo colpo subito dopo l'inizio non fa una slice da solo
          continue;
        continue;
      }
      m.push_back(at);
      if (m.size() >= MaxSlices)
        break;
    }
    setMarks(id, m, to);
    return (int)m.size();
  }
  int Kit::mark(int id, int at)
  {
    const Sample *q = sample(id);
    if (!q || !q->data || at < 0 || at >= q->data->frames)
      return 0;
    if (q->slices.size() >= MaxSlices)
      return 0;
    std::vector<Slice> v = q->slices;
    size_t i = 0;
    if (v.empty())
      v.push_back({0, q->data->frames});
    for (; i < v.size(); i++)
      if (at > v[i].start && at < v[i].end)
        break;
    if (i == v.size())
      return 0;
    begin();
    Sample &s = s_.samples[id];
    const Slice rest = {at, v[i].end};
    v[i].end = at;
    v.insert(v.begin() + i + 1, rest);
    for (Program &g : s_.programs)
      for (Pad &q : g.pad)
        for (Layer &p : q.layer)
          if (p.sample == id && p.slice > (int)i + 1)
            p.slice++;
    s.slices.swap(v);
    pushAll();
    changed();
    return (int)i + 2;
  }
  void Kit::setSliceRange(int id, int n, int a, int b, bool linked)
  {
    const Sample *q = sample(id);
    if (!q || !q->data || n < 1 || n > (int)q->slices.size())
      return;
    begin(5 + 10 * n + 100000 * id);
    std::vector<Slice> &v = s_.samples[id].slices;
    const Slice old = v[n - 1];
    int lo = 0, hi = q->data->frames;
    if (linked && n > 1 && v[n - 2].end == old.start) lo = v[n - 2].start + 1;
    if (linked && n < (int)v.size() && v[n].start == old.end) hi = v[n].end - 1;
    a = clampTo(a, lo, q->data->frames - 1);
    b = clampTo(b, a + 1, std::max(a + 1, hi));
    if (linked && n > 1 && v[n - 2].end == old.start) v[n - 2].end = a;
    if (linked && n < (int)v.size() && v[n].start == old.end) v[n].start = b;
    v[n - 1].start = a, v[n - 1].end = b;
    pushAll();
    changed();
  }
  void Kit::removeSlice(int id, int n)
  {
    const Sample *q = sample(id);
    if (!q || n < 1 || n > (int)q->slices.size())
      return;
    begin();
    std::vector<Slice> &v = s_.samples[id].slices;
    const Slice old = v[n - 1];
    for (Program &g : s_.programs)
      for (Pad &q : g.pad)
        for (Layer &p : q.layer)
          if (p.sample == id && p.slice == n) p.slice = 0, p.start = old.start, p.end = old.end;
          else if (p.sample == id && p.slice > n) p.slice--;
    if (n > 1 && v[n - 2].end == old.start) v[n - 2].end = old.end;
    else if (n == 1 && v.size() > 1 && v[1].start == old.end) v[1].start = old.start;
    v.erase(v.begin() + n - 1);
    if (v.size() == 1 && v[0].start == 0 && v[0].end == q->data->frames)
      bake(id, std::vector<Slice>(v), 0), s_.samples[id].slices.clear();
    pushAll();
    changed();
  }
  void Kit::clearSlices(int id)
  {
    if (!sample(id) || sample(id)->slices.empty())
      return;
    begin();
    Sample &s = s_.samples[id];
    bake(id, s.slices, 0);
    s.slices.clear();
    pushAll();
    changed();
  }
  int Kit::assign(int program, int k, int id)
  {
    const Sample *s = sample(id);
    const int n = s ? std::min((int)s->slices.size(), (int)Pads - k) : 0;
    if (n < 1)
      return 0;
    begin();
    for (int i = 0; i < n; i++)
    {
      Pad &p = prog(program).pad[k + i];
      if (p.layer[0].sample != id || p.count() > 1)
        p = Pad();
      p.layer[0].put(id, i + 1);
    }
    push(program);
    changed();
    return n;
  }
  int Kit::snap(int id, int at, int dir) const
  {
    const Sample *s = sample(id);
    if (!s || !s->data)
      return at;
    const Data &d = *s->data;
    auto zero = [&](int k) { return k > 0 && k < d.frames && ((d.sum(k - 1) < 0) != (d.sum(k) < 0) || d.sum(k) == 0); };
    if (at <= 0 || at >= d.frames)
      return clampTo(at, 0, d.frames);
    for (int i = 0; i < 4096; i++)
    {
      if (dir >= 0 && zero(at + i)) return at + i;
      if (dir <= 0 && zero(at - i)) return at - i;
    }
    return at;
  }

  // ---------------------------------------------------------- modifiche audio

  bool Kit::edit(int id, int what, int from, int to, std::string &why, int program, int k, int *made, int l)
  {
    if (made)
      *made = 0;
    const Sample *q = sample(id);
    if (!q || !q->data) { why = "NO SAMPLE HERE"; return false; }
    const DataRef src = q->data;
    const Data &d = *src;
    int a = 0, b = d.frames;
    std::shared_ptr<Data> n;
    try
    {
      if (what == Crop)
      {
        a = clampTo(from, 0, d.frames - 1), b = clampTo(to, a + 1, d.frames);
        if (!a && b == d.frames) { why = "START AND END ARE ALREADY AT THE EDGES"; return false; }
        n.reset(new Data(d.channels, d.rate, b - a));
        std::copy(d.at(a), d.at(b), n->at(0));
      }
      else if (what == Normalize)
      {
        float top = 0;
        for (const float *p = d.at(0), *e = d.at(d.frames); p < e; p++)
          top = std::max(top, fabsf(*p));
        if (top < 1e-6f) { why = "THE SAMPLE IS SILENT"; return false; }
        if (top > 0.9995f && top < 1.0005f) { why = "ALREADY AT FULL LEVEL"; return false; }
        n.reset(new Data(d.channels, d.rate, d.frames));
        const float g = 1 / top;
        const float *p = d.at(0);
        float *o = n->at(0);
        for (int i = 0; i < d.frames * d.channels; i++)
          o[i] = p[i] * g;
      }
      else if (what == Flip)
      {
        n.reset(new Data(d.channels, d.rate, d.frames));
        for (int i = 0; i < d.frames; i++)
          std::copy(d.at(i), d.at(i) + d.channels, n->at(d.frames - 1 - i));
      }
      else
      {
        if (d.channels < 2) { why = "IT IS ALREADY MONO"; return false; }
        n.reset(new Data(1, d.rate, d.frames));
        for (int i = 0; i < d.frames; i++)
          *n->at(i) = what == MonoSum ? d.sum(i) : d.at(i)[what == MonoRight];
      }
    }
    catch (const std::bad_alloc &) { why = "NOT ENOUGH MEMORY"; return false; }
    n->measure();
    begin();
    keep(src);
    keep(n);
    if (what == Crop && (program >= 0 || made))
    {
      bool others = foggsWith(id) > 0;
      for (int g = 0; g < Programs; g++)
        for (int i = 0; i < Pads; i++)
          for (int y = 0; y < Layers; y++)
            others |= layer(g, i, y).sample == id && (g != program || i != k || y != l);
      if (others)
      {
        const int to = s_.next++;
        Sample c;
        c.name = freeName(q->name);
        c.data = n;
        c.edited = true;
        c.beat = q->beat, c.beats = q->beats;
        s_.samples[to] = c;
        if (made)
          *made = to;
        if (program >= 0)
        {
          prog(program).pad[k].layer[l].put(to);
          push(program);
        }
        changed();
        return true;
      }
    }
    Sample &s = s_.samples[id];
    s.data = n;
    s.edited = true;
    s.file.clear();
    const int size = n->frames;
    if (what == Crop || what == Flip)
    {
      auto move = [&](int &x, int &y) {
        if (what == Flip) { int t = x; x = size - y; y = size - t; return; }
        x = clampTo(x - a, 0, size), y = clampTo(y - a, 0, size);
        if (y <= x) x = 0, y = 0;                    // tutta fuori dal ritaglio
      };
      int e = s.end < 0 ? d.frames : s.end;
      move(s.start, e);
      s.loopAt = what == Flip ? 0 : clampTo(s.loopAt - a, 0, size - 1);
      s.end = !e || (!s.start && e == size) ? -1 : e;
      std::vector<Slice> v;
      std::vector<int> where(s.slices.size() + 1, 0);
      for (size_t i = 0; i < s.slices.size(); i++)
      {
        Slice t = s.slices[i];
        move(t.start, t.end);
        if (t.end > t.start) v.push_back(t), where[i + 1] = (int)v.size();
      }
      for (Program &g : s_.programs)
        for (Pad &q : g.pad)
          for (Layer &p : q.layer)
            if (p.sample == id)
            {
              if (p.slice > 0) p.slice = p.slice < (int)where.size() ? where[p.slice] : 0;
              int y = p.end < 0 ? d.frames : p.end;
              move(p.start, y);
              p.end = !y || (!p.start && y == size) ? -1 : y;
              p.loopAt = what == Flip ? 0 : clampTo(p.loopAt - a, 0, size - 1);
            }
      if (what == Flip)
      {
        std::reverse(v.begin(), v.end());
        for (Program &g : s_.programs) for (Pad &q : g.pad) for (Layer &p : q.layer) if (p.sample == id && p.slice) p.slice = (int)v.size() + 1 - p.slice;
      }
      s.slices.swap(v);
    }
    pushAll();
    changed();
    return true;
  }
  int Kit::duplicate(int id)
  {
    const Sample *q = sample(id);
    if (!q || !q->data)
      return 0;
    begin();
    Sample n = *q;
    n.name = freeName(q->name);
    const int to = s_.next++;
    s_.samples[to] = n;
    changed();
    return to;
  }
  std::string Kit::freeName(std::string stem) const
  {
    size_t k = stem.rfind('-');
    if (k != std::string::npos && k + 1 < stem.size() && stem.find_first_not_of("0123456789", k + 1) == std::string::npos && stem.size() - k < 4)
      stem.erase(k);
    std::set<std::string> names;
    for (auto &i : s_.samples)
      names.insert(i.second.name);
    for (int i = 2;; i++)
    {
      const std::string n = stem + "-" + std::to_string(i);
      if (!names.count(n))
        return n;
    }
  }
  size_t Kit::freeMemory() const
  {
    size_t all = 0;
    for (const DataRef &d : alive_)
      all += d->bytes();
    return all < MaxMemory ? MaxMemory - all : 0;
  }
  int Kit::record(const std::string &name, const DataRef &d, int program, int k)
  {
    begin();
    keep(d);
    Sample n;
    std::set<std::string> names;
    for (auto &i : s_.samples)
      names.insert(i.second.name);
    char b[16];
    for (int i = 1; n.name.empty() || names.count(n.name); i++)
      snprintf(b, sizeof b, " %02d", i), n.name = name + b;
    n.data = d;
    n.edited = true;                                 // si scrive nel progetto, come le copie modificate
    const int id = s_.next++;
    s_.samples[id] = n;
    if (program >= 0 && k >= 0)
    {
      prog(program).pad[k].layer[0].put(id);
      push(program);
    }
    changed();
    return id;
  }
  void Kit::parts(const std::vector<std::pair<std::string, DataRef>> &v, int loop, int loopAt, float beat, int program)
  {
    begin();
    int k = 0;
    for (auto &i : v)
    {
      keep(i.second);
      Sample n;
      std::set<std::string> names;
      for (auto &q : s_.samples) names.insert(q.second.name);
      n.name = i.first;
      for (int j = 2; names.count(n.name); j++) n.name = i.first + " " + std::to_string(j);
      n.data = i.second, n.edited = true;
      n.loop = clampTo(loop, 0, 2), n.loopAt = clampTo(loopAt, 0, i.second->frames - 1);
      n.beat = beat, n.beats = beat > 0 ? (float)(beat * i.second->frames / i.second->rate / 60) : 0;
      const int id = s_.next++;
      s_.samples[id] = n;
      if (program < 0) continue;
      Layer &l = prog(program).pad[k++].layer[0];
      l.put(id), l.v[LLoop] = n.loop, l.loopAt = n.loopAt;
    }
    if (program >= 0) push(program);
    changed();
  }
  int Kit::removeUnused()
  {
    std::set<int> used;
    for (Program &g : s_.programs)
      for (Pad &p : g.pad)
        for (Layer &l : p.layer)
          used.insert(l.sample);
    for (int x : s_.grain) used.insert(x);
    int n = 0;
    for (auto &i : s_.samples)
      n += !used.count(i.first);
    if (!n)
      return 0;
    begin();
    for (auto i = s_.samples.begin(); i != s_.samples.end();)
      if (used.count(i->first)) ++i;
      else keep(i->second.data), s_.samples.erase(i++);
    changed();
    return n;
  }

  // -------------------------------------------------------------------- file

  static std::string nameOf(const std::string &path)
  {
    std::string n = path.substr(path.rfind('/') + 1);
    size_t k = n.rfind('.');
    return k ? n.substr(0, k) : n;
  }
  int Kit::add(const std::string &path)
  {
    begin();
    const int id = addQuiet(path);
    changed();
    return id;
  }
  int Kit::fill(int program, int k, const std::vector<std::string> &paths, int l)
  {
    const int n = std::min((int)paths.size(), (int)Pads - k);
    if (n < 1)
      return 0;
    begin();
    for (int i = 0; i < n; i++)
    {
      const int id = addQuiet(paths[i]);
      const bool blank = pad(program, k + i).empty();
      prog(program).pad[k + i].layer[l].put(id);
      if (keygroup(program))
        adopt(program, k + i, l, blank), remap(program);
    }
    push(program);
    changed();
    return n;
  }
  int Kit::fillZones(int program, int from, const std::vector<std::string> &paths)
  {
    begin();
    const Pad like = pad(program, from);
    int n = 0;
    for (const std::string &path : paths)
    {
      int k = n ? 0 : from;
      if (n)
        while (k < Pads && !pad(program, k).empty())
          k++;
      if (k >= Pads)
        break;
      Pad &p = prog(program).pad[k];
      p = like;
      for (Layer &l : p.layer)
        l = Layer();
      p.layer[0].put(addQuiet(path));
      adopt(program, k, 0, true);
      n++;
    }
    prog(program).map = true;
    remap(program);
    push(program);
    changed();
    return n;
  }
  static void listen(Play &o, const Data &d, int a, int b)
  {
    memset(&o, 0, sizeof o);
    o.data = &d;
    o.start = clampTo(a, 0, d.frames - 1), o.end = clampTo(b, o.start + 1, d.frames);
    o.level = 1, o.decay = 1, o.sustain = 1, o.oneShot = true, o.mute = 1, o.voices = 1, o.bus = ToMaster;
  }
  void Kit::pushChop(int id, int a, int b)
  {
    Play p[Pads];
    memset(p, 0, sizeof p);
    const Sample *s = sample(id);
    if (s && s->data)
      for (int i = 0; i < Pads; i++)
        if (s->slices.empty())
          listen(p[i], *s->data, a, b);
        else if (i < (int)s->slices.size())
          listen(p[i], *s->data, s->slices[i].start, s->slices[i].end);
    for (Play &q : p) q.beat = s ? s->beat : 0;
    engine_.setProgram(ChopProgram, p);
    engine_.follow(ChopProgram);
  }
  void Kit::pushTrim(int id, int a, int b, int loop, int loopAt, float fade)
  {
    Play p[Pads];
    memset(p, 0, sizeof p);
    const Sample *s = sample(id);
    if (s && s->data)
    {
      const Data &d = *s->data;
      for (int i = 0; i < Pads; i++)
        switch (i % 16)
        {
        case BeforeStart: if (a > 0) listen(p[i], d, std::max(0, a - 2 * d.rate), a); break;   // gli ultimi 2 secondi
        case AfterEnd: if (b < d.frames) listen(p[i], d, b, d.frames); break;
        case IntoEnd: listen(p[i], d, std::max(a, b - d.rate / 2), b); break;                  // l'ultimo mezzo secondo
        case Everything: listen(p[i], d, 0, d.frames); break;
        default:
          listen(p[i], d, a, b);
          if (i % 16 == Looped)                      // com'e' impostato; se il loop e' spento gira tutta la parte
            p[i].loop = loop ? loop : (int)Forward, p[i].loopAt = loop ? clampTo(loopAt, a, b - 1) : a;
          if (i % 16 == Looped && loop == Forward && fade > 0)
          {
            p[i].fade = fadeOf(b, p[i].loopAt, fade, 0);
            p[i].alike = likeness(d, b - p[i].fade, p[i].loopAt - p[i].fade, p[i].fade);
          }
          p[i].reverse = i % 16 == Backwards;
        }
      for (Play &q : p) q.beat = s->beat;
    }
    engine_.setProgram(ChopProgram, p);
    engine_.follow(ChopProgram);
  }
  int Kit::addQuiet(const std::string &path)
  {
    for (auto &i : s_.samples)
      if (i.second.file == path && !i.second.edited)
      {
        if (i.second.missing)
        {
          i.second.missing = false;
          Job j(JLoad, path, "", i.first, false, false, nullptr);
          post(j);
        }
        return i.first;
      }
    const int id = s_.next++;
    Sample s;
    s.name = nameOf(path);
    s.file = path;
    s_.samples[id] = s;
    uncut_.insert(id);
    Job j(JLoad, path, "", id, false, false, nullptr);
    post(j);
    return id;
  }
  void Kit::audition(const std::string &path)
  {
    engine_.stopPreview();
    listen_ = path;
    Job j(JLoad, path, "", 0, false, true, nullptr);
    post(j);
  }
  void Kit::stopAudition() { listen_.clear(); engine_.stopPreview(); }

  void Kit::post(const Job &j)
  {
    if (j.kind == JSave) saving_++; else pending_++;
    pthread_mutex_lock(&mutex_);
    if (j.listen)                                    // scorrendo l'elenco conta solo l'ultimo ascolto
      for (size_t i = jobs_.size(); i-- > 0;)
        if (jobs_[i].listen) jobs_.erase(jobs_.begin() + i), pending_--;
    j.listen ? jobs_.push_front(j) : jobs_.push_back(j);
    pthread_cond_signal(&wake_);
    pthread_mutex_unlock(&mutex_);
  }
  void *Kit::run(void *k) { ((Kit *)k)->work(); return 0; }
  void Kit::work()
  {
    pthread_mutex_lock(&mutex_);
    while (true)
    {
      while (jobs_.empty() && !stop_)
        pthread_cond_wait(&wake_, &mutex_);
      if (jobs_.empty())
        break;
      Job j = jobs_.front();
      jobs_.pop_front();
      working_ = true;
      pthread_mutex_unlock(&mutex_);
      Done d;
      d.kind = j.kind, d.id = j.listen ? 0 : j.id, d.path = j.path, d.ok = true;
      if (j.kind == JLoad)
      {
        d.data = readAudio(j.path, d.error), d.ok = d.data != nullptr;
        if (d.ok && !j.listen)
          for (const Cut &c : cutsIn(j.path))
            if (c.start < d.data->frames)
              d.cuts.push_back({c.start, std::min(c.end, d.data->frames)});
      }
      else
        d.detached = j.detached, saveJob(j, d);
      j.state.reset();
      pthread_mutex_lock(&mutex_);
      done_.push_back(d);
      working_ = false;
      pthread_cond_broadcast(&idle_);
    }
    pthread_mutex_unlock(&mutex_);
  }
  void Kit::wait()
  {
    pthread_mutex_lock(&mutex_);
    while (!jobs_.empty() || working_)
      pthread_cond_wait(&idle_, &mutex_);
    pthread_mutex_unlock(&mutex_);
    poll();
  }

  bool Kit::poll()
  {
    bool any = false;
    while (true)
    {
      pthread_mutex_lock(&mutex_);
      if (done_.empty()) { pthread_mutex_unlock(&mutex_); break; }
      Done d = done_.front();
      done_.pop_front();
      pthread_mutex_unlock(&mutex_);
      any = true;
      if (d.kind == JSave)
      {
        saving_--;
        if (!d.ok)
          error = d.error;
        if (d.detached)                              // il progetto continua a usare i suoi file
        {
          if (d.ok)
          {
            const std::string dir = d.path.substr(0, d.path.rfind('/'));
            note = "PROGRAM SAVED: " + dir.substr(dir.rfind('/') + 1);
          }
          continue;
        }
        saveFailed = !d.ok;
        if (!d.ok || !d.files.empty())
          dirty = true;                              // il file di lavoro deve conoscere i nuovi percorsi
        auto place = [&](State &s) {
          for (auto &i : s.samples)
            for (auto &f : d.files)
              if (f.first && i.second.data == f.first && i.second.file == f.second.first)
                i.second.file = f.second.second;
        };
        place(s_);
        for (State &s : undo_) place(s);
        for (State &s : redo_) place(s);
        continue;
      }
      pending_--;
      if (!d.id)
      {
        if (listen_ != d.path)
          continue;
        if (!d.data) { error = d.error; listen_.clear(); continue; }
        heard_ = d.data;
        keep(heard_);
        Play p;
        memset(&p, 0, sizeof p);
        p.data = heard_.get(), p.end = heard_->frames, p.level = 1, p.sustain = 1, p.decay = 1, p.oneShot = true, p.bus = ToMaster;
        engine_.preview(p, 1);
        continue;
      }
      size_t all = 0;
      for (const DataRef &x : alive_)
        all += x->bytes();
      if (d.data && all + d.data->bytes() > MaxMemory)
        d.data.reset(), d.error = "THE SAMPLE MEMORY IS FULL";
      const bool uncut = uncut_.erase(d.id) && d.data;
      auto place = [&](State &s) {
        auto i = s.samples.find(d.id);
        if (uncut && i != s.samples.end() && i->second.file == d.path && !i->second.data && i->second.slices.empty())
          i->second.slices = d.cuts;
        if (i != s.samples.end() && i->second.file == d.path && !i->second.data)
          i->second.data = d.data, i->second.missing = !d.data;
      };
      keep(d.data);
      place(s_);
      for (State &s : undo_) place(s);
      for (State &s : redo_) place(s);
      if (fresh_.erase(d.id) && d.data)
        for (int g = Drums; g < Programs; g++)
          for (int k = 0; k < Pads; k++)
            for (int l = 0; l < Layers; l++)
              if (layer(g, k, l).sample == d.id)
                adopt(g, k, l, l == 0 && rootless_.erase(g * Pads + k)), remap(g), dirty = true;
      if (!d.data)
        error = nameOf(d.path) + ": " + d.error;
      pushAll();
      version++;
    }
    if (any || ++ticks_ % 60 == 0)
      sweep();
    return any;
  }

  static bool exists(const std::string &p) { struct stat s; return !stat(p.c_str(), &s); }
  static bool under(const std::string &p, const std::string &dir) { return !dir.empty() && !p.compare(0, dir.size() + 1, dir + "/"); }

  static bool copyFile(const std::string &from, const std::string &to)
  {
    FILE *a = fopen(from.c_str(), "rb"), *b = a ? fopen((to + ".tmp").c_str(), "wb") : 0;
    bool ok = a && b;
    std::vector<char> buf(1 << 16);
    size_t n;
    while (ok && (n = fread(buf.data(), 1, buf.size(), a)) > 0)
      ok = fwrite(buf.data(), 1, n, b) == n;
    if (a) ok = !ferror(a) && ok, fclose(a);
    if (b) ok = !fflush(b) && !fsync(fileno(b)) && ok, ok = !fclose(b) && ok;
    ok = ok && !rename((to + ".tmp").c_str(), to.c_str());
    if (!ok && b) remove((to + ".tmp").c_str());
    return ok;
  }

  static bool same(const std::string &a, const std::string &b)
  {
    FILE *x = fopen(a.c_str(), "rb"), *y = fopen(b.c_str(), "rb");
    bool ok = x && y;
    std::vector<char> p(1 << 16), q(1 << 16);
    while (ok)
    {
      const size_t n = fread(p.data(), 1, p.size(), x), m = fread(q.data(), 1, q.size(), y);
      ok = n == m && !memcmp(p.data(), q.data(), n);
      if (n < p.size())
        break;
    }
    if (x) fclose(x);
    if (y) fclose(y);
    return ok;
  }

  // Prima i file audio, poi il testo che li nomina: se manca la corrente resta valido il salvataggio di prima
  void Kit::saveJob(const Job &j, Done &d)
  {
    State &s = *j.state;
    std::map<const Data *, std::string> written;
    for (auto &i : s.samples)
    {
      Sample &a = i.second;
      const bool here = !a.file.empty() && under(a.file, j.dir);
      const bool need = a.edited ? (j.scratch ? a.file.empty() : !here) : j.collect && !here;
      if (!need || (!a.data && a.file.empty()))
        continue;
      const std::string was = a.file;
      auto w = a.data ? written.find(a.data.get()) : written.end();
      if (w != written.end()) { d.files.push_back({a.data, {was, w->second}}); a.file = w->second; continue; }
      mkdir(j.dir.c_str(), 0755);
      std::string name;
      for (char c : a.name)
        name += (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ' || c == '.' ? c : '_';
      std::string ext = ".wav";
      if (!a.edited && was.rfind('.') != std::string::npos)
        ext = was.substr(was.rfind('.'));
      std::string to = j.dir + "/" + name + ext;
      bool ok;
      if (j.detached)
      {
        // Salvato di nuovo: un file identico si riusa, uno diverso non si tocca, perche' puo' servire ad altri progetti
        const std::string fresh = j.dir + "/new.part";
        ok = a.edited && a.data ? writeWav(fresh, *a.data) : copyFile(was, fresh);
        for (int k = 2; ok && exists(to) && !same(fresh, to); k++)
          to = j.dir + "/" + name + "_" + std::to_string(k) + ext;
        if (ok && exists(to)) remove(fresh.c_str());
        else if (ok) ok = !::rename(fresh.c_str(), to.c_str());
      }
      else
      {
        for (int k = 2; exists(to); k++)
          to = j.dir + "/" + name + "_" + std::to_string(k) + ext;
        ok = a.edited && a.data ? writeWav(to, *a.data) : copyFile(was, to);
      }
      if (!ok)
      {
        if (a.edited) { d.ok = false; d.error = "SAMPLES NOT SAVED: IS THE DISK FULL?"; return; }
        continue;                                    // originale non raggiungibile: resta il suo percorso
      }
      a.file = to;
      if (a.data)
        written[a.data.get()] = to;
      d.files.push_back({a.data, {was, to}});
    }
    const std::string base = j.scratch ? "" : j.path.substr(0, j.path.rfind('/')), t = text(s, base), tmp = j.path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    bool ok = f && fwrite(t.data(), 1, t.size(), f) == t.size();
    if (f) ok = !fflush(f) && !fsync(fileno(f)) && ok, ok = !fclose(f) && ok;
    ok = ok && !::rename(tmp.c_str(), j.path.c_str());
    if (!ok)
      d.ok = false, d.error = "SAMPLER NOT SAVED: IS THE DISK FULL?";
  }

  void Kit::save(const std::string &file, const std::string &dir, bool collect)
  {
    Job j(JSave, file, dir, 0, collect, false, std::shared_ptr<State>(new State(s_)));
    post(j);
  }
  bool Kit::saveProgram(int program, const std::string &dir, bool copy)
  {
    if (!used(program))
      return false;
    std::shared_ptr<State> n(new State(empty()));
    n->programs[program] = s_.programs[program];
    n->next = s_.next;
    for (const Pad &p : s_.programs[program].pad)
      for (const Layer &l : p.layer)
        if (const Sample *q = sample(l.sample))
          n->samples[l.sample] = *q;
    mkdir(dir.c_str(), 0755);
    Job j(JSave, dir + "/program.txt", dir + "/samples", 0, copy, false, n);
    j.detached = true;
    post(j);
    return true;
  }
  // Una cartella salvata qui, o il file di un'altra macchina
  bool Kit::readProgram(const std::string &path, State &n, std::string &why, std::string &note)
  {
    if (!isProgramFile(path))
    {
      if (parse(path + "/program.txt", n))
        return true;
      why = "THIS PROGRAM CANNOT BE READ";
      return false;
    }
    n = empty();
    return importProgram(path, n, why, note);
  }
  static int onlyProgram(const State &s)
  {
    for (int g = 0; g < Programs; g++)
      for (const Pad &p : s.programs[g].pad)
        if (!p.empty())
          return g;
    return -1;
  }
  Kit::Card Kit::peek(const std::string &dir)
  {
    State n;
    Card c = {false, false, 0};
    if (!readProgram(dir, n, c.error, c.note))
      return c;
    const int g = onlyProgram(n);
    c.ok = g >= 0, c.keys = keygroup(g), c.samples = (int)n.samples.size();
    return c;
  }
  bool Kit::loadProgram(int to, const std::string &dir)
  {
    State n;
    if (!readProgram(dir, n, error, note))
      return false;
    const int g = onlyProgram(n);
    if (g < 0 || keygroup(g) != keygroup(to)) { error = keygroup(g) ? "THIS IS A KEYGROUP: LOAD IT ON A NEW PROGRAM" : "THIS IS A DRUM PROGRAM: LOAD IT ON A NEW PROGRAM"; return false; }
    begin();
    const int was = used(to) ? s_.programs[to].out : 0;
    std::map<int, int> id;                           // dai sample del file a quelli del progetto
    for (auto &i : n.samples)
    {
      Sample q = i.second;
      for (auto &k : s_.samples)
        if (!q.file.empty() && k.second.file == q.file)
        {
          bool twin = k.second.slices.size() == q.slices.size();
          for (size_t c = 0; twin && c < q.slices.size(); c++)
            twin = k.second.slices[c].start == q.slices[c].start && k.second.slices[c].end == q.slices[c].end;
          if (twin) { id[i.first] = k.first; break; }
          q.data = k.second.data;                    // stesso audio, tagli diversi: un sample in piu', senza rileggerlo
        }
      if (id.count(i.first))
        continue;
      const int k = s_.next++;
      id[i.first] = k;
      if (!q.data && q.file.empty()) q.missing = true;
      s_.samples[k] = q;
      if (!q.data && !q.file.empty() && !q.missing)
      {
        Job j(JLoad, q.file, "", k, false, false, nullptr);
        post(j);
      }
    }
    Program &p = prog(to);
    p = n.programs[g];
    // I canali del mixer sono quelli di un altro progetto: ogni uscita separata ne prende uno libero di questo
    uint64_t mine = 0;
    std::map<int, int> channel;
    for (Pad &q : p.pad)
      for (Layer &l : q.layer)
        l.sample = l.sample ? id[l.sample] : 0;
    std::vector<float> outs;
    for (Pad &q : p.pad)
      outs.push_back(q.v[Out]), q.v[Out] = 0;
    if (was || (p.out >= 1 && p.out <= ToMaster))
      p.out = was;
    if (!p.out)
      p.out = freeChannel();
    if (p.out <= ToMaster)
      mine |= 1ull << (p.out - 1);
    for (int k = 0; k < Pads; k++)
    {
      int o = (int)outs[k];
      if (o >= 1 && o <= ToMaster)
      {
        if (!channel.count(o))
        {
          channel[o] = freeChannel(mine);
          if (channel[o] <= ToMaster) mine |= 1ull << (channel[o] - 1);
        }
        o = channel[o];
      }
      p.pad[k].v[Out] = (float)o;
    }
    pushAll();
    changed();
    return true;
  }
  void Kit::autosave()
  {
    if (!dirty || saving_ || work_.empty())
      return;
    dirty = false;
    Job j(JSave, work_, workDir_, 0, false, false, std::shared_ptr<State>(new State(s_)));
    j.scratch = true;
    post(j);
  }

  // Nei file le uscite hanno i numeri di sempre: 1-16 canali, 17-24 master, submix e uscite; dal 25 i canali 17-64
  static int outToFile(int o) { return o <= 16 ? o : o > ToMaster ? o - ToMaster + 16 : o + 8; }
  static int outFromFile(int o) { return o < 0 || o >= NOuts ? 0 : o <= 16 ? o : o <= 24 ? o - 16 + ToMaster : o - 8; }

  std::string Kit::text(const State &s, const std::string &base)
  {
    std::string o = "SAMPLER 1\n";
    char b[128];
    for (auto &i : s.samples)
    {
      const Sample &a = i.second;
      snprintf(b, sizeof b, "sample %d %d\n", i.first, a.edited);
      o += b;
      o += "name " + a.name + "\n";
      o += "file " + (under(a.file, base) ? a.file.substr(base.size() + 1) : a.file) + "\n";
      if (a.start || a.end >= 0)
        snprintf(b, sizeof b, "region %d %d\n", a.start, a.end), o += b;
      if (a.loop || a.loopAt)
        snprintf(b, sizeof b, "loop %d %d %.4g\n", a.loop, a.loopAt, a.fade), o += b;
      if (a.beat > 0)
        snprintf(b, sizeof b, "tempo %.6f %g\n", a.beat, a.beats), o += b;
      for (const Slice &c : a.slices)
        snprintf(b, sizeof b, "slice %d %d\n", c.start, c.end), o += b;
    }
    for (int i = 0; i < seq::FoggPrograms; i++) if (s.grain[i]) snprintf(b, sizeof b, "fogg %d %d\n", i, s.grain[i]), o += b;
    for (int g = 0; g < Programs; g++)
    {
      const Program &p = s.programs[g];
      snprintf(b, sizeof b, "program %d %d %d %d\n", g, outToFile(p.out), p.poly, p.map);
      o += b;
      o += "pname " + p.name + "\n";
      if (p.glide || p.glideWhen || p.glideSpeed || p.glideSteps)
        snprintf(b, sizeof b, "glide %g %d %d %d\n", p.glide, p.glideWhen, p.glideSpeed, p.glideSteps), o += b;
      for (int k = 0; k < Pads; k++)
      {
        const Pad &q = p.pad[k];
        const Layer blank;
        bool plain = q.empty();
        for (int i = 0; i < NParams; i++)
          plain = plain && q.v[i] == params[i].def;
        if (plain)
          continue;
        snprintf(b, sizeof b, "pad %d %d %d %d %d", k, q.layer[0].sample, q.layer[0].slice, q.layer[0].start, q.layer[0].end);
        o += b;
        for (int i = 0; i < NParams; i++)
          snprintf(b, sizeof b, " %.5g", i == Out ? (float)outToFile((int)q.v[i]) : q.v[i]), o += b;
        o += "\n";
        for (int l = 0; l < Layers; l++)
        {
          const Layer &y = q.layer[l];
          if (l ? !y.sample && !memcmp(y.v, blank.v, sizeof y.v) : !y.loopAt && !memcmp(y.v, blank.v, sizeof y.v))
            continue;
          snprintf(b, sizeof b, "layer %d %d %d %d %d %d", l, y.sample, y.slice, y.start, y.end, y.loopAt);
          o += b;
          for (int i = 0; i < NLayerParams; i++)
            snprintf(b, sizeof b, " %.5g", y.v[i]), o += b;
          o += "\n";
        }
      }
    }
    return o + "end\n";
  }

  bool Kit::parse(const std::string &file, State &s)
  {
    FILE *f = fopen(file.c_str(), "rb");
    if (!f)
      return false;
    s = empty();
    const std::string base = file.substr(0, file.rfind('/') + 1);
    char line[4400];
    Sample *a = 0;
    Program *p = 0;
    Pad *last = 0;
    auto values = [](const char *c, float *v, const ParamInfo *info, int n) {   // i valori che mancano restano quelli di partenza
      for (int k = 0; k < n; k++)
      {
        float f;
        int used;
        if (sscanf(c, "%f%n", &f, &used) != 1) break;
        c += used;
        v[k] = f >= info[k].lo ? std::min(f, info[k].hi) : info[k].lo;
        if (info[k].step == 1) v[k] = roundf(v[k]);
      }
    };
    bool head = false, end = false;
    while (!end && fgets(line, sizeof line, f))
    {
      line[strcspn(line, "\r\n")] = 0;
      int i, x, y, z, w, t, used;
      if (!strncmp(line, "SAMPLER 1", 9)) head = true;
      else if (!strcmp(line, "end")) end = true;
      else if (sscanf(line, "sample %d %d", &i, &x) == 2 && i > 0) { a = &s.samples[i]; a->edited = x != 0; s.next = std::max(s.next, i + 1); }
      else if (a && !strncmp(line, "name ", 5)) a->name = line + 5;
      else if (a && !strncmp(line, "file ", 5)) { a->file = line + 5; if (!a->file.empty() && a->file[0] != '/') a->file = base + a->file; a->file = found(a->file); }
      else if (a && sscanf(line, "region %d %d", &x, &y) == 2) a->start = std::max(0, x), a->end = y;
      else if (a && sscanf(line, "loop %d %d", &x, &y) == 2) { float t = 0; sscanf(line, "loop %*d %*d %f", &t); a->loop = clampTo(x, 0, 2), a->loopAt = std::max(0, y), a->fade = clampTo(t, 0.0f, 1.0f); }
      else if (a && !strncmp(line, "tempo ", 6)) { float t = 0, u = 0; if (sscanf(line + 6, "%f %f", &t, &u) >= 1 && t >= 1 && t <= 10000) a->beat = t, a->beats = u > 0 ? u : 0; }
      else if (a && sscanf(line, "slice %d %d", &x, &y) == 2) { if (x >= 0 && y > x && a->slices.size() < MaxSlices) a->slices.push_back({x, y}); }
      else if (sscanf(line, "fogg %d %d", &i, &x) == 2) { if (i >= 0 && i < seq::FoggPrograms && s.samples.count(x)) s.grain[i] = x; }
      else if (sscanf(line, "program %d %d", &i, &x) == 2) { last = 0; p = i >= 0 && i < Programs ? &s.programs[i] : 0; if (p) p->out = outFromFile(x); if (p && sscanf(line, "program %*d %*d %d", &y) == 1) p->poly = clampTo(y, 0, 32); if (p && sscanf(line, "program %*d %*d %*d %d", &y) == 1) p->map = y; }
      else if (p && !strncmp(line, "pname ", 6)) p->name = line + 6;
      else if (p && !strncmp(line, "glide ", 6))
      {
        float t = 0; x = y = z = 0;
        sscanf(line + 6, "%f %d %d %d", &t, &x, &y, &z);
        p->glide = clampTo(t, 0.0f, 1.0f), p->glideWhen = clampTo(x, 0, 2), p->glideSpeed = y, p->glideSteps = z;
      }
      else if (p && sscanf(line, "pad %d %d %d %d %d%n", &i, &x, &y, &z, &w, &used) == 5 && i >= 0 && i < Pads)
      {
        last = &p->pad[i];
        Layer &q = last->layer[0];
        q.sample = s.samples.count(x) ? x : 0, q.slice = std::max(0, y), q.start = std::max(0, z), q.end = w;
        values(line + used, last->v, params, NParams);
        last->v[Out] = outFromFile((int)last->v[Out]);
      }
      else if (last && sscanf(line, "layer %d %d %d %d %d %d%n", &i, &x, &y, &z, &w, &t, &used) == 6 && i >= 0 && i < Layers)
      {
        Layer &q = last->layer[i];
        q.sample = s.samples.count(x) ? x : 0, q.slice = std::max(0, y), q.start = std::max(0, z), q.end = w, q.loopAt = std::max(0, t);
        values(line + used, q.v, layerParams, NLayerParams);
      }
    }
    fclose(f);
    // Fino alla versione 13 ogni program aveva un canale anche da vuoto
    for (int i = 0; i < Programs; i++)
    {
      bool any = false;
      for (const Pad &q : s.programs[i].pad)
        any |= !q.empty();
      if (!any && s.programs[i].out == 6 + i % 11)
        s.programs[i].out = 0;
    }
    return head && end;
  }

  bool Kit::load(const std::string &file)
  {
    State n;
    if (!parse(file, n))
      return false;
    for (auto &i : s_.samples)
      keep(i.second.data);
    // Un campione gia' in memoria non si rilegge (i file non cambiano sotto un nome gia' usato)
    for (auto &i : n.samples)
      for (auto &k : s_.samples)
        if (!k.second.file.empty() && k.second.file == i.second.file && k.second.data)
          i.second.data = k.second.data;
    s_ = n;
    fresh_.clear(), rootless_.clear();
    undo_.clear();
    redo_.clear();
    undoKey_ = 0;
    engine_.silence();
    for (auto &i : s_.samples)
      if (!i.second.data)
      {
        if (i.second.file.empty()) { i.second.missing = true; continue; }
        Job j(JLoad, i.second.file, "", i.first, false, false, nullptr);
        post(j);
      }
    pushAll();
    changed();
    return true;
  }
  void Kit::clear()
  {
    for (auto &i : s_.samples)
      keep(i.second.data);
    s_ = empty();
    fresh_.clear(), rootless_.clear();
    undo_.clear();
    redo_.clear();
    undoKey_ = 0;
    engine_.silence();
    pushAll();
    changed();
  }

  void Kit::open(const std::string &workFile, const std::string &workDir)
  {
    work_ = workFile;
    workDir_ = workDir;
    const bool had = load(work_);
    dirty = false;
    // Le copie di lavoro che nessuno usa piu' si tolgono qui. Se il file non si legge non si tocca niente.
    if (!had)
      return;
    std::set<std::string> keepers;
    for (auto &i : s_.samples)
      keepers.insert(i.second.file);
    if (DIR *d = opendir(workDir_.c_str()))
    {
      while (dirent *e = readdir(d))
      {
        const std::string p = workDir_ + "/" + e->d_name;
        if (e->d_name[0] != '.' && isAudio(e->d_name) && !keepers.count(p))
          remove(p.c_str());
      }
      closedir(d);
    }
  }
}
