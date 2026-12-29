// BEZIER: sintetizzatore a quattro operatori in modulazione di fase, con l'oscillatore a due curve di Bezier di Fravarti Tools.
// Ogni operatore puo' muovere la fase, il punto di mezzo (bp) e le punte delle due gobbe (x1, x2) di tutti gli altri, campione per campione.
// Sedici voci in tutto, divise fra i program. plan() decide, render() suona a gruppi di quattro voci (ogni gruppo da qualsiasi thread), finish() somma
// sempre nello stesso ordine: con uno o piu' core il suono e' identico.
#pragma once
#include <od/groove/Groove.h>
#include <od/sampler/Engine.h>
#include <atomic>
#include <string>
#include <vector>

namespace bez
{
  enum { Ops = 4, Programs = seq::SynthPrograms, Voices = 16, Slots = 20, MaxFrames = 256, Groups = Slots / 4 };
  // I numeri finiscono nei progetti e nelle automazioni: non si spostano
  enum OpParam { Ratio, Fine, Bp, X1, X2, W, Feedback, Gain, Velocity, Attack, Decay, Sustain, Release, CurveA, CurveD, CurveR, Left, Right, OpParams, Stride = 24 };
  enum Kind { ToPhase, ToBp, ToX1, ToX2, Kinds };
  enum Param { FirstMatrix = Ops * Stride, Volume = FirstMatrix + 64, Poly, GlideTime, GlideWhen, BendRange, Tune, Cents, Out, BendNow, Params };
  inline int op(int k, int p) { return k * Stride + p; }
  inline int cell(int kind, int to, int from) { return FirstMatrix + kind * 16 + to * 4 + from; }
  inline bool isOp(int p) { return p >= 0 && p < FirstMatrix && p % Stride < OpParams; }
  inline bool isCell(int p) { return p >= FirstMatrix && p < Volume; }
  inline bool exists(int p) { return p >= 0 && p < Params && (p >= FirstMatrix || isOp(p)); }
  struct Info { const char *name; float lo, hi, def, step; };
  const Info &info(int p);
  std::string name(int p);                          // "OP 2  RATIO", "OP 3 > OP 1  PHASE"
  std::string text(int p, float v);
  float real(int p, float unit);                    // per automazioni e manopole: 0..1 -> valore vero
  float unit(int p, float real);
  bool automatable(int p);
  bool stepped(int p);
  float wave(float ph, float bp, float x1, float x2, float w);   // l'oscillatore, per il disegno

  struct Sound { float v[Params]; std::string name; Sound(); std::string write() const; bool read(const std::string &t); };
  struct Preset { const char *name; const char *text; };
  extern const Preset presets[];
  extern const int nPresets;

  class Synth
  {
  public:
    Synth();
    void setRate(double sr) { sr_ = sr; }
    // ---- schermo
    std::atomic<float> v[Programs][Params];
    std::string label[Programs];
    bool dirty = false;
    void set(int program, int p, float value);
    Sound get(int program) const;
    void put(int program, const Sound &s, bool keepOut = true);
    void clear();
    bool save(const std::string &file);
    bool load(const std::string &file);
    std::string nameOf(int program) const { return label[program].empty() ? "BEZIER " + std::to_string(program + 1) : label[program]; }
    int peak() { return peak_.exchange(0); }
    std::atomic<float> level[Programs][2];          // massimo dall'ultima lettura
    std::atomic<float> shown[Programs][Ops];        // inviluppo dell'ultima voce, per lo schermo
    // ---- thread audio
    void automate(const seq::ParamHit *h, int n);
    int plan(const seq::DrumHit *hits, int count, int n);      // quanti gruppi ci sono da suonare; program da 0
    void render(int group);
    void finish();
    const float *out(int program, int side) const { return used_[program] ? bus_[program][side] : 0; }

  private:
    typedef float V __attribute__((vector_size(16)));
    struct Shape { float a, d, s, r, ca, cd, cr, vel; };
    struct Patch                                     // un program in un istante
    {
      float bp[Ops], x1[Ops], x2[Ops], w[Ops], fb[Ops], gain[Ops], l[Ops], r[Ops], tune[Ops], m[Kinds][Ops][Ops], bend;
    };
    struct Live { bool on; Patch from, to; Shape env[Ops]; uint32_t uses[Kinds][Ops]; bool audible[Ops]; };
    struct Voice
    {
      // deciso da plan()
      bool on, gate, choking;
      int program, id; float key, vel; uint32_t age;
      // di chi suona
      bool sounding, done; float pitch, slide, slideBy, fade, fadeBy, heard;
      smp::Env env[Ops]; float phase[Ops], y[Ops], out[Ops], low[Ops], amp[Ops], velocity;
      int playing;                                   // program che sta suonando
      char far[64];
    };
    enum { Start, Let, Choke, Slide };
    struct Event { int frame, slot, kind, program; float key, vel, slide; };
    double sr_ = 48000;
    float over_[Programs][Params];
    Live live_[Programs];
    Voice voice_[Slots];
    std::vector<Event> events_;
    int group_[Groups][4], groups_ = 0, n_ = 128;
    float part_[Groups][4][2][MaxFrames], bus_[Programs][2][MaxFrames];
    int partOf_[Groups][4];
    bool used_[Programs];
    float last_[Programs];
    uint32_t clock_ = 0;
    std::atomic<int> peak_{0};
    float value(int program, int p) const { const float o = over_[program][p]; return o >= 0 ? real(p, o) : v[program][p].load(std::memory_order_relaxed); }
    void patch(int program, Patch &o, Live &l) const;
    void wake(int program);
    void hit(const seq::DrumHit &h, int frame);
    void drop(int slot, int frame);
    void apply(Voice &q, const Event &e);
  };
}
