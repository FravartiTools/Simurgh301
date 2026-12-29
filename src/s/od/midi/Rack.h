// I program CV: note, automazioni e orologio del sequencer diventano tensioni sulle otto uscite.
// Il thread audio mette in coda cio' che deve succedere e quando (come il MIDI); il thread delle uscite chiama run().
#pragma once
#include <od/groove/Groove.h>
#include <od/midi/Cv.h>
#include <atomic>
#include <string>
#include <vector>

namespace cv
{
  enum { Programs = seq::CvPrograms };
  // I numeri finiscono nei progetti e nelle automazioni: i nuovi vanno in fondo
  enum Param { PitchTo, GateTo, VelTo, ModTo, Zero, GateMode, Glide, Tune, Mod, Params };
  enum { Again, Legato, Trigger };
  struct Info { const char *name; float lo, hi, def, step; };
  const Info &info(int p);
  float real(int p, float unit);
  float unit(int p, float real);
  bool automatable(int p);
  bool stepped(int p);
  std::string text(int p, float v);
  double glideTime(float v);                         // secondi
  static const int Divisions = 8;
  extern const int divTicks[Divisions];              // in colpi da 24 per quarto
  extern const char *const divNames[Divisions];

  class Rack
  {
  public:
    static Rack &get();
    Rack();
    // ---- schermo
    std::atomic<float> v[Programs][Params];
    std::string label[Programs];
    std::atomic<int> clockTo{0}, clockEvery{2}, resetTo{0};   // uscita da 1, 0 = nessuna
    std::atomic<bool> clockSwing{false};
    bool dirty = false;
    void set(int program, int p, float x);
    std::string nameOf(int program) const { return label[program].empty() ? std::string("CV ") + (char)('A' + program) : label[program]; }
    void clear();
    std::string write() const;                       // tutto, come sta nel file del progetto
    bool read(const std::string &text);
    bool save(const std::string &file) const;
    bool load(const std::string &file);              // senza file: tutto come di partenza
    // Taratura di ogni uscita, della macchina e non del progetto: vale per le uscite che portano un'altezza
    std::atomic<float> offset[Outs], scale[Outs];    // millivolt; per cento
    bool dirtySetup = false;
    bool saveSetup(const std::string &file) const;
    bool loadSetup(const std::string &file);
    int pitchCode(int out, double volts) const { return fromVolts(volts * scale[out] / 100 + offset[out] / 1000); }

    // ---- thread audio
    void push(double when, const seq::MidiHit &h);   // program da 0
    void clock(double when, const seq::ClockHit &c);
    void automate(const seq::ParamHit *h, int n);

    // ---- thread delle uscite
    void run(double t, int *out);                    // i codici delle otto uscite adesso
    double next() const;                             // quando succede qualcosa di gia' noto
    std::atomic<int> lost{0};
    std::atomic<uint32_t> clocks{0}, resets{0};      // impulsi usciti: per lo schermo, che cosi' brevi non li vedrebbe

  private:
    struct Event { double when; int kind, program, id; float value, bend; };
    enum { Note, Panic, Tick, Start, Go, Stop, Place };
    enum { Ring = 1024, Most = 16 };
    struct Held { int id; double at; float vel; };
    struct Voice { Held held[Most]; int n = 0; bool gate = false; double rise = -1, fall = -1, low = -1, high = -1; double from = 0, to = 0, since = 0, length = 0; float vel = 0; uint32_t turn = 0; };
    std::atomic<float> over_[Programs][Params];
    Event ring_[Ring];
    std::atomic<uint32_t> head_{0}, tail_{0};
    std::atomic<bool> flood_{false};
    std::vector<Event> wait_;
    Voice voice_[Programs];
    uint32_t turn_ = 0;
    int64_t beat_ = 0; bool going_ = false;
    double clockEnd_ = -1, resetEnd_ = -1, last_ = 0;
    float value(int g, int p) const { const float o = over_[g][p]; return o >= 0 ? real(p, o) : v[g][p].load(); }
    void put(const Event &e);
    void handle(const Event &e, double t);
    void note(int g, const Event &e, double t);
    double pitch(const Voice &q, double t) const;
    void slide(Voice &q, double to, double t, double length);
  };
}
