// Effetti del mixer: quattro slot in ogni punto (canali, ritorni, submix, master), prima del fader.
// Lo schermo crea e butta gli effetti; il thread audio li prende e li restituisce senza mai aspettare ne' allocare.
#pragma once
#include <atomic>
#include <string>
#include <vector>

namespace fx
{
  // I numeri non finiscono nei file (ci va la sigla), quindi l'ordine e' quello del menu
  enum Type { None, Eq, Comp, Clip, Limit, Drive, Crush, Chorus, Phaser, Tape, Reverb, Grain, Scope, NTypes };
  enum { Slots = 4, MaxParams = 24, Frames = 256, Points = 73 };
  enum Curve { Lin, Log, Step };
  enum Unit_ { Hz, Db, Ratio, Percent, Ms, Seconds, Semis, Plain, Names };

  struct Param { const char *name; float lo, hi, def; Curve curve; Unit_ unit; const char *const *names; };
  struct Info { const char *name, *id, *about; int params; const Param *param; };
  const Info &info(int type);
  int typeOf(const char *id);                                // None se non esiste
  float real(int type, int p, float unit);                   // 0..1 -> valore vero
  float unit(int type, int p, float real);
  inline int steps(int type, int p) { const Param &q = info(type).param[p]; return q.curve == Step ? (int)(q.hi - q.lo) : 0; }
  std::string text(int type, int p, float unit);
  std::string pointName(int i);                              // CH 1, RETURN A, SUB 1, MASTER

  enum EqBand { BandType, BandFreq, BandGain, BandQ };       // cinque file da quattro, poi l'uscita
  enum { EqOut = 20 };
  enum CompParam { Threshold, CRatio, Attack, Release, Makeup, CMix, KeyFilter, KeySource, KeyListen, Knee };
  enum LimitParam { LimIn, LimTop, LimRelease, LimAuto, LimTrue };
  enum DriveParam { DrStyle, DrGain, DrTone, DrBias, DrLow, DrMix, DrOut, DrOver };
  enum CrushParam { CrBits, CrRate, CrFilter, CrCode, CrIn, CrJitter, CrMix, CrOut };
  enum ChorusParam { ChMode, ChRate, ChDepth, ChDelay, ChBack, ChWidth, ChMix, ChSync };
  enum PhaserParam { PhRate, PhDepth, PhCenter, PhBack, PhStages, PhWidth, PhMix, PhSync };
  enum TapeParam { TaTime, TaSync, TaBack, TaMix, TaDrive, TaLow, TaHigh, TaWow, TaMode, TaHeads, TaDuck, TaHold };
  enum ReverbParam { ReType, ReDecay, ReSize, RePre, ReDamp, ReLow, ReMod, ReMix, ReShimmer, RePitch, ReWidth, ReFreeze };
  enum GrainParam { GrPos, GrSize, GrPitch, GrDensity, GrSpray, GrTexture, GrSpread, GrMix, GrBack, GrScatter, GrReverse, GrFreeze, GrTiming, GrSync, GrWander, GrEvery };
  enum ScopeParam { ScTime, ScSync, ScAmp, ScTrigger, ScLevel, ScFreeze };
  float scopeBeats(int sync);                                // quarti; 0 = tempo libero
  inline int mixOf(int type) { return type == Grain ? (int)GrMix : type == Tape ? (int)TaMix : type == Reverb ? (int)ReMix : -1; }       // su un ritorno parte da 100
  float echoMs(int sync, float ms);
  inline bool allowed(int type, int point) { return type != Limit || point == Points - 1; }     // il limiter ritarda: solo sul master
  int latency(int type, double rate);                        // campioni
  float driveShape(int style, float x, float bias);
  float crushShape(int coding, float bits, float x);
  float phaserDb(const float *v, double hz, double rate, double lfo);
  float lfoHz(int sync, float hz);                           // sync 0 = la velocita' scelta, altrimenti a tempo
  enum ClipParam { ClipIn, ClipAt, ClipStyle, ClipOut, ClipMix, ClipOver };
  float eqDb(const float *v, double hz, double rate, int band = -1);       // risposta, per il disegno (v = 0..1); band = una sola
  float compDb(const float *v, float in);                    // livello d'uscita, senza makeup
  float clipShape(int style, float x);                       // 1 = soglia
  double attackTime(int step), releaseTime(int step);        // secondi; 0 = AUTO

  class Unit
  {
  public:
    explicit Unit(int t) : type(t) {}
    virtual ~Unit() {}
    const int type;
    std::atomic<float> reduction{0};                         // dB tolti, il massimo dall'ultima lettura
    virtual void set(const float *v, bool now) = 0;          // valori 0..1; now = senza scivolare
    virtual void process(float *l, float *r, const float *keyL, const float *keyR, int n) = 0;
    virtual void reset() = 0;
    virtual bool light() const { return true; }              // falso: dopo il silenzio non si cancella niente, costa troppo
    virtual int key() const { return -1; }                   // punto del mixer da cui prende la sidechain
    virtual int show(int, float &, float &, float &) const { return 0; }     // cose da disegnare mentre suona: x, y, quanto
    virtual bool shape(float, float, float &, float &) const { return false; }   // il suono in memoria fra x e y secondi fa: minimo e massimo
    virtual int tail() const { return 0; }                   // campioni da tenere acceso dopo il silenzio
  protected:
    void lost(float dB) { if (dB > reduction.load(std::memory_order_relaxed)) reduction.store(dB, std::memory_order_relaxed); }
  };
  Unit *create(int type, double rate);

  struct Slot
  {
    std::atomic<int> type{None};
    std::atomic<bool> on{true};
    std::atomic<float> v[MaxParams], over[MaxParams];        // over: automazione, -1 = nessuna
    float now(int p) const { const float o = over[p]; return o >= 0 ? o : (float)v[p]; }
    std::atomic<Unit *> live{0}, next{0}, trash{0};
    // solo thread audio
    float wet = 0;
    float last[MaxParams];
    bool fresh = true, slept = false, ready = false;                        // ready = ha ricevuto i valori almeno una volta
  };

  class Rack
  {
  public:
    Rack();
    ~Rack();
    Slot slot[Slots];
    // ---- thread dello schermo
    void put(int k, int type);                               // con i valori di partenza
    void swap(int a, int b);
    void sweep();                                            // butta gli effetti restituiti dal thread audio
    void clear() { for (int k = 0; k < Slots; k++) put(k, None); }
    std::string write(int k) const;                          // "EQ5 1 valori..."; vuoto se non c'e' niente
    bool read(int k, const char *line);                      // vuoto = libera lo slot
    // ---- thread audio
    bool any() const { for (const Slot &s : slot) if (s.live.load(std::memory_order_relaxed) || s.next.load(std::memory_order_relaxed)) return true; return false; }
    int key(int k) const { const Slot &s = slot[k]; const Unit *u = s.live.load(std::memory_order_relaxed); return u && s.on ? u->key() : -1; }
    // Vero = qualcosa puo' suonare. key: i punti del mixer, prima del fader
    bool process(float *l, float *r, const float (*keys)[2][Frames], int n);
    int latency() const { int n = 0; for (const Slot &s : slot) if (s.on) n += fx::latency(s.type, rate); return n; }
    static double rate;
    static std::atomic<double> beat;                         // quarti dall'inizio della sequenza a inizio blocco, -1 = fermo
    static std::atomic<float> bpm;                           // per gli LFO a tempo
  private:
    int quiet_ = 0;
  };
}
