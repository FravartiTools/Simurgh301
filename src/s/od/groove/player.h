// Riproduzione precisa al campione e NEXT SEQ.
// process() non alloca memoria. Non e' ancora thread-safe: vedi README.
#pragma once
#include <od/groove/sequence.h>

namespace seq {

struct OutEvent {
  enum Type { NoteOn, NoteOff, Param, SequenceChange };
  Type type;
  int frame;     // posizione dentro il blocco audio
  int track;     // -1 per SequenceChange
  int id;        // nota, parametro o indice della sequenza
  float value;
};
struct Sink {
  virtual ~Sink() {}
  virtual void on(const OutEvent &e) = 0;
  virtual void onTick(int /*frame*/, int /*tick*/) {}   // prima degli eventi di quel tick
  virtual void afterTick(int /*frame*/, int /*tick*/) {}   // dopo gli eventi di quel tick
  virtual void onWrap() {}                              // la sequenza (o il loop) ricomincia
};

struct SwitchRule {
  enum When { Now, OnGrid, Beat, Bar, EndOfSequence };
  enum From { Start, Continue };
  When when;
  From from;
  int grid;      // usato solo con OnGrid
  SwitchRule(When w = EndOfSequence, From f = Start, int g = G1_16) : when(w), from(f), grid(g) {}
};

// Da dove si calcola la posizione con From = Continue:
//  Phrase  la nuova sequenza e' dove sarebbe se girasse in loop dall'ultimo START
//  Local   conta solo la posizione nel giro attuale della sequenza che si lascia
enum ContinueMode { Phrase, Local };

class Player {
public:
  explicit Player(double sampleRate);
  void setProject(const Project *p) { project_ = p; }

  bool play(int sequence, int fromTick = 0, int startFrame = 0);
  void stop(Sink &out);
  void silence(Sink &out) { releaseAll(0, out); }
  void silence(Sink &out, int track) { for (int i = nActive_ - 1; i >= 0; i--) if (active_[i].track == track) release(i, 0, out); }   // solo una traccia: le altre non se ne accorgono
  void seed(uint32_t s) { rng_ = s ? s : 1; }
  int pass() const { return pass_; }     // giri completi, per le condizioni a:b
  bool playing() const { return playing_; }

  bool queue(int sequence, SwitchRule rule);
  void cancel() { pending_ = -1; }
  int pending() const { return pending_; }
  void setWhole(bool w) { whole_ = w; }  // nella song le battute in loop della sequenza non contano
  void setOnce(bool o) { once_ = o; }    // finita la sequenza ci si ferma
  void setMutes(bool own, uint64_t m) { ownMutes_ = own; mutes_ = m; }
  void setHold(bool h) { hold_ = h; }   // trattiene un cambio EndOfSequence
  void sudden() { rule_.when = SwitchRule::Now; }

  void setContinueMode(ContinueMode m) { continue_ = m; }
  void setChaseNotes(bool c) { chaseNotes_ = c; }   // riprende le note lunghe gia' iniziate
  void setMasterTempo(double bpm) { master_ = bpm; } // 0 = tempo della sequenza

  // Tick (con i decimali) passati dal PLAY all'inizio del prossimo blocco: serve a inseguire un orologio esterno
  int lastFrame() const { return (int)(toNext_ >> 32); }     // appena fermato da solo: dove, nel blocco
  double elapsed(double bpm) const { return now_ - toNext_ / 4294967296.0 * bpm * PPQ / (60 * sampleRate_); }
  double beat(double bpm) const { return playing_ ? std::max(tick_ / (double)PPQ - toNext_ / 4294967296.0 * bpm / (60 * sampleRate_), 0.0) : -1; }   // dove siamo, in quarti
  void jump(int ticks, Sink &out);       // si sposta di colpo, restando nel giro
  void chase(int frame, Sink &out);      // manda ogni parametro al valore che ha in questo punto
  int sequence() const { return current_; }
  int tick() const { return tick_; }    // prossimo tick da suonare
  int soundingNotes() const { return nActive_; }

  void process(int frames, Sink &out);

private:
  static const int MaxActive = 256;
  struct Active { int track, note; int64_t off; };
  const Project *project_;
  double sampleRate_, master_;
  int64_t toNext_;       // campioni al prossimo tick, virgola fissa 32.32: identico con ogni blocco
  bool whole_ = false, once_ = false, ownMutes_ = false; uint64_t mutes_ = 0;
  bool audible(int t) const { return ownMutes_ ? !(mutes_ >> t & 1) : cur().audible(t); }
  bool playing_, hold_, chaseNotes_, enter_ = false;   // enter_: appena partiti
  ContinueMode continue_;
  int current_, tick_, pending_, nActive_;
  int64_t phrase_, now_;
  SwitchRule rule_;
  Active active_[MaxActive];
  size_t cursor_[Rows], cursorFree_[Rows];
  void scan(int frame, int track, bool warped, bool both, size_t &cursor, Sink &out);
  uint32_t rng_; int pass_;
  bool roll(const Event &e);

  const Sequence &cur() const { return project_->sequences[current_]; }
  bool switchDue(const Sequence &s, bool atEnd) const;
  void change(int frame, Sink &out);
  void emitTick(int frame, Sink &out);
  void noteOn(int frame, int track, const Event &e, int duration, Sink &out);
  void release(int index, int frame, Sink &out);
  void releaseAll(int frame, Sink &out);
};

}  // namespace seq
