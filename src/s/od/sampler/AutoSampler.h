// AUTOSAMPLE: suona uno strumento nota per nota, lo registra e prepara i sample per un keygroup.
// tick() gira nel thread dello schermo: conta il tempo sui campioni registrati, quindi un disegno lento non sposta niente. L'analisi sta in un altro thread.
#pragma once
#include <od/sampler/Data.h>
#include <od/sampler/Recorder.h>
#include <functional>
#include <future>
#include <string>
#include <vector>

namespace smp
{
  struct AutoPlan
  {
    int from = 36, to = 84, every = 3;             // la nota piu' alta c'e' sempre
    float hold = 3, tail = 2;                      // secondi: nota tenuta, e quanto aspettare la coda al massimo
    int velocities = 1, loudest = 127;
    bool mono = false, loop = true, match = false, manual = false, inputs = false;   // inputs: ingressi fisici, che possono distorcere
    std::vector<int> notes() const;
    int velocity(int layer) const;                 // da 1 a 127, la piu' piano per prima
    double seconds() const;                        // al massimo
    double bytes(int rate) const;
  };
  struct AutoTake
  {
    enum { Good, Silent, Clipped };
    int note = 0, layer = 0, state = Good;
    DataRef data;                                  // gia' tagliato
    int loopAt = -1, loopEnd = -1, fade = 0;       // fotogrammi; -1 = senza loop
    float release = 0.2f, peak = 0, likeness = 0;  // release: secondi di coda sentiti davvero; likeness: quanto combaciano i due punti del loop
  };
  // raw: dalla nota premuta (fotogramma on) in poi; off = lasciata, -1 = non si sa. floor = rumore di fondo (picco)
  AutoTake analyse(const DataRef &raw, int on, int off, float floor, bool loop, bool inputs);
  void level(std::vector<AutoTake> &t, bool match);   // nessuno oltre il fondo scala, tutti nella stessa misura; match = ogni nota forte uguale

  class AutoSampler
  {
  public:
    enum State { Idle, Listening, Settling, Arming, Holding, Tail, Closing, Finishing, Done };
    AutoSampler(Recorder &r) : tape_(r) {}
    ~AutoSampler() { for (auto &w : work_) w.wait(); }
    std::function<void(int note, int velocity)> play;   // velocity 0 = lasciata
    std::function<double()> room;                  // byte ancora liberi per i sample
    bool start(const AutoPlan &p, int rate);       // falso = niente memoria, o il registratore e' occupato
    bool redo(int index, const AutoPlan *p = 0);   // rifa' una sola nota, dopo la fine; di p valgono tempi, forza e loop
    void again();                                  // a mano: rifa' quella appena suonata
    void skip();                                   // a mano: niente nota qui
    void stop();                                   // si tiene cio' che c'e'
    void tick(double now, float peak);             // peak: massimo sentito dall'ultima volta
    void clear();
    State state() const { return state_; }
    bool running() const { return state_ != Idle && state_ != Done; }
    const AutoPlan &plan() const { return plan_; }
    struct Step { int note, layer; int state; };   // state: -1 da fare, -2 in corso, -3 in analisi, poi quelli di AutoTake, 9 = saltata
    const std::vector<Step> &steps() const { return steps_; }
    int at() const { return at_; }
    float floor() const { return floor_; }
    std::vector<AutoTake> takes;                   // quelle buone (o distorte)
    std::string error;
    bool changed = false;                          // una nota rifatta e' pronta

  private:
    Recorder &tape_;
    AutoPlan plan_;
    State state_ = Idle;
    std::vector<Step> steps_;
    std::vector<std::future<AutoTake>> work_; std::vector<int> workOf_;
    int at_ = 0, rate_ = 48000, on_ = 0, off_ = -1; bool single_ = false, sounding_ = false, stopping_ = false;
    float floor_ = 0, heard_ = 0; double since_ = 0, quiet_ = 0, begun_ = 0;
    void next(double now);
    void enter(State s, double now) { state_ = s, since_ = now; }
    void let();
    void collect(bool wait);
    float quiet() const { return std::max(floor_ * 2.5f, 0.0006f); }
  };
}
