// FOGG: sintetizzatore granulare. Ogni nota e' una nuvola di grani presi da un sample del progetto; il file non si tocca mai.
// Otto note e 128 grani in tutto, divisi fra i program. Come in BEZIER: plan() decide, render() suona una nota (da qualsiasi thread),
// finish() somma sempre nello stesso ordine. Il caso di ogni nota ha il suo seme: con uno o piu' core il suono e' identico.
#pragma once
#include <od/groove/Groove.h>
#include <od/sampler/Engine.h>
#include <atomic>
#include <pthread.h>
#include <string>
#include <vector>

namespace fog
{
  enum { Programs = seq::FoggPrograms, Voices = 8, Slots = 12, MaxFrames = 256, Grains = 128, Most = 64, Dots = 32 };   // Most: grani di una nota sola
  // I numeri finiscono nei progetti e nelle automazioni: non si spostano, i nuovi vanno in fondo
  enum Param { Position, Scan, Start, End, Size, Density, Sync, Shape, AtEnd, KeyMode, Root, Spread, Follow, Tune, Cents, Glide,
               Spray, TimeRand, SizeRand, LevelRand, PitchRand, PitchTo, Reverse, Width,
               Attack, Decay, Sustain, Release, CurveA, CurveD, CurveR, Velocity, Filter, Cutoff, Reso, EnvAmount, FAttack, FDecay, FSustain, FRelease,
               LfoShape, LfoRate, LfoSync, LfoLevel, LfoPosition, LfoPitch, LfoCutoff, LfoSize, VelPosition, VelCutoff, VelSize, BendRange, Volume, Poly, Out, BendNow, Params };
  enum { KeyPitch, KeyPosition };
  enum { Loop, PingPong, Hold };
  enum { ToFree, ToSemis, ToOctaves, ToFifths };
  struct Info { const char *name; float lo, hi, def, step; };
  const Info &info(int p);
  std::string text(int p, float v);
  float real(int p, float unit);                    // 0..1 -> valore vero
  float unit(int p, float real);
  bool automatable(int p);
  bool stepped(int p);
  bool ofSample(int p);                             // appartiene al sample e al progetto, non al suono: un preset non lo cambia
  float window(float shape, float t);               // il volume di un grano lungo la sua vita

  struct Sound { float v[Params]; std::string name; Sound(); std::string write() const; bool read(const std::string &t); };
  struct Preset { const char *name; const char *text; };
  extern const Preset presets[];
  extern const int nPresets;

  class Synth : public smp::Reader
  {
  public:
    Synth();
    void setRate(double sr) { sr_ = sr; }
    void setTempo(float bpm) { bpm_ = bpm; }
    // ---- schermo
    std::atomic<float> v[Programs][Params];
    std::string label[Programs];
    bool dirty = false;
    void set(int program, int p, float value);
    Sound get(int program) const;
    void put(int program, const Sound &s, bool all = false);   // all: anche cio' che appartiene al sample
    void clear();
    bool save(const std::string &file);
    bool load(const std::string &file);
    std::string nameOf(int program) const { return label[program].empty() ? "FOGG " + std::to_string(program + 1) : label[program]; }
    void source(int program, const smp::Data *d);   // il sample, 0 = nessuno. Chi chiama lo tiene vivo finche' busy() risponde vero
    bool busy(const smp::Data *d);
    int peak() { return peak_.exchange(0); }
    int peakGrains() { return peakGrains_.exchange(0); }
    std::atomic<float> level[Programs][2];          // massimo dall'ultima lettura
    std::atomic<float> head[Programs];              // dove nascono i grani adesso, 0..1 del sample; -1 = fermo
    std::atomic<uint32_t> dot[Programs][Dots], dots[Programs];   // gli ultimi grani nati: posto (16 bit), pan (8), volume (8)
    // ---- thread audio
    void automate(const seq::ParamHit *h, int n);
    int plan(const seq::DrumHit *hits, int count, int n);      // quante note ci sono da suonare; program da 0
    void render(int job);
    void finish();
    const float *out(int program, int side) const { return used_[program] ? bus_[program][side] : 0; }

  private:
    struct Grain { int64_t pos, step; double flat; float bend;   // flat: il passo senza rotella; bend: i semitoni di rotella che ha adesso
                   int from, left, total; float gain[2]; const float *window; };   // from: campione del blocco in cui comincia
    struct Live { bool on; float p[Params]; double head; };
    struct Voice
    {
      // deciso da plan()
      bool on, gate, choking; int program, id; float key; uint32_t age;
      std::atomic<const smp::Data *> data, playing;             // della nota; dei grani che suonano adesso
      // di chi suona
      bool sounding, done; int prog; float pitch, slide, slideBy, vel, fade, fadeBy, heard, amp;
      smp::Env env, fenv;
      double head, next, lfo; float held; uint32_t seed;
      float cut, z[2][2];
      Grain grain[Most]; int grains;
      char far[64];
    };
    enum { Begin, Let, Choke };
    struct Event { int frame, slot, kind, program; float key, vel, from; uint32_t seed; const smp::Data *data; };
    double sr_ = 48000;
    std::atomic<float> bpm_{120};
    pthread_mutex_t mutex_;
    std::atomic<const smp::Data *> source_[Programs];
    float over_[Programs][Params];
    Live live_[Programs];
    Voice voice_[Slots];
    std::vector<Event> events_;
    int job_[Slots], jobs_ = 0, n_ = 128, budget_ = Most;
    float part_[Slots][2][2][MaxFrames], bus_[Programs][2][MaxFrames];
    int partOf_[Slots][2];
    bool used_[Programs];
    float last_[Programs];
    double shared_[Programs];                       // il punto comune, in fotogrammi da POSITION
    uint32_t clock_ = 0;
    std::atomic<int> peak_{0}, peakGrains_{0};
    float value(int g, int p) const { const float o = over_[g][p]; return o >= 0 ? real(p, o) : v[g][p].load(std::memory_order_relaxed); }
    void wake(int program);
    void hit(const seq::DrumHit &h, int frame);
    void drop(int slot, int frame);
    void apply(Voice &q, const Event &e);
    void run(Voice &q, float (*to)[MaxFrames], int a, int b);
    void spawn(Voice &q, const Live &l, const smp::Data &d, int frame, float lfo, float every);
  };
}
