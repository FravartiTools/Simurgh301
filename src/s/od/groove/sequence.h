// Struttura dati: progetto > sequenze > tracce > eventi. C++11, nessuna dipendenza.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include <od/groove/arp.h>

namespace seq {

const int PPQ = 960;          // tick per semiminima (la griglia MPC da 96 e' un sottomultiplo esatto)
const int MaxTracks = 64;
const int MaxBars = 999;
const int MaxChased = 512;     // parametri diversi ripresi entrando a meta' di una traccia

// Valori di quantizzazione, in tick
enum Grid { G1_4 = 960, G1_8 = 480, G1_8T = 320, G1_16 = 240, G1_16T = 160,
            G1_32 = 120, G1_32T = 80, G1_64 = 60 };

struct TimeSig {
  int num, den;
  TimeSig(int n = 4, int d = 4) : num(n), den(d) {}
  bool valid() const {
    return num >= 1 && num <= 32 &&
           (den == 1 || den == 2 || den == 4 || den == 8 || den == 16 || den == 32);
  }
  int beatTicks() const { return PPQ * 4 / den; }
  int ticks() const { return num * beatTicks(); }
};

// Che cosa muove un evento Param. MIDI: 0-127 = control change, poi pitch bend e pressione.
// Poi le uscite AUTO 1-16 verso l'ER-301 e i comandi del mixer (MixTarget + canale * 8 + MixValue), che valgono su qualsiasi traccia.
// Campionatore: SamplerParam + pad * 256 + parametro; pad 64 = tutto il program. Il valore va sempre da 0 a 1.
enum Target { PitchBend = 128, Pressure = 129, AutoTarget = 0x100, MixTarget = 0x200, FxTarget = 0x4000, SamplerParam = 0x10000, SynthParam = 0x18000, FoggParam = 0x1C000, CvParam = 0x20000, Targets = 0x24000 };
// Effetti del mixer: FxTarget + canale * 128 + slot * 32 + parametro
enum MixValue { MixLevel, MixPan, MixSendA, MixMute = 6, MixValues = 8 };
const int Autos = 16, MixStrips = 73, AllPads = 64;
enum { GlideTime = 200, Bend = 201 };                 // parametri del program intero, oltre a quelli dei pad
enum { SynthBend = 168, FoggBend = 55 };              // il BendNow di BEZIER e di FOGG
inline int samplerTarget(int pad, int param) { return SamplerParam + pad * 256 + param; }
inline bool isAuto(int t) { return t >= AutoTarget && t < AutoTarget + Autos; }
inline bool isMix(int t) { return t >= MixTarget && t < MixTarget + MixStrips * MixValues; }
inline int fxTarget(int strip, int slot, int param) { return FxTarget + strip * 128 + slot * 32 + param; }
inline bool isFx(int t) { return t >= FxTarget && t < FxTarget + MixStrips * 128; }
inline int stripOf(int t) { return isMix(t) ? (t - MixTarget) / MixValues : isFx(t) ? (t - FxTarget) / 128 : -1; }   // il punto del mixer
const int Rows = MaxTracks + MixStrips;     // le tracce, poi una traccia fantasma per ogni punto del mixer: solo automazioni
inline bool isShared(int t) { return isAuto(t) || isMix(t) || isFx(t); }   // non dipende dal program della traccia

struct Event {
  enum Type { Param, Note };
  int tick;
  int duration;   // solo Note, in tick
  Type type;
  int id;         // numero di nota/pad oppure parametro, vedi Target
  float value;    // velocity 0..1 oppure valore del parametro
  short chance;             // 0..100 = probabilita' in %; oltre 100 = condizione "a:b" (vedi condition())
  mutable bool fired;       // ha suonato all'ultimo passaggio? (scritto dal Player)
  bool selected, fresh;     // scelta nella griglia; appena registrata
  bool free;                // posizione esatta: lo swing in tempo reale non la sposta
  bool here;                // segno di passaggio per ritrovare un evento dopo averli riordinati
  // RATCHET: una nota divisa. parts = in quante parti (0 = intera), part = quale; whole = durata di prima, span = lo spazio diviso
  short parts, part; int whole, span;
  static Event note(int t, int n, float v, int d) { Event e = {t, d, Note, n, v, 100, true, false, false, false, false}; return e; }
  static Event param(int t, int p, float v) { Event e = {t, 0, Param, p, v, 100, true, false, false, true, false}; return e; }
};

// Condizioni: 101 = 1:2, 102 = 2:2, 103 = 1:3 ... La nota suona solo al giro a di ogni b.
const int ChanceMax = 117;
inline bool condition(int chance, int &a, int &b) {
  static const int groups[4] = {2, 3, 4, 8};
  int k = chance - 101;
  if (k < 0) return false;
  for (int g = 0; g < 4; g++) { if (k < groups[g]) { a = k + 1; b = groups[g]; return true; } k -= groups[g]; }
  return false;
}

// Un pezzo di registrazione sulla linea del tempo di una traccia AUDIO. Il punto d'inizio e' musicale, la durata e' in campioni:
// l'audio non segue i cambi di tempo. Su una traccia ne suona uno alla volta
struct Clip {
  int take, tick;               // quale file (vedi smp::Reel); dove comincia
  int64_t from, to;             // la parte che si sente, in campioni
  int in, out;                  // dissolvenze, in campioni
  float gain;
  float beat;                   // TEMPO LOCK: il BPM proprio del pezzo; 0 = suona alla sua velocita', qualunque sia il tempo
  int64_t length() const { return to - from; }
  static double one;            // campioni in un tick a 1 BPM
  double per(double now) const { return beat > 0 ? one / beat : now; }   // campioni del file in un tick; now = quelli del tempo di adesso
};

struct Track {
  std::string name;
  bool muted, solo;
  int program;                  // destinazione, vedi Groove
  uint64_t padMute;             // un bit per pad (64 nei drum program)
  int knob[4] = {-1, -1, -1, -1};   // che cosa muovono i Q-Link nella pagina AUTO; -1 = scelta di partenza
  ArpSet arp;                   // suona le note della traccia, scritte e dal vivo, una alla volta
  std::vector<Event> events;    // sempre ordinati per tick; a pari tick i Param prima delle Note
  std::vector<Clip> clips;      // solo tracce AUDIO, ordinati, mai sovrapposti
  bool empty() const { return events.empty() && clips.empty(); }
  void lay(Clip c, double perTick);   // mette un pezzo: cio' che trova sotto si accorcia, si divide o sparisce. perTick = campioni per tick
  Track() : muted(false), solo(false), program(0), padMute(0) {}
  void sort();
  bool rolled(size_t i) const;        // la nota i fa parte di un ratchet ancora intero?
  void fold(std::vector<std::vector<Event>> &rest, bool chosen);   // toglie le parti dopo la prima, che restano legate a lei; chosen = solo i gruppi tutti scelti
  void unfold(std::vector<std::vector<Event>> &rest, int length);  // e le rimette, dovunque sia andata
  void insert(const Event &e);
  size_t firstAt(int tick) const;
  int eraseRange(int from, int to);   // [from, to)
};

struct Position { int bar, beat, tick; };   // bar e beat partono da 1

class Sequence {
public:
  std::string name;
  double bpm;
  bool loop;
  int swing, swingGrid;         // 50..75 %; griglia in tick (1/8 o 1/16)
  int loopFrom, loopTo;         // battute da ripetere, da 0; -1 = tutta la sequenza
  std::vector<Track> tracks;

  explicit Sequence(int bars = 2, TimeSig ts = TimeSig(), int nTracks = 1);

  int length() const { return starts_.back(); }
  int barCount() const { return (int)bars_.size(); }
  TimeSig signature(int bar) const { return bars_[bar]; }
  int barStart(int bar) const { return starts_[bar]; }
  int barAt(int tick) const;            // indice da 0
  Position position(int tick) const;
  int tickOf(int bar, int beat, int tick = 0) const;   // inverso di position()

  // Modifiche alla struttura: gli eventi successivi si spostano con le loro battute.
  bool setSignature(int bar, TimeSig ts);   // accorciando, gli eventi oltre la fine battuta si perdono
  bool insertBars(int at, int count, TimeSig ts);
  bool deleteBars(int at, int count);       // almeno una battuta deve restare

  // Griglia relativa all'inizio di ogni battuta: ogni stanghetta e' sempre un punto di griglia.
  bool onGrid(int tick, int step) const;
  int nextGrid(int tick, int step) const;   // > tick, al massimo length()
  int prevGrid(int tick, int step) const;   // < tick; da 0 torna in fondo alla sequenza

  // Swing: sposta in avanti il secondo punto di ogni coppia, senza toccare gli eventi.
  int warp(int tick) const;                 // posizione scritta -> posizione suonata (monotona)
  int unwarp(int tick) const;
  int warpBy(int tick, int swing, int grid) const;
  int unwarpBy(int tick, int swing, int grid) const;
  int heard(const Event &e) const { return e.free ? e.tick : warp(e.tick); }   // quando suona davvero
  bool loopRange(int &a, int &b) const;     // in tick; falso se si ripete tutto
  bool audible(int track) const;            // muto e solo

private:
  std::vector<TimeSig> bars_;
  std::vector<int> starts_;                 // barCount()+1 valori
  void rebuild();
  void shift(int from, int delta);
};

struct Project { std::vector<Sequence> sequences; };

// Song: sequenze una dopo l'altra. Con own i muti sono quelli di mutes (un bit per traccia) e non quelli della sequenza
struct SongStep { int seq, reps; bool own; uint64_t mutes; };
struct Song {
  std::string name;
  int loopTo;                   // finita, si riparte da questo passo; -1 = ci si ferma
  std::vector<SongStep> steps;
  Song() : loopTo(-1) {}
};
const int Songs = 16, MaxSongSteps = 500, MaxReps = 99;

}  // namespace seq
