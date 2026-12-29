#include <od/midi/Rack.h>
#include <od/midi/Midi.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace midi
{
  template <class T> static T clampTo(T v, T a, T b) { return v < a ? a : v > b ? b : v; }

  int Slot::sent(int id) const
  {
    if (id < 0 || id > 127)
      return -1;
    const int n = port.empty() ? -1 : (note[0] == 255 ? id : id < seq::DrumPads ? note[id] : -1) + transpose;
    return n < 0 || n > 127 ? -1 : n;
  }

  bool Slot::plain(int i) const
  {
    if (name.compare(0, 4, "Midi") || msb >= 0 || lsb >= 0 || program >= 0 || transpose)
      return false;
    for (int k = 0; pads(i) && k < seq::DrumPads; k++)
      if (note[k] != 36 + k) return false;
    return true;
  }

  // ---------------------------------------------------------------- orologio

  void ClockIn::clock(double t)
  {
    const double gap = t - last_;
    last_ = t;
    if (count_ && gap > 0.5)
      count_ = 0;                                    // si era fermato: 0,5 s tra due colpi sono 5 BPM
    if (!count_)
      at_ = t, count_ = 1;
    else if (count_ == 1)
      period_ = clampTo(gap, 0.004, 0.25), at_ = t, n_++, count_ = 2;
    else
    {
      const double guess = at_ + period_, e = t - guess;
      n_++;
      if (fabs(e) > 0.6 * period_ && fabs(gap - period_) > 0.4 * period_)
        period_ = clampTo(gap, 0.004, 0.25), at_ = t, count_ = 2;   // un salto di tempo, non un ritardo: si riparte
      else
      {
        // Aggancio veloce all'inizio, poi sempre piu' calmo
        const double band = std::max(0.8, 5.0 - count_ * 0.1), w = std::min(2 * M_PI * band * period_, 0.9);
        at_ = guess + std::min(1.4142 * w, 0.95) * e;
        period_ = clampTo(period_ + w * w * e, 0.004, 0.25);
        count_++;
      }
    }
    if (fromZero_)
      n_ = 0, fromZero_ = false;
  }

  double Steady::operator()(double now, double length)
  {
    const double guess = t + length, e = now - guess;
    t = t < 0 || fabs(e) > 0.02 ? now : guess + 0.02 * e;
    return t;
  }

  // ---------------------------------------------------------- configurazione

  static double monotonic() { return seq::Groove::now(); }
  double (*Hub::now)() = monotonic;
  static std::atomic<Hub *> theHub(0);
  Hub *Hub::current() { return theHub; }

  void Hub::blank(Slot &s, int i)
  {
    char b[24];
    const bool d = pads(i);
    snprintf(b, sizeof b, d ? "MidiDrum%02d" : "Midi%02d", d ? i - seq::MidiKeys + 1 : i + 1);
    s.name = b;
    s.port = !d && i >= 16 ? "DIN B" : "DIN A";
    s.channel = d ? 9 : i % 16;
    s.msb = s.lsb = s.program = -1, s.transpose = 0, s.mpe = false, s.range = 2;
    for (int k = 0; k < seq::DrumPads; k++)
      s.note[k] = d ? 36 + k : 255;
  }

  Hub::Hub() : slots_(Slots)
  {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
    pthread_mutex_init(&mutex_, &a);
    for (int i = 0; i < Slots; i++)
      blank(slots_[i], i);
    for (auto &r : on_)
      for (On &o : r)
        o.port = -1;
    for (auto &r : bent_) for (int &b : r) b = 8192;
    for (int i = 0; i < Slots; i++) wheel_[i] = tuned_[i] = 0;
    queue_.reserve(Ring);
    theHub = this;
  }

  Slot Hub::slot(int i) { Lock l(mutex_); return slots_[clampTo(i, 0, Slots - 1)]; }
  void Hub::set(int i, const Slot &s)
  {
    if (i < 0 || i >= Slots)
      return;
    bool again;
    {
      Lock l(mutex_);
      const Slot &o = slots_[i];
      again = s.mpe != o.mpe || s.program != o.program || s.msb != o.msb || s.lsb != o.lsb || s.port != o.port || s.channel != o.channel;
      slots_[i] = s;
    }
    dirty = true;
    if (again)
      sendPrograms(1ull << i);
  }
  void Hub::clearAll()
  {
    {
      Lock l(mutex_);
      for (int i = 0; i < Slots; i++)
        blank(slots_[i], i);
      links_.clear();
    }
    jumps = false;
    dirty = true;
  }
  PortSetup Hub::port(const std::string &n) { Lock l(mutex_); auto i = setup_.find(n); return i == setup_.end() ? PortSetup() : i->second; }
  void Hub::setPort(const std::string &n, const PortSetup &p) { { Lock l(mutex_); setup_[n] = p; } dirtySetup = true; }
  std::string Hub::syncFrom() { Lock l(mutex_); return sync_; }
  void Hub::setSyncFrom(const std::string &n) { { Lock l(mutex_); sync_ = n; in_ = ClockIn(); follow_ = 0; } dirtySetup = true; }
  std::vector<std::string> Hub::ports() { Lock l(mutex_); return ports_; }
  void Hub::setPorts(const std::vector<std::string> &names)
  {
    uint64_t again = 0;
    {
      Lock l(mutex_);
      for (int i = 0; i < Slots; i++)                // una porta tornata: il synth deve sapere che suono usare
        if (std::find(names.begin(), names.end(), slots_[i].port) != names.end() && portOf(slots_[i].port) < 0)
          again |= 1ull << i;
      // Gli indici cambiano: cio' che suona si segna come finito, la nuova porta non lo conosce
      std::vector<int> to(ports_.size(), -1);
      for (size_t i = 0; i < ports_.size(); i++)
        for (size_t k = 0; k < names.size(); k++)
          if (names[k] == ports_[i]) to[i] = (int)k;
      for (auto &r : on_)
        for (On &o : r)
          if (o.port >= 0) o.port = o.port < (int)to.size() ? to[o.port] : -1;
      ports_.assign(names.begin(), names.begin() + std::min<size_t>(names.size(), MaxPorts));
      for (In &p : parse_)
        p = In();
      for (auto &r : bent_) for (int &b : r) b = -1;      // chi c'e' adesso su quella porta non si sa come sta
    }
    if (again)
      sendPrograms(again);
  }
  std::vector<std::string> Hub::known()
  {
    Lock l(mutex_);
    std::vector<std::string> v = {"DIN A", "DIN B"};
    auto add = [&](const std::string &s) { if (!s.empty() && std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s); };
    for (const std::string &s : ports_) add(s);
    for (const Slot &s : slots_) add(s.port);
    return v;
  }
  int Hub::portOf(const std::string &n) const
  {
    for (size_t i = 0; i < ports_.size(); i++)
      if (ports_[i] == n) return (int)i;
    return -1;
  }
  bool Hub::synced(double *bpm)
  {
    Lock l(mutex_);
    if (bpm) *bpm = in_.bpm();
    return !sync_.empty() && sync_ != "LINK" && in_.alive(now());
  }

  // ------------------------------------------------------------------- file

  static bool write(const char *path, const std::string &o)
  {
    const std::string tmp = std::string(path) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    bool ok = f && fwrite(o.data(), 1, o.size(), f) == o.size();
    if (f) ok = !fclose(f) && ok;
    if (ok) { remove(path); ok = !rename(tmp.c_str(), path); }
    return ok;
  }
  bool Hub::saveSlots(const char *path)
  {
    std::string o = "MIDI 1\n";
    char b[96];
    dirty = false;
    for (int i = 0; i < Slots; i++)
    {
      const Slot s = slot(i);
      Slot d;
      blank(d, i);
      if (s.name == d.name && s.port == d.port && s.channel == d.channel && s.msb < 0 && s.lsb < 0 && s.program < 0 && !s.transpose && !s.mpe && s.range == 2 && !memcmp(s.note, d.note, sizeof s.note))
        continue;
      snprintf(b, sizeof b, "slot %d %d %d %d %d %d\n", i, s.channel, s.msb, s.lsb, s.program, s.transpose);
      o += b;
      o += "name " + s.name + "\nport " + s.port + "\n";
      if (s.mpe || s.range != 2) o += "bend " + std::to_string((int)s.mpe) + " " + std::to_string(s.range) + "\n";
      if (pads(i))
      {
        o += "notes";
        for (uint8_t n : s.note) o += " " + std::to_string(n);
        o += "\n";
      }
    }
    if (jumps) o += "mapjump 1\n";
    for (const Link &q : links())
    {
      snprintf(b, sizeof b, "map %d %d %d %d %.5f %.5f ", q.channel, q.cc, q.program, q.target, q.lo, q.hi);
      o += b + q.port + "\n";
    }
    const bool ok = write(path, o + "end\n");
    if (!ok) dirty = true;
    return ok;
  }
  bool Hub::loadSlots(const char *path)
  {
    std::vector<Slot> v(Slots);
    for (int i = 0; i < Slots; i++)
      blank(v[i], i);
    FILE *f = fopen(path, "rb");
    char line[400];
    bool head = false, jump = false;
    std::vector<Link> maps;
    Slot *s = 0;
    while (f && fgets(line, sizeof line, f))
    {
      line[strcspn(line, "\r\n")] = 0;
      int i, c, m, l, p, t, used;
      float lo, hi;
      if (!strcmp(line, "MIDI 1")) head = true;
      else if (!strcmp(line, "mapjump 1")) jump = true;
      else if (used = 0, sscanf(line, "map %d %d %d %d %f %f %n", &c, &i, &p, &t, &lo, &hi, &used) == 6 && used)
      {
        if (c >= 0 && c < 16 && i >= 0 && i <= LastCc && p >= -1 && p < seq::Programs && t >= 0 && t < seq::Targets && lo >= 0 && lo <= 1 && hi >= 0 && hi <= 1 && maps.size() < MaxLinks) maps.push_back({line + used, c, i, p, t, lo, hi});
      }
      else if (sscanf(line, "slot %d %d %d %d %d %d", &i, &c, &m, &l, &p, &t) == 6)
      {
        s = i >= 0 && i < Slots ? &v[i] : 0;
        if (s) s->channel = clampTo(c, 0, 15), s->msb = clampTo(m, -1, 127), s->lsb = clampTo(l, -1, 127), s->program = clampTo(p, -1, 127), s->transpose = clampTo(t, -48, 48);
      }
      else if (s && !strncmp(line, "name ", 5)) s->name = line + 5;
      else if (s && !strncmp(line, "port ", 5)) s->port = line + 5;
      else if (s && sscanf(line, "bend %d %d", &c, &t) == 2) s->mpe = c != 0, s->range = clampTo(t, 1, 96);
      else if (s && !strncmp(line, "notes", 5) && pads((int)(s - &v[0])))
      {
        const char *q = line + 5;
        for (int k = 0; k < seq::DrumPads && sscanf(q, "%d%n", &t, &used) == 1; k++, q += used)
          s->note[k] = (uint8_t)clampTo(t, 0, 127);
      }
    }
    if (f) fclose(f);
    // I progetti di prima non hanno il file: si riparte dai valori di fabbrica
    { Lock l(mutex_); slots_.swap(v); links_.swap(maps); }
    jumps = jump;
    dirty = false;
    sendPrograms();
    return head;
  }
  bool Hub::saveSetup(const char *path)
  {
    dirtySetup = false;
    std::string o = "MIDI SETUP 1\n";
    char b[96];
    snprintf(b, sizeof b, "times %d %d\npc %d\nlink %d %d\n", (int)outDelay, (int)inOffset, (int)pcOnPlay, (int)quantum, (int)share);
    o += b;
    {
      Lock l(mutex_);
      o += "sync " + sync_ + "\n";
      for (auto &p : setup_)
        snprintf(b, sizeof b, "port %d %d %d ", p.second.notes, p.second.clock, p.second.channel), o += b + p.first + "\n";
    }
    return write(path, o);
  }
  bool Hub::loadSetup(const char *path)
  {
    FILE *f = fopen(path, "rb");
    if (!f)
      return false;
    char line[300];
    Lock l(mutex_);
    while (fgets(line, sizeof line, f))
    {
      line[strcspn(line, "\r\n")] = 0;
      int a, c, d, used = 0;
      if (sscanf(line, "times %d %d", &a, &c) == 2) outDelay = clampTo(a, -5, 50), inOffset = clampTo(c, -50, 50);
      else if (sscanf(line, "pc %d", &a) == 1) pcOnPlay = a != 0;
      else if (sscanf(line, "link %d %d", &a, &c) == 2) quantum = clampTo(a, 1, 32), share = c != 0;
      else if (!strncmp(line, "sync ", 5)) sync_ = line + 5;
      else if (sscanf(line, "port %d %d %d %n", &a, &c, &d, &used) == 3 && used && line[used])
      {
        PortSetup p;
        p.notes = a, p.clock = clampTo(c, 0, 2), p.channel = clampTo(d, -1, 15);
        setup_[line + used] = p;
      }
    }
    fclose(f);
    return true;
  }

  // ----------------------------------------------------------- thread audio

  void Hub::before(double t, int frames, double sr, seq::ExtSync &x)
  {
    sr_ = sr;
    blockAt_ = steady_(t, frames / sr);
    at_ = blockAt_ + latency(sr) + inOffset * 0.001;
    Session *k = session;
    if (k && linked())
    {
      const Session::State s = k->look(at_, quantum);
      x.on = true, x.bpm = s.bpm, x.tick = s.beat * seq::PPQ, x.quantum = (double)quantum * seq::PPQ, x.peers = s.peers;
      peers = s.peers;
      if (!linkOn_) linkOn_ = true, linkPlays_ = s.playing;      // chi suonava gia' non ci fa partire
      if (s.playing != linkPlays_ && share) go_ = s.playing ? 1 : 2;
      linkPlays_ = s.playing;
      return;
    }
    linkOn_ = false, peers = 0;
    Lock l(mutex_);
    x.on = !sync_.empty() && in_.alive(t);
    x.bpm = in_.bpm();
    x.tick = in_.tick(at_);
  }
  void Hub::push(const Item &i)
  {
    const uint32_t h = head_;
    if (h - tail_ >= Ring) { lost++; panic_ = true; return; }
    ring_[h % Ring] = i;
    head_ = h + 1;
  }
  void Hub::after(const seq::MidiHit *h, int nh, const seq::ClockHit *c, int nc)
  {
    const double base = blockAt_ + latency(sr_) + outDelay * 0.001;
    if (linkOn_ && groove)
      if (Session *k = session)
      {
        const seq::SessionAsk &q = groove->ask();
        if (q.bpm > 0) k->tempo(q.bpm, at_);
        if (q.align) k->align(q.tick / seq::PPQ, at_, quantum);
        if (q.play >= 0 && share && (q.play == 1) != linkPlays_) linkPlays_ = q.play == 1, k->playing(linkPlays_, at_);
      }
    // Le uscite CV escono con l'audio: il ritardo chiesto per le porte MIDI non le riguarda
    const double cvBase = blockAt_ + latency(sr_);
    cv::Rack &rack = cv::Rack::get();
    for (int i = 0; i < nc; i++) rack.clock(cvBase + c[i].frame / sr_, c[i]);
    for (int i = 0; i < nh; i++)
      if (h[i].program >= Slots || h[i].kind == seq::MidiPanic)
      {
        seq::MidiHit q = h[i];
        q.program -= seq::FirstCv - seq::FirstMidi;
        rack.push(q.frame < 0 ? 0 : cvBase + q.frame / sr_, q);
      }
    for (int i = 0; i < nc; i++)
      push({base + c[i].frame / sr_, true, c[i].which, c[i].kind, c[i].value, 0});
    for (int i = 0; i < nh; i++)
      if (h[i].program < Slots) push({h[i].frame < 0 ? 0 : base + h[i].frame / sr_, false, h[i].program, h[i].kind, h[i].id, h[i].value, h[i].bend});
  }

  // ------------------------------------------------------------ thread MIDI

  void Hub::put(std::vector<Bytes> &out, int port, int n, int a, int b, int c)
  {
    if (port < 0)
      return;
    Bytes m = {port, (uint8_t)n, {(uint8_t)a, (uint8_t)b, (uint8_t)c}};
    out.push_back(m);
    if (a < 0xF0 && port < MaxPorts)
      light[port].out++;
  }

  void Hub::bendTo(std::vector<Bytes> &out, int port, int c, int v)
  {
    v = clampTo(v, 0, 16383);
    if (port < 0 || port >= MaxPorts || bent_[port][c] == v) return;
    if (bent_[port][c] < 0 && v == 8192) { bent_[port][c] = v; return; }   // mai toccato: resta com'e'
    bent_[port][c] = v;
    put(out, port, 3, 0xE0 | c, v & 127, v >> 7);
  }
  // Chiamata con il mutex
  void Hub::send(const Item &i, std::vector<Bytes> &out)
  {
    if (i.clock)
    {
      static const uint8_t code[] = {0xF8, 0xFA, 0xFB, 0xFC};
      for (size_t p = 0; p < ports_.size(); p++)
      {
        auto s = setup_.find(ports_[p]);
        if (s == setup_.end() || !(s->second.clock & i.program))
          continue;
        if (i.kind == seq::ClockPosition) put(out, (int)p, 3, 0xF2, i.id & 127, i.id >> 7 & 127);
        else put(out, (int)p, 1, code[i.kind]);
      }
      if ((i.kind == seq::ClockStart || i.kind == seq::ClockPosition) && pcOnPlay)
        pcPending_ = ~0ull;
      return;
    }
    if (i.program < 0 || i.program >= Slots || i.id < 0 || i.id > seq::Pressure)
      return;
    const Slot &s = slots_[i.program];
    const int port = portOf(s.port);
    if (i.kind == seq::MidiParam)
    {
      const int v = clampTo((int)lrintf(i.value * (i.id == seq::PitchBend ? 16383 : 127)), 0, 16383);
      if (i.id == seq::PitchBend)
      {
        // La rotella si somma a cio' che chiede la scala; 0.5 e' il centro esatto
        wheel_[i.program] = i.value == 0.5f ? 0 : v - 8192;
        const int to = clampTo(8192 + wheel_[i.program] + (s.mpe ? 0 : tuned_[i.program]), 0, 16383);
        if (port >= 0) bent_[port][s.voice()] = to, put(out, port, 3, 0xE0 | s.voice(), to & 127, to >> 7);
      }
      else if (i.id == seq::Pressure) put(out, port, 2, 0xD0 | s.voice(), v);
      else put(out, port, 3, 0xB0 | s.voice(), i.id, v);
      return;
    }
    if (i.id > 127)
      return;
    On &o = on_[i.program][i.id];
    if (o.port >= 0)
      put(out, o.port, 3, 0x80 | o.channel, o.note, 64), o.port = -1;
    int note = s.sent(i.id), extra = 0, channel = s.channel;
    if (!pads(i.program) && !s.port.empty() && i.bend)
    {
      // Una nota tra due tasti: il piu' vicino, e il resto col pitch bend
      const float to = i.id + s.transpose + i.bend;
      note = (int)lrintf(to);
      extra = (int)lrintf((to - note) / (s.mpe ? 48 : s.range) * 8192);
      if (note < 0 || note > 127) note = -1;
    }
    if (i.value > 0 && note >= 0 && port >= 0)
    {
      if (s.mpe && !pads(i.program))
      {
        // Il canale libero da piu' tempo; se suonano tutti, il piu' vecchio
        bool busy[16] = {false};
        for (auto &r : on_) for (const On &x : r) if (x.port == port) busy[x.channel] = true;
        channel = 1;
        for (int c = 2; c < 16; c++)
          if (busy[c] != busy[channel] ? !busy[c] : used_[port][c] < used_[port][channel]) channel = c;
        used_[port][channel] = ++turn_;
        bendTo(out, port, channel, 8192 + extra);
      }
      else if (!pads(i.program))
      {
        tuned_[i.program] = extra;
        bendTo(out, port, channel, 8192 + extra + wheel_[i.program]);
      }
      put(out, port, 3, 0x90 | channel, note, clampTo((int)lrintf(i.value * 127), 1, 127));
      o.port = port, o.channel = channel, o.note = note;
    }
  }

  void Hub::panic(std::vector<Bytes> &out)
  {
    Lock l(mutex_);
    uint32_t used[MaxPorts] = {0};
    for (auto &r : on_)
      for (On &o : r)
        if (o.port >= 0)
          put(out, o.port, 3, 0x80 | o.channel, o.note, 64), o.port = -1;
    for (const Slot &s : slots_)
      if (portOf(s.port) >= 0) used[portOf(s.port)] |= s.mpe ? 0xFFFFu : 1u << s.channel;
    for (size_t p = 0; p < ports_.size(); p++)
      for (int c = 0; c < 16; c++)
        if (used[p] >> c & 1)
          put(out, (int)p, 3, 0xB0 | c, 123, 0);
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [](const Item &i) { return !i.clock && i.value > 0; }), queue_.end());
  }

  void Hub::run(double t, std::vector<Bytes> &out)
  {
    for (uint32_t k = tail_; k != head_; tail_ = ++k)
    {
      const Item i = ring_[k % Ring];
      queue_.insert(std::upper_bound(queue_.begin(), queue_.end(), i, [](const Item &a, const Item &b) { return a.when < b.when; }), i);
    }
    if (panic_.exchange(false))
      panic(out);
    const int go = go_.exchange(0);
    if (go == 1 && groove && !groove->active()) groove->play(true);
    if (go == 2 && groove && groove->active()) groove->stop();
    const uint64_t pc = pcPending_.exchange(0);
    size_t n = 0;
    Lock l(mutex_);
    if (directs_.exchange(false)) { for (const Bytes &b : direct_) put(out, b.port, 3, b.b[0], b.b[1], b.b[2]); direct_.clear(); }
    for (int i = 0; pc && i < Slots; i++)
    {
      const Slot &s = slots_[i];
      const int p = portOf(s.port);
      if (!(pc >> i & 1) || p < 0)
        continue;
      if (s.mpe && !pads(i))
      {
        // "Usa la MPE con 15 canali", e bend di 48 semitoni su ognuno
        const int zone[][3] = {{0xB0, 101, 0}, {0xB0, 100, 6}, {0xB0, 6, 15}};
        for (auto &m : zone) put(out, p, 3, m[0], m[1], m[2]);
        for (int c = 1; c < 16; c++)
          put(out, p, 3, 0xB0 | c, 101, 0), put(out, p, 3, 0xB0 | c, 100, 0), put(out, p, 3, 0xB0 | c, 6, 48);
      }
      if (s.msb >= 0) put(out, p, 3, 0xB0 | s.voice(), 0, s.msb);
      if (s.lsb >= 0) put(out, p, 3, 0xB0 | s.voice(), 32, s.lsb);
      if (s.program >= 0) put(out, p, 2, 0xC0 | s.voice(), s.program);
    }
    for (; n < queue_.size() && queue_[n].when <= t; n++)
    {
      if (queue_[n].kind == seq::MidiPanic && !queue_[n].clock) panic_ = true;
      else send(queue_[n], out);
    }
    queue_.erase(queue_.begin(), queue_.begin() + n);
  }
  void Hub::direct(const std::string &port, int channel, int note, int v)
  {
    Lock l(mutex_);
    const int p = portOf(port);
    if (p < 0 || note < 0 || note > 127) return;
    Bytes b = {p, 3, {(uint8_t)((v ? 0x90 : 0x80) | (channel & 15)), (uint8_t)note, (uint8_t)(v ? v : 64)}};
    direct_.push_back(b), directs_ = true;
  }
  double Hub::next()
  {
    if (directs_ || tail_ != head_ || panic_ || pcPending_)
      return 0;
    return queue_.empty() ? 1e18 : queue_[0].when;
  }

  bool Hub::hears(int p) const { return !sync_.empty() && p < (int)ports_.size() && (sync_ == "*" || sync_ == ports_[p]); }

  void Hub::receive(int port, uint8_t b, double t, std::vector<Bytes> &out)
  {
    if (port < 0 || port >= MaxPorts)
      return;
    In &p = parse_[port];
    if (b >= 0xF8)
    {
      int go = 0;
      bool stop = false;
      {
        Lock l(mutex_);
        if (!hears(port))
          return;
        if (b == 0xF8)
        {
          if (follow_) in_.restart();
          in_.clock(t);
          go = follow_, follow_ = 0;
        }
        else if (b == 0xFA) follow_ = 1;
        else if (b == 0xFB) follow_ = 2;
        else if (b == 0xFC) follow_ = 0, stop = true;
      }
      if (groove && go) groove->follow(go == 1);
      if (groove && stop && groove->running()) groove->stop();
      return;
    }
    if (b & 0x80)
    {
      p.sysex = b == 0xF0;
      p.status = b == 0xF0 || b == 0xF7 ? 0 : b;
      p.have = 0;
      return;
    }
    if (p.sysex || !p.status)
      return;
    p.data[p.have++] = b;
    const int kind = p.status & 0xF0, need = kind == 0xC0 || kind == 0xD0 || p.status == 0xF1 || p.status == 0xF3 ? 1 : 2;
    if (p.have < need)
      return;
    p.have = 0;
    const uint8_t st = p.status;
    if (st >= 0xF0)
      p.status = 0;                                  // i messaggi di sistema non si ripetono
    message(port, st, p.data[0], need > 1 ? p.data[1] : 0, out);
  }

  bool Hub::taken(int port, int channel, int cc, int value)
  {
    Lock l(mutex_);
    if (port < 0 || port >= (int)ports_.size()) return false;
    const std::string &name = ports_[port];
    bool mine = learning;
    for (const Link &q : links_) mine |= q.cc == cc && q.channel == channel && q.port == name;
    if (!mine) return false;
    bool had = false;
    for (Move &m : moves_) if (m.cc == cc && m.channel == channel && m.port == name) m.value = value, had = true;
    if (!had && moves_.size() < 512) moves_.push_back({name, channel, cc, value});
    moved_ = true;
    return true;
  }
  void Hub::moves(std::vector<Move> &out)
  {
    out.clear();
    if (!moved_.exchange(false)) return;
    Lock l(mutex_);
    out.swap(moves_);
  }

  void Hub::message(int port, uint8_t st, uint8_t a, uint8_t b, std::vector<Bytes> &out)
  {
    if (st == 0xF2)
    {
      bool mine;
      { Lock l(mutex_); mine = hears(port); }
      if (groove && mine) groove->cue(a | b << 7);
      return;
    }
    if (st >= 0xF0)
      return;
    light[port].in++;
    if ((st & 0xF0) == 0xB0 && a <= LastCc && taken(port, st & 15, a, b))
      return;
    PortSetup p;
    { Lock l(mutex_); if (port >= (int)ports_.size()) return; auto i = setup_.find(ports_[port]); if (i != setup_.end()) p = i->second; }
    if (!p.notes || (p.channel >= 0 && p.channel != (st & 15)) || !groove)
      return;
    const int kind = st & 0xF0;
    if (kind == 0x90 || kind == 0x80)
    {
      groove->key(a, kind == 0x90 ? b / 127.0f : 0);
      return;
    }
    // Rotelle, manopole e pedali: con le automazioni in WRITE si registrano, e li manda il sequencer; altrimenti passano dritti allo strumento
    {
      const int to = groove->trackProgram(), wheel = a | b << 7;
      const float bend = wheel == 8192 ? 0.5f : wheel / 16383.0f;
      if (seq::isSampler(to) && kind == 0xE0) groove->control(seq::samplerTarget(seq::AllPads, seq::Bend), bend, 0.5f);
      if (seq::isMidi(to) && (kind == 0xB0 || kind == 0xD0 || kind == 0xE0))
      {
        const int what = kind == 0xB0 ? a : kind == 0xD0 ? (int)seq::Pressure : (int)seq::PitchBend;
        bool known;
        const float before = groove->manual(what, &known);
        if (groove->control(what, kind == 0xE0 ? bend : (kind == 0xD0 ? a : b) / 127.0f, known ? before : -1, false))
          return;
      }
    }
    const int program = groove->trackProgram() - seq::FirstMidi;
    if (program < 0 || program >= Slots)   // AUDIO, BEZIER, FOGG e CV vengono dopo i program MIDI: non hanno una porta
      return;
    Lock l(mutex_);
    const Slot &s = slots_[program];
    if (kind == 0xE0)
    {
      const int wheel = a | b << 7;
      send({0, false, program, seq::MidiParam, seq::PitchBend, wheel == 8192 ? 0.5f : wheel / 16383.0f, 0}, out);
      return;
    }
    put(out, portOf(s.port), kind == 0xC0 || kind == 0xD0 ? 2 : 3, kind | s.voice(), a, b);
  }
}
