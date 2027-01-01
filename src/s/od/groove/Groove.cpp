#include <od/groove/Groove.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <memory>
#include <time.h>

namespace seq {

const int Groove::StepValues[NSteps] = {G1_4, G1_8, G1_8T, G1_16, G1_16T, G1_32, G1_32T, G1_64};
static const SwitchRule::When Whens[Groove::NWhen] = {SwitchRule::Now, SwitchRule::OnGrid, SwitchRule::Beat, SwitchRule::Bar, SwitchRule::EndOfSequence};

static double monotonic() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
double (*Groove::now)() = monotonic;
static int wrap(int v, int n) { return ((v % n) + n) % n; }
template <class T> static T clampTo(T v, T a, T b) { return v < a ? a : v > b ? b : v; }
static void copyName(char *d, const std::string &s) { snprintf(d, 24, "%s", s.c_str()); }
static std::string cleanName(const char *n) {
  std::string s;
  for (; n && *n && s.size() < 16; n++) if ((unsigned char)*n >= 32 && *n != 127) s += *n;
  return s;
}

void Groove::initSequence(Sequence &s, int i) {
  char b[24]; snprintf(b, sizeof b, "Sequence%02d", i + 1);
  s.name = b;
  for (int t = 0; t < MaxTracks; t++) {
    snprintf(b, sizeof b, "Track%02d", t + 1);
    s.tracks[t].name = b;
    s.tracks[t].program = t >= 1 && t <= Voices ? t : 0;
  }
  for (int t = MaxTracks; t < (int)s.tracks.size(); t++) s.tracks[t].program = 0;
}
bool Groove::emptySeq(const Sequence &s) {
  for (size_t t = 0; t < s.tracks.size(); t++) if (!s.tracks[t].empty()) return false;
  return true;
}

Groove::Groove(double sr)
    : sr_(sr), bpm_(120), player_(sr), mode_(Play), bank_(0), rec_(0), current_(0), track_(0), stopTick_(0),
      stepIndex_(3), when_(1), from_(1), octave_(4), clickMode_(1), padSel_(0), noteSel_(60), tcOff_(false), erase_(false), dirty_(false),
      repeat_(false), latch_(false), full_(false), levels_(false), bpmFromSeq_(false), countIn_(true), hold_(false), wrapped_(false),
      lastTap_(-10), tapSum_(0), taps_(0), loopPress_(-1), undoKey_(0), undoTime_(0), clipBase_(0),
      samples_(0), nOut_(0), nLive_(0), nMidi_(0), nClock_(0), beat24_(0), wasPlaying_(false), stopped_(false), freeClock_(0), ext_(false), rebase_(true), extBpm_(120), extBase_(0), panic_(false), preroll_(0), freeTick_(0), freeNext_(0),
      blockTime_(-1), wait_(0), blockLen_(0), started_(false), running_(false),
      clickPhase_(0), clickStep_(0), clickEnv_(0), clickAt_(-1), clickAccent_(false) {
  step_.setGate(0.9);   // un po' di aria tra note consecutive: il gate torna basso prima della successiva
  pthread_mutexattr_t a;
  pthread_mutexattr_init(&a);
  pthread_mutexattr_setprotocol(&a, PTHREAD_PRIO_INHERIT);
  pthread_mutex_init(&mutex_, &a);
  memset(hits_, 0, sizeof(hits_)); memset(drumHits_, 0, sizeof(drumHits_)); nDrum_ = 0;
  for (int i = 0; i < Clocks; i++) { clockAt_[i] = -1; clockLeft_[i] = 0; }
  memset(trackHits_, 0, sizeof(trackHits_));
  memset(held_, 0, sizeof(held_));
  memset(skipUntil_, 0, sizeof(skipUntil_));
  memset(skipOff_, 0, sizeof(skipOff_));
  for (int p = 0; p < Programs; p++) { root_[p] = 60; count_[p] = 12; for (int k = 0; k < 128; k++) pitch_[p][k] = k; }
  for (int i = 0; i < Knobs; i++) { knob_[i] = knobOut_[i] = 0; curve_[i] = Linear; }
  for (int i = 0; i < Pads + Voices; i++) { Gate g = {false, 0, 0, -1, -1, -1000}; gates_[i] = g; }
  for (int i = 0; i < Voices; i++) { keyNote_[i] = -1; keyCv_[i] = nextCv_[i] = 0; }
  project_.sequences.reserve(Sequences);
  for (int i = 0; i < Sequences; i++) {
    project_.sequences.push_back(Sequence(2, TimeSig(), Rows));
    initSequence(project_.sequences.back(), i);
  }
  player_.setProject(&project_);
  player_.setMasterTempo(bpm_);
}

int Groove::idOf(int p) {
  const int pr = trackNow().program;
  if (!isMelodic(pr)) return p + bankBase(pr);
  return clampTo(root_[pr] + count_[pr] * (octave_ - 4) + 16 * bank_ + p, 0, 127);
}
int Groove::firstKey() { Lock l(mutex_); const int pr = trackNow().program; return isMelodic(pr) ? clampTo(root_[pr] + count_[pr] * (octave_ - 4), 0, 127) : 0; }
void Groove::setPitch(int p, const float *semis, int root, int notes) {
  if (p < 0 || p >= Programs) return;
  Lock l(mutex_);
  memcpy(pitch_[p], semis, sizeof pitch_[p]);
  root_[p] = (uint8_t)clampTo(root, 0, 127); count_[p] = (short)clampTo(notes, 1, 127);
}
bool Groove::anyRepeat() const {
  for (int i = 0; i < AllHeld; i++) if (held_[i].down && held_[i].repeat) return true;
  return false;
}

// ------------------------------------------------------------------ annulla

// Una sola voce per una raffica di modifiche dello stesso tipo (es. un giro di manopola).
void Groove::mark(int key) {
  bool same = key && key == undoKey_ && !undo_.empty() && undo_.back().seq == seqIndex() && samples_ - undoTime_ < (int64_t)(sr_ * 1.5);
  undoKey_ = key; undoTime_ = samples_; dirty_ = refresh_ = true;
  if (same) return;
  if ((int)undo_.size() >= MaxUndo) undo_.erase(undo_.begin());
  undo_.push_back(Snap(seqIndex(), seqNow()));
  redo_.clear();
}
// In registrazione: un solo punto di ritorno per tutta la ripresa (da fermi, uno per colpo).
void Groove::markTake() {
  if (!player_.playing() && step_.active()) mark();
  else if (undoKey_ != 50) mark(50);
}
static bool sameNotes(const Track &a, const Track &b) {
  if (a.events.size() != b.events.size()) return false;
  for (size_t i = 0; i < a.events.size(); i++) { const Event &x = a.events[i], &y = b.events[i]; if (x.tick != y.tick || x.duration != y.duration || x.type != y.type || x.id != y.id || x.value != y.value) return false; }
  return true;
}
static bool sameClips(const Track &a, const Track &b) {
  if (a.clips.size() != b.clips.size()) return false;
  for (size_t i = 0; i < a.clips.size(); i++) { const Clip &x = a.clips[i], &y = b.clips[i]; if (x.take != y.take || x.tick != y.tick || x.from != y.from || x.to != y.to || x.in != y.in || x.out != y.out || x.gain != y.gain || x.beat != y.beat) return false; }
  return true;
}
void Groove::restore(std::vector<Snap> &from, std::vector<Snap> &to) {
  if (from.empty()) return;
  Snap s = from.back(); from.pop_back();
  to.push_back(Snap(s.seq, project_.sequences[s.seq]));
  // Si spegne solo cio' che cambia davvero: le altre tracce continuano senza accorgersene
  Sequence &was = project_.sequences[s.seq];
  const bool live = player_.playing() && player_.sequence() == s.seq;
  const size_t both = std::min(was.tracks.size(), s.s.tracks.size());
  for (size_t t = 0; live && t < both; t++) {
    const Track &a = was.tracks[t], &b = s.s.tracks[t];
    if (a.program != b.program || !sameNotes(a, b)) player_.silence(*this, (int)t);
    if (a.program != b.program) arpStop((int)t, 0);
    if ((isAudio(a.program) || isAudio(b.program)) && (a.program != b.program || !sameClips(a, b))) chaseClips_ = true;
  }
  if (live && was.length() != s.s.length()) chaseClips_ = true;
  was = s.s;
  undoKey_ = 0; dirty_ = refresh_ = true;
  for (int i = 0; i < Writers; i++) writer_[i].until = -1;
  for (int i = 0; i < AllHeld; i++) held_[i].recorded = false;
  structureChanged();
}
void Groove::undo() { Lock l(mutex_); restore(undo_, redo_); }
void Groove::redo() { Lock l(mutex_); restore(redo_, undo_); }

// Dopo un cambio di lunghezza le posizioni salvate devono restare valide.
void Groove::structureChanged() {
  if (player_.playing()) return;      // il Player si corregge da solo
  Sequence &s = seqNow();
  stopTick_ %= s.length();
  if (step_.active()) { if (step_.position() < s.length()) stopTick_ = step_.position(); beginStep(); }
}

// ------------------------------------------------------------------ pad

void Groove::sound(int dest, int id, float vel) {
  if (nLive_ >= 64) { panic_ = true; return; }   // coda piena: meglio spegnere tutto che lasciare note appese
  Out e = {0, dest, id, vel};
  live_[nLive_++] = e;
}

void Groove::queueSeq(int s) {
  if (s < 0 || s >= Sequences || songLive_) return;      // nella song decide la song
  if (player_.playing()) {
    if (player_.pending() == s) player_.cancel();
    else player_.queue(s, SwitchRule(Whens[when_], from_ ? SwitchRule::Continue : SwitchRule::Start, stepTicks()));
  } else if (s != current_ && !preroll_) {
    if (step_.active()) stopTick_ = step_.position();
    current_ = s;
    stopTick_ %= seqNow().length();
    if (bpmFromSeq_) propose(seqNow().bpm);
    if (rec_) beginStep();
  }
}
void Groove::select(int s) { Lock l(mutex_); queueSeq(s); }
void Groove::addSequence(int d) { Lock l(mutex_); queueSeq(clampTo((player_.pending() >= 0 ? player_.pending() : seqIndex()) + d, 0, Sequences - 1)); }

void Groove::pad(int p, float vel) {
  if (p < 0 || p >= Pads) return;
  Lock l(mutex_);
  if (vel <= 0) { letGo(held_[p]); return; }
  if (choose(p)) return;
  int dest = trackNow().program, id = idOf(p);
  if (levels_) { id = isMelodic(dest) ? noteSel_ : std::min(padSel_, topNote(dest)); vel = (p + 1) / 16.0f; }
  else if (full_) vel = 1;
  if (isMelodic(dest)) noteSel_ = id, hits_[p]++; else padSel_ = id;
  press(p, dest, id, vel);
}
void Groove::key(int note, float vel) {
  if (note < 0 || note > 127) return;
  Lock l(mutex_);
  int slot = -1;
  for (int i = Pads; i < AllHeld; i++) if (held_[i].down && held_[i].key == note) slot = i;
  if (vel <= 0) { if (slot >= 0) letGo(held_[slot]); return; }
  for (int i = Pads; i < AllHeld && slot < 0; i++) if (!held_[i].down) slot = i;
  if (slot < 0) return;
  int dest = trackNow().program, id = note;
  if (!isMelodic(dest)) {                    // dalla nota 36 in su, come i pad delle MPC
    id = note - 36;
    if (id < 0 || id > topNote(dest)) return;
  }
  if (full_) vel = 1;
  if (isMelodic(dest)) noteSel_ = id, hits_[id & 15]++; else padSel_ = id;
  press(slot, dest, id, vel);
  held_[slot].key = note;
}
void Groove::letGo(Held &h) {
    if (!h.down) return;
    if (h.erasing) { h.down = h.erasing = false; return; }
    if (h.repeat && latch_) return;        // resta in ripetizione finche' non si tocca di nuovo
    if (h.repeat && h.off == -2) return;   // agganciato
    h.down = false;
    quiet(h);
    if (h.repeat) h.tick = 0;
    if (h.recorded) {
      Sequence &s = project_.sequences[h.sequence];
      double ticks = (samples_ + soft() - h.since) / sr_ * tempo() / 60 * PPQ;
      std::vector<Event> &ev = s.tracks[h.track].events;
      for (size_t i = s.tracks[h.track].firstAt(h.tick); i < ev.size() && ev[i].tick == h.tick; i++)
        if (ev[i].type == Event::Note && ev[i].id == h.id) ev[i].duration = clampTo((int)(ticks + .5), h.exact ? 10 : (int)G1_64, s.length());
    } else if (rec_ && !player_.playing() && !preroll_ && !h.repeat) step_.padUp(h.id);
}

void Groove::press(int slot, int dest, int id, float vel) {
  if (isAudio(dest)) return;
  Held &h = held_[slot];
  if (h.down) { bool latched = h.repeat; h.down = false; if (latched) h.tick = 0; quiet(h); if (latched) return; }   // secondo colpo: spegne la ripetizione

  Held n = {true, false, false, false, dest, track_, id, 0, 0, -1, -1, vel, samples_ + soft(), false, false};
  h = n;
  if (erase_) {
    h.erasing = true;
    mark();
    if (!player_.playing()) {
      std::vector<Event> &ev = trackNow().events;
      for (size_t i = ev.size(); i-- > 0;)
        if (ev[i].type == Event::Note && ev[i].id == id) ev.erase(ev.begin() + i);
    }
    return;
  }
  if (rec_) { markTake(); std::vector<Event> &ev = trackNow().events; ev.reserve(ev.size() + 256); }   // il thread audio non deve allocare
  if (repeat_ || latch_) {
    h.repeat = true;
    if (latch_) h.off = -2;
    if (player_.playing()) return;         // parte al prossimo punto di griglia
    if (!preroll_) { freeTick_ = 0; freeNext_ = 0; }
    return;
  }
  // Con l'arpeggiatore si registra l'accordo tenuto; inserendo le note da fermi si sentono invece com'erano
  if (arpOn(trackNow()) && (!rec_ || player_.playing() || preroll_)) h.arp = true, arpAdd(track_, id, vel, true);
  else { trackHits_[track_]++; sound(dest, id, vel); }
  if (!rec_) return;
  if (player_.playing()) recordLive(h, vel);
  else if (preroll_) {                     // colpo appena prima del via: vale come primo movimento
    if (preroll_ > (tcOff_ ? (int)G1_32 : stepTicks() / 2)) return;
    Track &t = trackNow();
    Event e = Event::note(stopTick_, id, vel, stepTicks() * 9 / 10); e.fresh = true;
    t.insert(e);
    skipUntil_[dest][id] = samples_ + (int64_t)(stepTicks() * sr_ * 60 / (tempo() * PPQ)) + 2048;
    h.recorded = true; h.sequence = current_; h.tick = stopTick_;
  } else { step_.padDown(id, vel); dirty_ = true; }
}

bool Groove::choose(int p) {
  Track &t = seqNow().tracks[bank_ * 16 + p];
  switch (mode_) {
    case TrackMute: if (ownMutes()) { songs_[songIndex_].steps[songStep_].mutes ^= 1ull << (bank_ * 16 + p); songApply(); } else t.muted = !t.muted; break;
    case TrackSolo: t.solo = !t.solo; break;
    case PadMute: trackNow().padMute ^= 1ull << (p + bankBase(trackNow().program)); break;
    case NextSeq: queueSeq(bank_ * 16 + p); break;
    case TrackPick: view_ = -1; track_ = bank_ * 16 + p; tapeRoom(); if (step_.active()) { stopTick_ = step_.position(); beginStep(); } break;
    default: return false;
  }
  dirty_ = true;
  return true;
}
void Groove::tile(int p) { Lock l(mutex_); if (p >= 0 && p < Pads) choose(p); }
void Groove::audition(int id, float v) { Lock l(mutex_); if (id >= 0 && id < 128) sound(trackNow().program, id, v); }

int Groove::nearest(const Sequence &s, int played) const {
  int g = stepTicks(), t = s.unwarp(played % s.length());
  int before = s.onGrid(t, g) ? t : s.prevGrid(t, g), after = s.nextGrid(t, g);
  return s.warp(after) - played < played - s.warp(before) ? after : before;
}

// Il suono di un colpo parte sempre all'inizio del blocco audio successivo; la nota registrata senza
// T.C. usa invece l'istante vero, centrato su quel ritardo medio: cosi' la risoluzione resta il tick.
int Groove::soft() const {
  if (blockTime_ < 0) return 0;
  return (int)(clampTo((now() - blockTime_) * sr_, 0.0, (double)blockLen_) - blockLen_ / 2.0);
}

// Registrazione in tempo reale: la nota va al punto di griglia piu' vicino. Se quel punto deve
// ancora suonare, il sequencer lo salta una volta: il colpo dal vivo si e' gia' sentito.
void Groove::recordLive(Held &h, float vel) {
  Sequence &s = seqNow();
  int t = player_.tick(), la, lb;
  if (t >= s.length()) t = 0;
  int q;
  bool ahead;
  int64_t window = (int64_t)(stepTicks() * sr_ * 60 / (tempo() * PPQ)) + 2048;
  if (tcOff_) {
    if (!region(s, la, lb)) { la = 0; lb = s.length(); }
    if (t == lb) t = la;
    int off = (int)floor(soft() * tempo() * PPQ / (60 * sr_) + .5);
    q = t + off;
    ahead = off >= 0;
    if (t >= la && q < la) q = player_.pass() ? q + lb - la : la;
    if (t < lb && q >= lb) q = s.loop || songLive_ ? q - (lb - la) : lb - 1;
    q = clampTo(q, 0, s.length() - 1);
    window = 128 + 2048;
  } else {
    q = nearest(s, t);
    ahead = s.warp(q) >= t;
    if (region(s, la, lb) && q == lb && t < lb) q = la;
  }
  if (q >= s.length()) q = s.loop || songLive_ ? 0 : s.prevGrid(s.length(), stepTicks());      // senza LOOP non c'e' un giro dopo
  std::vector<Event> &ev = s.tracks[h.track].events;
  bool found = false;
  for (size_t i = s.tracks[h.track].firstAt(q); i < ev.size() && ev[i].tick == q; i++)
    if (ev[i].type == Event::Note && ev[i].id == h.id) { ev[i].value = vel; ev[i].fresh = true; ev[i].free = tcOff_; found = true; }
  if (!found) { Event e = Event::note(q, h.id, vel, stepTicks() * 9 / 10); e.fresh = true; e.free = tcOff_; s.tracks[h.track].insert(e); }
  if (ahead) skipUntil_[h.dest][h.id] = samples_ + window;
  h.exact = tcOff_;
  h.recorded = true; h.sequence = player_.sequence(); h.tick = q;
  dirty_ = true;
}

void Groove::beginStep() {
  if (audioTrack()) return;
  Sequence &s = project_.sequences[current_];
  int from = stopTick_ % s.length();
  if (!s.onGrid(from, stepTicks())) from = s.prevGrid(from, stepTicks());
  step_.setStep(stepTicks());
  step_.begin(&s, track_, rec_ == 1 ? StepRecorder::Rec : StepRecorder::Overdub, from);
}
void Groove::endHeld() {
  for (int i = 0; i < AllHeld; i++) {
    held_[i].recorded = false;
    if (held_[i].down && held_[i].repeat) { held_[i].down = false; held_[i].tick = 0; sound(held_[i].dest, held_[i].id, 0); }
  }
}

void Groove::setPadMode(int m) { Lock l(mutex_); if (m >= Play && m <= TrackSolo) mode_ = m; }
void Groove::setBank(int b) { Lock l(mutex_); bank_ = clampTo(b, 0, 3); }
void Groove::setRepeat(bool on) {
  Lock l(mutex_);
  repeat_ = on;
  if (!on) for (int i = 0; i < AllHeld; i++) {
    Held &h = held_[i];
    if (h.down && h.repeat && h.off != -2) { h.down = false; h.tick = 0; sound(h.dest, h.id, 0); }
  }
}
void Groove::latchNext(bool on) { Lock l(mutex_); latch_ = on; }
void Groove::toggleFull() { Lock l(mutex_); full_ = !full_; }
void Groove::toggleLevels() { Lock l(mutex_); levels_ = !levels_; }
void Groove::setErase(bool e) { Lock l(mutex_); erase_ = e; if (!e) for (int i = 0; i < AllHeld; i++) if (held_[i].erasing) held_[i].down = held_[i].erasing = false; }

void Groove::play(bool start) {
  Lock l(mutex_);
  if (preroll_ || (armed_ && !start) || (bouncing_ && songLive_)) return;     // esportando si puo' solo fermare
  if (player_.playing()) { if (!start) return; current_ = player_.sequence(); player_.stop(*this); stopped_ = true; }
  if (step_.active()) { stopTick_ = step_.position(); step_.end(); }
  if (songOn_) songEnter(start);
  Sequence &s = seqNow();
  int a, b;
  if (rec_) { undoKey_ = 0; markTake(); tapeRoom(); }
  if (start) stopTick_ = region(s, a, b) ? a : 0;
  stopTick_ %= s.length();
  for (int t = 0; t < MaxTracks; t++) { std::vector<Event> &ev = s.tracks[t].events; for (size_t i = 0; i < ev.size(); i++) ev[i].fresh = false; }
  if (linked_) { armed_ = true; next_.play = 1; return; }      // parte process(), al punto giusto della sessione
  if (rec_ && countIn_) { rebase_ = true; preroll_ = s.signature(s.barAt(stopTick_)).ticks(); freeTick_ = 0; freeNext_ = 0; return; }
  rebase_ = true;
  begin(0);
}
void Groove::follow(bool start) {
  Lock l(mutex_);
  if (bouncing_) return;
  if (preroll_) preroll_ = 0;
  if (player_.playing()) { if (!start) return; current_ = player_.sequence(); player_.stop(*this); stopped_ = true; }
  if (step_.active()) { stopTick_ = step_.position(); step_.end(); }
  if (songOn_) songEnter(start);
  if (rec_) { undoKey_ = 0; markTake(); tapeRoom(); }
  int a, b;
  Sequence &s = seqNow();
  if (start) stopTick_ = region(s, a, b) ? a : 0;
  stopTick_ %= s.length();
  for (int t = 0; t < MaxTracks; t++) { std::vector<Event> &ev = s.tracks[t].events; for (size_t i = 0; i < ev.size(); i++) ev[i].fresh = false; }
  extBase_ = songLive_ && !start ? songOffset() : 0; rebase_ = false;
  begin(0);
}
void Groove::stop() {
  Lock l(mutex_);
  for (int i = 0; i < Writers; i++) writer_[i].until = -1;
  if (linked_ && (armed_ || preroll_ || player_.playing())) next_.play = 0;
  if (armed_) armed_ = false;
  else if (preroll_) preroll_ = 0;
  else if (player_.playing()) {
    current_ = player_.sequence();
    stopTick_ = player_.tick() % project_.sequences[current_].length();
    player_.stop(*this);
    stopped_ = true;
  } else { stopTick_ = 0; if (songReady()) { songStep_ = songRep_ = 0; current_ = songs_[songIndex_].steps[0].seq; } }
  songLeave();
  rec_ = 0;
  handsOff();
  step_.end();
  endHeld();
  arpStopAll(0);
  hushClips_ = true;
}
void Groove::record(int m) {
  Lock l(mutex_);
  if (bouncing_) return;
  rec_ = rec_ == m ? 0 : m;
  if (preroll_) { if (!rec_) preroll_ = 0; return; }
  if (armed_) return;
  if (player_.playing()) {
    if (audioTrack()) { if (rec_) { undoKey_ = 0; markTake(); tapeRoom(); } return; }
    if (rec_ == 1) { std::vector<Event> &ev = trackNow().events; undoKey_ = 0; markTake(); for (size_t i = 0; i < ev.size(); i++) ev[i].fresh = false; }
    return;
  }
  if (step_.active()) stopTick_ = step_.position();
  if (audioTrack()) { step_.end(); if (rec_) tapeRoom(); return; }        // REC da fermi: pronti, si registra al PLAY
  if (rec_) beginStep(); else step_.end();
}
void Groove::tap(double now) {
  Lock l(mutex_);
  double d = now - lastTap_;
  lastTap_ = now;
  if (d > 2.0 || d < 0.15) { taps_ = 0; tapSum_ = 0; return; }
  tapSum_ += d;
  if (++taps_ >= 2) {
    double v = clampTo((double)(int)(60 * taps_ / tapSum_ + 0.5), 30.0, 300.0);
    if (bpmFromSeq_) seqNow().bpm = v; else { bpm_ = v; player_.setMasterTempo(bpm_); }
    propose(v);
    dirty_ = true;
  }
}
void Groove::rest() { Lock l(mutex_); if (step_.active()) { mark(3); step_.rest(); } }
void Groove::back() { Lock l(mutex_); if (step_.active()) step_.back(); }
void Groove::locate(int t) {
  Lock l(mutex_);
  if (player_.playing() || preroll_ || armed_) return;
  stopTick_ = clampTo(t, 0, seqNow().length() - 1);
  if (step_.active()) beginStep();
}
int Groove::tracksOn(int program) {
  Lock l(mutex_);
  int n = 0;
  for (size_t i = 0; i < project_.sequences.size(); i++) for (int t = 0; t < MaxTracks; t++) n += project_.sequences[i].tracks[t].program == program;
  return n;
}
void Groove::cue(int k) {
  Lock l(mutex_);
  if (player_.playing() || preroll_ || armed_) return;
  int64_t at = (int64_t)k * G1_16;
  if (songReady()) {                         // la posizione vale dall'inizio della song
    const Song &q = songs_[songIndex_];
    songStep_ = songRep_ = 0;
    for (int i = 0; i < (int)q.steps.size(); i++) {
      const int64_t one = project_.sequences[q.steps[i].seq].length(), all = one * q.steps[i].reps;
      songStep_ = i;
      if (at < all) { songRep_ = (int)(at / one); at %= one; break; }
      at -= all;
    }
    current_ = q.steps[songStep_].seq;
  }
  stopTick_ = (int)(at % seqNow().length());
  if (step_.active()) beginStep();
}
void Groove::moveCursor(int n) {
  Lock l(mutex_);
  if (player_.playing() || preroll_ || armed_) return;
  Sequence &s = seqNow();
  int t = step_.active() ? step_.position() : stopTick_ % s.length(), g = stepTicks();
  for (; n > 0; n--) { t = s.nextGrid(t, g); if (t >= s.length()) t = 0; }
  for (; n < 0; n++) t = s.prevGrid(t, g);
  stopTick_ = t;
  if (step_.active()) beginStep();
}

// ------------------------------------------------------------------ impostazioni

void Groove::addBpm(double d) {
  Lock l(mutex_);
  double v = floor(clampTo(tempo() + d, 30.0, 300.0) * 10 + 0.5) / 10;
  if (bpmFromSeq_) seqNow().bpm = v; else { bpm_ = v; player_.setMasterTempo(bpm_); }
  propose(v);
  dirty_ = true;
}
void Groove::toggleTempoSource() {
  Lock l(mutex_);
  bpmFromSeq_ = !bpmFromSeq_;
  propose(bpmFromSeq_ ? seqNow().bpm : bpm_);
  player_.setMasterTempo(bpmFromSeq_ ? 0 : bpm_); dirty_ = true;
}
void Groove::addStep(int d) {
  Lock l(mutex_);
  dirty_ = true;
  if (tcOff_) { if (d > 0) tcOff_ = false; return; }
  if (d < 0 && !stepIndex_) { tcOff_ = true; return; }
  if (step_.active()) stopTick_ = step_.position();
  stepIndex_ = clampTo(stepIndex_ + d, 0, NSteps - 1);
  if (step_.active()) beginStep();
}
void Groove::toggleTc() { Lock l(mutex_); tcOff_ = !tcOff_; dirty_ = true; }
void Groove::addSwing(int d) { Lock l(mutex_); mark(4); seqNow().swing = clampTo(seqNow().swing + d, 50, 75); }
void Groove::toggleSwingGrid() { Lock l(mutex_); mark(); seqNow().swingGrid = seqNow().swingGrid == G1_16 ? G1_8 : G1_16; }
void Groove::addOctave(int d) { Lock l(mutex_); octave_ = clampTo(octave_ + d, 0, 8); }
void Groove::addClick(int d) { Lock l(mutex_); clickMode_ = wrap(clickMode_ + d, 3); dirty_ = true; }
void Groove::toggleCountIn() { Lock l(mutex_); countIn_ = !countIn_; dirty_ = true; }
void Groove::addWhen(int d) { Lock l(mutex_); when_ = wrap(when_ + d, NWhen); dirty_ = true; }
void Groove::toggleFrom() { Lock l(mutex_); from_ = !from_; dirty_ = true; }
void Groove::toggleHold() { Lock l(mutex_); hold_ = !hold_; player_.setHold(hold_); }
void Groove::sudden() { Lock l(mutex_); player_.sudden(); }
void Groove::cancelNext() { Lock l(mutex_); player_.cancel(); }

// ------------------------------------------------------------------ sequenza

void Groove::addBars(int d) {
  Lock l(mutex_);
  Sequence &s = seqNow();
  int n = s.barCount();
  if ((d > 0 && n >= MaxBars) || (d < 0 && n <= 1)) return;
  mark(5);
  if (d > 0) s.insertBars(n, 1, s.signature(n - 1)); else s.deleteBars(n - 1, 1);
  structureChanged();
}
void Groove::insertBar(int at) { Lock l(mutex_); Sequence &s = seqNow(); if (at < 0 || at > s.barCount() || s.barCount() >= MaxBars) return; mark(); s.insertBars(at, 1, s.signature(std::min(at, s.barCount() - 1))); structureChanged(); }
void Groove::deleteBar(int at) { Lock l(mutex_); Sequence &s = seqNow(); if (at < 0 || at >= s.barCount() || s.barCount() < 2) return; mark(); s.deleteBars(at, 1); structureChanged(); }
// Il giro in loop resta sulle stesse battute anche se se ne aggiungono prima
void Groove::openLoop(Sequence &s, int after, int count) {
  if (s.loopFrom < 0) return;
  if (after <= s.loopFrom) s.loopFrom += count;
  if (after <= s.loopTo) s.loopTo += count;
}
int Groove::copyBars(int from, int to, int after, int copies) {
  Lock l(mutex_); Sequence &s = seqNow(); int n = to - from + 1, bars = s.barCount();
  if (from < 0 || n < 1 || to >= bars || after < 0 || after > bars || copies < 1 || bars + n * copies > MaxBars) return 0;
  mark();
  const int a = s.barStart(from), b = s.barStart(to + 1), len = b - a, base = s.barStart(after);
  std::vector<TimeSig> sig;
  std::vector<std::vector<Event> > part(s.tracks.size());
  std::vector<std::vector<Clip> > audio(s.tracks.size());
  const double per = samplesPerTick();
  for (int i = from; i <= to; i++) sig.push_back(s.signature(i));
  for (size_t t = 0; t < s.tracks.size(); t++) {
    const std::vector<Event> &ev = s.tracks[t].events;
    for (size_t i = s.tracks[t].firstAt(a); i < ev.size() && ev[i].tick < b; i++) { Event e = ev[i]; e.tick -= a; e.selected = false; part[t].push_back(e); }
    for (Clip c : s.tracks[t].clips) if (c.tick >= a && c.tick < b) { c.to = std::min(c.to, c.from + (int64_t)((b - c.tick) * c.per(per) + .5)); c.tick -= a; audio[t].push_back(c); }
  }
  for (int i = 0; i < n * copies; i++) s.insertBars(after + i, 1, sig[i % n]);
  for (size_t t = 0; t < s.tracks.size(); t++) for (int c = 0; c < copies; c++) for (Clip q : audio[t]) { q.tick += base + c * len; s.tracks[t].lay(q, per); }
  for (size_t t = 0; t < s.tracks.size(); t++) {
    if (part[t].empty()) continue;
    for (int c = 0; c < copies; c++) for (size_t i = 0; i < part[t].size(); i++) { Event e = part[t][i]; e.tick += base + c * len; s.tracks[t].events.push_back(e); }
    s.tracks[t].sort();
  }
  openLoop(s, after, n * copies);
  structureChanged();
  return n * copies;
}
int Groove::insertEmpty(int after, int count) {
  Lock l(mutex_); Sequence &s = seqNow();
  if (after < 0 || after > s.barCount() || count < 1 || s.barCount() + count > MaxBars) return 0;
  mark(); s.insertBars(after, count, s.signature(std::max(after - 1, 0))); openLoop(s, after, count); structureChanged();
  return count;
}
int Groove::deleteRange(int from, int to) {
  Lock l(mutex_); Sequence &s = seqNow(); int n = to - from + 1;
  if (from < 0 || n < 1 || to >= s.barCount() || n >= s.barCount()) return 0;
  mark(); s.deleteBars(from, n);
  if (s.loopFrom >= 0) {
    if (s.loopFrom > to) { s.loopFrom -= n; s.loopTo -= n; }
    else if (s.loopTo >= from) {
      int inside = std::min(s.loopTo, to) - std::max(s.loopFrom, from) + 1, left = s.loopTo - s.loopFrom + 1 - inside;
      if (left < 1) s.loopFrom = s.loopTo = -1;
      else { s.loopFrom = std::min(s.loopFrom, from); s.loopTo = s.loopFrom + left - 1; }
    }
  }
  structureChanged();
  return n;
}
void Groove::barNotes(int *count, int n) {
  Lock l(mutex_); const Sequence &s = seqNow();
  for (int i = 0; i < n; i++) count[i] = 0;
  for (size_t t = 0; t < s.tracks.size(); t++) {
    for (const Clip &c : s.tracks[t].clips) { const int b = s.barAt(c.tick); if (b < n) count[b]++; }
    const std::vector<Event> &ev = s.tracks[t].events; int b = 0;
    for (size_t i = 0; i < ev.size(); i++) { while (b + 1 < s.barCount() && s.barStart(b + 1) <= ev[i].tick) b++; if (b < n && ev[i].type == Event::Note) count[b]++; }
  }
}
void Groove::addNumerator(int d) {
  Lock l(mutex_);
  Sequence &s = seqNow(); int b = s.barAt(player_.playing() ? player_.tick() : step_.active() ? step_.position() : stopTick_);
  TimeSig t = s.signature(b); mark(6);
  s.setSignature(b, TimeSig(clampTo(t.num + d, 1, 16), t.den)); structureChanged();
}
void Groove::addDenominator(int d) {
  Lock l(mutex_);
  Sequence &s = seqNow(); int b = s.barAt(player_.playing() ? player_.tick() : step_.active() ? step_.position() : stopTick_);
  TimeSig t = s.signature(b); mark(6);
  s.setSignature(b, TimeSig(t.num, clampTo(d > 0 ? t.den * 2 : t.den / 2, 2, 16))); structureChanged();
}
int Groove::setSignature(int from, int to, TimeSig t, bool *changed) {
  Lock l(mutex_);
  Sequence &s = seqNow();
  from = clampTo(from, 0, s.barCount() - 1); to = clampTo(to, from, s.barCount() - 1);
  if (changed) *changed = false;
  if (!t.valid()) return 0;
  bool any = false;
  for (int b = from; b <= to; b++) any |= s.signature(b).num != t.num || s.signature(b).den != t.den;
  if (!any) return 0;
  auto notes = [&] { int n = 0; for (const Track &k : s.tracks) for (const Event &e : k.events) n += e.type == Event::Note; return n; };
  const int had = notes();
  mark();
  for (int b = from; b <= to; b++) s.setSignature(b, t);
  structureChanged();
  if (changed) *changed = true;
  return had - notes();
}
bool Groove::goBar(int d) {
  Lock l(mutex_);
  if (player_.playing() || preroll_ || armed_) return false;
  Sequence &s = seqNow();
  const int t = step_.active() ? step_.position() : stopTick_ % s.length();
  stopTick_ = s.barStart(clampTo(s.barAt(t) + d, 0, s.barCount() - 1));
  if (step_.active()) beginStep();
  return true;
}
// LOOP acceso senza un pezzo scelto ripete tutta la sequenza; spento, si suona fino in fondo e ci si ferma
static void keepLoop(Sequence &s, int from, int to) {
  s.loop = true;
  if (from <= 0 && to >= s.barCount() - 1) s.loopFrom = s.loopTo = -1; else { s.loopFrom = from; s.loopTo = to; }
}
void Groove::addLoopFrom(int d) {
  Lock l(mutex_); Sequence &s = seqNow(); mark(7);
  const int last = s.barCount() - 1, from = clampTo((s.loopFrom < 0 ? 0 : s.loopFrom) + d, 0, last);
  keepLoop(s, from, std::max(from, s.loopFrom < 0 ? last : std::min(s.loopTo, last)));
}
void Groove::addLoopTo(int d) {
  Lock l(mutex_); Sequence &s = seqNow(); mark(7);
  const int last = s.barCount() - 1, to = clampTo((s.loopFrom < 0 ? last : std::min(s.loopTo, last)) + d, 0, last);
  keepLoop(s, std::min(to, std::max(s.loopFrom, 0)), to);
}
// Un tocco accende e spegne. Acceso tenendo premuto mentre suona: dalla battuta in cui si preme a quella in cui si lascia
void Groove::loopHere(bool down) {
  Lock l(mutex_);
  Sequence &s = seqNow();
  int b = s.barAt(player_.playing() ? player_.tick() : stopTick_);
  if (down) {
    loopPress_ = -1;
    if (s.loop) { mark(); s.loop = false; }
    else loopPress_ = b, loopTime_ = now();
  } else if (loopPress_ >= 0) {
    mark();
    if (player_.playing() && now() - loopTime_ > 0.4) keepLoop(s, std::min(loopPress_, b), std::max(loopPress_, b));
    else s.loop = true;
    loopPress_ = -1;
  }
}
void Groove::setSeqName(const char *n) { Lock l(mutex_); std::string s = cleanName(n); if (s.empty()) return; mark(); seqNow().name = s; }
void Groove::copySequence(int to) {
  Lock l(mutex_);
  if (to < 0 || to >= Sequences || to == seqIndex()) return;
  if ((int)undo_.size() >= MaxUndo) undo_.erase(undo_.begin());
  undo_.push_back(Snap(to, project_.sequences[to])); redo_.clear(); undoKey_ = 0;
  project_.sequences[to] = seqNow(); dirty_ = true;
}
void Groove::clearSequence() {
  Lock l(mutex_); mark(); int i = seqIndex();
  if (player_.playing()) player_.silence(*this);
  Sequence s(2, TimeSig(), Rows); initSequence(s, i); s.bpm = seqNow().bpm; seqNow() = s;
  structureChanged();
}
void Groove::doubleSequence() {
  Lock l(mutex_); Sequence &s = seqNow(); int n = s.barCount(), len = s.length();
  if (n * 2 > MaxBars) return;
  mark();
  for (int i = 0; i < n; i++) s.insertBars(s.barCount(), 1, s.signature(i));
  for (int t = 0; t < (int)s.tracks.size(); t++) {
    std::vector<Event> &ev = s.tracks[t].events; size_t k = ev.size();
    for (size_t i = 0; i < k; i++) { Event e = ev[i]; e.tick += len; e.selected = false; ev.push_back(e); }
    const std::vector<Clip> had = s.tracks[t].clips;
    for (Clip c : had) { c.to = std::min(c.to, c.from + (int64_t)((len - c.tick) * c.per(samplesPerTick()) + .5)); c.tick += len; s.tracks[t].lay(c, samplesPerTick()); }
  }
}
int Groove::freeSequence() const {
  for (int i = 0; i < Sequences; i++) if (emptySeq(project_.sequences[i]) && i != current_ && !(player_.playing() && i == player_.sequence())) return i;
  return -1;
}
int Groove::freeze(int to) {
  Lock l(mutex_);
  if (to < 0) to = freeSequence();
  if (to < 0 || to >= Sequences || emptySeq(seqNow())) return -1;
  if (player_.playing() && to == player_.sequence()) return -4;
  if ((int)undo_.size() >= MaxUndo) undo_.erase(undo_.begin());
  undo_.push_back(Snap(to, project_.sequences[to])); redo_.clear(); undoKey_ = 0;
  Sequence s = seqNow();
  for (int t = 0; t < (int)s.tracks.size(); t++) {
    std::vector<Event> &ev = s.tracks[t].events;
    for (size_t i = ev.size(); i-- > 0;) {
      if (ev[i].type == Event::Note && ev[i].chance != 100 && !ev[i].fired) ev.erase(ev.begin() + i);
      else { ev[i].chance = 100; ev[i].selected = false; }
    }
  }
  if (to != current_) s.name = (s.name.substr(0, 14) + " F");
  project_.sequences[to] = s; dirty_ = true;
  structureChanged();
  return to;
}

// ------------------------------------------------------------------ song

void Groove::setSongOn(bool on) {
  Lock l(mutex_);
  if (songOn_ == on || songLive_ || player_.playing() || armed_ || preroll_) return;
  songOn_ = on; songStep_ = songRep_ = stopTick_ = 0; dirty_ = true;
  if (songReady()) current_ = songs_[songIndex_].steps[0].seq;
}
bool Groove::selectSong(int i) {
  Lock l(mutex_);
  if (songLive_ || i < 0 || i >= Songs) return false;
  songIndex_ = i; songStep_ = songRep_ = stopTick_ = 0; dirty_ = true;
  if (songReady() && !player_.playing()) current_ = songs_[i].steps[0].seq;
  return true;
}
void Groove::setSong(int i, const Song &n) {
  if (i < 0 || i >= Songs) return;
  Song s = n;
  if ((int)s.steps.size() > MaxSongSteps) s.steps.resize(MaxSongSteps);
  for (size_t k = 0; k < s.steps.size(); k++) { s.steps[k].seq = clampTo(s.steps[k].seq, 0, Sequences - 1); s.steps[k].reps = clampTo(s.steps[k].reps, 1, MaxReps); }
  s.loopTo = clampTo(s.loopTo, -1, (int)s.steps.size() - 1);
  Lock l(mutex_);
  std::swap(songs_[i], s);
  dirty_ = true;
  if (i != songIndex_) return;
  const int size = (int)songs_[i].steps.size();
  if (songStep_ >= size) songStep_ = std::max(0, size - 1);
  if (!songLive_) return;
  if (!size) { player_.setOnce(true); player_.cancel(); }      // tolti tutti i passi: si finisce la sequenza e basta
  else songApply();
}
uint64_t Groove::mutesOf(int i) { Lock l(mutex_); const Sequence &s = project_.sequences[clampTo(i, 0, Sequences - 1)]; uint64_t m = 0; for (int t = 0; t < MaxTracks; t++) if (!s.audible(t)) m |= 1ull << t; return m; }
uint64_t Groove::tracksIn(int i) { Lock l(mutex_); const Sequence &s = project_.sequences[clampTo(i, 0, Sequences - 1)]; uint64_t m = 0; for (int t = 0; t < MaxTracks; t++) if (!s.tracks[t].events.empty()) m |= 1ull << t; return m; }
int Groove::lengthOf(int i, double *sec) { Lock l(mutex_); const Sequence &s = project_.sequences[clampTo(i, 0, Sequences - 1)]; if (sec) *sec = s.length() * 60.0 / (PPQ * (ext_ ? extBpm_ : bpmFromSeq_ ? s.bpm : bpm_)); return s.barCount(); }
void Groove::songCue(int k) {
  Lock l(mutex_);
  const Song &s = songs_[songIndex_];
  if (songLive_ || player_.playing() || armed_ || preroll_ || k < 0 || k >= (int)s.steps.size()) return;
  songStep_ = k; songRep_ = 0;
  if (songOn_) { current_ = s.steps[k].seq; stopTick_ = 0; }
}
int Groove::songOffset() const {
  const Song &s = songs_[songIndex_];
  int64_t t = 0;
  for (int i = 0; i < songStep_ && i < (int)s.steps.size(); i++) t += (int64_t)project_.sequences[s.steps[i].seq].length() * s.steps[i].reps;
  if (songStep_ < (int)s.steps.size()) t += (int64_t)project_.sequences[s.steps[songStep_].seq].length() * songRep_;
  return (int)std::min<int64_t>(t, 1 << 30);
}
void Groove::songEnter(bool start) {
  if (!songReady()) return;
  const Song &s = songs_[songIndex_];
  if (start) { songStep_ = songRep_ = 0; stopTick_ = 0; }
  songStep_ = clampTo(songStep_, 0, (int)s.steps.size() - 1);
  if (current_ != s.steps[songStep_].seq) { current_ = s.steps[songStep_].seq; stopTick_ = 0; songRep_ = 0; }
  songLive_ = true;
  player_.setWhole(true);
}
void Groove::songApply() {
  const Song &s = songs_[songIndex_];
  if (songStep_ >= (int)s.steps.size()) return;
  const SongStep &p = s.steps[songStep_];
  player_.setMutes(p.own, p.mutes);
  player_.setOnce(false); player_.cancel(); songNext_ = -1;
  if (songRep_ + 1 < p.reps) return;
  songNext_ = songStep_ + 1 < (int)s.steps.size() ? songStep_ + 1 : s.loopTo;
  if (songNext_ < 0) player_.setOnce(true);
  else player_.queue(s.steps[songNext_].seq, SwitchRule(SwitchRule::EndOfSequence, SwitchRule::Start));
}
void Groove::songLeave() {
  songLive_ = false;
  player_.setMutes(false, 0); player_.setOnce(false); player_.setWhole(false);
  if (!bouncing_) return;
  bouncing_ = false;
  songOn_ = keepOn_; songIndex_ = keepSong_; songStep_ = keepStep_; songRep_ = stopTick_ = 0;
  current_ = keepSeq_;
  songs_[Songs] = Song();
}
bool Groove::bounce(bool song, int reps) {
  {
  Lock l(mutex_);
  if (player_.playing() || armed_ || preroll_ || bouncing_ || (song && songs_[songIndex_].steps.empty())) return false;
  Song q = songs_[songIndex_];
  if (!song) { const SongStep p = {current_, clampTo(reps, 1, (int)MaxReps), false, 0}; q.steps.assign(1, p); }
  q.loopTo = -1;
  keepOn_ = songOn_; keepSong_ = songIndex_; keepSeq_ = current_; keepStep_ = songStep_;
  rec_ = 0; step_.end();
  songs_[Songs] = q; songIndex_ = Songs; songOn_ = true; songStep_ = songRep_ = 0; stopTick_ = 0; current_ = q.steps[0].seq;
  bouncing_ = true;
  }
  play(true);
  return true;
}
int Groove::songToSequence(bool *mixed, int to) {
  Lock l(mutex_);
  const Song &q = songs_[songIndex_];
  if (mixed) *mixed = false;
  if (q.steps.empty()) return -3;
  int bars = 0;
  for (size_t i = 0; i < q.steps.size(); i++) bars += project_.sequences[q.steps[i].seq].barCount() * q.steps[i].reps;
  if (bars > MaxBars) return -2;
  if (to < 0) to = freeSequence();
  if (to < 0 || to >= Sequences) return -1;
  if (player_.playing() && to == player_.sequence()) return -4;
  Sequence o = project_.sequences[q.steps[0].seq];          // nomi e program delle tracce sono quelli della prima
  o.deleteBars(1, o.barCount() - 1);
  o.setSignature(0, project_.sequences[q.steps[0].seq].signature(0));
  o.swing = 50; o.loopFrom = o.loopTo = -1; o.loop = true;
  o.name = q.name.empty() ? std::string("Song") : q.name;
  for (size_t t = 0; t < o.tracks.size(); t++) { o.tracks[t].events.clear(); o.tracks[t].clips.clear(); o.tracks[t].muted = o.tracks[t].solo = false; o.tracks[t].padMute = 0; }
  int have = 0;
  for (size_t i = 0; i < q.steps.size(); i++) for (int r = 0; r < q.steps[i].reps; r++) {
    const Sequence &s = project_.sequences[q.steps[i].seq];
    for (int b = 0; b < s.barCount(); b++, have++) if (have) o.insertBars(have, 1, s.signature(b));
  }
  // Una traccia che cambia program durante la song si divide: ogni program in piu' va su una traccia che nessuno usa
  bool taken[MaxTracks] = {false};
  for (size_t i = 0; i < q.steps.size(); i++) for (int t = 0; t < MaxTracks; t++) taken[t] |= !project_.sequences[q.steps[i].seq].tracks[t].empty();
  struct Split { int track, program, to; ArpSet arp; };
  std::vector<Split> split;
  auto place = [&](int t, const Track &k) {
    Track &d = o.tracks[t];
    if (t >= MaxTracks || (d.program == k.program && d.arp == k.arp)) return t;
    if (d.empty()) { d.program = k.program; d.arp = k.arp; d.name = k.name; return t; }
    for (size_t i = 0; i < split.size(); i++) if (split[i].track == t && split[i].program == k.program && split[i].arp == k.arp) return split[i].to;
    int free = 0;
    while (free < MaxTracks && taken[free]) free++;
    if (free == MaxTracks) { if (mixed) *mixed = true; return t; }
    taken[free] = true; o.tracks[free].program = k.program; o.tracks[free].arp = k.arp; o.tracks[free].name = k.name;
    const Split n = {t, k.program, free, k.arp}; split.push_back(n);
    return free;
  };
  int at = 0;
  for (size_t i = 0; i < q.steps.size(); i++) for (int r = 0; r < q.steps[i].reps; r++) {
    const SongStep &p = q.steps[i];
    const Sequence &s = project_.sequences[p.seq];
    for (int t = 0; t < Rows; t++) {
      const bool heard = t >= MaxTracks ? true : p.own ? !(p.mutes >> t & 1) : s.audible(t);
      const Track &k = s.tracks[t];
      if (k.empty()) continue;
      Track &d = o.tracks[place(t, k)];
      if (heard) for (Clip c : k.clips) {
        const double per = sr_ * 60 / ((bpmFromSeq_ ? s.bpm : bpm_) * PPQ);
        c.to = std::min(c.to, c.from + (int64_t)((s.length() - c.tick) * per + .5));   // alla fine della sequenza si ferma, come suonando la song
        c.tick += at; d.clips.push_back(c);
      }
      for (size_t e = 0; e < k.events.size(); e++) {
        Event v = k.events[e];
        if (v.type == Event::Note) {
          if (!heard || (v.id < 64 && k.padMute >> v.id & 1 && !isMelodic(k.program))) continue;
          int x, y;                         // "1:2" conta i giri di quella sequenza: qui si sa gia' se tocca a lei
          if (condition(v.chance, x, y)) { if (r % y != x - 1) continue; v.chance = 100; }
          const int from = s.heard(v), end = v.free ? from + v.duration : s.warp(v.tick + v.duration);
          v.duration = std::max(1, std::min(end, s.length()) - from); v.tick = from; v.free = s.swing > 50 || v.free;
        }
        v.tick += at; v.selected = v.fresh = false;
        d.events.push_back(v);
      }
    }
    at += s.length();
  }
  for (size_t t = 0; t < o.tracks.size(); t++) o.tracks[t].sort();
  if ((int)undo_.size() >= MaxUndo) undo_.erase(undo_.begin());
  undo_.push_back(Snap(to, project_.sequences[to])); redo_.clear(); undoKey_ = 0;
  project_.sequences[to] = o; dirty_ = true;
  structureChanged();
  return to;
}

// ------------------------------------------------------------------ tracce

void Groove::setTrack(int t) {
  Lock l(mutex_);
  t = clampTo(t, 0, MaxTracks - 1);
  view_ = -1;
  if (t == track_) return;
  track_ = t;
  if (rec_ && !player_.playing() && !preroll_) { if (audioTrack()) { if (step_.active()) stopTick_ = step_.position(); step_.end(); tapeRoom(); } else if (!step_.active()) beginStep(); }
  else tapeRoom();
  if (step_.active()) { stopTick_ = step_.position(); beginStep(); }
}
void Groove::addProgram(int d) {
  int p; { Lock l(mutex_); p = clampTo(trackNow().program + d, 0, Programs - 1); }
  setProgram(p);
}
void Groove::setProgram(int p) {
  Lock l(mutex_); Track &t = trackNow();
  if (p == t.program || p < 0 || p >= Programs) return;
  mark(8);
  const bool audio = isAudio(p) || isAudio(t.program);
  // Solo questa traccia: le altre, e le tracce AUDIO, vanno avanti come se niente fosse
  if (player_.playing()) player_.silence(*this, track_);
  for (int i = 0; i < AllHeld; i++) if (held_[i].down && held_[i].track == track_) { held_[i].down = false; quiet(held_[i]); }
  arpStop(track_, 0);
  t.program = p;
  if (tape_.on && tapeTrack_ == track_) tapeEnd_ = 0;
  if (step_.active() && isAudio(p)) { stopTick_ = step_.position(); step_.end(); }
  tapeRoom();
  if (audio) { clipsEdited(); if (!player_.playing()) hushClips_ = true; }
}
void Groove::setTrackName(const char *n) { Lock l(mutex_); std::string s = cleanName(n); if (s.empty()) return; mark(); trackNow().name = s; }
void Groove::toggleMute(int t) { Lock l(mutex_); if (t < 0 || t >= MaxTracks) return; if (ownMutes()) { songs_[songIndex_].steps[songStep_].mutes ^= 1ull << t; songApply(); dirty_ = true; return; } Track &k = seqNow().tracks[t]; k.muted = !k.muted; dirty_ = true; }
void Groove::toggleSolo(int t) { Lock l(mutex_); if (t < 0 || t >= MaxTracks) return; Track &k = seqNow().tracks[t]; k.solo = !k.solo; dirty_ = true; }
void Groove::muteAll() { Lock l(mutex_); if (mode_ == PadMute) trackNow().padMute = isBanked(trackNow().program) ? ~0ull : 0xFFFF; else for (int i = 0; i < MaxTracks; i++) { seqNow().tracks[i].muted = true; seqNow().tracks[i].solo = false; } dirty_ = true; }
void Groove::unmuteAll() { Lock l(mutex_); if (mode_ == PadMute) trackNow().padMute = 0; else for (int i = 0; i < MaxTracks; i++) seqNow().tracks[i].muted = seqNow().tracks[i].solo = false; dirty_ = true; }
void Groove::clearSolo() { Lock l(mutex_); for (int i = 0; i < MaxTracks; i++) seqNow().tracks[i].solo = false; dirty_ = true; }
void Groove::copyTrack(int to) {
  Lock l(mutex_); if (to < 0 || to >= MaxTracks || to == track_) return; mark();
  const bool audio = isAudio(seqNow().tracks[to].program) || isAudio(trackNow().program);
  if (player_.playing()) player_.silence(*this, to);
  arpStop(to, 0);
  seqNow().tracks[to] = trackNow();
  if (audio) clipsEdited();
}
void Groove::clearTrack() { Lock l(mutex_); mark(); trackNow().events.clear(); trackNow().clips.clear(); clipsEdited(); }
void Groove::transpose(int d) {
  Lock l(mutex_); mark(9); Track &t = trackNow(); int hi = topNote(t.program);
  for (size_t i = 0; i < t.events.size(); i++) if (t.events[i].type == Event::Note && (t.events[i].id + d < 0 || t.events[i].id + d > hi)) return;
  for (size_t i = 0; i < t.events.size(); i++) if (t.events[i].type == Event::Note) t.events[i].id += d;
}
void Groove::quantize(int strength) {
  int g;
  { Lock l(mutex_); g = stepTicks(); }
  Correct c = {WholeTrack, 0, 0, g, strength, 50, G1_16, 0}; correct(c); }

// La nota va verso il punto di griglia piu' vicino a dove si sente. Con lo swing della finestra la posizione
// diventa definitiva (free): lo swing in tempo reale non la sposta una seconda volta.
int Groove::correct(const Correct &c) {
  Lock l(mutex_);
  Sequence &s = seqNow();
  const int len = s.length(), power = clampTo(c.strength, 0, 100), sw = clampTo(c.swing, 50, 75), sg = c.swingGrid == G1_8 ? G1_8 : G1_16;
  const bool bake = sw > 50;
  int a = 0, b = len, first = track_, last = track_, count = 0;
  if (c.scope == Bars) { a = s.barStart(clampTo(c.fromBar, 0, s.barCount() - 1)); b = s.barStart(clampTo(c.toBar + 1, 1, s.barCount())); }
  if (c.scope == AllTracks) { first = 0; last = MaxTracks - 1; }
  #define MINE(e) ((e).type == Event::Note && (e).tick >= a && (e).tick < b && (c.scope != Selected || (e).selected))
  for (int t = first; t <= last; t++) { const std::vector<Event> &ev = s.tracks[t].events; for (size_t i = 0; i < ev.size(); i++) count += MINE(ev[i]); }
  if (!count || (c.grid <= 0 && !bake && !c.shift)) return 0;
  mark();
  for (int t = first; t <= last; t++) {
    Track &k = s.tracks[t];
    bool any = false;
    std::vector<std::vector<Event>> rest;
    k.fold(rest, false);                             // le parti di un ratchet seguono la prima, non la griglia
    for (size_t i = 0; i < k.events.size(); i++) {
      Event &e = k.events[i];
      if (!MINE(e)) continue;
      any = true;
      int from = e.tick;
      bool exact = e.free;
      if (c.grid > 0) {
        // Dove cadrebbero i due punti vicini, nello stesso "tempo" in cui e' misurata la nota
        int ws = !e.free ? 50 : bake ? sw : s.swing, wg = bake ? sg : s.swingGrid;
        int u = s.unwarpBy(e.tick, ws, wg), lo = s.onGrid(u, c.grid) ? u : s.prevGrid(u, c.grid), hi = s.nextGrid(u, c.grid);
        int q = s.warpBy(hi, ws, wg) - e.tick < e.tick - s.warpBy(lo, ws, wg) ? hi : lo, target;
        if (bake) { from = s.heard(e); target = s.warpBy(q, sw, sg); exact = true; }
        else if (!e.free) target = q;
        else if (power == 100) { target = q; exact = false; }
        else target = s.warp(q);
        from += (target - from) * power / 100;
      } else if (bake) { from = s.warpBy(e.tick, sw, sg); exact = true; }
      from += c.shift;
      e.tick = from < 0 ? 0 : from % len;      // mai prima dell'inizio: il primo colpo non deve sparire
      e.free = exact;
    }
    if (!any) { k.unfold(rest, len); continue; }
    k.sort();
    // Due note uguali finite nello stesso punto diventano una: resta la piu' forte
    for (size_t i = 0; i < k.events.size(); i++)
      for (size_t j = i + 1; j < k.events.size() && k.events[j].tick == k.events[i].tick;) {
        Event &x = k.events[i]; const Event &y = k.events[j];
        if (x.type != Event::Note || y.type != Event::Note || x.id != y.id) { j++; continue; }
        if (y.value > x.value) { bool sel = x.selected || y.selected; x = y; x.selected = sel; }
        k.events.erase(k.events.begin() + j);
      }
    k.unfold(rest, len);
  }
  #undef MINE
  return count;
}

// ------------------------------------------------------------------ note

bool Groove::pickNote(int tick, int id, bool add) {
  Lock l(mutex_); std::vector<Event> &ev = trackNow().events; int best = -1;
  for (size_t i = 0; i < ev.size(); i++)
    if (ev[i].type == Event::Note && ev[i].id == id && ev[i].tick <= tick && tick < ev[i].tick + std::max(ev[i].duration, stepTicks() * 9 / 10)) best = (int)i;
  bool was = best >= 0 && ev[best].selected;
  if (!add) for (size_t i = 0; i < ev.size(); i++) ev[i].selected = false;
  if (best >= 0) ev[best].selected = add ? !was : true;
  if (isMelodic(trackNow().program)) noteSel_ = clampTo(id, 0, 127); else padSel_ = clampTo(id, 0, topNote(trackNow().program));
  return best >= 0;
}
bool Groove::tapNote(int tick, int id) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = trackNow();
  if (tick < 0 || tick >= s.length() || id < 0 || id > topNote(t.program)) return false;
  mark();
  int g = stepTicks(), q = s.onGrid(tick, g) ? tick : s.prevGrid(tick, g), end = s.nextGrid(q, g);
  if (isMelodic(t.program)) noteSel_ = id; else padSel_ = id;
  bool removed = false;
  for (size_t i = t.events.size(); i-- > 0;) {
    Event &e = t.events[i];
    if (e.type == Event::Note && e.id == id && e.tick < end && (e.tick >= q || (tick < e.tick + e.duration))) { t.events.erase(t.events.begin() + i); removed = true; }
    else e.selected = false;
  }
  if (removed) return false;
  Event e = Event::note(q, id, full_ ? 1.0f : 0.8f, std::max(1, (end - q) * 9 / 10)); e.selected = true; e.fresh = true;
  t.insert(e);
  return true;
}
void Groove::selectRect(int from, int to, int low, int high, bool add) {
  Lock l(mutex_); std::vector<Event> &ev = trackNow().events;
  for (size_t i = 0; i < ev.size(); i++) {
    bool in = ev[i].type == Event::Note && ev[i].tick >= from && ev[i].tick < to && ev[i].id >= low && ev[i].id <= high;
    ev[i].selected = in || (add && ev[i].selected);
  }
}
void Groove::selectAll() { Lock l(mutex_); std::vector<Event> &ev = trackNow().events; for (size_t i = 0; i < ev.size(); i++) ev[i].selected = ev[i].type == Event::Note; }
void Groove::deselect() { Lock l(mutex_); std::vector<Event> &ev = trackNow().events; for (size_t i = 0; i < ev.size(); i++) ev[i].selected = false; }

void Groove::nudge(int f, int d) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = trackNow(); bool any = false;
  for (size_t i = 0; i < t.events.size(); i++) any |= t.events[i].selected && t.events[i].type == Event::Note;
  if (!any || !d) return;
  mark(20 + f);
  int g = stepTicks();
  std::vector<std::vector<Event>> rest;
  if (f == Shift) t.fold(rest, true);              // un ratchet si sposta tutto insieme
  for (size_t i = 0; i < t.events.size(); i++) {
    Event &e = t.events[i];
    if (!e.selected || e.type != Event::Note) continue;
    if (f == Velocity) e.value = clampTo((float)(floor(e.value * 127 + 0.5) + d) / 127.0f, 1 / 127.0f, 1.0f);
    else if (f == Duration) e.duration = clampTo(e.duration + d * 10, 10, s.length());
    else if (f == Chance) e.chance = (short)clampTo(e.chance + d, 0, ChanceMax);
    else {
      int b = s.onGrid(e.tick, g) ? e.tick : s.prevGrid(e.tick, g), a = s.nextGrid(e.tick, g), q = a - e.tick < e.tick - b ? a : b;
      int off = clampTo(e.tick - q + d, -g / 2 + 1, g / 2 - 1), n = q + off;
      if (n >= 0 && n < s.length()) e.tick = n;
    }
  }
  if (f == Shift) t.unfold(rest, s.length());
}

// Lo spazio che una nota occupa davvero: quelle disegnate durano il 90% del loro passo, quelle suonate sono sempre un po' storte.
// Il ratchet divide il valore musicale piu' vicino, cosi' le parti cadono a tempo
static int musical(int dur) {
  static const int values[] = {60, 80, 120, 160, 240, 320, 360, 480, 640, 720, 960};
  int best = 60; double off = 1e9;
  for (int i = 0; i < 11 + 4 * 4 * MaxBars; i++) {
    const int v = i < 11 ? values[i] : 960 + (i - 10) * 240;
    if (dur == v * 9 / 10) return v;
    const double d = fabs(log((double)dur / v));
    if (d < off) { off = d; best = v; } else if (v > dur * 2) break;
  }
  return best;
}
int Groove::ratchet(int d) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = trackNow(); std::vector<Event> &ev = t.events;
  // Una parte sola scelta vale per tutta la nota
  std::vector<size_t> heads; int shown = 0;
  for (size_t i = 0; i < ev.size(); i++) {
    if (!ev[i].selected || ev[i].type != Event::Note) continue;
    size_t h = i;
    if (t.rolled(i)) { const int at = ev[i].tick - ev[i].span * ev[i].part / ev[i].parts; for (h = t.firstAt(at); !(ev[h].type == Event::Note && ev[h].id == ev[i].id && !ev[h].part && ev[h].parts == ev[i].parts && ev[h].span == ev[i].span); h++) ; }
    if (std::find(heads.begin(), heads.end(), h) == heads.end()) heads.push_back(h);
  }
  if (heads.empty()) return 0;
  if (!d) return t.rolled(heads[0]) ? ev[heads[0]].parts : 1;
  mark(45);
  std::vector<Event> made; std::vector<char> gone(ev.size(), 0);
  for (size_t h : heads) {
    Event f = ev[h];
    std::vector<Event> old(1, f);
    const bool was = t.rolled(h);
    if (was) for (size_t k = h + 1; k < ev.size() && ev[k].tick < f.tick + f.span; k++) if (ev[k].type == Event::Note && ev[k].id == f.id && ev[k].parts == f.parts && ev[k].span == f.span && ev[k].part == (int)old.size()) { old.push_back(ev[k]); gone[k] = 1; }
    gone[h] = 1;
    if (!was) {
      f.whole = f.duration; f.span = musical(f.duration);
      if (!isMelodic(t.program)) f.span = std::max(f.span, stepTicks());   // un colpo di batteria registrato e' cortissimo: conta il passo
      // La nota dopo, uguale, non si copre; se e' solo un po' in anticipo non conta
      int room = s.length() - f.tick;
      for (size_t k = h + 1; k < ev.size(); k++) if (ev[k].type == Event::Note && ev[k].id == f.id && ev[k].tick > f.tick) { room = std::min(room, ev[k].tick - f.tick); break; }
      if (room < f.span * 0.94) f.span = std::max(room, 1);
    }
    const int had = (int)old.size(), n = clampTo(had + d, 1, std::max(1, std::min(16, f.span / 10)));
    for (int k = 0; k < n; k++) {
      Event e = old[k * had / n];
      e.tick = f.tick + f.span * k / n; e.whole = f.whole; e.span = f.span; e.selected = true; e.free = f.free; e.chance = f.chance; e.fresh = false;
      e.parts = n > 1 ? (short)n : 0; e.part = n > 1 ? (short)k : 0;
      e.duration = n > 1 ? std::max(1, (f.span * (k + 1) / n - f.span * k / n) * 9 / 10) : f.whole;
      if (n == 1) e.whole = e.span = 0;
      if (e.tick < s.length()) made.push_back(e);
    }
    if (!shown) shown = n;
  }
  size_t n = 0;
  for (size_t i = 0; i < ev.size(); i++) if (!gone[i]) ev[n++] = ev[i];
  ev.resize(n, Event::note(0, 0, 0, 1));
  ev.insert(ev.end(), made.begin(), made.end());
  t.sort();
  return shown;
}
void Groove::setField(int tick, int id, int f, float v) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = trackNow(); v = clampTo(v, 0.0f, 1.0f);
  for (size_t i = t.firstAt(tick); i < t.events.size() && t.events[i].tick == tick; i++) {
    Event &e = t.events[i];
    if (e.type != Event::Note || e.id != id) continue;
    mark(30 + f);
    Event &k = trackNow().events[i];
    if (f == Velocity) k.value = std::max(v, 1 / 127.0f);
    else if (f == Duration) k.duration = clampTo((int)(v * stepTicks() * 2), 10, s.length());
    else if (f == Chance) k.chance = (short)(v * 100 + 0.5f);
    return;
  }
}
void Groove::beginDrag() { Lock l(mutex_); dragMarked_ = false; }
void Groove::dropSelection() {
  Lock l(mutex_); Track &t = trackNow(); std::vector<Event> &ev = t.events;
  if (!dragMarked_) return;
  dragMarked_ = false;
  for (size_t i = ev.size(); i-- > 0;) {
    if (ev[i].selected || ev[i].type != Event::Note) continue;
    bool hit = false;
    for (size_t k = t.firstAt(ev[i].tick); k < ev.size() && ev[k].tick == ev[i].tick; k++) hit |= ev[k].selected && ev[k].type == Event::Note && ev[k].id == ev[i].id;
    if (hit) ev.erase(ev.begin() + i);
  }
}
bool Groove::moveSelection(int steps, int semis, bool drag) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = trackNow(); int hi = topNote(t.program), g = steps * stepTicks(); bool any = false;
  for (size_t i = 0; i < t.events.size(); i++) {
    const Event &e = t.events[i];
    if (!e.selected || e.type != Event::Note) continue;
    any = true;
    if (e.tick + g < 0 || e.tick + g >= s.length() || e.id + semis < 0 || e.id + semis > hi) return false;
  }
  if (!any) return false;
  if (!drag) mark(40);
  else if (!dragMarked_) { mark(); dragMarked_ = true; }
  dirty_ = true;
  for (size_t i = 0; i < t.events.size(); i++) if (t.events[i].selected && t.events[i].type == Event::Note) { t.events[i].tick += g; t.events[i].id += semis; }
  t.sort();
  return true;
}
void Groove::copyNotes() {
  Lock l(mutex_); const std::vector<Event> &ev = trackNow().events; std::vector<Event> c;
  for (size_t i = 0; i < ev.size(); i++) if (ev[i].selected && ev[i].type == Event::Note) c.push_back(ev[i]);
  if (c.empty()) return;
  const Sequence &s = seqNow(); int b = c[0].tick;      // gli shift restano: si parte dal punto di griglia
  if (!s.onGrid(b, stepTicks())) { int p = s.prevGrid(b, stepTicks()), n = s.nextGrid(b, stepTicks()); b = n - b < b - p ? n : p; }
  clip_ = c; clipBase_ = b;
}
void Groove::pasteNotes() {
  Lock l(mutex_); if (clip_.empty()) return;
  Sequence &s = seqNow(); Track &t = trackNow(); int hi = topNote(t.program);
  int at = player_.playing() ? s.prevGrid(player_.tick() + 1, stepTicks()) : step_.active() ? step_.position() : stopTick_;
  mark();
  for (size_t i = 0; i < t.events.size(); i++) t.events[i].selected = false;
  for (size_t i = 0; i < clip_.size(); i++) {
    Event e = clip_[i]; e.tick = at + e.tick - clipBase_; e.selected = true;
    if (e.tick < 0 || e.tick >= s.length() || e.id > hi) continue;
    for (size_t k = t.firstAt(e.tick); k < t.events.size() && t.events[k].tick == e.tick; k++)
      if (t.events[k].type == Event::Note && t.events[k].id == e.id) { t.events.erase(t.events.begin() + k); break; }
    t.insert(e);
  }
}
void Groove::deleteNotes() {
  Lock l(mutex_); std::vector<Event> &ev = trackNow().events; bool any = false;
  for (size_t i = 0; i < ev.size(); i++) any |= ev[i].selected && ev[i].type == Event::Note;
  if (!any) return;
  mark();
  for (size_t i = ev.size(); i-- > 0;) if (ev[i].selected && ev[i].type == Event::Note) ev.erase(ev.begin() + i);
}

// ------------------------------------------------------------------ Q-Link

void Groove::turn(int k, float d) { if (k < 0 || k >= Knobs) return; Lock l(mutex_); knob_[k] = clampTo(knob_[k] + d, 0.0f, 1.0f); dirty_ = true; }
void Groove::nextCurve(int k) { if (k < 0 || k >= Knobs) return; Lock l(mutex_); curve_[k] = (curve_[k] + 1) % NCurves; dirty_ = true; }

// La manopola va da 0 a 1; la curva decide come arriva all'ER-301.
float Groove::shape(float x, int c) {
  const float K = 4.0f, D = 53.59815f;         // e^4 - 1: circa 35 dB di rapporto tra inizio e fine
  switch (c) {
    case Exponential: return (expf(K * x) - 1) / D;      // fine in basso, rapido in alto
    case Logarithmic: return logf(1 + D * x) / K;        // rapido in basso, fine in alto
    case Bipolar:     return 2 * x - 1;
    default:          return x;
  }
}

// ------------------------------------------------------------------ automazioni

bool (*Groove::jumps)(int) = [](int t) { return isMix(t) && (t - MixTarget) % MixValues == MixMute; };

void Groove::setAutomation(int m) { Lock l(mutex_); autoMode_ = clampTo(m, 0, 2); handsOff(); for (int i = 0; i < Writers; i++) writer_[i].until = -1; refresh_ = dirty_ = true; }
void Groove::setKnobsAuto(bool on) { Lock l(mutex_); knobsAuto_ = on; dirty_ = true; }

Groove::Live *Groove::live(int program, int target) {
  if (isShared(target)) program = -1;
  for (int i = 0; i < nLane_; i++) if (lane_[i].target == target && lane_[i].program == program) return &lane_[i];
  return 0;
}
// Un parametro cambia, dal sequencer. I piccoli passi si lisciano, i salti restano salti
void Groove::take(int frame, int program, int target, float v) {
  if (!fits(target, program)) return;
  Live *x = live(program, target);
  const bool made = !x;
  if (made) {
    if (nLane_ == MaxLive) return;
    x = &lane_[nLane_++];
    Live n = {isShared(target) ? -1 : program, target, v, v, true, true, false}; *x = n;
  }
  x->seen = true;
  if (x->manual) return;
  if (target <= Pressure) {
    const float k = target == PitchBend ? 16383 : 127;
    if ((made || lrintf(x->to * k) != lrintf(v * k)) && nMidi_ < MaxOut) { MidiHit h = {frame, program - FirstMidi, MidiParam, target, v}; midi_[nMidi_++] = h; }
    x->cur = x->to = v;
    return;
  }
  x->to = v;
  if (fabsf(v - x->cur) > 0.1f || jumps(target)) { x->fresh |= x->cur != v; x->cur = v; }
}
void Groove::drop() {
  for (int i = nLane_; i-- > 0;) {
    const Live x = lane_[i];
    if (x.seen || x.manual) continue;
    lane_[i] = lane_[--nLane_];
    if (x.target > Pressure) { ParamHit h = {x.program, x.target, -1}; param_[nParam_++] = h; }
    else if (x.target == PitchBend && x.to != 0.5f && nMidi_ < MaxOut + 64) { MidiHit h = {-1, x.program - FirstMidi, MidiParam, PitchBend, 0.5f}; midi_[nMidi_++] = h; }   // lo strumento non resta stonato
  }
}
int Groove::held(int target, float &v, int program) {
  Lock l(mutex_);
  const Live *x = live(program == -2 ? trackNow().program : program, target);
  if (x) v = x->to;
  return x ? 1 + x->manual : 0;
}
float Groove::manual(int target, bool *known) {
  Lock l(mutex_);
  if (known) *known = true;
  if (isAuto(target)) return aux_[target - AutoTarget];
  std::map<int, float>::const_iterator i = manual_.find(trackNow().program * Targets / 256 + target);
  if (i != manual_.end()) return i->second;
  if (known) *known = target == PitchBend || target == Pressure || target == 1;
  return target == PitchBend || target == 10 || (target >= 70 && target < 80) ? 0.5f : target == 7 ? 100 / 127.0f : target == 11 ? 1 : 0;
}
void Groove::putPoint(Track &t, int tick, int target, float v) {
  for (size_t i = t.firstAt(tick); i < t.events.size() && t.events[i].tick == tick; i++)
    if (t.events[i].type == Event::Param && t.events[i].id == target) { t.events[i].value = v; return; }
  if (t.events.size() + 64 > t.events.capacity()) t.events.reserve(t.events.size() * 3 / 2 + 512);
  t.insert(Event::param(tick, target, v));
}
// La traccia di chi suona in quel canale: quella scelta, se e' una di loro, poi la prima con delle note
static int playerOf(const std::vector<Track> &t, const bool *feeds, int chosen) {
  auto plays = [&](int i) { return t[i].program >= 0 && t[i].program < Programs && feeds[t[i].program]; };
  if (chosen >= 0 && plays(chosen)) return chosen;
  int empty = -1;
  for (int i = 0; i < (int)t.size(); i++) if (plays(i)) {
    for (const Event &e : t[i].events) if (e.type == Event::Note) return i;
    if (empty < 0) empty = i;
  }
  return empty;
}
static bool automates(const Track &t, int target) { for (const Event &e : t.events) if (e.type == Event::Param && e.id == target) return true; return false; }
// Vero se l'automazione di quel punto puo' stare nella traccia k
static bool rightRow(const std::vector<Track> &t, const bool *feeds, int strip, int k) {
  return k < MaxTracks ? feeds[t[k].program] : k == MaxTracks + strip && playerOf(t, feeds, -1) < 0;
}
int Groove::homeOf(int target, const Feeds &feeds) {
  Lock l(mutex_);
  if (!isShared(target)) return track_;
  const std::vector<Track> &t = seqNow().tracks;
  const int strip = stripOf(target);
  if (strip < 0) {                                       // auto1-16 dell'ER-301: dove ci sono gia', se no nella traccia scelta
    if (automates(t[track_], target)) return track_;
    for (int i = 0; i < MaxTracks; i++) if (automates(t[i], target)) return i;
    return track_;
  }
  if (rightRow(t, feeds[strip], strip, track_) && automates(t[track_], target)) return track_;
  for (int i = 0; i < (int)t.size(); i++) if (automates(t[i], target) && rightRow(t, feeds[strip], strip, i)) return i;
  const int p = playerOf(t, feeds[strip], track_);
  return p < 0 ? MaxTracks + strip : p;
}
void Groove::viewLanes(int row) { Lock l(mutex_); view_ = row >= MaxTracks && row < Rows ? row : -1; }
int Groove::gather(const Feeds &feeds) {
  Lock l(mutex_);
  if (player_.playing()) return 0;
  int moved = 0;
  for (Sequence &s : project_.sequences) for (int k = 0; k < (int)s.tracks.size(); k++) {
    std::vector<int> seen;
    for (const Event &e : s.tracks[k].events)
      if (e.type == Event::Param && stripOf(e.id) >= 0 && std::find(seen.begin(), seen.end(), e.id) == seen.end()) seen.push_back(e.id);
    for (int target : seen) {
      const int strip = stripOf(target);
      const bool *f = feeds[strip];
      if (rightRow(s.tracks, f, strip, k)) continue;                      // e' gia' al suo posto
      const int p = playerOf(s.tracks, f, -1), to = p < 0 ? MaxTracks + strip : p;
      // Se anche di la' ce n'e' una si uniscono come gia' suonavano: allo stesso tick vale la traccia piu' avanti
      Track &a = s.tracks[k], &b = s.tracks[to];
      const bool both = automates(b, target);
      for (const Event &e : a.events) {
        if (e.type != Event::Param || e.id != target) continue;
        if (both) {
          size_t i = b.firstAt(e.tick);
          while (i < b.events.size() && b.events[i].tick == e.tick && (b.events[i].type != Event::Param || b.events[i].id != target)) i++;
          if (i < b.events.size() && b.events[i].tick == e.tick) { if (k > to) b.events[i].value = e.value; continue; }
          b.insert(e);
        }
        else b.events.push_back(e);
      }
      b.sort();
      a.events.erase(std::remove_if(a.events.begin(), a.events.end(), [&](const Event &e) { return e.type == Event::Param && e.id == target; }), a.events.end());
      for (int q = 0; q < Knobs; q++) if (a.knob[q] == target) a.knob[q] = -1;
      moved++;
    }
  }
  if (moved) dirty_ = refresh_ = true;
  return moved;
}
// La rotella muove il BendNow di BEZIER e di FOGG, e il program intero nel campionatore
int Groove::bendTarget(int program) {
  return isSampler(program) ? samplerTarget(AllPads, Bend) : isSynth(program) ? SynthParam + SynthBend : isFogg(program) ? FoggParam + FoggBend : -1;
}
bool Groove::control(int target, float v, float before, bool send, int home) {
  if (target < 0 || target >= Targets) return false;
  v = clampTo(v, 0.0f, 1.0f);
  Lock l(mutex_);
  // Un parametro di program si scrive nella traccia scelta, o in quella indicata (una manopola MIDI legata a un altro program)
  if (home < 0 || home >= (int)seqNow().tracks.size() || (!isShared(target) && home >= MaxTracks)) home = track_;
  const int program = isShared(target) ? trackNow().program : seqNow().tracks[home].program;
  if (!fits(target, program)) return false;
  Track &t = seqNow().tracks[home];
  if (erase_ && !player_.playing()) {
    std::vector<Event> &ev = t.events;
    bool any = false;
    for (size_t i = 0; i < ev.size(); i++) any |= ev[i].type == Event::Param && ev[i].id == target;
    if (any) mark();
    for (size_t i = ev.size(); i-- > 0;) if (ev[i].type == Event::Param && ev[i].id == target) ev.erase(ev.begin() + i);
    return true;
  }
  if (player_.playing() && (erase_ || autoMode_ == AutoWrite)) {
    Sequence &s = seqNow();
    Writer *w = 0;
    for (int i = 0; i < Writers; i++) if (writer_[i].track == home && writer_[i].target == target && writer_[i].sequence == player_.sequence()) w = &writer_[i];
    const bool begins = !w || samples_ > w->until || w->wipe != erase_;
    if (!w) { w = writer_; for (int i = 1; i < Writers; i++) if (writer_[i].until < w->until) w = &writer_[i]; }
    int a, b, q = player_.tick();
    if (region(s, a, b) && q == b) q = a;
    if (q >= s.length()) q = 0;
    if (Live *x = live(program, target)) x->manual = false;
    if (begins) {
      if (rec_) markTake(); else mark();
      bool any = false;
      const std::vector<Event> &ev = t.events;
      for (size_t i = 0; i < ev.size() && !any; i++) any = ev[i].type == Event::Param && ev[i].id == target;
      if (!any && !erase_ && before >= 0 && q > 0) putPoint(t, 0, target, before);   // fino a qui vale cio' che si sentiva
    }
    w->track = home; w->target = target; w->sequence = player_.sequence(); w->last = q; w->until = samples_ + (int64_t)(sr_ * 0.5); w->wipe = erase_;
    if (!erase_) putPoint(t, q, target, v);
    dirty_ = true;
    return true;
  }
  if (isAuto(target)) { aux_[target - AutoTarget] = v; dirty_ = true; }
  else if (target <= Pressure) {
    manual_[program * Targets / 256 + target] = v;
    if (send && nNow_ < 64) { Out o = {-1, program, target, v}; now_[nNow_++] = o; }
  }
  else if (target == bendTarget(program) && nNow_ < 62) {      // la rotella di una tastiera, dal vivo
    if (bent_ >= 0 && bent_ != program) { Out o = {-1, bent_, bendTarget(bent_), -1}; now_[nNow_++] = o; }
    Out o = {-1, program, target, v == 0.5f ? -1 : v}; now_[nNow_++] = o;
    bent_ = v == 0.5f ? -1 : program;
  }
  return false;
}
bool Groove::touch(int target, float v, float before, int home) {
  if (control(target, v, before, true, home)) return true;
  if (target < MixTarget || !fits(target, trackProgram())) return false;
  Lock l(mutex_);
  if (erase_) return false;
  Live *x = live(trackNow().program, target);
  if (!x) {
    if (nLane_ == MaxLive) return false;
    x = &lane_[nLane_++];
    Live n = {isShared(target) ? -1 : trackNow().program, target, v, v, false, true, true}; *x = n;
  }
  x->manual = true;
  x->to = clampTo(v, 0.0f, 1.0f);
  if (jumps(target) && x->cur != x->to) { x->cur = x->to; x->fresh = true; }
  return false;
}
int Groove::knobTarget(int k) { Lock l(mutex_); return k >= 0 && k < Knobs ? laneNow().knob[k] : -1; }
void Groove::setKnobTarget(int k, int target) { Lock l(mutex_); if (k >= 0 && k < Knobs && target < Targets) laneNow().knob[k] = target; dirty_ = true; }
int Groove::lanes(LaneView *out, int max) {
  Lock l(mutex_); const std::vector<Event> &ev = laneNow().events; int n = 0;
  for (size_t i = 0; i < ev.size(); i++) {
    if (ev[i].type != Event::Param) continue;
    int k = 0;
    while (k < n && out[k].target != ev[i].id) k++;
    if (k < n) out[k].points++;
    else if (n < max) { LaneView v = {ev[i].id, 1, laneRow()}; out[n++] = v; }
  }
  return n;
}
int Groove::lanesElsewhere(LaneView *out, int max) {
  Lock l(mutex_); const std::vector<Track> &t = seqNow().tracks; int n = 0;
  for (int k = 0; k < (int)t.size(); k++) {
    if (k == laneRow()) continue;
    const int from = n;
    for (const Event &e : t[k].events) {
      if (e.type != Event::Param || !isShared(e.id)) continue;
      int i = from;
      while (i < n && out[i].target != e.id) i++;
      if (i < n) out[i].points++;
      else if (n < max) { LaneView v = {e.id, 1, k}; out[n++] = v; }
    }
  }
  return n;
}
int Groove::points(int target, PointView *out, int max, int from, int to) {
  Lock l(mutex_); const std::vector<Event> &ev = laneNow().events; int n = 0;
  if (max < 1) return 0;
  const Event *before = 0, *last = 0;
  for (size_t i = 0; i < ev.size(); i++) if (ev[i].type == Event::Param && ev[i].id == target) { last = &ev[i]; if (ev[i].tick <= from) before = &ev[i]; }
  if (!last) return 0;
  PointView p = {from, before ? before->value : last->value}; out[n++] = p;      // in giro: prima del primo punto vale l'ultimo
  for (size_t i = 0; i < ev.size() && n < max && ev[i].tick < to; i++)
    if (ev[i].type == Event::Param && ev[i].id == target && ev[i].tick > from) { PointView q = {ev[i].tick, ev[i].value}; out[n++] = q; }
  return n;
}
void Groove::edited(int target) {
  dirty_ = true;
  if (!player_.playing() || autoMode_ == AutoOff || seqIndex() != player_.sequence()) return;
  if (target <= Pressure) { refresh_ = true; return; }
  const std::vector<Event> &ev = laneNow().events;
  const Event *before = 0, *last = 0;
  for (size_t i = 0; i < ev.size(); i++) if (ev[i].type == Event::Param && ev[i].id == target) { last = &ev[i]; if (ev[i].tick <= player_.tick()) before = &ev[i]; }
  if (last) take(0, laneNow().program, target, (before ? before : last)->value);
  else if (Live *x = live(laneNow().program, target)) x->seen = false;
}
static void removePoints(Track &t, int target, int from, int to) {   // [from, to)
  std::vector<Event> &ev = t.events;
  size_t k = t.firstAt(from), o = k;
  for (; k < ev.size(); k++) if (ev[k].tick >= to || ev[k].type != Event::Param || ev[k].id != target) { if (o != k) ev[o] = ev[k]; o++; }
  ev.erase(ev.begin() + o, ev.end());
}
void Groove::drawPoints(int target, int t0, float v0, int t1, float v1, bool first) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = laneNow();
  if (!fits(target, t.program)) return;
  if (first) mark();
  if (t1 < t0) { std::swap(t0, t1); std::swap(v0, v1); }
  const int step = 40, end = s.length() - 1;
  t0 = clampTo(t0, 0, end); t1 = clampTo(t1, 0, end);
  removePoints(t, target, t0, t1 + 1);
  for (int q = t0;; q = std::min(q + step, t1)) {
    const float v = t1 > t0 ? v0 + (v1 - v0) * (q - t0) / (t1 - t0) : v1;
    t.events.push_back(Event::param(q, target, clampTo(v, 0.0f, 1.0f)));
    if (q >= t1) break;
  }
  t.sort();
  edited(target);
}
void Groove::drawStep(int target, int tick, float v, bool first) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = laneNow();
  if (!fits(target, t.program) || tick < 0 || tick >= s.length()) return;
  if (first) mark();
  int q = s.unwarp(tick);
  if (!s.onGrid(q, stepTicks())) q = s.prevGrid(q, stepTicks());
  const int a = s.warp(q), n = s.nextGrid(q, stepTicks()), b = n >= s.length() ? s.length() : s.warp(n);
  // Il passo dopo resta com'era
  float after = -1; bool there = false;
  for (size_t i = 0; i < t.events.size() && t.events[i].tick <= b; i++)
    if (t.events[i].type == Event::Param && t.events[i].id == target) { after = t.events[i].value; there = t.events[i].tick == b; }
  if (after < 0) for (size_t i = t.events.size(); i-- > 0 && after < 0;) if (t.events[i].type == Event::Param && t.events[i].id == target) after = t.events[i].value;
  removePoints(t, target, a, b);
  putPoint(t, a, target, clampTo(v, 0.0f, 1.0f));
  if (after >= 0 && !there && b < s.length()) putPoint(t, b, target, after);
  edited(target);
}
void Groove::erasePoints(int target, int from, int to, bool first) {
  Lock l(mutex_);
  if (first) mark();
  removePoints(laneNow(), target, from, to);
  edited(target);
}
void Groove::copyLane(int target) {
  Lock l(mutex_); const std::vector<Event> &ev = laneNow().events;
  laneClip_.clear(); laneClipLength_ = seqNow().length();
  for (size_t i = 0; i < ev.size(); i++) if (ev[i].type == Event::Param && ev[i].id == target) laneClip_.push_back(ev[i]);
}
bool Groove::pasteLane(int target) {                 // in una sequenza piu' lunga si ripete
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = laneNow();
  if (laneClip_.empty() || !fits(target, t.program)) return false;
  mark();
  removePoints(t, target, 0, s.length());
  for (int at = 0; at < s.length(); at += laneClipLength_)
    for (size_t i = 0; i < laneClip_.size(); i++) if (at + laneClip_[i].tick < s.length()) t.events.push_back(Event::param(at + laneClip_[i].tick, target, laneClip_[i].value));
  t.sort();
  return true;
}

// ------------------------------------------------------------------ elenco

int Groove::cursorNow() { return (player_.playing() ? player_.tick() : step_.active() ? step_.position() : stopTick_) % seqNow().length(); }
int Groove::hereRow(int f) {
  int row = -1, n = 0;
  for (Event &e : laneNow().events) { if (e.here && listed(e, f)) row = n; e.here = false; n += listed(e, f); }
  return row;
}
int Groove::steps(int f, int from, StepView *out, int max, StepInfo &o) {
  Lock l(mutex_); const Sequence &s = seqNow(); const int at = cursorNow(); int n = 0;
  o.total = o.selected = 0; o.now = -1;
  for (const Event &e : laneNow().events) {
    if (!listed(e, f)) continue;
    if ((e.type == Event::Note ? s.heard(e) : e.tick) <= at) o.now = o.total;
    if (o.total >= from && n < max) {
      const Position p = s.position(e.tick);
      StepView v = {e.type == Event::Note, e.tick, e.duration, e.id, e.chance, p.bar, p.beat, p.tick, e.value, e.selected, e.free, e.fired}; out[n++] = v;
    }
    o.total++; o.selected += e.selected;
  }
  return n;
}
int Groove::stepAt(int f, int tick) {
  Lock l(mutex_); int n = 0;
  for (const Event &e : laneNow().events) if (listed(e, f)) { if (e.tick >= tick) return n; n++; }
  return std::max(0, n - 1);
}
void Groove::stepSelect(int f, int a, int b, int mode) {
  Lock l(mutex_); int n = 0;
  if (mode == 2 && a > b) std::swap(a, b);
  for (Event &e : laneNow().events) {
    const bool in = listed(e, f);
    if (mode == 1) { if (in && n == a) e.selected = !e.selected; }
    else e.selected = in && (mode == 3 || (mode == 2 && n >= a && n <= b));
    n += in;
  }
}
int Groove::stepEdit(int f, int row, int what, int d, float dv, bool fine) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = laneNow(); std::vector<Event> &ev = t.events;
  int n = 0, cur = -1, first = -1; bool any = false;
  for (size_t i = 0; i < ev.size(); i++) if (listed(ev[i], f)) { if (n++ == row) cur = (int)i; if (ev[i].selected && !any) { any = true; first = (int)i; } }
  if (cur < 0) return -1;
  const int lead = any && !ev[cur].selected ? first : cur, hi = topNote(t.program);
  auto mine = [&](size_t i) { return any ? ev[i].selected && listed(ev[i], f) : (int)i == cur; };
  const int key = 1000 + row * 8 + what;
  if (what == StepTime) {
    int by = d;
    const int len = s.length();
    int lo = len, up = 0;
    for (size_t i = 0; i < ev.size(); i++) if (mine(i)) { lo = std::min(lo, ev[i].tick); up = std::max(up, ev[i].tick); }
    if (!fine) {
      // Sulla griglia di T.C.: un evento "free" sta dove si sente, quindi segue la griglia gia' spostata dallo swing
      const Event &e = ev[lead]; const int g = stepTicks(); int at = e.free ? s.unwarp(e.tick) : e.tick;
      auto heard = [&](int q) { return e.free ? s.warp(q) : q; };
      const int now = e.tick;
      for (int k = 0; k < abs(d); k++) {
        const int was = at;
        if (d > 0) { at = s.nextGrid(at, g); if (!k && heard(at) <= now && at < len) at = s.nextGrid(at, g); if (at >= len) { at = was; break; } }
        else { if (at <= 0) break; at = s.prevGrid(at, g); if (!k && heard(at) >= now && at > 0) at = s.prevGrid(at, g); }
      }
      by = (d > 0 ? std::max(heard(at), now) : std::min(heard(at), now)) - now;
      if (lo + by < 0 || up + by >= len) by = 0;
    }
    else by = clampTo(by, -lo, len - 1 - up);
    if (!by) return row;
    mark(key);
    ev[cur].here = true;
    for (size_t i = 0; i < ev.size(); i++) if (mine(i)) ev[i].tick += by;      // "here" non cambia: si puo' riordinare dopo
    t.sort();
    return hereRow(f);
  }
  if (what == StepNote) {
    int lo = 127, up = 0; bool notes = false;
    for (size_t i = 0; i < ev.size(); i++) if (mine(i) && ev[i].type == Event::Note) { notes = true; lo = std::min(lo, ev[i].id); up = std::max(up, ev[i].id); }
    if (!notes) return -1;
    d = clampTo(d, -lo, std::max(hi - up, -lo));
    if (!d) return row;
  }
  bool can = false;
  for (size_t i = 0; i < ev.size(); i++) can |= mine(i) && (what == StepValue || ev[i].type == Event::Note);
  if (!can) return -1;
  mark(key);
  for (size_t i = 0; i < ev.size(); i++) {
    if (!mine(i)) continue;
    Event &e = ev[i];
    if (e.type == Event::Param) { if (what == StepValue) e.value = clampTo(e.value + dv, 0.0f, 1.0f); continue; }
    if (what == StepNote) e.id += d;
    else if (what == StepValue) e.value = clampTo((float)(floor(e.value * 127 + 0.5) + d) / 127.0f, 1 / 127.0f, 1.0f);
    else if (what == StepLength) e.duration = clampTo(e.duration + (fine ? d : d * 10), 1, s.length());
    else e.chance = (short)clampTo(e.chance + d, 0, ChanceMax);
  }
  return row;
}
int Groove::stepNew(int f, int target, int note, float v) {
  Lock l(mutex_); Sequence &s = seqNow(); Track &t = laneNow(); const int g = stepTicks(), len = s.length();
  const bool param = target >= 0;
  if (param ? !fits(target, t.program) : laneRow() >= MaxTracks || note < 0 || note > topNote(t.program)) return -1;
  int at = cursorNow();
  if (!tcOff_) { const int u = s.unwarp(at), q = s.onGrid(u, g) ? u : s.prevGrid(u, g); at = param ? s.warp(q) : q; }      // con T.C. il punto di griglia di quel momento
  // Dove ce n'e' gia' uno uguale si va al passo dopo
  auto taken = [&](int q) { for (size_t i = t.firstAt(q); i < t.events.size() && t.events[i].tick == q; i++) if (param ? t.events[i].type == Event::Param && t.events[i].id == target : t.events[i].type == Event::Note && t.events[i].id == note) return true; return false; };
  while (at < len && taken(at)) at = s.nextGrid(at, g);
  if (at >= len) return -1;
  mark();
  if (param) for (const Event &e : t.events) { if (e.type != Event::Param || e.id != target) continue; if (e.tick <= at || v < 0) v = e.value; }     // il valore che c'e' in quel punto
  for (Event &e : t.events) e.selected = false;
  Event e = param ? Event::param(at, target, clampTo(v, 0.0f, 1.0f)) : Event::note(at, note, clampTo(v, 1 / 127.0f, 1.0f), std::max(1, g * 9 / 10));
  e.here = true;
  t.insert(e);
  return hereRow(f);
}
int Groove::stepDelete(int f, int row) {
  Lock l(mutex_); std::vector<Event> &ev = laneNow().events; int n = 0, count = 0; bool any = false;
  for (const Event &e : ev) { any |= e.selected && listed(e, f); n += listed(e, f); }
  if (row < 0 || (row >= n && !any)) return 0;
  mark(); n = 0;
  size_t o = 0;
  for (size_t i = 0; i < ev.size(); i++) {
    const bool in = listed(ev[i], f), gone = in && (any ? ev[i].selected : n == row);
    n += in; count += gone;
    if (!gone) { if (o != i) ev[o] = ev[i]; o++; }
  }
  ev.erase(ev.begin() + o, ev.end());
  return count;
}
int Groove::stepCopy(int f, int row) {
  Lock l(mutex_); const std::vector<Event> &ev = laneNow().events; int n = 0; bool any = false;
  for (const Event &e : ev) any |= e.selected && listed(e, f);
  std::vector<Event> c;
  for (const Event &e : ev) { if (!listed(e, f)) continue; if (any ? e.selected : n == row) c.push_back(e); n++; }
  if (!c.empty()) stepClip_.swap(c);
  return c.empty() && stepClip_.empty() ? 0 : (int)stepClip_.size();
}
int Groove::stepPaste() {
  Lock l(mutex_); if (stepClip_.empty()) return 0;
  Sequence &s = seqNow(); Track &t = laneNow(); const int by = cursorNow() - stepClip_[0].tick, hi = topNote(t.program); const bool ghost = laneRow() >= MaxTracks;
  std::vector<Event> c;
  for (Event e : stepClip_) {
    e.tick += by; e.selected = true; e.fresh = e.here = false;
    if (e.tick < 0 || e.tick >= s.length()) continue;
    if (e.type == Event::Note ? ghost || e.id > hi : !fits(e.id, t.program) || (ghost && stripOf(e.id) != laneRow() - MaxTracks)) continue;
    c.push_back(e);
  }
  if (c.empty()) return 0;
  mark();
  for (Event &e : t.events) e.selected = false;
  for (const Event &e : c) {
    for (size_t k = t.firstAt(e.tick); k < t.events.size() && t.events[k].tick == e.tick; k++)
      if (t.events[k].type == e.type && t.events[k].id == e.id) { t.events.erase(t.events.begin() + k); break; }
    t.insert(e);
  }
  return (int)c.size();
}

// ------------------------------------------------------------------ lettura

void Groove::state(GrooveState &o) {
  Lock l(mutex_);
  Sequence &s = seqNow(); Track &t = trackNow();
  o.playing = player_.playing(); o.erase = erase_; o.repeat = repeat_ || anyRepeat(); o.full = full_; o.levels = levels_;
  o.bpmFromSeq = bpmFromSeq_; o.countIn = countIn_; o.rec = rec_; o.padMode = mode_; o.bank = bank_; o.hold = hold_;
  o.sequence = seqIndex(); o.pending = player_.pending(); o.track = track_; o.lane = laneRow(); o.program = t.program;
  o.padSelected = isMelodic(t.program) ? noteSel_ : std::min(padSel_, topNote(t.program));
  o.tick = (o.playing ? player_.tick() : step_.active() ? step_.position() : stopTick_) % s.length();
  o.bar = s.barAt(o.tick); o.bars = s.barCount(); o.pos = s.position(o.tick); o.sig = s.signature(o.bar);
  o.firstKey = isMelodic(t.program) ? clampTo(root_[t.program] + count_[t.program] * (octave_ - 4), 0, 127) : 0;
  o.songOn = bouncing_ ? keepOn_ : songOn_; o.songPlays = songLive_ && (o.playing || armed_ || preroll_); o.song = bouncing_ ? keepSong_ : songIndex_; o.songStep = songStep_; o.songRep = songRep_;
  o.songSteps = (int)songs_[songIndex_].steps.size(); o.songReps = songStep_ < o.songSteps ? songs_[songIndex_].steps[songStep_].reps : 0;
  o.waiting = armed_;
  o.counting = preroll_ ? (preroll_ + o.sig.beatTicks() - 1) / o.sig.beatTicks() : 0;
  o.automation = autoMode_; o.knobsAuto = knobsAuto_;
  o.tcOff = tcOff_; o.step = stepTicks(); o.stepIndex = stepIndex_; o.swing = s.swing; o.swingGrid = s.swingGrid; o.loopFrom = s.loop ? s.loopFrom : -1; o.loopTo = s.loopTo;
  o.loop = s.loop; o.loopA = std::max(s.loopFrom, 0); o.loopB = s.loopFrom < 0 ? s.barCount() - 1 : std::min(s.loopTo, s.barCount() - 1);
  o.bpm = tempo(); o.when = when_; o.from = from_; o.octave = octave_; o.clickMode = clickMode_; o.pass = player_.pass();
  o.undo = (int)undo_.size(); o.redo = (int)redo_.size(); o.clipboard = (int)clip_.size();
  copyName(o.seqName, s.name); copyName(o.trackName, t.name);
  o.pendingName[0] = 0; if (o.pending >= 0) copyName(o.pendingName, project_.sequences[o.pending].name);
  memcpy(o.hits, isBanked(t.program) ? drumHits_[hitRow(t.program)] + 16 * bank_ : hits_, sizeof(hits_)); memcpy(o.trackHits, trackHits_, sizeof(trackHits_));
  const int base = bankBase(t.program);
  o.padMute = (unsigned)(t.padMute >> base) & 0xFFFF; o.hasNotes = 0; o.selection = 0;
  for (size_t i = 0; i < t.events.size(); i++) if (t.events[i].type == Event::Note) { if (!isBanked(t.program) || t.events[i].id >> 4 == bank_) o.hasNotes |= 1u << (t.events[i].id & 15); o.selection += t.events[i].selected; }
  for (int i = 0; i < Knobs; i++) { o.knob[i] = shape(knob_[i], curve_[i]); o.curve[i] = curve_[i]; }
  o.soloing = false;
  for (int i = 0; i < MaxTracks && !ownMutes(); i++) o.soloing |= s.tracks[i].solo;
  for (int i = 0; i < Pads; i++) {
    const Track &k = s.tracks[bank_ * 16 + i];
    o.seqUsed[i] = !emptySeq(project_.sequences[bank_ * 16 + i]);
    o.trackUsed[i] = !k.empty(); o.trackMuted[i] = mutedNow(s, bank_ * 16 + i); o.trackSolo[i] = k.solo && !ownMutes();
  }
}
int Groove::notes(NoteView *out, int max, int from, int to) {
  Lock l(mutex_); const std::vector<Event> &ev = trackNow().events; int n = 0;
  for (size_t i = 0; i < ev.size() && n < max; i++) {
    const Event &e = ev[i];
    if (e.tick >= to) break;
    if (e.type != Event::Note || e.tick + e.duration <= from) continue;
    NoteView v = {e.tick, e.duration, e.id, e.chance, e.value, e.selected, e.fired, e.free, e.parts, e.part}; out[n++] = v;
  }
  return n;
}
void Groove::trackView(int i, TrackView &v) {
  Lock l(mutex_); Sequence &s = seqNow(); const Track &t = s.tracks[clampTo(i, 0, MaxTracks - 1)];
  copyName(v.name, t.name); v.program = t.program; v.muted = mutedNow(s, clampTo(i, 0, MaxTracks - 1)); v.solo = t.solo && !ownMutes(); v.arp = arpOn(t); v.notes = (int)t.events.size();
  memset(v.map, 0, sizeof v.map);
  for (size_t k = 0; k < t.events.size(); k++) if (t.events[k].type == Event::Note) { int c = (int)((int64_t)t.events[k].tick * 64 / s.length()), h = 60 + (int)(t.events[k].value * 195); if (c >= 0 && c < 64 && h > v.map[c]) v.map[c] = (unsigned char)h; }
  for (const Clip &c : t.clips) for (int a = (int)((int64_t)c.tick * 64 / s.length()), b = std::min(63, (int)((c.tick + c.length() / c.per(samplesPerTick()) - 1) * 64 / s.length())); a <= b; a++) v.map[a] = 210;
}
void Groove::seqView(int i, SeqView &v) { Lock l(mutex_); const Sequence &s = project_.sequences[clampTo(i, 0, Sequences - 1)]; copyName(v.name, s.name); v.bars = s.barCount(); v.used = !emptySeq(s); }
void Groove::keysUsed(int *n) { Lock l(mutex_); memset(n, 0, 128 * sizeof *n); for (const Event &e : trackNow().events) if (e.type == Event::Note && e.id >= 0 && e.id < 128) n[e.id]++; }
int Groove::lowestNote() { Lock l(mutex_); int m = -1; const std::vector<Event> &ev = trackNow().events; for (size_t i = 0; i < ev.size(); i++) if (ev[i].type == Event::Note && (m < 0 || ev[i].id < m)) m = ev[i].id; return m; }
int Groove::bars() { Lock l(mutex_); return seqNow().barCount(); }
int Groove::barStart(int b) { Lock l(mutex_); return seqNow().barStart(clampTo(b, 0, seqNow().barCount())); }
TimeSig Groove::signature(int b) { Lock l(mutex_); return seqNow().signature(clampTo(b, 0, seqNow().barCount() - 1)); }

// ------------------------------------------------------------------ salvataggio

bool Groove::dirty() { Lock l(mutex_); return dirty_; }

// Il mutex si tiene solo per copiare una sequenza alla volta: scrivere il testo richiede millisecondi
// e il thread audio non puo' aspettarli.
bool Groove::save(const char *path) {
  std::string out;
  char b[500];
  std::unique_ptr<Sequence> copy(new Sequence(1, TimeSig(), Rows));
  for (int i = 0; i < Sequences; i++) {
    {
      Lock l(mutex_);
      if (!i) {
        dirty_ = false;
        int n = snprintf(b, sizeof b, "GROOVE 2\nbpm %.2f\ntempo %d\nnext %d %d\nclick %d %d\nstep %d %d\nactive %d %d\n", bpm_, bpmFromSeq_, when_, from_, clickMode_, countIn_, stepIndex_, tcOff_, seqIndex(), track_);
        snprintf(b + n, sizeof b - n, "knobs %.4f %.4f %.4f %.4f\ncurves %d %d %d %d\n", knob_[0], knob_[1], knob_[2], knob_[3], curve_[0], curve_[1], curve_[2], curve_[3]);
        n = (int)strlen(b);
        snprintf(b + n, sizeof b - n, "automation %d %d\naux", autoMode_, knobsAuto_);
        for (int k = 0; k < Autos; k++) { n = (int)strlen(b); snprintf(b + n, sizeof b - n, " %.4f", aux_[k]); }
        n = (int)strlen(b); snprintf(b + n, sizeof b - n, "\n");
      }
      *copy = project_.sequences[i];
    }
    if (!i) out = b;
    const Sequence &s = *copy;
    snprintf(b, sizeof b, "seq %d %d %.2f %d %d %d %d%s\n", i, s.barCount(), s.bpm, s.swing, s.swingGrid, s.loopFrom, s.loopTo, s.loop ? "" : " 0"); out += b;
      out += "name " + s.name + "\n";
      for (int k = 0; k < s.barCount(); k++) if (s.signature(k).num != 4 || s.signature(k).den != 4) { snprintf(b, sizeof b, "bar %d %d %d\n", k, s.signature(k).num, s.signature(k).den); out += b; }
      for (int t = 0; t < MaxTracks; t++) {
        const Track &k = s.tracks[t];
        snprintf(b, sizeof b, "track %d %d %d %d %llu\n", t, k.program, k.muted, k.solo, (unsigned long long)k.padMute);
        char d[24]; snprintf(d, sizeof d, "Track%02d", t + 1);
        bool plain = k.empty() && !k.muted && !k.solo && !k.padMute && k.name == d && k.program == (t >= 1 && t <= Voices ? t : 0) && k.arp == ArpSet();
        const bool knobs = k.knob[0] >= 0 || k.knob[1] >= 0 || k.knob[2] >= 0 || k.knob[3] >= 0;
        if (plain && !knobs) continue;
        out += b; out += "tname " + k.name + "\n";
        if (!(k.arp == ArpSet())) { snprintf(b, sizeof b, "arp %d %d %d %d %d %d\n", k.arp.on, k.arp.mode, k.arp.rate, k.arp.octaves, k.arp.gate, k.arp.latch); out += b; }
        if (knobs) { snprintf(b, sizeof b, "qlinks %d %d %d %d\n", k.knob[0], k.knob[1], k.knob[2], k.knob[3]); out += b; }
        for (size_t e = 0; e < k.events.size(); e++) {
          const Event &v = k.events[e];
          if (v.type == Event::Note) {
            if (v.parts > 1) snprintf(b, sizeof b, "n %d %d %d %.4f %d %d %d %d %d %d\n", v.tick, v.duration, v.id, v.value, v.chance, v.free ? 1 : 0, v.parts, v.part, v.whole, v.span);
            else snprintf(b, sizeof b, v.free ? "n %d %d %d %.4f %d 1\n" : "n %d %d %d %.4f %d\n", v.tick, v.duration, v.id, v.value, v.chance);
            out += b;
          }
          else { snprintf(b, sizeof b, "p %d %d %.5f\n", v.tick, v.id, v.value); out += b; }
        }
        for (const Clip &c : k.clips) { snprintf(b, sizeof b, c.beat > 0 ? "clip %d %d %lld %lld %d %d %.4f %.6f\n" : "clip %d %d %lld %lld %d %d %.4f\n", c.take, c.tick, (long long)c.from, (long long)c.to, c.in, c.out, c.gain, c.beat); out += b; }
      }
      for (int t = MaxTracks; t < Rows; t++) {        // le tracce fantasma del mixer, solo quelle usate
        const Track &k = s.tracks[t];
        if (k.events.empty()) continue;
        snprintf(b, sizeof b, "ghost %d\nqlinks %d %d %d %d\n", t - MaxTracks, k.knob[0], k.knob[1], k.knob[2], k.knob[3]); out += b;
        for (const Event &v : k.events) if (v.type == Event::Param) { snprintf(b, sizeof b, "p %d %d %.5f\n", v.tick, v.id, v.value); out += b; }
      }
    }
  {
    int on, at; std::vector<Song> songs;
    { Lock l(mutex_); on = bouncing_ ? keepOn_ : songOn_; at = bouncing_ ? keepSong_ : songIndex_; songs.assign(songs_, songs_ + Songs); }
    snprintf(b, sizeof b, "songmode %d %d\n", on, at); out += b;
    for (int i = 0; i < Songs; i++) {
      const Song &s = songs[i];
      if (s.steps.empty() && s.name.empty()) continue;
      snprintf(b, sizeof b, "song %d %d\n", i, s.loopTo); out += b;
      out += "sname " + s.name + "\n";
      for (size_t k = 0; k < s.steps.size(); k++) { snprintf(b, sizeof b, "part %d %d %d %llu\n", s.steps[k].seq, s.steps[k].reps, (int)s.steps[k].own, (unsigned long long)s.steps[k].mutes); out += b; }
    }
  }
  out += "end\n";
  std::string tmp = std::string(path) + ".tmp";
  FILE *f = fopen(tmp.c_str(), "wb");
  bool ok = f && fwrite(out.data(), 1, out.size(), f) == out.size();
  if (f) ok = fclose(f) == 0 && ok;
  if (ok) { remove(path); ok = rename(tmp.c_str(), path) == 0; }
  if (!ok) { Lock l(mutex_); dirty_ = true; }
  return ok;
}

// Progetto nuovo: sequenze vuote e impostazioni di partenza. I Q-Link restano dove sono.
void Groove::clearAll() {
  Project p; p.sequences.reserve(Sequences);
  for (int i = 0; i < Sequences; i++) { p.sequences.push_back(Sequence(2, TimeSig(), Rows)); initSequence(p.sequences.back(), i); }
  std::vector<Snap> u, r;                  // la memoria vecchia si libera dopo aver lasciato il mutex
  Lock l(mutex_);
  if (player_.playing()) player_.stop(*this);
  preroll_ = 0; armed_ = false; soft_ = true; rec_ = 0; step_.end(); endHeld(); arpStopAll(0); handsOff(); hushClips_ = true; tapeEnd_ = tape_.on ? 0 : -1; tapeSeq_ = -1; clipClip_.take = 0;
  project_.sequences.swap(p.sequences);
  bpm_ = 120; bpmFromSeq_ = false; player_.setMasterTempo(bpm_);
  current_ = track_ = stopTick_ = 0; view_ = -1; undo_.swap(u); redo_.swap(r); undoKey_ = 0; dirty_ = refresh_ = true;
  songLeave(); songOn_ = false; songIndex_ = songStep_ = songRep_ = 0; for (int i = 0; i < Songs; i++) songs_[i] = Song();
  autoMode_ = AutoRead; knobsAuto_ = false; memset(aux_, 0, sizeof aux_); manual_.clear();
  for (int i = 0; i < Writers; i++) writer_[i].until = -1;
}

bool Groove::load(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) { f = fopen((std::string(path) + ".tmp").c_str(), "rb"); if (!f) return false; }
  Project p; p.sequences.reserve(Sequences);
  char line[200]; double bpm = 120; int when = 1, from = 1, src = 0, click = 1, count = 1, step = 3, as = 0, at = 0, version = 0, tr = -1, bar = 0; unsigned muted = 0;
  float k[Knobs] = {0, 0, 0, 0}; int cu[Knobs] = {0, 0, 0, 0}; bool tcOff = false, end = false, bad = false; int am = AutoRead, ka = 0; float ax[Autos] = {}; Song songs[Songs]; int songAt = -1, songOn = 0, songNow = 0;
  while (fgets(line, sizeof line, f) && !bad && !end) {
    int a, b, c, d, e, g, r[4]; unsigned u; unsigned long long w; float v; double x;
    line[strcspn(line, "\r\n")] = 0;
    Sequence *s = p.sequences.empty() ? 0 : &p.sequences.back();
    if (sscanf(line, "GROOVE %d", &a) == 1) version = a;
    else if (sscanf(line, "bpm %lf", &x) == 1) bpm = x;
    else if (sscanf(line, "tempo %d", &a) == 1) src = a;
    else if (sscanf(line, "next %d %d", &a, &b) == 2) { when = a; from = b; }
    else if (sscanf(line, "click %d %d", &a, &b) == 2) { click = a; count = b; }
    else if ((b = 0, sscanf(line, "step %d %d", &a, &b) >= 1)) { step = a; tcOff = b != 0; }
    else if (sscanf(line, "active %d %d", &a, &b) == 2) { as = a; at = b; }
    else if (sscanf(line, "muted %u", &u) == 1) muted = u;
    else if (sscanf(line, "curves %d %d %d %d", &a, &b, &c, &d) == 4) { cu[0] = a; cu[1] = b; cu[2] = c; cu[3] = d; }
    else if (!strncmp(line, "knobs ", 6)) sscanf(line, "knobs %f %f %f %f", k, k + 1, k + 2, k + 3);
    else if (sscanf(line, "automation %d %d", &a, &b) == 2) { am = a; ka = b; }
    else if (!strncmp(line, "aux", 3)) { char *p = line + 3; for (int i = 0; i < Autos; i++) { const float q = strtof(p, &p); ax[i] = q >= 0 && q <= 1 ? q : 0; } }
    else if (tr >= 0 && s && sscanf(line, "qlinks %d %d %d %d", &a, &b, &c, &d) == 4) { const int q[4] = {a, b, c, d}; for (int i = 0; i < 4; i++) s->tracks[tr].knob[i] = q[i] >= 0 && q[i] < Targets ? q[i] : -1; }
    else if (tr >= 0 && tr < MaxTracks && s && sscanf(line, "arp %d %d %d %d %d %d", &a, &b, &c, &d, &e, &g) == 6) {
      ArpSet &q = s->tracks[tr].arp;
      q.on = a != 0; q.mode = (uint8_t)clampTo(b, 0, ArpSet::NModes - 1); q.rate = (uint8_t)clampTo(c, 0, ArpSet::NRates - 1); q.octaves = (uint8_t)clampTo(d, 1, (int)ArpSet::MaxOctaves); q.gate = (uint8_t)clampTo(e, 5, 100); q.latch = g != 0;
    }
    else if (sscanf(line, "songmode %d %d", &a, &b) == 2) { songOn = a; songNow = clampTo(b, 0, Songs - 1); }
    else if (sscanf(line, "song %d %d", &a, &b) == 2) { songAt = a >= 0 && a < Songs ? a : -1; if (songAt >= 0) songs[songAt].loopTo = b; }
    else if (!strncmp(line, "sname ", 6)) { if (songAt >= 0) songs[songAt].name = cleanName(line + 6); }
    else if (sscanf(line, "part %d %d %d %llu", &a, &b, &c, &w) == 4) { if (songAt >= 0 && a >= 0 && a < Sequences && (int)songs[songAt].steps.size() < MaxSongSteps) { SongStep q = {a, clampTo(b, 1, MaxReps), c != 0, w}; songs[songAt].steps.push_back(q); } }
    else if (!strncmp(line, "seq ", 4)) {
      int on = 1, n = sscanf(line, "seq %d %d %lf %d %d %d %d %d", &a, &b, &x, &c, &d, &e, &g, &on);
      if (n < 2 || a != (int)p.sequences.size() || a >= Sequences || b < 1 || b > MaxBars) { bad = true; break; }
      p.sequences.push_back(Sequence(b, TimeSig(), Rows)); s = &p.sequences.back(); initSequence(*s, a); bar = 0; tr = -1;
      if (n >= 7) { s->bpm = clampTo(x, 30.0, 300.0); s->swing = clampTo(c, 50, 75); s->swingGrid = d == G1_8 ? G1_8 : G1_16; s->loopFrom = clampTo(e, -1, b - 1); s->loopTo = clampTo(g, s->loopFrom, b - 1); s->loop = on != 0; }
      if (version == 1) s->tracks[0].padMute = muted & 0xFFFF;
    }
    else if (!strncmp(line, "end", 3)) end = true;
    else if (!s) continue;
    else if (!strncmp(line, "name ", 5)) s->name = cleanName(line + 5);
    else if (version == 1 && sscanf(line, "bar %d %d", &a, &b) == 2) { if (bar >= s->barCount() || !s->setSignature(bar++, TimeSig(a, b))) bad = true; }
    else if (sscanf(line, "bar %d %d %d", &a, &b, &c) == 3) { if (!s->setSignature(a, TimeSig(b, c))) bad = true; }
    else if (sscanf(line, "track %d %d %d %d %llu", &a, &b, &c, &d, &w) == 5) {
      if (a < 0 || a >= MaxTracks || b < 0 || b >= Programs) { bad = true; break; }
      tr = a; Track &t = s->tracks[a]; t.program = b; t.muted = c != 0; t.solo = d != 0; t.padMute = w;
    }
    else if (sscanf(line, "ghost %d", &a) == 1) { if (a < 0 || a >= MixStrips) { bad = true; break; } tr = MaxTracks + a; }
    else if (tr >= 0 && !strncmp(line, "tname ", 6)) s->tracks[tr].name = cleanName(line + 6);
    else if (tr >= 0 && tr < MaxTracks && (e = r[0] = 0, sscanf(line, "n %d %d %d %f %d %d %d %d %d %d", &a, &b, &c, &v, &d, &e, r, r + 1, r + 2, r + 3) >= 5)) {
      if (a < 0 || a >= s->length() || b < 1 || c < 0 || c > 127 || !(v >= 0 && v <= 1) || d < 0 || d > ChanceMax) { bad = true; break; }
      Event ev = Event::note(a, c, v, b); ev.chance = (short)d; ev.free = e == 1;
      if (r[0] >= 2 && r[0] <= 16 && r[1] >= 0 && r[1] < r[0] && r[2] > 0 && r[3] > 0 && r[3] <= s->length()) { ev.parts = (short)r[0]; ev.part = (short)r[1]; ev.whole = r[2]; ev.span = r[3]; }
      s->tracks[tr].events.push_back(ev);
    }
    else if (tr >= 0 && tr < MaxTracks && !strncmp(line, "clip ", 5)) {
      Clip c; long long from, to;
      c.beat = 0;
      if (sscanf(line, "clip %d %d %lld %lld %d %d %f %f", &c.take, &c.tick, &from, &to, &c.in, &c.out, &c.gain, &c.beat) < 7 || !(c.beat >= 0 && c.beat <= 10000) || c.take < 1 || c.tick < 0 || c.tick >= s->length() || from < 0 || to <= from || c.in < 0 || c.out < 0 || !(c.gain >= 0 && c.gain <= 16)) { bad = true; break; }
      c.from = from; c.to = to; s->tracks[tr].clips.push_back(c);
    }
    else if (tr >= 0 && sscanf(line, "p %d %d %f", &a, &b, &v) == 3) {
      if (a < 0 || a >= s->length() || b < 0 || b >= Targets || !(v >= 0 && v <= 1)) { bad = true; break; }
      s->tracks[tr].events.push_back(Event::param(a, b, v));
    }
    else if (version == 1 && sscanf(line, "note %d %d %d %d %f", &a, &b, &c, &d, &v) == 5) {
      if (a < 0 || a > 1 || b < 0 || b >= s->length() || c < 1 || d < 0 || d > (a ? 127 : 15) || !(v >= 0 && v <= 1)) { bad = true; break; }
      s->tracks[a].events.push_back(Event::note(b, d, v, c));
    }
  }
  fclose(f);
  if (version < 1 || version > 2 || !end || bad || p.sequences.empty()) return false;
  for (size_t i = 0; i < p.sequences.size(); i++) for (int t = 0; t < Rows; t++) p.sequences[i].tracks[t].sort();
  while ((int)p.sequences.size() < Sequences) { int i = (int)p.sequences.size(); p.sequences.push_back(Sequence(2, TimeSig(), Rows)); initSequence(p.sequences.back(), i); }
  Lock l(mutex_);
  if (player_.playing()) player_.stop(*this);
  preroll_ = 0; armed_ = false; soft_ = true; rec_ = 0; step_.end(); endHeld(); arpStopAll(0); handsOff(); hushClips_ = true; tapeEnd_ = tape_.on ? 0 : -1; tapeSeq_ = -1; clipClip_.take = 0;
  project_.sequences.swap(p.sequences);
  bpm_ = clampTo(bpm, 30.0, 300.0); bpmFromSeq_ = src != 0; player_.setMasterTempo(bpmFromSeq_ ? 0 : bpm_);
  when_ = clampTo(when, 0, NWhen - 1); from_ = from ? 1 : 0; clickMode_ = clampTo(click, 0, 2); countIn_ = count != 0; stepIndex_ = clampTo(step, 0, NSteps - 1); tcOff_ = tcOff;
  for (int i = 0; i < Knobs; i++) { knob_[i] = clampTo(k[i], 0.0f, 1.0f); curve_[i] = clampTo(cu[i], 0, NCurves - 1); }
  current_ = clampTo(as, 0, Sequences - 1); track_ = clampTo(at, 0, MaxTracks - 1); view_ = -1; stopTick_ = 0;
  undo_.clear(); redo_.clear(); undoKey_ = 0;
  songLeave(); songOn_ = songOn != 0; songIndex_ = songNow; songStep_ = songRep_ = 0;
  for (int i = 0; i < Songs; i++) { songs[i].loopTo = clampTo(songs[i].loopTo, -1, (int)songs[i].steps.size() - 1); std::swap(songs_[i], songs[i]); }
  autoMode_ = am == AutoOff ? AutoOff : AutoRead; knobsAuto_ = ka != 0; memcpy(aux_, ax, sizeof aux_); manual_.clear(); refresh_ = true;   // mai in WRITE da soli
  for (int i = 0; i < Writers; i++) writer_[i].until = -1;
  dirty_ = version == 1;                    // un progetto vecchio si riscrive nel formato nuovo
  return true;
}

// ------------------------------------------------------------------ audio

void Groove::emit(int frame, int dest, int id, float vel) {
  if (nOut_ >= MaxOut) { panic_ = true; return; }
  Out e = {frame, dest, id, vel};
  out_[nOut_++] = e;
}

void Groove::on(const OutEvent &e) {
  if (e.type == OutEvent::Param && e.track >= 0 && e.track < Rows) {
    if (autoMode_ != AutoOff) take(e.frame, project_.sequences[player_.sequence()].tracks[e.track].program, e.id, e.value);
    return;
  }
  if (e.type == OutEvent::SequenceChange && songLive_) { songStep_ = songNext_ < 0 ? 0 : songNext_; songRep_ = 0; songApply(); }
  if (e.type == OutEvent::SequenceChange) { chaseClips_ = true; if (tape_.on && tapeEnd_ < 0) tapeEnd_ = e.frame; letLanes(); if (bpmFromSeq_) propose(project_.sequences[player_.sequence()].bpm);
    for (int k = 0; k < MaxTracks; k++) {        // LATCH non passa da una sequenza all'altra; le dita si'
      Arp &a = arp_[k];
      int n = 0;
      for (int i = 0; i < a.n; i++) if (a.note[i].live) a.note[n++] = a.note[i];
      a.n = n;
      if (!n) arpStop(k, e.frame);
    }
  }
  if (e.type != OutEvent::NoteOn && e.type != OutEvent::NoteOff) return;
  if (e.track < 0 || e.track >= MaxTracks || e.id < 0 || e.id > 127) return;
  const Track &t = project_.sequences[player_.sequence()].tracks[e.track];
  int dest = t.program;
  if (e.type == OutEvent::NoteOn) {
    bool &skip = skipOff_[dest][e.id];
    if (samples_ + e.frame < skipUntil_[dest][e.id]) { skipUntil_[dest][e.id] = 0; skip = true; return; }
    if (!isMelodic(dest) && (e.id > topNote(dest) || (t.padMute >> e.id & 1))) { skip = true; return; }
    skip = false;
    if (arpOn(t)) { arpAdd(e.track, e.id, std::max(e.value, 1e-4f), false); return; }
    trackHits_[e.track]++;
    emit(e.frame, dest, e.id, std::max(e.value, 1e-4f));
  } else if (skipOff_[dest][e.id]) skipOff_[dest][e.id] = false;
  else if (!arpRemove(e.track, e.id, false)) emit(e.frame, dest, e.id, 0);
}

int Groove::gridAt(const Sequence &s, int tick, int step) {   // punto di griglia che suona proprio a questo tick
  int u = s.unwarp(tick);
  for (int k = u; k <= u + 1; k++) if (k < s.length() && s.warp(k) == tick && s.onGrid(k, step)) return k;
  return -1;
}

int Groove::written(const Sequence &s, int tick) {
  int u = s.unwarp(tick);
  while (u + 1 < s.length() && s.warp(u + 1) <= tick) u++;
  return u;
}

// Impulsi per l'ER-301, contati dall'inizio della battuta: dritti qualunque sia lo swing, e gli stessi spostati come le note
void Groove::clocks(int frame, const Sequence &s, int tick) {
  static const int every[8] = {0, G1_4, G1_8, G1_16, G1_32, G1_8T, G1_16T, PPQ / 24}, swung[4] = {G1_8, G1_16, G1_32, PPQ / 24};
  const int from = s.barStart(s.barAt(tick)), in = tick - from; int a, b;
  if (!in) clockAt_[0] = frame;
  for (int i = 1; i < 8; i++) if (in % every[i] == 0) clockAt_[i] = frame;
  if (started_) { started_ = false; clockAt_[8] = clockAt_[ClockRun] = frame; }
  if (tick == (region(s, a, b) ? a : 0)) clockAt_[9] = frame;
  for (int k = written(s, tick); k >= from && s.warp(k) == tick; k--)      // nella parte accorciata due tick scritti cadono insieme
    for (int i = 0; i < 4; i++) if ((k - from) % swung[i] == 0) clockAt_[ClockRun + 1 + i] = frame;
}

void Groove::click(int frame, bool accent) { clickAt_ = frame; clickAccent_ = accent; }

// Chiamata a ogni tick, prima degli eventi scritti in quel punto.
void Groove::onTick(int frame, int tick) {
  // Clock MIDI: 24 per quarto contati dal via, qualunque sequenza suoni. Chi riparte a meta' aspetta il primo sedicesimo
  // Con lo swing i colpi sono gli stessi, mai uno in piu' o in meno: si spostano come le note scritte in quel punto
  const Sequence &in = project_.sequences[player_.sequence()];
  const bool begins = !wasPlaying_;
  if (begins) { wasPlaying_ = true; beat24_ = tick + (songLive_ ? songOffset() : 0); }
  for (int w = 0; w < 2; w++) {
    Beat &c = beat_[w];
    const int which = w ? Swung : Straight, every = PPQ / 24;
    const int64_t at = std::max<int64_t>(w ? beat24_ + written(in, tick) - tick : beat24_, 0);
    if (begins) {
      c.last = (at + every - 1) / every - 1; c.late = beat24_ != 0;
      if (!beat24_) sendClock(frame, ClockStart, 0, which); else sendClock(frame, ClockPosition, (int)std::min<int64_t>((at + G1_16 - 1) / G1_16, 16383), which);
    }
    if (at / every <= c.last) continue;
    c.last++;
    if (c.late && c.last % 6 == 0) { c.late = false; sendClock(frame, ClockContinue, 0, which); }
    sendClock(frame, ClockTick, 0, which);
  }
  beat24_++;
  Sequence &s = project_.sequences[player_.sequence()];
  if (wrapped_) {
    wrapped_ = false;
    chaseClips_ = wrappedNow_ = true;
    if (tape_.on && tapeEnd_ < 0) { tapeEnd_ = frame; tapeStep(-1); }      // fine del giro: la ripresa si chiude, e si risente subito
    if (rec_ == 1) rec_ = 2;                // come sulle MPC: dal secondo giro si sovrappone
  }
  if (clickMode_ == 2 || (clickMode_ == 1 && rec_)) {
    int b = s.barAt(tick), in = tick - s.barStart(b);
    if (in % s.signature(b).beatTicks() == 0) click(frame, in == 0);
  }
  clocks(frame, s, tick);
  clipTick(frame, s, tick);
  if (rec_ == 1) {                          // REC sostituisce cio' che incontra
    std::vector<Event> &ev = s.tracks[track_].events;
    for (size_t i = s.tracks[track_].firstAt(s.unwarp(tick)); i < ev.size() && ev[i].tick <= tick;)
      if (ev[i].type == Event::Note && s.heard(ev[i]) == tick && !ev[i].fresh) ev.erase(ev.begin() + i); else i++;
  }
  // Una manopola che scrive sostituisce cio' che incontra; con ERASE toglie e basta
  for (int k = 0; k < Writers; k++) {
    const Writer &w = writer_[k];
    if (samples_ > w.until || w.sequence != player_.sequence() || (tick == w.last && !w.wipe)) continue;
    std::vector<Event> &ev = s.tracks[w.track].events;
    for (size_t i = s.tracks[w.track].firstAt(tick); i < ev.size() && ev[i].tick == tick;)
      if (ev[i].type == Event::Param && ev[i].id == w.target) ev.erase(ev.begin() + i); else i++;
  }
  for (int p = 0; p < AllHeld; p++) if (held_[p].down && held_[p].erasing) {
    std::vector<Event> &ev = s.tracks[held_[p].track].events;
    for (size_t i = s.tracks[held_[p].track].firstAt(s.unwarp(tick)); i < ev.size() && ev[i].tick <= tick;)
      if (ev[i].type == Event::Note && s.heard(ev[i]) == tick && ev[i].id == held_[p].id) ev.erase(ev.begin() + i); else i++;
  }
  repeatTick(frame, gridHere(s, tick));
}

void Groove::repeatTick(int frame, int q) {
  for (int p = 0; p < AllHeld; p++) {
    Held &h = held_[p];
    if (!h.repeat) continue;
    int &left = h.tick;                     // per i pad in ripetizione: tick alla fine del colpo
    if (left > 0 && --left == 0) emit(frame, h.dest, h.id, 0);
    if (!h.down || q < 0) continue;
    if (rec_ && player_.playing()) {        // si scrive la nota: la suona il sequencer subito dopo
      Track &t = project_.sequences[player_.sequence()].tracks[h.track];
      bool found = false;
      for (size_t i = t.firstAt(q); i < t.events.size() && t.events[i].tick == q; i++) if (t.events[i].type == Event::Note && t.events[i].id == h.id) { t.events[i].value = h.vel; t.events[i].fresh = true; found = true; }
      if (!found && t.events.size() < t.events.capacity()) { Event e = Event::note(q, h.id, h.vel, stepTicks() / 2); e.fresh = true; t.insert(e); }
      dirty_ = true;
      continue;
    }
    trackHits_[h.track]++;
    emit(frame, h.dest, h.id, h.vel);
    left = stepTicks() / 2;
  }
}

// ------------------------------------------------------------------ tracce AUDIO

// A ogni tick: partono i pezzi scritti li'. Dopo un salto, un giro o una modifica si riprende a meta' quello che sta sotto
void Groove::clipTick(int frame, const Sequence &s, int tick) {
  const bool chase = chaseClips_;
  chaseClips_ = false;
  const double per = samplesPerTick();
  bool found[AudioPrograms] = {false};
  for (int t = 0; t < MaxTracks; t++) {
    const Track &k = s.tracks[t];
    if (!isAudio(k.program) || k.clips.empty()) continue;
    const int slot = k.program - FirstAudio;
    for (size_t i = 0; i < k.clips.size() && k.clips[i].tick <= tick; i++) {
      const Clip &c = k.clips[i];
      const int64_t skip = (int64_t)((tick - c.tick) * c.per(per) + .5);
      if (c.tick != tick && (!chase || skip >= c.length())) continue;
      playClip(frame, slot, &c, skip);
      slotTrack_[slot] = t; found[slot] = true;
    }
  }
  if (chase) for (int i = 0; i < AudioPrograms; i++) if (!found[i]) playClip(frame, i, 0, 0);
}

// Con n < 0 chiude soltanto (chiamata a meta' blocco, al punto tapeEnd_)
void Groove::tapeStep(int n) {
  if (tape_.on && n >= 0 && tapeEnd_ < 0 && (!rec_ || !player_.playing())) tapeEnd_ = !player_.playing() && ranNow_ ? std::min(std::max(player_.lastFrame(), 0), n) : 0;
  if (tape_.on && tapeEnd_ >= 0) {
    const int64_t len = tapeFrames_ + tapeEnd_;
    taped_.to = tapeEnd_; taped_.on = false; tape_.on = false; tapeEnd_ = -1;
    if (tapeSeq_ >= 0 && tapeSeq_ < (int)project_.sequences.size() && len > 480) {
      Track &t = project_.sequences[tapeSeq_].tracks[tapeTrack_];
      const Clip c = {tape_.take, tapeTick_, tapeLate_ + tapeSkip_, tapeLate_ + len, 0, 0, 1};
      if (isAudio(t.program) && c.to > c.from && t.clips.size() + 3 < t.clips.capacity()) t.lay(c, samplesPerTick()), dirty_ = true;
      if (player_.playing()) chaseClips_ = true;
    }
    rec_ = 0;
    return;
  }
  if (n < 0) return;
  if (!tape_.on && rec_ && nextTake_ > 0 && player_.playing() && wasPlaying_ && !bouncing_ && !wrappedNow_ && audioTrack()) {
    const int from = clockAt_[ClockRun] >= 0 ? clockAt_[ClockRun] : 0;
    const double per = samplesPerTick(), at = std::max(player_.beat(tempo()) * PPQ - (n - from) / per, 0.0);
    tape_ = {trackNow().program - FirstAudio, nextTake_, from, -1, true};
    nextTake_ = 0; tapeTrack_ = track_; tapeSeq_ = player_.sequence(); tapeEnd_ = -1;
    tapeTick_ = (int)ceil(at - 0.02); tapeSkip_ = (int64_t)(std::max(tapeTick_ - at, 0.0) * per + .5);     // il pezzo comincia su un tick intero
    tapeFrames_ = -from;
    taped_ = tape_;
  }
  if (tape_.on) { tapeFrames_ += n; taped_.on = true; }
}

int Groove::ahead(AudioWant *out, int max) {
  Lock l(mutex_);
  const double per = samplesPerTick();
  int n = 0;
  // Le tracce audio di una sequenza, fra due tick
  auto span = [&](const Sequence &s, double a, double b) {
    for (int t = 0; t < MaxTracks; t++) {
      if (!isAudio(s.tracks[t].program)) continue;
      for (const Clip &c : s.tracks[t].clips) {
        if (c.tick >= b) break;
        const double own = c.per(per);
        const int64_t from = (int64_t)((std::max(a, (double)c.tick) - c.tick) * own), to = std::min((int64_t)((b - c.tick) * own), c.length());
        if (to > from && n < max) { const AudioWant w = {c.take, c.from + from, c.from + to}; out[n++] = w; }
      }
    }
  };
  const double half = 0.5 * sr_ / per;       // mezzo secondo alla volta, per dare prima cio' che viene prima
  const Sequence &s = seqNow();
  int la, lb;
  const bool loop = region(s, la, lb);
  if (!loop) { la = 0; lb = s.length(); }
  auto walk = [&](const Sequence &q, double at, int a, int b, int steps) { for (int i = 0; i < steps; i++) { span(q, at, std::min(at + half, (double)b)); at += half; if (at >= b) at = a, span(q, a, a + half); } };
  if (player_.playing()) {
    walk(s, player_.tick(), la, lb, 3);
    const int next = player_.pending();
    if (next >= 0) span(project_.sequences[next], 0, half * 4);
    if (tape_.on && n < max) { const AudioWant w = {tape_.take, tapeLate_, tapeLate_ + (int64_t)(sr_ * 3)}; out[n++] = w; }
    walk(s, player_.tick() + half * 3 < lb ? player_.tick() + half * 3 : la, la, lb, 7);
  } else {
    walk(s, stopTick_, la, lb, 5);
    span(s, 0, half * 4);
    span(s, la, la + half * 4);
    if (songReady()) span(project_.sequences[songs_[songIndex_].steps[songStep_ < (int)songs_[songIndex_].steps.size() ? songStep_ : 0].seq], 0, half * 4);
  }
  return n;
}

void Groove::usedTakes(std::vector<int> &out) {
  Lock l(mutex_);
  auto add = [&](const Sequence &s) { for (const Track &t : s.tracks) for (const Clip &c : t.clips) out.push_back(c.take); };
  for (const Sequence &s : project_.sequences) add(s);
  for (const Snap &q : undo_) add(q.s);
  for (const Snap &q : redo_) add(q.s);
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
}

int Groove::clips(ClipView *out, int max) {
  Lock l(mutex_);
  const std::vector<Clip> &c = trackNow().clips;
  const double per = samplesPerTick();
  int n = 0;
  for (size_t i = 0; i < c.size() && n < max; i++) { ClipView v = {c[i], c[i].tick + c[i].length() / c[i].per(per)}; if (i + 1 < c.size()) v.end = std::min(v.end, (double)c[i + 1].tick); out[n++] = v; }
  return n;
}
bool Groove::tapeView(ClipView &v) {
  Lock l(mutex_);
  if (!tape_.on || tapeTrack_ != track_ || tapeSeq_ != seqIndex()) return false;
  const Clip c = {tape_.take, tapeTick_, tapeLate_ + tapeSkip_, tapeLate_ + tapeSkip_ + std::max<int64_t>(tapeFrames_, 1), 0, 0, 1};
  v.clip = c; v.end = c.tick + c.length() / samplesPerTick();
  return true;
}
#define CLIP(i) std::vector<Clip> &v = trackNow().clips; if (i < 0 || i >= (int)v.size() || !audioTrack()) return -1
static int placeOf(const std::vector<Clip> &v, int tick) { for (size_t i = 0; i < v.size(); i++) if (v[i].tick == tick) return (int)i; return -1; }
int Groove::clipMove(int i, int tick) {
  Lock l(mutex_); CLIP(i);
  tick = clampTo(tick, 0, seqNow().length() - 1);
  if (tick == v[i].tick) return i;
  mark();
  Clip c = v[i];
  v.erase(v.begin() + i); c.tick = tick; trackNow().lay(c, samplesPerTick());
  clipsEdited();
  return placeOf(v, tick);
}
int Groove::clipCut(int tick) {
  Lock l(mutex_);
  std::vector<Clip> &v = trackNow().clips;
  const double per = samplesPerTick();
  for (size_t i = 0; i < v.size(); i++) {
    const int64_t at = (int64_t)((tick - v[i].tick) * v[i].per(per) + .5);
    if (tick <= v[i].tick || at >= v[i].length() || at < 32 || v[i].length() - at < 32) continue;
    mark();
    Clip b = v[i];
    v[i].to = b.from = b.from + at; v[i].out = 0; b.in = 0; b.tick = tick;
    v[i].in = std::min<int64_t>(v[i].in, v[i].length()); b.out = std::min<int64_t>(b.out, b.length());
    v.insert(v.begin() + i + 1, b);
    clipsEdited();
    return (int)i + 1;
  }
  return -1;
}
bool Groove::clipDelete(int i) {
  Lock l(mutex_); std::vector<Clip> &v = trackNow().clips;
  if (i < 0 || i >= (int)v.size()) return false;
  mark(); v.erase(v.begin() + i); clipsEdited();
  return true;
}
int Groove::clipEdit(int i, int f, int64_t d, float db) {
  Lock l(mutex_); CLIP(i);
  mark(70 + f);
  Clip c = v[i];
  const double now = samplesPerTick(), per = c.per(now);
  if (f == ClipStart) {                      // il suono resta fermo sulla griglia, cambia da dove si comincia a sentire
    int64_t ticks = (int64_t)(d >= 0 ? d / per + .5 : d / per - .5);
    if (!ticks) ticks = d > 0 ? 1 : -1;
    ticks = std::max(ticks, -(int64_t)c.tick);
    ticks = std::max(ticks, -(int64_t)(c.from / per));
    ticks = std::min(ticks, (int64_t)((c.length() - 480) / per));
    c.tick += (int)ticks; c.from = std::max<int64_t>(0, c.from + (int64_t)(ticks * per + (ticks > 0 ? .5 : -.5)));
    if (i > 0 && c.tick <= v[i - 1].tick) return i;
  } else if (f == ClipEnd) c.to = std::max(c.to + d, c.from + 480);
  else if (f == ClipIn) c.in = (int)clampTo<int64_t>(c.in + d, 0, c.length() - c.out);
  else if (f == ClipOut) c.out = (int)clampTo<int64_t>(c.out + d, 0, c.length() - c.in);
  else { const float was = c.gain > 1e-3f ? 20 * log10f(c.gain) : -48; const float now = clampTo(was + db, -48.0f, 12.0f); c.gain = now <= -47.9f ? 0 : powf(10, now / 20); }
  c.in = (int)std::min<int64_t>(c.in, c.length()); c.out = (int)std::min<int64_t>(c.out, c.length() - c.in);
  v.erase(v.begin() + i); trackNow().lay(c, now);
  clipsEdited();
  return placeOf(v, c.tick);
}
int Groove::clipLock(int i, float beat) {
  Lock l(mutex_); CLIP(i);
  mark();
  Clip c = v[i];
  c.beat = beat > 0 ? clampTo(beat, 1.0f, 10000.0f) : 0;
  v.erase(v.begin() + i); trackNow().lay(c, samplesPerTick());
  clipsEdited();
  return placeOf(v, c.tick);
}
int Groove::clipCopy(int i) { Lock l(mutex_); CLIP(i); clipClip_ = v[i]; return i; }
int Groove::clipPaste(int tick) { return clipClip_.take ? clipAdd(clipClip_.take, -1, -1, tick) : -1; }
int Groove::clipAdd(int take, int64_t from, int64_t to, int tick) {
  Lock l(mutex_);
  if (!audioTrack() || tick < 0 || tick >= seqNow().length()) return -1;
  mark();
  Clip c = from < 0 ? clipClip_ : Clip{take, tick, from, to, 0, 0, 1};
  c.tick = tick;
  trackNow().lay(c, samplesPerTick()); clipsEdited();
  return placeOf(trackNow().clips, tick);
}

// ------------------------------------------------------------------ arpeggiatore

void Groove::arpAdd(int track, int id, float vel, bool live) {
  Arp &a = arp_[track];
  bool held = false;
  for (int i = 0; i < a.n; i++) held |= a.note[i].live || a.note[i].seq;
  if (!held) {                              // un accordo nuovo: si riparte dalla prima nota (LATCH dimentica quello di prima)
    a.n = a.step = 0; a.soon = a.last = -1;
    if (live) {
      const int little = std::max(1, (int)(0.012 * tempo() * PPQ / 60));     // il tempo di raccogliere le dita di un accordo
      if (player_.playing()) {              // appena dopo il punto di griglia: vale ancora per quello
        const Sequence &s = project_.sequences[player_.sequence()];
        const int step = s.tracks[track].arp.ticks(), u = s.unwarp(player_.tick() % s.length()), g = s.onGrid(u, step) ? u : s.prevGrid(u, step);
        if (u >= g && u - g <= step * 35 / 100) a.soon = little;
      } else if (!preroll_ && !anyRepeat() && !anyArp()) { freeTick_ = 0; freeNext_ = (int64_t)(0.012 * sr_) << 32; }
    }
  }
  for (int i = 0; i < a.n; i++) if (a.note[i].id == id) { (live ? a.note[i].live : a.note[i].seq) = true; a.note[i].vel = vel; return; }
  if (a.n >= ArpSet::MaxNotes) return;
  const ArpNote n = {id, vel, live, !live};
  a.note[a.n++] = n;
}

bool Groove::arpRemove(int track, int id, bool live) {
  Arp &a = arp_[track];
  for (int i = 0; i < a.n; i++) {
    ArpNote &n = a.note[i];
    if (n.id != id || !(live ? n.live : n.seq)) continue;
    (live ? n.live : n.seq) = false;
    if (n.live || n.seq || project_.sequences[seqIndex()].tracks[track].arp.latch) return true;
    for (int k = i + 1; k < a.n; k++) a.note[k - 1] = a.note[k];
    if (--a.n == 0) for (int k = 0; k < a.nOn; k++) if (project_.sequences[seqIndex()].tracks[track].arp.gate >= 100) a.on[k].left = 1;
    return true;
  }
  return false;
}

void Groove::arpStop(int track, int frame) {
  Arp &a = arp_[track];
  for (int i = 0; i < a.nOn; i++) emit(frame, a.on[i].dest, a.on[i].id, 0);
  a.n = a.nOn = a.step = 0; a.soon = a.last = -1;
}

void Groove::arpTick(int frame, const Sequence &s, int tick) {
  for (int t = 0; t < MaxTracks; t++) {
    Arp &a = arp_[t];
    if (!a.n && !a.nOn) continue;
    for (int i = a.nOn; i-- > 0;) if (--a.on[i].left <= 0) { emit(frame, a.on[i].dest, a.on[i].id, 0); a.on[i] = a.on[--a.nOn]; }
    const Track &k = s.tracks[t];
    if (!arpOn(k)) { arpStop(t, frame); continue; }
    const int step = k.arp.ticks();
    bool go = a.soon > 0 && --a.soon == 0;
    if (gridAt(s, tick, step) >= 0) go = true, a.soon = -1;
    if (!go || !a.n) continue;
    bool live = false;
    for (int i = 0; i < a.n; i++) live |= a.note[i].live;
    if (!live && player_.playing() && (ownMutes() ? songs_[songIndex_].steps[songStep_].mutes >> t & 1 : !s.audible(t))) continue;   // LATCH su una traccia muta
    int ids[ArpSet::MaxNotes], out[ArpSet::MaxNotes];
    for (int i = 0; i < a.n; i++) ids[i] = a.note[i].id;
    arpDice_ = arpDice_ * 1664525u + 1013904223u;
    const int shift = count_[k.program], n = arpStep(k.arp, ids, a.n, shift, a.step++, arpDice_ >> 8, a.last, out);
    const bool touch = k.arp.gate >= 100;    // la nota nuova parte prima che finisca la vecchia: LEGATO e SLIDE scivolano
    ArpSound was[ArpSet::MaxNotes];
    int nWas = 0;
    for (int i = 0; i < a.nOn; i++) {
      if (touch && std::find(out, out + n, a.on[i].id) == out + n) was[nWas++] = a.on[i];
      else emit(frame, a.on[i].dest, a.on[i].id, 0);
    }
    a.nOn = 0;
    for (int i = 0; i < n; i++) {
      float vel = 0.8f;
      for (int o = 0; o < k.arp.octaves; o++) for (int j = 0; j < a.n; j++) if (ids[j] + o * shift == out[i]) { vel = a.note[j].vel; o = ArpSet::MaxOctaves; break; }
      emit(frame, k.program, out[i], std::max(vel, 1e-4f));
      const ArpSound now = {k.program, out[i], touch ? step * 2 : std::max(step * k.arp.gate / 100, 4)};
      a.on[a.nOn++] = now;
    }
    for (int i = 0; i < nWas; i++) emit(frame, was[i].dest, was[i].id, 0);
    trackHits_[t]++;
  }
}

void Groove::setArp(const ArpSet &n) {
  Lock l(mutex_);
  Track &t = trackNow();
  if (t.arp == n) return;
  mark(60);
  Arp &a = arp_[track_];
  if (!n.on && t.arp.on) arpStop(track_, 0);
  if (!n.latch && t.arp.latch) {
    int k = 0;
    for (int i = 0; i < a.n; i++) if (a.note[i].live || a.note[i].seq) a.note[k++] = a.note[i];
    a.n = k;
  }
  t.arp = n;
}

void Groove::arpView(ArpView &v) {
  Lock l(mutex_);
  const Track &t = trackNow();
  const Arp &a = arp_[track_];
  v.set = t.arp; v.can = isMelodic(t.program); v.muted = mutedNow(seqNow(), track_); v.octave = count_[t.program]; v.step = a.step; v.n = a.n; v.on = a.nOn;
  for (int i = 0; i < a.n; i++) v.notes[i] = a.note[i].id;
  for (int i = 0; i < a.nOn; i++) v.sounding[i] = a.on[i].id;
}

void Groove::apply(const Out &e, int64_t now) {
  if (e.vel > 0 && bendOf(e.dest, e.id) < -200) return;      // la scala lascia vuoto questo tasto
  if (isMidi(e.dest) || isCv(e.dest)) {
    if (e.id > topNote(e.dest) || nMidi_ >= MaxOut + 64) return;
    if (e.vel > 0 && isMidiDrum(e.dest)) drumHits_[hitRow(e.dest)][e.id]++;
    MidiHit h = {now < samples_ ? -1 : (int)std::min<int64_t>(now - samples_, blockLen_ - 1), e.dest - FirstMidi, MidiNote, e.id, e.vel, bendOf(e.dest, e.id)};
    midi_[nMidi_++] = h;
    return;
  }
  if (isSampler(e.dest)) {
    const bool drum = isDrum(e.dest);
    if (e.id > topNote(e.dest) || nDrum_ >= MaxOut + 64) return;
    if (e.vel > 0 && drum) drumHits_[e.dest - FirstDrum][e.id]++;
    DrumHit h = {(int)std::min<int64_t>(now - samples_, blockLen_ - 1), e.dest - FirstDrum, e.id, e.vel, bendOf(e.dest, e.id)};
    drum_[nDrum_++] = h;
    return;
  }
  if (isSynth(e.dest) || isFogg(e.dest)) {
    if (e.id > topNote(e.dest) || nSynth_ >= MaxOut + 64) return;
    DrumHit h = {(int)std::min<int64_t>(now - samples_, blockLen_ - 1), e.dest - FirstSynth, e.id, e.vel, bendOf(e.dest, e.id)};
    synth_[nSynth_++] = h;
    return;
  }
  if (isAudio(e.dest) || (e.dest == 0 && e.id >= Pads)) return;
  int v = e.dest - 1;
  Gate &g = gates_[e.dest ? Pads + v : e.id];
  if (e.vel > 0) {
    if (e.dest) { keyNote_[v] = e.id; nextCv_[v] = (e.id + bendOf(e.dest, e.id) - 60) / 120.0f; }   // 0.1 = 1 V nell'ER-301
    else hits_[e.id]++;
    if (g.on) { g.on = false; g.lastFall = now; }
    g.rise = std::max(now, g.lastFall + MinLow);   // un breve intervallo basso rende visibile ogni colpo
    g.fall = -1; g.nextVel = e.vel;
  } else {
    if (e.dest && e.id != keyNote_[v]) return;     // voce unica: conta l'ultima nota
    if (g.rise >= 0) g.fall = g.rise + MinHigh;
    else if (g.on) { g.on = false; g.lastFall = now; }
  }
}

double Groove::worstWait() { Lock l(mutex_); double w = wait_ * 1000; wait_ = 0; return w; }

void Groove::process(int n, const Buffers &b, const ExtSync *sync) {
  double before = now();
  Lock l(mutex_);
  blockTime_ = before; blockLen_ = n; nDrum_ = nSynth_ = nMidi_ = nClock_ = nParam_ = nAudio_ = 0; wrappedNow_ = false;
  taped_ = {tape_.slot, tape_.take, -1, -1, tape_.on};
  if (hushClips_) { hushClips_ = false; for (int i = 0; i < AudioPrograms; i++) playClip(0, i, 0, 0); }
  ask_ = next_; next_ = SessionAsk();
  if (grip_) for (int i = 0; i < Writers; i++) if (samples_ <= writer_[i].until) writer_[i].until = std::max(writer_[i].until, samples_ + (int64_t)(sr_ * 0.15));
  if (stopped_) { stopped_ = false; letLanes(); drop(); if (wasPlaying_) { wasPlaying_ = false; freeClock_ = 0; sendClock(0, ClockStop); } }
  wait_ = std::max(wait_, now() - before);
  // Orologio esterno: si suona al suo tempo, un filo piu' svelti o piu' lenti finche' la posizione coincide
  const bool ext = sync && sync->on, link = ext && sync->quantum > 0;
  if (link) {
    const double Q = sync->quantum;
    if ((!linked_ || soft_) && !sync->peers) ask_.bpm = bpmFromSeq_ ? seqNow().bpm : bpm_;   // da soli il tempo lo decidiamo noi; con altri vale il loro
    extBpm_ = ask_.bpm > 0 ? ask_.bpm : sync->bpm;
    double bpm = extBpm_;
    const double perFrame = bpm * PPQ / (60 * sr_);
    if (!linked_ && player_.playing()) {      // Link acceso mentre si suona: con altri si entra in fase, da soli la fase e' la nostra
      linkFrom_ = 0; linkShift_ = player_.tick() - player_.elapsed(bpm);
      if (!sync->peers) { ask_.align = true; ask_.tick = player_.tick(); }
    }
    if (armed_) {
      Sequence &s = seqNow();
      const int count = rec_ && countIn_ ? s.signature(s.barAt(stopTick_)).ticks() : 0;
      double wait = stopTick_ - count - sync->tick;
      wait -= Q * floor(wait / Q);
      if (Q - wait < 10) wait = 0;            // appena passata: vale ancora
      if (!sync->peers) { wait = 0; ask_.align = true; ask_.tick = stopTick_ - count; }
      const int frame = (int)(wait / perFrame);
      if (frame < n) {
        armed_ = false;
        if (count) { preroll_ = count; freeTick_ = 0; freeNext_ = (int64_t)frame << 32; }
        else begin(frame);
      }
    } else if (player_.playing() && !ask_.align) {
      double off = sync->tick - (linkFrom_ + player_.elapsed(bpm) + linkShift_);
      off -= Q * floor(off / Q + 0.5);
      if (fabs(off) > 120) {                  // la sessione e' cambiata: meglio un salto che rincorrerla per secondi
        const int d = (int)lrint(off);
        player_.jump(d, *this); linkShift_ += d; off -= d; chaseClips_ = true;
        if (wasPlaying_) { wasPlaying_ = false; sendClock(0, ClockStop); }   // chi segue il nostro clock riceve la posizione nuova
      }
      bpm *= 1 + clampTo(off / (0.3 * bpm * PPQ / 60), -0.5, 0.5);
    }
    player_.setMasterTempo(bpm);
  } else if (ext) {
    extBpm_ = sync->bpm;
    double bpm = extBpm_;
    if (player_.playing()) {
      const double here = player_.elapsed(bpm);
      if (rebase_) { rebase_ = false; extBase_ = floor((sync->tick - here) / 40 + 0.5) * 40; }
      const double off = sync->tick - extBase_ - here, perSecond = bpm * PPQ / 60;
      bpm *= 1 + clampTo(off / (0.3 * perSecond), -0.5, 0.5);
    }
    player_.setMasterTempo(bpm);
  } else if (ext_) {                         // orologio sparito: si va avanti con l'ultimo tempo
    if (bpmFromSeq_) player_.setMasterTempo(0);
    else player_.setMasterTempo(bpm_ = floor(clampTo(extBpm_, 30.0, 300.0) * 10 + 0.5) / 10);
  }
  if (linked_ && !link && armed_) { armed_ = false; begin(0); }
  linked_ = link; soft_ = false;
  ext_ = ext;
  // Conteggio e note repeat a sequencer fermo hanno un orologio loro, con lo stesso tempo.
  if (!player_.playing() && (preroll_ || anyRepeat() || anyArp())) {
    const int64_t block = (int64_t)n << 32;
    Sequence &s = seqNow();
    while (freeNext_ < block && !player_.playing()) {
      int frame = (int)(freeNext_ >> 32);
      if (preroll_) {
        TimeSig sig = s.signature(s.barAt(stopTick_));
        if (preroll_ % sig.beatTicks() == 0) click(frame, preroll_ == sig.ticks());
      }
      repeatTick(frame, gridHere(s, freeTick_));
      arpTick(frame, s, freeTick_);
      freeTick_ = (freeTick_ + 1) % s.length();
      freeNext_ += (int64_t)(sr_ * 60.0 / (tempo() * PPQ) * 4294967296.0 + 0.5);
      if (preroll_ && --preroll_ == 0) { begin((int)(freeNext_ >> 32)); break; }
    }
    freeNext_ -= block;
  } else if (!player_.playing())
    for (int p = 0; p < AllHeld; p++) if (held_[p].repeat && held_[p].tick > 0) { held_[p].tick = 0; emit(0, held_[p].dest, held_[p].id, 0); }
  if (refresh_) { refresh_ = false; letLanes(); if (player_.playing()) player_.chase(0, *this); }
  const bool ran = ranNow_ = player_.playing();
  heardBeat_ = player_.beat(tempo());
  player_.process(n, *this);                // out_ puo' gia' contenere le fini di stop()
  tapeStep(n);
  if (ran && !player_.playing()) for (int i = 0; i < AudioPrograms; i++) playClip(std::min(std::max(player_.lastFrame(), 0), n), i, 0, 0);
  {
    const Sequence &s = project_.sequences[seqIndex()];
    audioMask_ = 0;
    for (int i = 0; i < AudioPrograms; i++) {
      const int t = slotTrack_[i];
      if (!(tape_.on && tape_.slot == i) && (ownMutes() ? !(songs_[songIndex_].steps[songStep_].mutes >> t & 1) : s.audible(t))) audioMask_ |= 1u << i;
    }
  }
  if (songLive_ && !player_.playing() && wasPlaying_ && !armed_ && !preroll_) {      // la song e' finita da sola
    const bool back = bouncing_;             // songLeave() ha gia' rimesso la sequenza di prima
    songLeave(); songRep_ = 0; stopTick_ = 0; rec_ = 0; step_.end();
    if (!back) songStep_ = 0, current_ = songReady() ? songs_[songIndex_].steps[0].seq : player_.sequence();
    if (linked_) next_.play = 0;
    handsOff();
  }
  else if (ran && !player_.playing()) {               // senza LOOP: arrivati in fondo ci si ferma, pronti a ripartire dall'inizio
    for (int i = 0; i < Writers; i++) writer_[i].until = -1;
    current_ = player_.sequence(); stopTick_ = 0; rec_ = 0; step_.end();
    if (linked_) next_.play = 0;
    handsOff();
  }
  for (int i = 0; i < nLive_; i++) apply(live_[i], isMidi(live_[i].dest) || isCv(live_[i].dest) ? samples_ - 1 : samples_);
  if (!player_.playing()) letLanes();
  drop();
  for (int i = 0; i < nLane_; i++) {
    Live &x = lane_[i];
    if (x.target <= Pressure) continue;
    if (x.cur != x.to) { x.cur += (x.to - x.cur) * 0.3f; if (fabsf(x.to - x.cur) < 5e-4f) x.cur = x.to; x.fresh = true; }
    if (x.fresh && nParam_ < MaxLive * 2) { x.fresh = false; ParamHit h = {x.program, x.target, x.cur}; param_[nParam_++] = h; }
  }
  for (int i = 0; i < nNow_; i++) if (now_[i].id > Pressure) { if (nParam_ < MaxLive * 2) { ParamHit h = {now_[i].dest, now_[i].id, now_[i].vel}; param_[nParam_++] = h; } }
  else if (nMidi_ < MaxOut + 64) { MidiHit h = {-1, now_[i].dest - FirstMidi, MidiParam, now_[i].id, now_[i].vel}; midi_[nMidi_++] = h; }
  nNow_ = 0;
  if (!player_.playing()) {
    if (wasPlaying_) { wasPlaying_ = false; freeClock_ = 0; sendClock(0, ClockStop); }
    for (; freeClock_ < n; freeClock_ += sr_ * 60 / (tempo() * 24)) sendClock((int)freeClock_, ClockTick);   // il tempo si sente anche da fermi
    freeClock_ -= n;
  }
  nLive_ = 0;
  if (panic_) {
    panic_ = false; nOut_ = 0;
    DrumHit all = {0, -1, 0, 0}; drum_[nDrum_++] = all; synth_[nSynth_++] = all;
    MidiHit off = {-1, 0, MidiPanic, 0, 0}; nMidi_ = 0; midi_[nMidi_++] = off;
    for (int g = 0; g < Pads + Voices; g++) { gates_[g].on = false; gates_[g].rise = gates_[g].fall = -1; gates_[g].lastFall = samples_; }
  }
  runTo_ = ran && !player_.playing() ? std::min(std::max(player_.lastFrame(), 0), n) : -1;
  runFrom_ = clockAt_[ClockRun]; runOn_ = player_.playing(); heard_ = tempo();
  const int pulse = (int)(sr_ * 0.005);
  if (!player_.playing()) running_ = false;
  for (int c = 0; c < Clocks; c++) for (int i = 0; i < n && c != ClockRun; i++) {
    if (i == clockAt_[c]) clockLeft_[c] = pulse;
    b.clock[c][i] = clockLeft_[c] > 0 ? 1.0f : 0.0f;
    if (clockLeft_[c] > 0) clockLeft_[c]--;
  }
  for (int i = 0; i < n; i++) { if (i == clockAt_[ClockRun]) running_ = true; b.clock[ClockRun][i] = running_ ? 1.0f : 0.0f; }
  for (int c = 0; c < Clocks; c++) clockAt_[c] = -1;
  int k = 0;
  for (int i = 0; i < n; i++) {
    int64_t now = samples_ + i;
    while (k < nOut_ && out_[k].frame <= i) apply(out_[k++], now);
    for (int g = 0; g < Pads + Voices; g++) {
      Gate &x = gates_[g];
      if (x.rise == now) { x.on = true; x.vel = x.nextVel; x.rise = -1; if (g >= Pads) keyCv_[g - Pads] = nextCv_[g - Pads]; }
      if (x.fall == now) { x.on = false; x.fall = -1; x.lastFall = now; }
      float v = x.on ? 1.0f : 0.0f;
      if (g < Pads) { b.gate[g][i] = v; b.vel[g][i] = x.vel; }
      else { int q = g - Pads; b.keyGate[q][i] = v; b.keyVel[q][i] = x.vel; b.keyCv[q][i] = keyCv_[q]; }
    }
    if (i == clickAt_) { clickPhase_ = 0; clickStep_ = 2 * M_PI * (clickAccent_ ? 1760 : 1175) / sr_; clickEnv_ = clickAccent_ ? 0.35f : 0.22f; clickAt_ = -1; }
    b.click[i] = clickEnv_ > 1e-4f ? (float)sin(clickPhase_) * clickEnv_ : 0;
    clickPhase_ += clickStep_; clickEnv_ *= 0.9975f;
  }
  for (; k < nOut_; k++) apply(out_[k], samples_ + n);
  nOut_ = 0;
  for (int q = 0; q < Knobs; q++) {
    float a = knobOut_[q], target = shape(knob_[q], curve_[q]), d = (target - a) / n;
    for (int i = 0; i < n; i++) b.knob[q][i] = a + d * (i + 1);
    knobOut_[q] = target;
  }
  for (int q = 0; q < Autos; q++) {
    float target = aux_[q];
    for (int i = 0; i < nLane_; i++) if (lane_[i].target == AutoTarget + q) target = lane_[i].cur;
    if (b.aux[q]) { const float a = auxOut_[q], d = (target - a) / n; for (int i = 0; i < n; i++) b.aux[q][i] = a + d * (i + 1); }
    auxOut_[q] = target;
  }
  samples_ += n;
}

}  // namespace seq
