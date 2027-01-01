// Le voci del campionatore. process() gira nel thread audio; il resto da qualsiasi thread, con sezioni critiche brevi.
// Chi chiama garantisce che i Data usati restino vivi finche' busy() risponde vero.
#pragma once
#include <od/groove/Groove.h>
#include <od/sampler/Data.h>
#include <atomic>
#include <pthread.h>

namespace smp
{
  enum { Pads = seq::DrumPads, Drums = seq::DrumPrograms, Programs = seq::SamplerPrograms, ChopProgram = Programs };   // da Drums in poi i keygroup, dove i pad sono zone; l'ultimo serve alla pagina CHOP
  inline bool keygroup(int program) { return program >= Drums && program < Programs; }
  // Dove esce una voce: canali del mixer 0-63, master, submix 1-4, uscite 1/2 3/4 5/6
  enum Bus { Channel1 = 0, ToMaster = 64, Sub1, Sub2, Sub3, Sub4, Out12, Out34, Out56, Buses };
  enum FilterKind { NoFilter, LowPass, BandPass, HighPass };

  enum LoopKind { NoLoop, Forward, PingPong };
  enum Curve { Expo, Linear, Logar };              // valori notevoli: in mezzo si va in continuo, da 0 a 2
  //             // Expo: la salita parte piano, la discesa cade subito. Logar: il contrario
  enum LayerMode { ByVelocity, Random, RoundRobin, Together, Morphing };
  enum LfoShape { Triangle, Sine, SawUp, SawDown, Square, Stepped };
  enum GlideWhen { GlideAlways, GlideLegato, GlideSlide };   // Slide: se la nota prima e' tenuta il suono continua, senza un nuovo attacco (solo MONO)
  enum { Layers = 4, LfoSyncs = 14 };
  enum Param { Level, Pan, Tune, Fine, Attack, Decay, Sustain, Release, Filter, Cutoff, Reso, Velocity, Mode, MuteGroup, VoiceCount, Out, Reverse,
               CurveA, CurveD, CurveR, EnvAmount, FAttack, FDecay, FSustain, FRelease, FCurveA, FCurveD, FCurveR, VelCutoff,
               LayerPick, Morph, VelMorph, LfoShapeP, LfoRate, LfoSync, LfoStart, LfoFade, LfoLevel, LfoPitch, LfoFilter, LfoPan, LfoMorph,
               KeyLow, KeyHigh, KeyRoot, KeyCutoff, LoopOut,
               PitchAmount, VelPitch, PAttack, PDecay, PSustain, PRelease, PCurveA, PCurveD, PCurveR, NParams };   // in coda i nuovi: i file di prima restano leggibili
  struct ParamInfo { const char *name; float lo, hi, def, step; };
  extern const ParamInfo params[NParams];
  bool automatable(int param);                     // quelli che un'automazione puo' muovere
  bool stepped(int param);                         // a scatti
  inline float seconds(float x) { return x * x * x * 10; }
  extern const float lfoBeats[LfoSyncs];           // durata di un ciclo in quarti; 0 = libero, in Hz

  struct Part                                      // un layer pronto da suonare
  {
    const Data *data;                              // 0 = vuoto
    int start, end;
    float level, pan, tune;                        // guadagno, -1..1, semitoni
    int loop, loopAt;                              // LoopKind; punto a cui si torna (tra start e end)
    int fade; float alike;                         // dissolvenza prima della fine del giro, in fotogrammi; quanto si somigliano le due parti, -1..1
    float velFrom;                                 // velocity da cui suona, 0..1; 0 = parti uguali
    float beat;                                    // TEMPO LOCK: il BPM proprio del sample; 0 = libero
    float mine[3];                                 // guadagno, pan e semitoni del solo layer: con quelli del pad fanno level, pan e tune
  };
  struct Play : Part                               // un pad: il layer 1 e' la base, gli altri in more
  {
    Part more[Layers - 1];
    float attack, decay, sustain, release;         // secondi e livello
    float curveA, curveD, curveR;                  // Curve
    int filter; float cutoff, reso, velocity;      // cutoff e reso 0..1
    float envAmount, fAttack, fDecay, fSustain, fRelease, velCutoff;   // inviluppo del filtro; quantita' -1..1
    float fCurveA, fCurveD, fCurveR;
    float pitchEnv, velPitch, pAttack, pDecay, pSustain, pRelease, pCurveA, pCurveD, pCurveR;   // inviluppo dell'intonazione: semitoni, e quanto la velocity li riduce
    bool oneShot, reverse;
    int mute, voices, bus;                         // gruppo (0 = nessuno), voci (0 = libere), Bus
    int low, high, root; float keyCutoff;          // solo keygroup: tasti della zona, nota originale, filtro che segue i tasti 0..1
    float glide; int glideWhen; bool glideSpeed, glideSteps;   // portamento: secondi (con glideSpeed, per ottava), a semitoni
    bool loopOut;                                  // al rilascio si esce dal giro e si prosegue nel sample
    int layerMode; float morph, velMorph;
    int lfoShape, lfoSync; bool lfoFree;
    float lfoRate, lfoFade;                        // Hz, secondi
    float lfoLevel, lfoPitch, lfoFilter, lfoPan, lfoMorph;   // -1..1
    float own[4];                                  // Level, Pan, Tune e Fine del pad, come sulle manopole
    const Part &part(int i) const { return i ? more[i - 1] : *this; }
    Part &part(int i) { return i ? more[i - 1] : *this; }
  };
  void put(Play &o, int param, float v);           // un parametro del pad, nella sua unita'
  void settle(Play &o, float boost = 1, float pan = 0, float tune = 0);   // livello, pan e intonazione dei layer, dopo put
  float cutoffHz(float x);                         // 0..1 -> 20 Hz..20 kHz
  float lfoWave(int shape, float phase, float held);   // -1..1; held = valore del gradino casuale
  float shape(float curve, bool rising, float t);    // progresso 0..1 di un tratto di inviluppo, per il disegno

  // Un tratto alla volta. La curva si calcola ogni pochi campioni e in mezzo si va dritti: una somma per campione, qualunque sia
  struct Env
  {
    float v, by, from, to, k, scale;
    int left, stage, piece, total;                 // stage: 0 attacco, 1 decadimento, 2 tenuta, 3 rilascio
    void go(float target, float seconds, float curve, bool rising, double sr);
    void next();
    float at(int done) const;
    // n campioni in un colpo, per cio' che si legge solo ogni tanto; mute = nessuno lo ascolta, basta tenere il tempo
    void walk(int n, float sustain, float decay, float curve, double sr, bool mute);
    void tick() { if (left) { v += by; --left; if (!--piece) left ? next() : void(v = to); } }
  };

  // Chi altro suona i sample del progetto (FOGG): riceve l'audio, e dice se lo sta ancora usando
  struct Reader { virtual void source(int program, const Data *d) = 0; virtual bool busy(const Data *d) = 0; virtual ~Reader() {} };

  class Engine
  {
  public:
    enum { MaxVoices = 80, MaxFrames = 256, Chunk = 16 };
    Engine();
    void setRate(double sr);
    void setTempo(float bpm) { bpm_ = bpm; }
    void setProgram(int program, const Play *pads);
    void preview(const Play &p, float velocity);   // ascolto dallo schermo; uno alla volta
    void stopPreview();
    bool toggle(int program, int pad, float velocity);   // come tap, ma se sta gia' suonando si ferma (falso)
    void follow(int program);                      // le voci in loop prendono subito i nuovi start e end
    void stop(int program);
    int loopingPad(int program);                   // -1 = nessuno
    void tap(int program, int pad, float velocity);   // suona subito, senza passare dal sequencer
    void silence();
    void drop(const Data *d);                      // ferma le voci che lo usano
    bool busy(const Data *d);
    double position(const Data *d);                // punto dell'ultima voce partita, in fotogrammi; -1 = ferma
    double heard(const Data *d, int latency);      // cio' che si sente in questo istante, per i marker al volo
    int sounding();
    int peak();                                    // voci insieme, al massimo, dall'ultima chiamata

    void automate(const seq::ParamHit *h, int n);  // prima di process(), dallo stesso thread: i valori coprono quelli del program
    int automated() { Lock l(mutex_); return nOver_; }
    void process(const seq::DrumHit *hits, int count, int frames);
    const float *bus(int b, int side) const { return used_[b] ? bus_[b][side] : 0; }

  private:
    struct Lock { pthread_mutex_t &m; explicit Lock(pthread_mutex_t &x) : m(x) { pthread_mutex_lock(&m); } ~Lock() { pthread_mutex_unlock(&m); } };
    struct Voice
    {
      bool on, gate, choking, lead, fresh, back, leaving;   // lead: conta per la polifonia; back: sta tornando indietro; leaving: esce dal giro appena puo'
      float key;                                   // altezza della nota in semitoni: con le scale non e' il suo numero
      int program, pad, note, layer, slot, slots;        // slot su slots: posto tra i layer pieni, per il morphing
      uint32_t age;                                // uguale per tutti i layer dello stesso colpo
      float vel;
      Part a;                                      // l'audio, fissato alla partenza
      Play p;                                      // il suono, aggiornato a ogni blocco
      int64_t pos; double base; int64_t step;      // 32.32
      Env env, fenv, penv;
      float gain[2], tail, a1, a2, a3, k, z[2][2];
      double phase; float held, since; uint32_t seed;
      float soft[2][2];                            // livello e pan dell'audio, a passi morbidi: girare una manopola non deve fare click
      float slide, slideBy;                        // semitoni che mancano alla nota, e quanto cambiano a campione
    };
    pthread_mutex_t mutex_;
    double sr_, blockTime_;
    int blockLen_;
    uint32_t clock_, dice_;
    int peak_;
    double samples_;
    std::atomic<float> bpm_;
    uint8_t turn_[Programs + 1][Pads];             // layer suonato per ultimo
    Play play_[Programs + 1][Pads];
    Voice voice_[MaxVoices];
    float bus_[Buses][2][MaxFrames];
    bool used_[Buses];
    void start(int program, int pad, const Play &p, float velocity);
    float aim_ = 0;                                // altezza del colpo che sta partendo
    void chord(int program, int note, float velocity, float pitch);
    void layers(int program, int pad, int note, const Play &p, float velocity, uint32_t age, bool lead);
    void room();
    void begin(int program, int pad, int note, const Play &p, float velocity, int layer, int slot, int slots, uint32_t age, bool lead);
    double lfoStep(const Play &p) const;
    void release(Voice &v);
    void choke(Voice &v);
    void hit(const seq::DrumHit &h);
    void render(Voice &v, int from, int to);
    const Voice *newest(const Data *d) const;
    struct Over { short program, pad, param; float value; };   // pad AllPads = tutto il program
    enum { MaxOver = seq::MaxChased };
    Over over_[MaxOver]; int nOver_ = 0;
    short overs_[Programs + 1] = {0};
    const Play &play(int program, int pad, Play &tmp) const;   // il pad come suona adesso, automazioni comprese
    float last_[Programs];                         // ultima nota di ogni keygroup; < 0 = nessuna
    void forget() { for (float &x : last_) x = -1; }
    void glide(Voice &v, const Play &p, float from);
  };
}
