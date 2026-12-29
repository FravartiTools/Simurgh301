// Step recording a sequencer fermo: pad -> scrive -> avanza di uno step.
#pragma once
#include <od/groove/sequence.h>
#include <bitset>

namespace seq {

class StepRecorder {
public:
  enum Mode { Rec, Overdub };   // Rec sostituisce il contenuto dello step, Overdub aggiunge
  StepRecorder() : seq_(0), track_(0), pos_(0), step_(G1_16), gate_(1.0), mode_(Overdub), fresh_(true) {}

  bool begin(Sequence *s, int track, Mode m, int fromTick = 0);
  void end() { seq_ = 0; held_.reset(); }
  bool active() const { return seq_ != 0; }

  void setStep(int ticks) { step_ = std::max(ticks, 1); }
  void setGate(double g) { gate_ = std::min(std::max(g, 0.01), 1.0); }  // durata, frazione dello step
  int position() const { return pos_; }

  void padDown(int note, float velocity);
  void padUp(int note);                 // avanza quando si rilascia l'ultimo pad (accordi)
  void param(int id, float value);      // valore di un parametro su questo step, senza avanzare
  void rest();                          // pausa: avanza (in Rec svuota lo step)
  void back();                          // torna allo step precedente senza cancellare

private:
  Sequence *seq_;
  int track_, pos_, step_;
  double gate_;
  Mode mode_;
  bool fresh_;                          // nulla ancora scritto su questo step
  std::bitset<128> held_;
  void touch();
  void moveTo(int tick);
};

}  // namespace seq
