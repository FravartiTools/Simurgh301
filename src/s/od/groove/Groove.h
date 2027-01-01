// Sequencer e pad della MPC: 64 sequenze x 64 tracce che producono gate e CV per l'ER-301.
// I comandi arrivano da qualsiasi thread; process() dal thread audio. Un mutex con ereditarieta'
// di priorita' protegge i dati: le sezioni critiche durano pochi microsecondi.
#pragma once
#include <od/groove/player.h>
#include <od/groove/step_recorder.h>
#include <pthread.h>
#include <map>

namespace seq {

const int Pads = 16;
const int Sequences = 64;
const int Knobs = 4;
const int Voices = 8;              // voci KEY dell'ER-301
const int Clocks = 15, ClockRun = 10;             // battuta, 1/4, 1/8, 1/16, 1/32, 1/8T, 1/16T, 24 ppq, START, giro, RUN; poi con lo swing: 1/8, 1/16, 1/32, 24 ppq
const int DrumPads = 64;           // 4 banchi da 16
const int DrumPrograms = 32;
const int KeygroupPrograms = 16;
const int FirstDrum = 1 + Voices, FirstKeygroup = FirstDrum + DrumPrograms;
const int SamplerPrograms = DrumPrograms + KeygroupPrograms;
const int MidiKeys = 32, MidiDrums = 16, MidiPrograms = MidiKeys + MidiDrums;
const int FirstMidi = FirstDrum + SamplerPrograms, FirstMidiDrum = FirstMidi + MidiKeys;
const int AudioPrograms = 8, FirstAudio = FirstMidi + MidiPrograms;     // tracce AUDIO: registrazioni lette dal disco
const int SynthPrograms = 16, FirstSynth = FirstAudio + AudioPrograms;     // BEZIER
const int FoggPrograms = 16, FirstFogg = FirstSynth + SynthPrograms;         // FOGG
const int CvPrograms = 8, FirstCv = FirstFogg + FoggPrograms;                // CV: le uscite CV/gate della macchina
const int Programs = FirstCv + CvPrograms;   // 0 = PADS, 1..8 = KEY 1..8 (ER-301), poi i drum program e i keygroup del campionatore, poi i MIDI: prima le tastiere, poi quelli a pad
inline bool isKey(int program) { return program >= 1 && program <= Voices; }
inline bool isDrum(int program) { return program >= FirstDrum && program < FirstKeygroup; }
inline bool isKeygroup(int program) { return program >= FirstKeygroup && program < FirstMidi; }
inline bool isSampler(int program) { return program >= FirstDrum && program < FirstMidi; }
inline bool isMidi(int program) { return program >= FirstMidi && program < FirstAudio; }
inline bool isAudio(int program) { return program >= FirstAudio && program < FirstSynth; }
inline bool isSynth(int program) { return program >= FirstSynth && program < FirstFogg; }
inline bool isFogg(int program) { return program >= FirstFogg && program < FirstCv; }
inline bool isCv(int program) { return program >= FirstCv && program < Programs; }
inline bool isMidiDrum(int program) { return program >= FirstMidiDrum && program < FirstAudio; }
inline bool isBanked(int program) { return isDrum(program) || isMidiDrum(program); }                // 64 pad su 4 banchi
inline bool isMelodic(int program) { return isKey(program) || isKeygroup(program) || isSynth(program) || isFogg(program) || isCv(program) || (isMidi(program) && !isMidiDrum(program)); }   // i pad sono una tastiera
inline int topNote(int program) { return isMelodic(program) ? 127 : isBanked(program) ? DrumPads - 1 : Pads - 1; }
struct DrumHit { int frame, program, pad; float vel, bend; };   // program da FirstDrum; pad = nota nei keygroup; vel 0 = rilascio; program -1 = tutto zitto

struct MidiHit { int frame, program, kind, id; float value, bend; };   // bend: semitoni in piu' o in meno, dalla scala del program
   // program da 0, quelli CV da FirstCv - FirstMidi; frame < 0 = suonato adesso, senza aspettare l'audio
// Tracce AUDIO. slot = program da FirstAudio
struct AudioHit { int frame, slot; Clip clip; int64_t skip; };   // si parte da skip campioni dentro il pezzo; take 0 = silenzio
struct AudioWant { int take; int64_t from, to; };                // campioni che serviranno presto, i piu' urgenti prima
struct Taping { int slot, take, from, to; bool on; };            // registrazione: in questo blocco comincia a from e finisce a to (-1 = no); on = in corso alla fine del blocco
struct ClipView { Clip clip; double end; };                      // end: tick a cui finisce, al tempo di adesso
struct ParamHit { int program, target; float value; };           // automazione: program -1 se vale per tutti; valore -1 = il parametro torna libero
enum MidiKind { MidiNote, MidiParam, MidiPanic };                // nota: valore 0 = rilascio
enum { Straight = 1, Swung = 2 };                                // due orologi in uscita: chi ascolta sceglie
struct ClockHit { int frame, kind, value, which; };              // orologio MIDI in uscita; which: per chi e'
enum ClockKind { ClockTick, ClockStart, ClockContinue, ClockStop, ClockPosition };   // posizione in sedicesimi
struct ExtSync { bool on; double tick, bpm; double quantum = 0; int peers = 0; };   // orologio esterno: tick dal suo START all'istante in cui questo blocco si sentira'
// Con quantum > 0 non comanda nessuno: e' una sessione Link. tick e' la posizione comune, si parte e si resta in fase ogni quantum tick,
// e cio' che succede qui si propone agli altri:
struct SessionAsk { double bpm = 0; bool align = false; double tick = 0; int play = -1; };   // tempo nuovo; "adesso siamo a tick"; 1 = partiti, 0 = fermi
struct GrooveState {               // fotografia per luci e schermo
  bool playing, erase, repeat, full, levels, bpmFromSeq, countIn, soloing, waiting;   // waiting: si parte alla prossima battuta della sessione
  int rec;                         // 0 no, 1 REC, 2 OVERDUB
  int counting;                    // movimenti che mancano alla fine del conteggio, 0 = no
  int padMode, bank;               // Groove::PadMode
  int sequence, pending, tick, track, program, padSelected;
  int lane;                               // la traccia di cui si vedono le automazioni: track, o MaxTracks + punto del mixer
  int bar, bars;                   // da 0
  Position pos;
  TimeSig sig;
  int automation; bool knobsAuto;  // Groove::Automation; i Q-Link muovono le corsie anche fuori dalla pagina AUTO
  bool tcOff;                      // TIMING CORRECT spento: si registra a 960 ppq
  int step, stepIndex, swing, swingGrid, loopFrom, loopTo;   // loopFrom -1: nessun pezzo in loop
  bool loop; int loopA, loopB;     // LOOP acceso, e le battute scritte nei campi FROM e TO
  double bpm;
  int when, from, octave, clickMode, pass;
  bool hold;
  int undo, redo, clipboard, selection, firstKey;
  bool songOn, songPlays;                  // si suona la song; e' in corso
  int song, songStep, songRep, songReps, songSteps;
  char seqName[24], trackName[24], pendingName[24];
  uint32_t hits[Pads];             // contatore colpi, per i lampeggi
  unsigned padMute, hasNotes;
  float knob[Knobs]; int curve[Knobs];
  bool seqUsed[Pads], trackUsed[Pads], trackMuted[Pads], trackSolo[Pads];   // del banco corrente
  uint32_t trackHits[MaxTracks];
};
struct NoteView { int tick, dur, id, chance; float vel; bool selected, fired, free; short parts, part; };
struct PointView { int tick; float value; };
struct LaneView { int target, points, track; };
struct StepView { bool note; int tick, dur, id, chance, bar, beat, sub; float value; bool selected, free, fired; };
struct ArpView { ArpSet set; bool can, muted; int notes[ArpSet::MaxNotes], n, sounding[ArpSet::MaxNotes], on, step, octave; };   // note tenute, quelle che suonano ora, passi fatti
struct StepInfo { int total, selected, now; };   // quanti eventi, quanti scelti, l'ultimo passato dal cursore (-1 = nessuno)
struct TrackView { char name[24]; int program, notes; bool muted, solo, arp; unsigned char map[64]; };
struct SeqView { char name[24]; int bars; bool used; };

class Groove : private Sink {
public:
  enum PadMode { Play, TrackMute, PadMute, NextSeq, TrackPick, TrackSolo };
  enum Field { Velocity, Duration, Shift, Chance, NFields };
  static const int NWhen = 5, NSteps = 8;
  static const int StepValues[NSteps];
  explicit Groove(double sampleRate);

  // Song
  void setSongOn(bool on);
  bool selectSong(int i);                  // falso mentre suona
  Song song(int i) { Lock l(mutex_); return songs_[i < 0 ? 0 : i >= Songs ? Songs - 1 : i]; }
  void setSong(int i, const Song &s);      // anche mentre suona
  uint64_t mutesOf(int sequence);          // tracce che non si sentono, un bit ciascuna
  uint64_t tracksIn(int sequence);         // tracce con qualcosa dentro
  int lengthOf(int sequence, double *seconds);   // battute
  void songCue(int step);                  // da fermi: PLAY parte da qui
  int songToSequence(bool *mixed = 0, int to = -1);     // to = -1: la prima sequenza vuota. -1 = nessun posto, -2 = piu' di 128 battute, -3 = song vuota, -4 = sta suonando. mixed: tracce con program diversi
  // Pad e trasporto
  void pad(int index, float velocity);     // 0 = rilascio
  void setPadMode(int m);
  void tile(int index);                    // come il pad, dallo schermo
  void key(int note, float velocity);      // tastiera MIDI: 0 = rilascio. Suona e registra come i pad
  void follow(bool fromStart);             // START o CONTINUE da un orologio esterno
  void cue(int sixteenth);                 // posizione da un orologio esterno, solo da fermi
  bool running() { Lock l(mutex_); return player_.playing(); }
  // Altezza dei 128 tasti di un program, in semitoni (60 = C4; sotto -100 = muto), e quale tasto comincia la scala, di quante note
  void setPitch(int program, const float *semis, int root, int notes);
  float pitchOf(int program, int key) { Lock l(mutex_); return pitch_[program][key & 127]; }
  int firstKey();                          // tasto del primo pad
  bool active() { Lock l(mutex_); return player_.playing() || armed_ || preroll_; }
  int tracksOn(int program);               // tracce che usano il program, in tutte le sequenze
  int trackProgram() { Lock l(mutex_); return trackNow().program; }
  void strike(int program, int id, float velocity) { Lock l(mutex_); plain_ = program; if (id >= 0 && id < 128) sound(program, id, velocity); }   // AUTOSAMPLE: una nota di un program qualsiasi, senza la scala, finche' non arriva strikeEnd
  void strikeEnd() { Lock l(mutex_); plain_ = -1; }
  void audition(int id, float velocity);   // fa sentire una nota della traccia, senza registrarla
  void setBank(int b);
  void setRepeat(bool on);                 // NOTE REPEAT tenuto
  void latchNext(bool on);                 // SHIFT tenuto: il pad resta in note repeat
  void toggleFull();
  void toggleLevels();
  void play(bool fromStart);
  void stop();
  void record(int mode);                   // 1 REC, 2 OVERDUB; di nuovo = spegne
  void setErase(bool e);
  void tap(double seconds);
  void rest();
  void back();
  void moveCursor(int steps);              // da fermi
  void locate(int tick);

  // Impostazioni
  void addBpm(double d);
  void toggleTempoSource();
  void addStep(int d);                     // sotto 1/4 c'e' OFF
  void toggleTc();
  void addSwing(int d);
  void toggleSwingGrid();
  void addOctave(int d);
  void addClick(int d);
  void toggleCountIn();
  void addWhen(int d);
  void toggleFrom();
  void toggleHold();
  void sudden();
  void cancelNext();
  void select(int sequence);               // come toccare la sequenza sui pad
  void addSequence(int d);

  // Sequenza corrente
  void addBars(int d);
  void addNumerator(int d);
  void addDenominator(int d);
  int setSignature(int from, int to, TimeSig t, bool *changed = 0);      // a tutte queste battute; dice quante note si sono perse accorciando
  bool goBar(int d);                       // avanti o indietro di battute, da fermi
  void addLoopFrom(int d);
  void addLoopTo(int d);
  void loopHere(bool down);                // premuto = inizio, rilasciato = fine
  void setSeqName(const char *n);
  void copySequence(int to);
  void clearSequence();
  void doubleSequence();
  void insertBar(int at);
  void deleteBar(int at);
  int freeze(int to = -1);                 // "Fissa": l'ultimo giro ascoltato diventa una sequenza; -1 = nessun posto, -4 = sta suonando
  int freePlace() { Lock l(mutex_); return freeSequence(); }
  // Esportazione: suona da capo la song (senza giro finale) o la sequenza intera, reps volte, e poi si ferma e rimette tutto com'era
  bool bounce(bool song, int reps);
  // Thread audio, dopo process(): dove il sequencer e' partito e si e' fermato in questo blocco, -1 = no
  bool edges(int &from, int &to) const { from = runFrom_; to = runTo_; return runOn_; }   // vero = suona ancora
  double heardBeat() const { return heardBeat_; }   // quarti dall'inizio della sequenza a inizio blocco; -1 = fermo
  double heard() const { return heard_; }  // thread audio: il tempo di questo blocco

  // Tracce
  void setTrack(int t);
  void addProgram(int d);
  void setProgram(int p);
  void setTrackName(const char *n);
  void setArp(const ArpSet &a);            // della traccia scelta
  void arpView(ArpView &v);
  void toggleMute(int t);
  void toggleSolo(int t);
  void muteAll();
  void unmuteAll();
  void clearSolo();
  void copyTrack(int to);
  void clearTrack();
  void transpose(int d);
  void quantize(int strength);             // tutta la traccia, al valore di T.C.
  // Timing Correct sulle note gia' scritte. Rende quante note ha toccato.
  enum Scope { Selected, WholeTrack, Bars, AllTracks };
  struct Correct { int scope, fromBar, toBar, grid, strength, swing, swingGrid, shift; };   // grid 0 = non quantizza; swing 50 = nessuno; shift in tick
  int correct(const Correct &c);

  // Note della traccia corrente
  bool tapNote(int tick, int id);          // vero = aggiunta, falso = tolta
  bool pickNote(int tick, int id, bool add); // sceglie la nota sotto il dito
  void selectRect(int from, int to, int low, int high, bool add);
  void selectAll();
  void deselect();
  void nudge(int field, int delta);        // note scelte
  int ratchet(int delta);                  // divide le note scelte in 1..16 parti uguali; dice in quante (0 = nessuna nota)
  void setField(int tick, int id, int field, float v01);
  bool moveSelection(int steps, int semis, bool drag = false);   // false se una nota uscirebbe
  void beginDrag();                        // un solo punto di UNDO per tutto il trascinamento
  void dropSelection();                    // le note spostate sostituiscono quelle su cui cadono
  // Battute: "after" e' quante battute restano prima (0 = all'inizio). Rendono quante ne hanno toccate.
  int copyBars(int from, int to, int after, int copies);
  int insertEmpty(int after, int count);
  int deleteRange(int from, int to);
  void barNotes(int *count, int n);        // note di tutte le tracce, battuta per battuta
  void copyNotes();
  void pasteNotes();                       // alla posizione corrente
  void deleteNotes();
  void undo();
  void redo();

  enum Curve { Linear, Exponential, Logarithmic, Bipolar, NCurves };
  void turn(int knob, float delta);
  void nextCurve(int knob);
  static float shape(float x, int curve);

  // Tracce AUDIO: i pezzi della traccia scelta. index = posto nell'elenco di clips(); rendono il posto nuovo, -1 = niente
  enum ClipField { ClipStart, ClipEnd, ClipIn, ClipOut, ClipGain };
  int clips(ClipView *out, int max);
  int clipMove(int index, int tick);
  int clipCut(int tick);                   // il pezzo sotto quel punto diventa due; rende quello di destra
  bool clipDelete(int index);
  int clipEdit(int index, int field, int64_t samples, float gain = 0);   // spostamento in campioni; il guadagno in dB
  int clipLock(int index, float beat);     // TEMPO LOCK di un pezzo: il suo BPM, 0 = libero; rende dov'e' finito
  int clipCopy(int index);
  int clipPaste(int tick);
  int clipAdd(int take, int64_t from, int64_t to, int tick);
  double perTick() { Lock l(mutex_); return samplesPerTick(); }
  void usedTakes(std::vector<int> &out);   // in tutte le sequenze e in cio' che si puo' ancora annullare
  void offerTake(int id, int latency) { Lock l(mutex_); nextTake_ = id; tapeLate_ = latency; }   // il prossimo file pronto da registrare; latency = campioni di ritardo dell'ingresso
  int offeredTake() { Lock l(mutex_); return nextTake_; }
  bool taping() { Lock l(mutex_); return tape_.on; }
  bool tapeView(ClipView &v);               // la registrazione in corso, se sta nella traccia scelta
  int ahead(AudioWant *out, int max);      // dal thread del disco: che cosa sta per servire
  const AudioHit *audio(int &n) const { n = nAudio_; return audio_; }                            // come drums()
  const Taping &tape() const { return taped_; }
  unsigned audioMask() const { return audioMask_; }                                               // slot che si sentono

  // Automazioni. Durante il PLAY coprono il valore di partenza senza cambiarlo; allo STOP torna quello
  enum Automation { AutoOff, AutoRead, AutoWrite };
  void setAutomation(int m);
  void setKnobsAuto(bool on);
  // Una manopola si e' mossa. Vero = scritto (o cancellato, con ERASE) nella traccia; falso = tocca a chi chiama cambiare il valore di partenza.
  // before = valore prima del movimento, < 0 se non si sa
  bool control(int target, float value, float before, bool send = true, int home = -1);      // home: la traccia dove scrivere, -1 = quella scelta
  // L'automazione di un canale (fader, mandate, effetti) sta nella traccia dello strumento che ci suona dentro;
  // se non ci suona nessuno, e per ritorni, submix e master, nella traccia fantasma di quel punto
  typedef bool Feeds[MixStrips][Programs];             // quali program arrivano a ogni punto del mixer
  int homeOf(int target, const Feeds &feeds);
  void viewLanes(int row);                             // quale traccia mostrano le corsie: -1 = quella scelta, MaxTracks + punto = fantasma
  int gather(const Feeds &feeds);                      // porta li' quelle rimaste in tracce che non c'entrano; quante ne ha spostate
  // Come control, ma se non si scrive il valore si sente lo stesso, sopra il program e l'automazione, fino allo STOP
  bool touch(int target, float value, float before, int home = -1);
  int held(int target, float &v, int program = -2);    // 1 = lo muove un'automazione, 2 = una mano (touch), 0 = libero; -2 = program della traccia
  float manual(int target, bool *known = 0);           // ultimo valore dato a mano a un CC o a un'uscita AUTO
  int knobTarget(int k);                               // -1 = scelta di partenza
  void setKnobTarget(int k, int target);
  int lanesElsewhere(LaneView *out, int max);          // mixer, effetti e ER-301 automatizzati nelle altre tracce
  int lanes(LaneView *out, int max);                   // parametri automatizzati nella traccia
  int points(int target, PointView *out, int max, int from, int to);   // prima il valore con cui si entra, a tick "from"
  void drawPoints(int target, int t0, float v0, int t1, float v1, bool first);   // una retta; first = comincia un gesto
  void drawStep(int target, int tick, float v, bool first);                      // un passo di T.C.
  void erasePoints(int target, int from, int to, bool first);
  void copyLane(int target);
  bool pasteLane(int target);
  static bool fits(int target, int program) { return isShared(target) || (target <= Pressure ? isMidi(program) : target >= CvParam ? isCv(program) : target >= FoggParam ? isFogg(program) : target >= SynthParam ? isSynth(program) : target >= SamplerParam && isSampler(program)); }
  static int bendTarget(int program);                  // dove va la rotella del pitch bend; -1 = non c'e'
  static bool (*jumps)(int target);                    // parametri a scatti: niente vie di mezzo

  // Elenco degli eventi della traccia mostrata (viewLanes). filter: un parametro, oppure tutto, solo note, solo automazioni.
  // Le modifiche valgono per gli eventi scelti; se non ce ne sono, per la riga indicata. Rendono la riga dov'e' finita, -1 = niente
  enum { AllSteps = -1, OnlyNotes = -2, OnlyParams = -3 };
  enum StepField { StepTime, StepNote, StepValue, StepLength, StepChance };
  int steps(int filter, int from, StepView *out, int max, StepInfo &info);
  int stepEdit(int filter, int row, int field, int d, float dv, bool fine);     // StepTime: passi di T.C., o tick con fine; dv = per i parametri
  int stepNew(int filter, int target, int note, float value);                   // dove sta il cursore; target < 0 = una nota
  int stepDelete(int filter, int row);                                          // quanti
  void stepSelect(int filter, int a, int b, int mode);                          // 0 nessuno, 1 cambia la riga a, 2 da a a b, 3 tutti
  int stepCopy(int filter, int row);
  int stepPaste();                                                              // dove sta il cursore; quanti
  int stepAt(int filter, int tick);                                             // la prima riga da tick in poi, l'ultima se non ce n'e'

  // Lettura
  void state(GrooveState &s);
  int notes(NoteView *out, int max, int from, int to);
  void trackView(int t, TrackView &v);
  void seqView(int s, SeqView &v);
  int bars();
  void keysUsed(int count[128]);           // quante note della traccia su ogni tasto
  int lowestNote();                        // della traccia, -1 se vuota
  int barStart(int bar);                   // tick; bar = numero di battute -> fine
  TimeSig signature(int bar);
  bool dirty();
  bool save(const char *path);
  void clearAll();
  bool load(const char *path);

  // Audio: ogni puntatore riceve `frames` campioni
  struct Buffers { float *gate[Pads], *vel[Pads], *keyCv[Voices], *keyGate[Voices], *keyVel[Voices], *knob[Knobs], *clock[Clocks], *click, *aux[Autos] = {}; };
  void process(int frames, const Buffers &b, const ExtSync *sync = 0);
  const MidiHit *midi(int &n) const { n = nMidi_; return midi_; }      // come drums()
  const ParamHit *params(int &n) const { n = nParam_; return param_; }
  const SessionAsk &ask() const { return ask_; }
  void grip(bool on) { Lock l(mutex_); grip_ = on; }                  // un Q-Link e' toccato: chi scrive continua anche se sta fermo
  const ClockHit *clock(int &n) const { n = nClock_; return clockOut_; }
  const DrumHit *synths(int &n) const { n = nSynth_; return synth_; }   // lo stesso per BEZIER e, dopo i suoi, FOGG: program da FirstSynth
  const DrumHit *drums(int &n) const { n = nDrum_; return drum_; }   // colpi dell'ultimo blocco, solo dal thread audio
  double worstWait();                      // attesa massima del thread audio dall'ultima chiamata, in ms
  static double (*now)();                  // secondi; si puo' sostituire nelle prove

private:
  struct Lock {
    pthread_mutex_t &m;
    explicit Lock(pthread_mutex_t &x) : m(x) { pthread_mutex_lock(&m); }
    ~Lock() { pthread_mutex_unlock(&m); }
  };
  struct Gate { bool on; float vel, nextVel; int64_t rise, fall, lastFall; };
  struct Held { bool down, recorded, repeat, erasing; int dest, track, id, sequence, tick, off, key; float vel; int64_t since; bool exact, arp; };
  struct Out { int frame, dest, id; float vel; };   // vel 0 = fine nota
  struct Snap { int seq; Sequence s; Snap(int i, const Sequence &q) : seq(i), s(q) {} };
  static const int MinLow = 32, MinHigh = 48, MaxOut = 1024, MaxUndo = 24, Keys = 32, AllHeld = Pads + Keys, MaxClock = 32;   // held_: i pad, poi i tasti MIDI

  pthread_mutex_t mutex_;
  double sr_, bpm_;
  Project project_;
  Player player_;
  StepRecorder step_;
  int view_ = -1;
  int mode_, bank_, rec_, current_, track_, stopTick_, stepIndex_, when_, from_, octave_, clickMode_;
  int padSel_, noteSel_;
  bool dragMarked_ = false;
  void openLoop(Sequence &s, int after, int count);
  bool tcOff_, erase_, dirty_, repeat_, latch_, full_, levels_, bpmFromSeq_, countIn_, hold_, wrapped_;
  uint32_t hits_[Pads], trackHits_[MaxTracks];
  float knob_[Knobs], knobOut_[Knobs];
  int curve_[Knobs];
  double lastTap_, tapSum_; int taps_;
  int loopPress_; double loopTime_ = 0;

  Song songs_[Songs + 1];                  // l'ultima e' di bounce()
  bool bouncing_ = false, keepOn_ = false; int keepSong_ = 0, keepSeq_ = 0, keepStep_ = 0, runFrom_ = -1, runTo_ = -1; bool runOn_ = false; double heard_ = 120, heardBeat_ = -1;
  int songIndex_ = 0, songStep_ = 0, songRep_ = 0, songNext_ = -1;
  bool songOn_ = false, songLive_ = false;
  bool songReady() const { return songOn_ && !songs_[songIndex_].steps.empty(); }
  void songEnter(bool start);              // prima del via: sequenza e punto giusti
  void songApply();                        // muti del passo, e cosa viene dopo
  void songLeave();
  int songOffset() const;                  // tick dall'inizio della song al passo corrente
  bool region(const Sequence &s, int &a, int &b) const { return !songLive_ && s.loopRange(a, b); }
  bool ownMutes() const { return songLive_ && player_.playing() && songStep_ < (int)songs_[songIndex_].steps.size() && songs_[songIndex_].steps[songStep_].own; }
  bool mutedNow(const Sequence &s, int t) const { return ownMutes() ? songs_[songIndex_].steps[songStep_].mutes >> t & 1 : s.tracks[t].muted; }
  std::vector<Snap> undo_, redo_;
  int undoKey_; int64_t undoTime_;
  std::vector<Event> clip_; int clipBase_;

  Gate gates_[Pads + Voices];
  int keyNote_[Voices]; float keyCv_[Voices], nextCv_[Voices];
  Held held_[AllHeld];
  void press(int slot, int dest, int id, float vel);
  void letGo(Held &h);
  void quiet(Held &h) { if (!h.arp || !arpRemove(h.track, h.id, true)) sound(h.dest, h.id, 0); h.arp = false; }
  // Arpeggiatori, uno per traccia: le note arrivano dal sequencer e dalle dita, e sul passo ne parte una (o l'accordo)
  struct ArpNote { int id; float vel; bool live, seq; };
  struct ArpSound { int dest, id, left; };                       // left: tick alla fine
  struct Arp { ArpNote note[ArpSet::MaxNotes]; ArpSound on[ArpSet::MaxNotes]; int n = 0, nOn = 0, step = 0, soon = -1, last = -1; } arp_[MaxTracks];
  // Tracce AUDIO
  double samplesPerTick() { return sr_ * 60 / (tempo() * PPQ); }
  AudioHit audio_[64]; int nAudio_ = 0;
  int slotTrack_[AudioPrograms] = {0};
  unsigned audioMask_ = 0;
  bool chaseClips_ = false, hushClips_ = false;
  Clip clipClip_ = {0, 0, 0, 0, 0, 0, 1};
  Taping tape_ = {0, 0, -1, -1, false}, taped_ = {0, 0, -1, -1, false};
  int nextTake_ = 0, tapeLate_ = 0, tapeTrack_ = 0, tapeSeq_ = 0, tapeTick_ = 0, tapeEnd_ = -1; int64_t tapeFrames_ = 0, tapeSkip_ = 0;
  bool wrappedNow_ = false, ranNow_ = false;
  void playClip(int frame, int slot, const Clip *c, int64_t skip) { if (nAudio_ < 64) { AudioHit h = {frame, slot, c ? *c : Clip{0, 0, 0, 0, 0, 0, 1}, skip}; audio_[nAudio_++] = h; } }
  void clipTick(int frame, const Sequence &s, int tick);
  void tapeStep(int n);                    // comincia, conta e chiude la registrazione
  void tapeRoom() { if (isAudio(trackNow().program)) { std::vector<Clip> &c = trackNow().clips; c.reserve(c.size() + 64); } }   // il thread audio non deve allocare
  bool audioTrack() { return isAudio(trackNow().program); }
  void clipsEdited() { chaseClips_ = player_.playing(); dirty_ = true; }
  uint32_t arpDice_ = 0x2F6E2B1u;
  static bool arpOn(const Track &t) { return t.arp.on && isMelodic(t.program); }
  bool anyArp() const { for (const Arp &a : arp_) if (a.n || a.nOn) return true; return false; }
  void arpAdd(int track, int id, float vel, bool live);
  bool arpRemove(int track, int id, bool live);                  // falso = quella nota non c'era
  void arpStop(int track, int frame);                            // tutto zitto e dimenticato
  void arpStopAll(int frame) { for (int t = 0; t < MaxTracks; t++) arpStop(t, frame); }
  void arpTick(int frame, const Sequence &s, int tick);
  void afterTick(int frame, int tick) { arpTick(frame, project_.sequences[player_.sequence()], tick); }
  int64_t samples_, skipUntil_[Programs][128];
  bool skipOff_[Programs][128];
  Out out_[MaxOut]; int nOut_;
  Out live_[64]; int nLive_;
  DrumHit drum_[MaxOut + 65], synth_[MaxOut + 65]; int nDrum_, nSynth_ = 0;
  MidiHit midi_[MaxOut + 65]; int nMidi_;
  ClockHit clockOut_[MaxClock]; int nClock_;
  void sendClock(int frame, int kind, int value = 0, int which = Straight | Swung) { if (nClock_ < MaxClock) { ClockHit h = {frame, kind, value, which}; clockOut_[nClock_++] = h; } }
  // Automazioni in corso, e manopole che stanno scrivendo
  enum { MaxLive = 512, Writers = 8 };
  struct Live { int program, target; float cur, to; bool seen, fresh, manual; };   // manual: mosso a mano sopra l'automazione, fino allo STOP
  struct Writer { int track, target, sequence, last; int64_t until = -1; bool wipe; };
  Live lane_[MaxLive]; int nLane_ = 0;
  ParamHit param_[MaxLive * 2]; int nParam_ = 0;
  Writer writer_[Writers]; int bent_ = -1;
  int autoMode_ = AutoRead; bool knobsAuto_ = false, refresh_ = false;
  float aux_[Autos] = {}, auxOut_[Autos] = {};
  std::map<int, float> manual_;            // CC mossi a mano: solo dai comandi, mai dal thread audio
  std::vector<Event> laneClip_; int laneClipLength_ = 0;
  float pitch_[Programs][128]; uint8_t root_[Programs]; short count_[Programs];
  int plain_ = -1;
  float bendOf(int dest, int id) const { return dest != plain_ && isMelodic(dest) ? pitch_[dest][id & 127] - id : 0; }
  Out now_[64]; int nNow_ = 0;             // CC da mandare subito: dest, id, vel = valore
  Live *live(int program, int target);
  void take(int frame, int program, int target, float v);
  void drop();                             // cio' che nessuna traccia muove piu' torna libero
  void handsOff() { for (int i = 0; i < nLane_; i++) lane_[i].manual = false; }
  void letLanes() { for (int i = 0; i < nLane_; i++) lane_[i].seen = false; }
  void edited(int target);                 // corsia cambiata col dito: si riprende solo quella, senza rileggere tutto
  void putPoint(Track &t, int tick, int target, float v);
  static int written(const Sequence &s, int tick);      // l'ultimo tick scritto che si sente entro questo
  struct Beat { int64_t last; bool late; } beat_[2];     // colpi gia' mandati, dritti e con lo swing
  int64_t beat24_; bool wasPlaying_, stopped_; double freeClock_;     // clock in uscita: tick dal via, CONTINUE in attesa del prossimo sedicesimo
  bool ext_, rebase_; double extBpm_, extBase_;
  bool linked_ = false, armed_ = false, grip_ = false, soft_ = false; int linkFrom_ = 0; double linkShift_ = 0;
  SessionAsk ask_, next_;                  // dell'ultimo blocco; e cio' che si e' chiesto da allora
  void propose(double bpm) { if (linked_) { next_.bpm = bpm; extBpm_ = bpm; } }
  void begin(int frame) { linkFrom_ = stopTick_; linkShift_ = 0; wrapped_ = false; started_ = chaseClips_ = true; player_.play(current_, stopTick_, frame); if (songLive_) songApply(); }
  uint32_t drumHits_[DrumPrograms + MidiDrums][DrumPads];
  static int hitRow(int program) { return isDrum(program) ? program - FirstDrum : DrumPrograms + program - FirstMidiDrum; }
  int bankBase(int program) const { return isBanked(program) ? 16 * bank_ : 0; }
  bool panic_;
  int preroll_, freeTick_; int64_t freeNext_;       // orologio a sequencer fermo
  double blockTime_, wait_; int blockLen_;
  int clockAt_[Clocks], clockLeft_[Clocks]; bool started_, running_;
  double clickPhase_, clickStep_; float clickEnv_; int clickAt_; bool clickAccent_;

  int seqIndex() const { return player_.playing() ? player_.sequence() : current_; }
  Sequence &seqNow() { return project_.sequences[seqIndex()]; }
  Track &trackNow() { return seqNow().tracks[track_]; }
  int laneRow() const { return view_ >= 0 ? view_ : track_; }
  static bool listed(const Event &e, int filter) { return filter == AllSteps || (filter == OnlyNotes ? e.type == Event::Note : e.type == Event::Param && (filter == OnlyParams || e.id == filter)); }
  int hereRow(int filter);
  int cursorNow();
  std::vector<Event> stepClip_;
  Track &laneNow() { return seqNow().tracks[laneRow()]; }
  double tempo() { return ext_ ? extBpm_ : bpmFromSeq_ ? seqNow().bpm : bpm_; }
  int stepTicks() const { return StepValues[stepIndex_]; }
  int idOf(int pad);
  int nearest(const Sequence &s, int tick) const;
  int soft() const;                        // istante del colpo rispetto al prossimo blocco, in campioni
  void clocks(int frame, const Sequence &s, int tick);
  int gridHere(const Sequence &s, int tick) const { return gridAt(s, tick, stepTicks()); }
  static int gridAt(const Sequence &s, int tick, int step);
  bool anyRepeat() const;
  void on(const OutEvent &e);
  void onTick(int frame, int tick);
  void onWrap() { wrapped_ = true; if (songLive_) { songRep_++; songApply(); } }
  void repeatTick(int frame, int gridTick);
  void click(int frame, bool accent);
  void emit(int frame, int dest, int id, float vel);
  void sound(int dest, int id, float vel);
  void beginStep();
  void endHeld();
  void structureChanged();
  void recordLive(Held &h, float vel);
  void apply(const Out &e, int64_t now);
  void queueSeq(int s);
  bool choose(int p);                      // pad usati come tasti; falso se devono suonare
  void mark(int key = 0);                  // punto di ritorno per UNDO
  void markTake();
  void restore(std::vector<Snap> &from, std::vector<Snap> &to);
  int freeSequence() const;
  static void initSequence(Sequence &s, int index);
  static bool emptySeq(const Sequence &s);
};

}  // namespace seq
