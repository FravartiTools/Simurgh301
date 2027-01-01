// Le pagine dello schermo della MPC: MENU, MAIN, GRID, MUTE, SEQ, EDIT, T.C., PADS, PROJECT ed ER-301. Coordinate in pixel (1280x800).
// touch, jog e tasti arrivano dal thread del disegno; i comandi dal pannello passano per variabili atomiche.
#pragma once
#include <SDL2/SDL.h>
#include <atomic>
#include <memory>
#include <pthread.h>
#include <string>
#include <vector>
#include <od/groove/Groove.h>
#include <emu/Canvas.h>
#include <emu/PadFeel.h>
#include <emu/Projects.h>
#include <map>
#include <od/midi/Midi.h>
#include <od/midi/Rack.h>
#include <od/mixer/Mixer.h>
#include <od/mixer/Probe.h>
#include <od/sampler/Recorder.h>
#include <od/scale/Scale.h>
#include <od/scale/Finder.h>

namespace emu
{
  struct Window;
  class Live;
  class SeqScreen
  {
  public:
    enum Page { Main, Grid, Mute, Seqs, Edit, Er301, Menu, Tc, Pads, Proj, BarsPg, Mix, Prog, Trim, Files, Rec, Lib, Midi, Auto, Scale, Song, Fx, Look, List, Arp, Samp, Maps, CvPg, About, Find, Stems, NPages };
    Page page() const { return (Page)current.load(); }

    // dal thread del pannello
    std::atomic<int> jog{0}, push{0}, goMain{0}, goMenu{0}, qlink[4], shift{0};
    std::atomic<int> plus{0}, copyKey{0}, menuPad{0};
    void tell(const char *t, int v) { told = t, toldValue = v; }                // dal thread del pannello: un avviso con un numero
    std::atomic<const char *> told{0}; std::atomic<int> toldValue{0};
    std::atomic<int> goPage{0}, deleteKey{0}, trackStep{0};   // goPage = pagina + 1: i modelli con piu' tasti ci arrivano diretti
    PadFeel feel;
    std::atomic<int> undoKey{0}, stopKey{0}, bank{0};
    std::atomic<unsigned> padFull{0};                         // pad del banco con un sample, per le luci
    bool padHit(int pad, float velocity);                     // vero = il colpo serve alla pagina CHOP
    std::atomic<int> songPads{0};                             // un pad colpito nella pagina SONG: sequenza da aggiungere (+1)
    bool ownUndo() const { return page() == Song || page() == Fx || page() == Prog || page() == Trim || page() == Files || page() == Rec || page() == Lib || page() == Samp; }
    void openKit(const std::string &dir);
    void openReel(const std::string &dir);            // tracce AUDIO
    void saveReel();
    void huntStop();                                 // si esce: FIND SCALE smette
    void stemStop();                                 // e STEMS anche
    void audioLanded(bool wait = false);             // wait: si sta uscendo, si finisce la copia
    void openBezier(const std::string &dir);          // BEZIER
    void saveBezier();
    void openFogg(const std::string &dir);            // FOGG
    void saveFogg();
    void openCv(const std::string &dir);              // program CV
    void saveCv();
    void tellAside() { ask(11, "THE LAST PROJECT MADE THE APP CRASH", "It is safe in PROJECT, named After a crash"); }
    void autoGather(seq::Groove *g);                 // le automazioni di un canale stanno nella traccia che ci suona
    void openScales(const std::string &dir);
    void saveScales();
    bool tunedNow() const { return isTuned; }
    std::atomic<int> padDark{0};                              // pad che non sono la prima nota della scala, o tasti neri
    int voicesPeak() const { return engine ? engine->peak() : 0; }
    int padLight(int i) const { return trimOn == i ? 0x402000 : trimLit >> i & 1 ? 0x241000 : 0x080808; }
    bool recording() const { return tape && tape->state() != smp::Recorder::Idle; }
    void endRecording() { if (tape) tape->stop(); }
    Projects projects;
    void erFrames(const uint8_t *main, const uint8_t *sub);   // schermi dell'ER-301
    static uint32_t menuColor(int pad);                       // colore del pad nel menu, 0 = niente
    void closing(bool on) { if (on) exportDrop(); leaving = on; }                   // si esce appena l'ER-301 ha finito di salvare
    int theme() const { return look; }
    void setTheme(int n);
    bool themeChanged = false;
    bool confirming() const { return confirm != 0; }
    void openEffects(const std::string &dir);
    void openExports(const std::string &dir) { exportDir = dir + "EXPORT"; }
    SeqScreen();

    // dal thread del disegno
    void service();                                  // applica cio' che e' arrivato dal pannello
    void down(Live *live, int finger, int x, int y);
    void move(int finger, int x, int y);
    void up(Live *live, int finger, int x, int y);
    const std::vector<SDL_Rect> &draw(Window *w, SDL_Surface *target);   // rende le zone cambiate

  private:
    enum Focus { FTrack, FSeq, FBpm, FBars, FBarAt, FNum, FDen, FLoopA, FLoopB, FTc, FSwing, FClick, FCount, FOctave, FProgram, FWhen, FFrom, FDstSeq, FDstTrack, FAmount, FStrength, FZoom, FScope, FBarA, FBarB, FQGrid, FQSwing, FQShift, FThreshold, FSense, FFeel, FProj, FCopyFrom, FCopyTo, FAfter, FCopies, FEmpty, FMixIn, FMixOut, FType, FNone };
    struct Hit { SDL_Rect r; int kind, a, b; };
    enum Kind { Tab, Field, Key, Row, MuteBox, SoloBox, Tile, Action, ErButton, ErToggle, Curve, GridArea, LaneArea, LaneField, LabelArea, KeyChar, LoopBtn, Bank, MenuTile, ProjRow, Answer, NoteDrag, Strip, BarMap, SigPick, MixFader, MixPan, MixPick, MixMute, MixSolo, MixPre, MixView, MixField, GridPinch, AutoArea, AutoCard, AutoRow, AutoChip, ScaleRowHit, SongRow, SongTile, PickTile, FxSlotHit, FxCurveHit, StepRow, StepHead, StepBar, KeyMap, ClipArea, BezCell, FogWave, PadBox, Wave, WaveMap, FileRow, KeyArea, MidiPad };
    struct Finger { bool on; int kind, a, b, x0, y0, x, y, lastTick, lastId; bool add; float v0; };

    std::atomic<int> current{0};
    int last = Main;                                 // ultima pagina del sequencer, per MENU
    int focus = FTrack, firstRow = 0, zoom = 1, viewBar = 0, lowKey = 48, keyOf = -1, lane = 3, mutePick = 0;
    int dstSeq = 1, dstTrack = 1, amount = 1, strength = 100;
    int scope = 1, barA = 0, barB = 0, qGrid = 4, qSwing = 50, qSwingGrid = 240, qShift = 0;   // correzione delle note
    int menuFrom = Main, confirm = 0, projPick = 0, projFirst = 0;
    int cFrom = 0, cTo = 0, after = 1, copies = 1, empties = 1; seq::TimeSig sigNow; int sigFor = -1;                                // pagina BARS
    int mixView = 0, mixParam = 0, mixSel = 0, mixTap = -1; uint32_t mixTapAt = 0;             // pagina MIXER
    float meter[mix::Strips][2] = {{0}};
    int look = 0; bool leaving = false;
    bool follow = true; uint32_t edgeAt = 0;                                                    // la griglia segue il PLAY
    std::string confirmText, confirmName, confirmPath;
    std::vector<uint32_t> erMain, erSub;
    Canvas canvas;
    bool ratchet = false;                            // GRID: la jog divide le note scelte
    bool drawMode = true, keyboard = false, lower = false; int keyboardFor = 0; std::string text;
    char message[64] = ""; uint32_t messageAt = 0;
    float acc[4] = {0, 0, 0, 0};
    uint32_t seen[seq::MaxTracks] = {0}, flash[seq::MaxTracks] = {0};
    std::vector<Hit> hits;                           // zone toccabili dell'ultimo disegno
    Finger fingers[10];
    seq::GrooveState s;
    std::vector<seq::NoteView> notes;
    SDL_Rect box = {0, 0, 0, 0};                     // riquadro di selezione
    int viewFrom = 0, viewTo = 1;                    // tick visibili
    Window *w = 0;

    void setPage(int p);
    void say(const char *fmt, ...);
    void change(seq::Groove *g, int field, int d);
    void action(seq::Groove *g, int key);
    void tile(seq::Groove *g, int i);
    void typed(seq::Groove *g, int c);
    bool isKeys() const { return seq::isMelodic(s.program); }    // i pad sono una tastiera
    bool isZones() const { return seq::isKeygroup(s.program); }
    bool hasProg() const { return seq::isSampler(s.program); }   // drum o keygroup
    int curZone = 0;
    int slot() const { return isZones() ? curZone : s.padSelected; }   // il pad, o la zona, su cui lavorano le pagine del campionatore
    std::string slotName(int n) const;
    bool isDrums() const { return seq::isDrum(s.program); }
    int lowId() const { return isKeys() ? lowKey : seq::isBanked(s.program) ? s.bank * 16 : 0; }   // nota della riga piu' bassa
    enum { ErType, DrumType, KeysType, MidiType, MidiDrumType, AudioType, SynthType, FoggType, CvType, NTypes };
    static int typeOf(int program) { return seq::isCv(program) ? CvType : seq::isFogg(program) ? FoggType : seq::isSynth(program) ? SynthType : seq::isAudio(program) ? AudioType : seq::isMidiDrum(program) ? MidiDrumType : seq::isMidi(program) ? MidiType : seq::isKeygroup(program) ? KeysType : seq::isDrum(program) ? DrumType : ErType; }
    static void typeRange(int type, int &from, int &to);
    int lastProgram[seq::Sequences][seq::MaxTracks][NTypes] = {{{0}}};   // l'ultimo scelto di ogni tipo (+1), per tornarci
    void setType(seq::Groove *g, int type);
    // Program salvati fuori dal progetto: home/front/Programs
    struct Saved { std::string name, path; int kind; smp::Kit::Card card; bool read; };   // kind: 0 cartella, 1 salvato qui, 2 file di un'altra macchina
    std::string libAt; bool fresh = true; smp::Kit::Card &libCard(Saved &q);
    void placeBar(const std::string &at, const std::string &home);
    void goTo(std::string path);
    bool isAkai(const std::string &dir) const, canWrite(const std::string &dir);
    std::string libDir; std::vector<Saved> library; int libPick = 0, libFirst = 0; bool libCopy = true; int libSeen = 0;
    void libRefresh();
    void libSave(const std::string &name);
    void drawLib(seq::Groove *g);
    std::string programLabel(int p) const;
    // Automazioni: dove si scrivono e come si ritrovano
    int autoLast = -1, autoLastTrack = 0;
    bool autoAsked = false;                          // aperto apposta: si mostra anche se non ha ancora punti
    int ghost() const { return s.lane >= seq::MaxTracks ? s.lane - seq::MaxTracks : -1; }      // il punto del mixer di cui si vedono le corsie
    void autoRow(seq::Groove *g, int row);
    void autoShow(seq::Groove *g);
    void autoStep(seq::Groove *g, int d);
    void autoAsk(int target) { autoLast = target, autoAsked = true; }
    int autoHome(seq::Groove *g, int target);
    const seq::Groove::Feeds &autoFeeds();
    bool autoWrite(seq::Groove *g, int target, float v, float before);
    void autoFind(seq::Groove *g, int target, int track);
    void autoArrive(seq::Groove *g);
    std::string autoKey(seq::Groove *g);
    // BEZIER (BezierScreen.inc)
    enum { FBez = 4200 };                            // + parametro
    enum { BzTab = 6800, BzOp = 6810, BzKind = 6820, BzTile = 6830, BzCopy = 6870, BzPaste, BzClear, BzSave, BzDrop, BzLeft, BzRight, BzMixer, BzUse, BzEnd };
    bez::Synth *synth = 0;
    std::string bezFile, bezDir;
    std::vector<std::string> bezMine;                // suoni salvati
    int bezTab = 0, bezOp = 0, bezKind = 0, bezPage = 0, bezLast = -1; uint32_t bezWhen = 0;
    float bezClip[bez::OpParams] = {0}, bezMeter[2] = {0, 0}; bool bezHas = false;
    std::vector<std::pair<int, bez::Sound>> bezUndo, bezRedo;
    int bezNow() const { return seq::isSynth(s.program) ? s.program - seq::FirstSynth : 0; }
    int synthAt(int channel) const;
    void bezList();
    bool bezSave(const std::string &name);
    void bezLoad(int preset, bool follow = false);
    int bezAt() const;
    void bezKeep(int what, int program = -1);
    bool bezBack(bool undo);
    void bezService(seq::Groove *g);
    const int *bezRow() const;
    void bezSet(seq::Groove *g, int param, float value);
    float bezGet(seq::Groove *g, int param) const;
    bool bezChange(seq::Groove *g, int field, int d);
    bool bezKeys(seq::Groove *g, int j, int e, int pm, int copy, const int *q);
    void bezPick(int op);
    bool bezAction(seq::Groove *g, int key);
    void bezDrag(seq::Groove *g, Finger &f, int x, bool down);
    void bezField(seq::Groove *g, int x, int y, int param);
    void bezCurve(int x, int y, int w, int h, int op, uint32_t c, bool thick);
    void drawBezier(seq::Groove *g);
    // MIDI LEARN (MapScreen.inc)
    enum { FMapRow = 4700, FMapLo, FMapHi, FMapEnd };
    enum { MpOpen = 7300, MpLearn, MpDrop, MpFlip, MpJump, MpClear, MpAuto = 7310, MpLine = 7330, MpEnd = 7350 };
    typedef midi::Hub::Link Link;
    struct Grip { float knob = -1, left = -1; };     // dov'era la manopola, e dove ha lasciato il parametro: se non e' piu' li', si riaggancia
    std::map<std::pair<int, int>, Grip> grips;
    int mapAt = 0, mapFirst = 0, mapTarget = -1, mapProgram = -1; uint32_t mapSaidAt = 0;     // mapTarget: scelto in LEARN, aspetta la manopola
    midi::Hub::Move mapLast{"", 0, -1, 0};
    bool mapPick(seq::Groove *g, const Hit &h);
    bool mapPlace(int program, int target, float &now) const;
    void mapMove(seq::Groove *g, const Link &q, int value);
    void mapService(seq::Groove *g);
    std::string mapName(const Link &q) const;
    std::string mapText(const Link &q, float v) const;
    bool mapChange(int field, int d);
    bool mapAction(seq::Groove *g, int key);
    void drawMap(seq::Groove *g);
    // CV TEST (CvScreen.inc)
    enum { FCvVolts = 4720, FCvPitch, FCvGate, FCvRate, FCvEnd };
    enum { CvOpen = 7360, CvZero, CvOut = 7370, CvVolt = 7380, CvRun = 7390, CvEnd = 7400 };
    int cvAt = 0; uint32_t cvSeenAt = 0, cvSeen = 0; int cvPerSecond = 0;
    void cvService();
    void cvSay();
    bool cvChange(int field, int d);
    bool cvAction(int key);
    void drawCv();
    // Program CV (CvProgScreen.inc)
    enum { FCvProg = 4740, FCvOffset = 4755, FCvScale, FCvClock, FCvEvery, FCvFeel, FCvReset, FCvpEnd };   // FCvProg + parametro
    enum { CvName = 7402 };
    enum { AbOpen = 7420, AbCredits, AbMecha, AbEnd };
    struct Art { int w = 0, h = 0; bool tried = false; std::vector<uint32_t> px; } art[2];     // ABOUT: i disegni accanto al programma
    int aboutView = 0;
    bool aboutAction(int key);
    void drawAbout();
    void artService();
    const Art &picture(int i);
    cv::Rack *volts = 0;
    std::string cvFile, cvSetup;
    std::vector<std::string> cvUndo, cvRedo; int cvLast = -1; uint32_t cvWhen = 0, cvBeats[2] = {0}, cvFlash[2] = {0};
    int cvNow() const { return seq::isCv(s.program) ? s.program - seq::FirstCv : 0; }
    void cvKeep(int what);
    bool cvBack(bool undo);
    float cvGet(seq::Groove *g, int param) const;
    void cvSet(seq::Groove *g, int param, float x);
    static const int cvRows[4][4];
    const int *cvRow() const;
    bool cvpChange(seq::Groove *g, int field, int d);
    bool cvpKeys(seq::Groove *g, int j, int e, int pm, const int *q);
    bool cvpAction(int key);
    void drawCvProg(seq::Groove *g);
    // AUTOSAMPLE (AutoSampleScreen.inc)
    enum { FAsWhat = 4600, FAsWho, FAsChannel, FAsFrom, FAsTo, FAsEvery, FAsHold, FAsTail, FAsVels, FAsTopVel, FAsLoop, FAsMatch, FAsEnd };
    enum { AsOpen = 7000, AsGo, AsTest, AsAgain, AsSkip, AsHear, AsTrack, AsName, AsMatch, AsCell = 7010, AsEnd = AsCell + 256 };
    std::unique_ptr<smp::AutoSampler> asBox;
    smp::AutoPlan asSet;
    int asWhat = 0, asProgram = 1, asChannel = 0, asMade = -1, asPick = 0, asTestNote = 60, asWaveOf = -1;   // asWhat: 0 MIDI, 1 un program di qui, 2 a mano
    uint32_t asTest = 0, asHear = 0;
    std::string asPort, asName, asMadeName;
    std::vector<std::pair<short, short>> asWave;
    std::vector<int> asPrograms(seq::Groove *g) const;
    void asFollow();
    void asOpen(seq::Groove *g);
    void asPlay(int note, int velocity);
    std::string asTitle() const;
    smp::AutoPlan asPlan() const;
    void asService(seq::Groove *g, float peak);
    bool asChange(seq::Groove *g, int field, int d);
    const int *asRow(int &n) const;
    bool asKeys(seq::Groove *g, int j, int e, int pm, const int *q);
    bool asAction(seq::Groove *g, int key);
    void drawAutoSample(seq::Groove *g);
    // FOGG (FoggScreen.inc)
    enum { FFog = 4500 };                            // + parametro
    enum { FgTab = 6900, FgTile = 6910, FgSample = 6950, FgEdit, FgPool, FgNone, FgSave, FgDrop, FgLeft, FgRight, FgMixer, FgUse, FgEnd };
    fog::Synth *cloud = 0;
    std::string fogFile, fogDir;
    std::vector<std::string> fogMine;
    int fogTab = 0, fogPage = 0, fogLast = -1, fogNew = 0, fogNewOf = 0; uint32_t fogWhen = 0;   // fogNew: un sample appena messo, di cui leggere nota e parte
    float fogMeter[2] = {0, 0};
    struct FogStep { int program; fog::Sound sound; int sample; };
    std::vector<FogStep> fogUndo, fogRedo;
    struct Spark { uint32_t mark, at; }; std::vector<Spark> sparks; uint32_t sparkSeen = 0; int sparkOf = -1;
    const void *fogWaveOf = 0; std::vector<std::pair<short, short>> fogWave;
    int fogNow() const { return seq::isFogg(s.program) ? s.program - seq::FirstFogg : 0; }
    int cloudAt(int channel) const;
    void fogList();
    bool fogSave(const std::string &name);
    void fogLoad(int preset, bool follow = false);
    int fogAt() const;
    void fogKeep(int what, int program = -1);
    bool fogBack(bool undo);
    void fogTake(int id);
    void fogService();
    const int (*fogRows(int &n) const)[4];
    const int *fogRow() const;
    void fogSet(seq::Groove *g, int param, float value);
    float fogGet(seq::Groove *g, int param) const;
    bool fogChange(seq::Groove *g, int field, int d);
    bool fogKeys(seq::Groove *g, int j, int e, int pm, const int *q);
    bool fogAction(seq::Groove *g, int key);
    void fogDrag(seq::Groove *g, Finger &f, int x, int y, bool down);
    void fogField(seq::Groove *g, int x, int y, int param);
    void fogEnv(int x, int y, int w, int h, int first, uint32_t c, bool thick);
    void fogView(seq::Groove *g, int y, int h);
    void drawFogg(seq::Groove *g);
    // Tracce AUDIO (ClipScreen.inc)
    enum { FAudIn = 3960, FAudMode, FAudGain, FAudMon, FAudOut, FAudLate, FAudZoom, FClipStart, FClipEnd, FClipIn, FClipOut, FClipGain, FAudEnd };
    enum { AuCut = 6700, AuDelete, AuCopy, AuPaste, AuRename, AuMixer, AuImport, AuPool, AuFit, AuToPool };
    bool audioFit = false;                           // importando, la sequenza si allunga se serve
    void audioImport(seq::Groove *g, const std::string &path);
    void audioPool(seq::Groove *g);
    // Una sezione che diventa un sample del progetto: si legge dal disco in un thread a parte
    struct Lift
    {
      std::string path, name, project, error;
      float beat = 0; int64_t from, to; int in, out; float gain;
      std::shared_ptr<smp::Data> data;
      std::atomic<bool> done{false};
      pthread_t thread;
    };
    std::unique_ptr<Lift> lift;
    void audioLift(seq::Groove *g);
    smp::Reel *reel = 0;
    std::string reelDir, reelFile;
    int clipPick = -1, audioZoom = 2, audioLate = 0, audioState = 0; uint32_t audioLateAt = 0;
    float audioLevel[2] = {0, 0};
    int audioAt(int channel) const;                  // lo slot che esce su quel canale del mixer, -1 = nessuno
    bool fed(int channel) const;                     // ci suona un program o una traccia AUDIO
    std::string feederName(int channel, int *more = 0) const;
    void audioService(seq::Groove *g);
    void audioPick(seq::Groove *g, int d);
    int audioSnap(seq::Groove *g, int tick) const;
    void audioEdit(seq::Groove *g, int field, int64_t samples, float db = 0);
    bool audioChange(seq::Groove *g, int field, int d);
    bool audioAction(seq::Groove *g, int key);
    bool audioKeys(seq::Groove *g, int j, int e, int pm, int copy, const int *q);
    void audioTouch(seq::Groove *g, Finger &f, int x, int y, int phase);
    void drawAudio(seq::Groove *g);
    // Arpeggiatore (ArpScreen.inc)
    enum { FArpMode = 3950, FArpRate, FArpGate, FArpOctaves, FArpEnd };
    enum { ArOpen = 6600, ArOn, ArLatch, ArProg, ArMode = 6610 };
    int stepsPerOctave = 12;
    bool arpChange(seq::Groove *g, int field, int d);
    bool arpAction(seq::Groove *g, int key);
    void arpDraw(const seq::ArpSet &a, const int *notes, int n, int steps, int at, int x0, int y0, int ww, int h, uint32_t c, int thick);
    void drawArp(seq::Groove *g);
    // Elenco degli eventi (StepScreen.inc)
    enum { FStepShow = 3900, FStepRow, FStepTime, FStepNote, FStepValue, FStepLength, FStepChance, FStepEnd };
    enum { StOpen = 6500, StNew, StDelete, StCopy, StPaste, StAll, StFollow, StCurve, StPrev, StNext };
    int stepFilter = -1, stepPick = 0, stepFirst = 0, stepAnchor = 0; bool stepFollow = false, stepSee = true;
    bool laneView() const { return page() == Auto || page() == List; }      // le pagine che possono mostrare una traccia fantasma
    std::string stepName(int id) const;
    std::string stepShown() const;
    void stepGo(seq::Groove *g, int row, bool extend);
    void stepHear(seq::Groove *g);
    void stepShow(seq::Groove *g, int d);
    void stepOpen(seq::Groove *g, int filter);
    bool stepChange(seq::Groove *g, int field, int d);
    void stepBar(seq::Groove *g, int d);
    bool stepAction(seq::Groove *g, int key);
    void stepTouch(seq::Groove *g, int row, int col);
    void stepScroll(Finger &f, int y);
    void drawList(seq::Groove *g);
    // Analisi (MeterScreen.inc)
    enum { FLookPoint = 3800, FLookTarget };
    enum { LkOpen = 6400, LkFx, LkReset, LkOnPlay, LkTilt, LkHold, LkMaster };
    int lookTarget = 0; bool lookTilt = true, lookHold = true;
    void lookOpen(int point);
    bool lookAction(int key);
    bool lookChange(int field, int d);
    void drawLook();
    // Effetti (FxScreen.inc)
    enum { FFxStrip = 3700, FFx, FFxEnd = FFx + fx::MaxParams };
    enum { FxOpen = 5700, FxMixer, FxChange, FxDrop, FxLeft, FxRight, FxCopy, FxPaste, FxStore, FxMore, FxSee, FxOnOff = 5720, FxBand = 5730, FxNew = 5740, FxPreset = 5800, FxLast = 6300 };
    struct FxChain { int strip; std::string line[fx::Slots]; };
    int fxStrip = 0, fxSlot = 0, fxPage = 0, fxKey = -1, fxWasBand = -1; uint32_t fxAt = 0; bool fxChoose = false, hasFxClip = false;
    float fxLess = 0, fxWas[fx::MaxParams] = {0};
    std::vector<float> fxCurve;
    std::vector<FxChain> fxUndo, fxRedo; FxChain fxClip;
    fx::Spectrum *fxSpec = 0; bool fxSee = true;     // lo spettro dietro la curva dell'EQ
    void fxWatch();
    void drawScope(const float *v);
    std::string fxDir; std::vector<std::string> fxSaved;
    fx::Rack &rack() const;
    int fxType() const;
    bool onReturn() const { return fxStrip >= mix::FirstReturn && fxStrip < mix::FirstReturn + 4; }
    std::string fxPoint(int strip) const;
    std::string fxText(int type, int param, float v) const;
    FxChain fxChain() const;
    void fxPut(const FxChain &c);
    void fxKeep(int key);
    bool fxBack(bool undo);
    void fxSet(int param, float v);
    void fxTurn(int param, float d, int knob = -1);
    bool fxChange(int field, int d);
    void fxPick(int slot);
    void fxScan();
    void fxSave(const std::string &name);
    void fxLoad(int preset);
    bool fxAction(int key);
    void fxTouch(Finger &f, int x, int y, bool first);
    void fxCell(int x, int y, int w, int param, int knob);
    void fxGraph(int type, const float *v, uint32_t line);
    void drawFx();
    // Riquadri sopra le pagine (ExportScreen.inc)
    enum { FExportReps = 3600, FExportTail };
    enum { PkTake = 5600, PkCancel, ExSong, ExSequence, ExName, ExStart, ExCancel, ExKeep, ExClose };
    enum { PickSong = 1, PickFreeze }; enum { ExSetup = 1, ExRun, ExDone };
    std::atomic<int> picking{0}, exporting{0};
    int pickTo = 0, exportReps = 1, exportTail = 3, exportSeq = 0; bool exportSong = false;
    double exportTotal = 0, exportFree = -1; float exportPeak[2] = {0, 0};
    std::string exportDir, exportName, exportFile;
    void pickOpen(seq::Groove *g, int what);
    void pickDone(seq::Groove *g);
    void drawPick(seq::Groove *g);
    double exportSeconds(seq::Groove *g) const;
    void exportOpen(seq::Groove *g, bool song);
    void exportStart(seq::Groove *g);
    void exportDrop();
    bool overAction(seq::Groove *g, int key);
    bool overChange(int field, int d);
    bool overService(seq::Groove *g, int jog, int push);
    void drawExport(seq::Groove *g);
    // Song (SongScreen.inc)
    enum { FSongIndex = 3500, FSongPick, FSongSeq, FSongReps, FSongMutes, FSongEndAt, FSongEnd };
    enum { SgOpen = 5400, SgOn, SgCopy, SgDrop, SgUp, SgDown, SgName, SgWrite, SgSeqs, SgMute = 5500 };
    int songPick = 0, songFirst = 0, songSeen = -1, songKey = -1, songMade = 0; uint32_t songAt = 0, songMadeAt = 0; bool songMixed = false;
    std::vector<std::pair<int, seq::Song>> songUndo, songRedo;
    void songStore(seq::Groove *g, const seq::Song &n);
    bool songBack(seq::Groove *g, bool undo);
    void songSelect(seq::Groove *g, int step);
    void songAdd(seq::Groove *g, int sequence);
    bool songChange(seq::Groove *g, int field, int d);
    bool songAction(seq::Groove *g, int key);
    void drawSong(seq::Groove *g);
    // STEMS (StemsScreen.inc)
    enum { SmOpen = 7700, SmTrim, SmStop, SmStart, SmBack, SmAgain, SmAll, SmTogether, SmSamples, SmProgram, SmKeep = 7720, SmHear = 7730, SmEnd = 7740 };
    enum Pace { Full, Light, Gentle, Held };         // tutti i core liberi, uno solo, uno solo a meta' tempo, fermo
    struct Stem
    {
      smp::DataRef data, out[4]; int from = 0, to = 0;
      std::string error; double seconds = 0, spent[4] = {0, 0, 0, 0}; unsigned late = 0, gaps = 0; int waits = 0, worst = 0;
      std::atomic<float> done{0};
      std::atomic<int> pace{0}, pair{0};
      std::atomic<double> held{0};                   // da quando aspetta; 0 = lavora
      std::atomic<bool> stop{false}, over{false};
      pthread_t thread;
    };
    struct StemWish { smp::DataRef data; int id = 0, from = 0, to = 0, kind = 0, at = 0; float beat = 0; std::string name; };
    std::unique_ptr<Stem> stem;
    StemWish stemWish, stemHas;                      // cosa si sta per dividere; da dove viene il risultato
    smp::DataRef stemIn, stemOut[4], stemOld[5], stemMix; int stemFrom = 0, stemTo = 0, stemHearing = 0;
    bool stemAsk = true, stemOne = false, stemKeep[4] = {true, true, true, true};
    float stemLevel[4] = {0, 0, 0, 0}; uint32_t stemAt = 0; std::string stemError; std::vector<SDL_Point> stemWave[4];
    static void *stemRun(void *p);
    bool stemNews = false;                           // pronti, ma nessuno li ha ancora guardati
    double stemShown() const; bool stemHeldLong() const;
    void stemOpen(); void stemStart(); void stemService(); void stemHear(int mask);
    std::shared_ptr<smp::Data> stemSum(int mask) const;
    bool stemAction(seq::Groove *g, int k); void drawStems(seq::Groove *g);
    // FIND SCALE (FindScreen.inc)
    enum { FFindList = 4770 };
    enum { FTempoBeats = 4771 };                     // TEMPO LOCK (emu/TempoScreen.inc)
    enum { TlOpen = 7620, TlCancel, TlOff, TlLess, TlMore, TlHalf, TlTwice, TlLock, TlNow, TlPick = 7630, TlEnd = 7640 };
    bool tempoAsk = false; float tempoBeats = 4;
    bool tempoAction(seq::Groove *g, int k); bool tempoChange(int field, int d); void drawTempo(seq::Groove *g);
    bool tempoWhat(seq::Groove *g, std::string &name, double &sec, float &locked);      // il sample di TRIM, o il pezzo scelto di una traccia AUDIO
    enum { FnOpen = 7500, FnTrim, FnStop, FnAgain, FnHear, FnTonic, FnOut, FnUse, FnSave, FnLike = 7520, FnRow = 7540, FnEnd = 7610 };
    struct Hunt
    {
      smp::DataRef data; int from = 0, to = 0;
      tune::Found out; double seconds = 0;
      std::atomic<int> percent{0};
      std::atomic<bool> stop{false}, done{false};
      pthread_t thread;
    };
    std::unique_ptr<Hunt> hunt;
    tune::Found found; std::vector<tune::Match> alike;
    std::string foundName; double foundLength = 0; int foundPick = 0, foundNext = 0;
    smp::DataRef foundIn, foundTone[4]; int foundFrom = 0, foundTo = 0;      // da dove viene il risultato; le ultime note fatte sentire
    static void *huntRun(void *p);
    void huntStart(bool again = false);
    void huntService();
    void foundHear(const std::vector<double> &hz);
    std::string tonicName() const;
    void foundUse(seq::Groove *g, const tune::Scale &q);
    void foundSave();
    bool findAction(seq::Groove *g, int key);
    bool findChange(int field, int d);
    void drawFind(seq::Groove *g);
    // Scale (ScaleScreen.inc)
    enum { FScaleList = 3400, FScaleRoot, FScaleFine, FScaleKeys, FScaleOrder, FScaleRepeat, FScaleBend, FScaleRange, FScaleEnd };
    enum { ScOpen = 5300, ScBuiltin, ScFolder, ScDisks, ScUp, ScSearch, ScReset, ScBefore, ScAll, ScProject, ScOwn };
    struct ScaleRow { std::string name; int kind; };         // 0 cartella, 1 .scl, 2 .kbm
    tune::Book scales, scaleWas;
    std::string scaleFile, scalaDir, scaleAt, scaleText;
    std::vector<ScaleRow> scaleRows; std::vector<int> scaleShown;   // tutto cio' che c'e'; cio' che la ricerca lascia
    int scalePick = 0, scaleFirst = 0; uint32_t scaleDue = 0; bool scaleBuiltin = true, isTuned = false;
    float tuned[128] = {0};
    void scaleOpen(const std::string &path, const std::string &pick);
    void scaleFind(const std::string &t);
    void scaleMove(int d);
    void scaleShow();
    void scaleSend(seq::Groove *g);
    void scaleTake(seq::Groove *g);
    void scaleEnter(seq::Groove *g);
    bool scaleChange(seq::Groove *g, int field, int d);
    bool scaleAction(seq::Groove *g, int key);
    void scaleRefresh();
    std::string keyName(int id) const;
    bool keyDark(int id) const;
    void drawScale(seq::Groove *g);
    // Automazioni (AutoScreen.inc)
    enum { FLaneOf = 3300, FLaneWho, FLaneWhat, FAutoKnobs, FAutoEnd };
    enum { ATool = 5200, AErase, ACopy, APaste, AClear, AOpen, AMode = 5210 };
    enum { DrawTool, LineTool, StepTool };
    int curLane = 0, tool = DrawTool, autoHints = 0; bool wiping = false;
    int lineA = 0, lineB = 0; float lineVa = 0, lineVb = 0; bool lining = false;
    int laneTarget(seq::Groove *g, int k) const;
    float laneBase(seq::Groove *g, int target, bool *known = 0) const;   // il valore senza automazione, 0..1
    static bool laneCentred(int target);
    static int laneSteps(int target);                                    // valori possibili meno uno; 0 = continuo
    std::string laneName(int target) const;
    std::string laneText(int target, float v) const;
    void laneMove(seq::Groove *g, int k, float d);
    bool autoMove(seq::Groove *g, int target, float d, int clicks = 0);  // il parametro di una pagina: vero = scritto nella traccia
    bool mixAuto(int strip, int what, float v);                          // idem per il mixer, con il valore nuovo
    bool autoChange(seq::Groove *g, int field, int d);
    bool autoAction(seq::Groove *g, int key);
    void autoTouch(seq::Groove *g, Finger &f, int x, int y, int phase);
    void drawAuto(seq::Groove *g);
    void viewUpdate(seq::Groove *g);
    void drawTime(seq::Groove *g);                                       // la striscia con tutta la sequenza
    void trackBox(int y);
    float mixNow(int strip) const;
    int mixWhat(int strip) const { return mixParam == 0 || (mixParam > 1 && strip >= mix::Channels) ? 0 : mixParam; }
    // MIDI
    enum { FMidi = 3000, FMidiSync = FMidi, FMidiInOffset, FMidiOutDelay, FMidiPc, FMidiPort, FMidiChannel, FMidiTranspose, FMidiNote, FMidiMsb, FMidiLsb, FMidiProgram, FLinkQuantum, FLinkShare, FMidiChan = 3100, FMidiEnd = 3200 };
    enum { MPanic = 5000, MSend, MRename, MSetup, MProgram, MNotesReset, MMain, MGrid, MPortNotes = 5100, MPortClock = 5116 };
    int midiFirst = 0, midiOffId = 0, midiHitsOf = -1; uint32_t midiHits = 0; uint32_t midiOff = 0, midiSeen[16][2] = {{0}}, midiFlash[16][2] = {{0}};
    bool midiChange(seq::Groove *g, int field, int d);
    bool midiAction(seq::Groove *g, int key);
    const int *midiRow() const;
    void drawMidi();
    void drawMidiProg(seq::Groove *g);
    uint32_t programColor(int p) const;
    int rows() const { return isKeys() ? 24 : 16; }
    // La finestra della GRID sulle 128 note
    int padBase = -1, padSeen = -1, pinchLow = 0; float pinchMid = 0;
    void lookAt(int key) { lowKey = std::min(std::max(key, 0), 128 - rows()); }
    void reveal(int low, int high);                  // la sposta il meno possibile perche' si vedano
    void revealSelection();
    void keyMap(int y);
    int tickAt(int x) const;
    int idAt(int y) const;
    int xOf(int tick) const;
    const seq::NoteView *noteAt(int tick, int id) const;
    void laneTouch(seq::Groove *g, int x, int y);

    void fill(int x, int y, int ww, int h, uint32_t c);
    void frame(int x, int y, int ww, int h, uint32_t c);
    void label(int x, int y, int size, uint32_t c, const char *t, int align = 0, int maxW = 0);
    void hot(int x, int y, int ww, int h, int kind, int a = 0, int b = 0);
    void field(int x, int y, int ww, int f, const char *name, const char *value, int size = 26);
    void keys(const char *const *names, const bool *lit, const int *codes, int n = 6);
    void button(int x, int y, int ww, int h, const char *t, int key, uint32_t c, bool lit = false);
    void menu();
    int span() const;                                // battute visibili nella griglia
    void scroll(seq::Groove *g, int bar);            // porta la griglia (e da fermi il cursore) su una battuta
    void drag(seq::Groove *g, Finger &f);
    int barPage = 0;                                 // pagina BARS: 128 battute alla volta
    void barMap(int x, int y, Finger &f, bool first);
    int barAtPoint(int x, int y) const;
    void drawBars(seq::Groove *g);
    std::atomic<float> *mixValue(int strip, float &lo, float &reset) const;   // 0 = il comando non c'e' su questo canale
    void mixTurn(int strip, float d);
    void mixChange(int field, int d);
    std::string mixText(int strip) const;
    void drawMix();
    void answer(seq::Groove *g, bool yes);
    void ask(int what, const char *text, const std::string &name);
    void drawBar();
    void drawMain(seq::Groove *g);
    void drawGrid(seq::Groove *g);
    void drawTiles(seq::Groove *g);
    void drawEdit(seq::Groove *g);
    void drawEr();
    void drawMenu();
    void drawTc(seq::Groove *g);
    void drawPads();
    void drawProj();
    void drawConfirm();

    // ---- campionatore (SampleScreen.inc)
    smp::Kit *kit = 0;
    smp::Engine *engine = 0;
    enum { FPar = 1000, FProgOut = 1100, FSample, FStart, FEnd, FCurSlice, FMethod, FParts, FSensitivity, FFromPad, FRecSource, FRecChannels, FRecGain, FRecStart, FRecLevel, FRecBars, FRecTo, FRecProgram, FRecPad, FTrimName, FTrimLoop, FLoopAt, FTrimFade, FPoly, FGlide, FGlideWhen, FGlideBy, FGlideSteps,
           FLay = 1200 };                                 // layer l, voce k: FLay + 10 * l + k (0 sample, 1 slice, 2.. LayerParam)
    enum ProgTab { TSample, TLayers, TAmp, TFilter, TPitch, TLfo, TOut, NTabs };
    int progTab = TSample, curLayer = 0;                      // TRIM e SAMPLES lavorano su questo layer
    bool layerLoad = false;
    const int *progRow(int focusId) const;                    // le quattro voci sulla riga di quella scelta
    void cell(int x, int y, int w, int id, int size = 24);
    void drawEnv(int x, int y, int w, int h, int tab);
    void drawTab(seq::Groove *g);
    bool trimLoop(int &kind, int &at) const;
    void setTrimLoop(int kind, int at);
    float trimFade() const;
    void setTrimFade(float v);
    bool editZones = true, learn = false; uint32_t keysHit = 0;
    bool toAll(int param) const;                              // la modifica vale per tutti i pad, o tutte le zone
    void stepZone(int d);
    void drawZones(seq::Groove *g);
    bool editAll = false, chopping = false, snapZero = true, linked = true, nextPad = true, autoPlay = true, showSamples = false;
    std::atomic<bool> chopPads{false}, lazy{false};
    std::atomic<int> padSlice{0};                             // slice suonata da un pad: diventa quella da rifinire
    std::atomic<unsigned> trimLit{0}; std::atomic<int> trimOn{-1};   // luci dei pad in TRIM / CHOP
    void pushPads();
    void tryPad(int n);
    std::atomic<const smp::Data *> trimData{0};
    std::atomic<int> lazyHits{0}, lazyRing[32];
    int lazySeen = 0, lazyRun = 0;
    std::vector<int> lazyMarks;
    int curSlice = 1, method = 0, parts = 16, sense = 50, fromPad = 0, trimId = 0, cutAt = 0, trimPadId = -1, justLoaded = -1;
    double viewA = 0, viewB = 1; float pinch0 = 0; int gridZoom = 0, gridUndo = 0, gridPad = 0, gridBar = 0; double pinchA = 0, pinchB = 1;
    unsigned chopVersion = 0; smp::Pad padClip; bool hasClip = false;
    const void *waveOf = 0; double waveA = -1, waveB = -1; std::vector<std::pair<short, short>> wave;
    smp::Recorder *tape = 0;
    int recStart = 0, recBars = 0, recLevel = -30, recGain = 0;   // dB
    bool recMono = false, recToPad = false;
    std::string recName; int recLast = 0, recProgram = -1, recPadTo = 0, recHere = -1; unsigned recVersion = 0;   // ultima ripresa e destinazione
    float recMeter[2] = {0, 0}; uint32_t recClip = 0;
    void recService(seq::Groove *g);
    void drawRec(seq::Groove *g);
    struct Entry { std::string name, path; bool dir; };
    bool folderMoved = false;
  public:
    void saveFolder();
  private:
    std::string mediaRoot, folder, browseFile; std::vector<Entry> entries; int filePick = 0, fileFirst = 0;
    int poolPick = 0, poolFirst = 0, listShown = -1;           // SAMPLES mostra i dischi o i sample del progetto (showSamples)
    int &listPick() { return showSamples ? poolPick : filePick; }
    int &listFirst() { return showSamples ? poolFirst : fileFirst; }
    int listSize() const { return showSamples ? (int)kit->state().samples.size() : (int)entries.size(); }
    int picked() const;                                       // id del sample scelto nel progetto, 0 = nessuno
    void listPlay(bool force);
    void editSample(seq::Groove *g, int id);
    int renaming = 0;
    bool trimPool = false; int openInTrim = 0;                // TRIM lavora sul sample, non sul pad
    void trimTo(int id);
    void trimWhole(int &a, int &b) const;
    int drumOf() const { return s.program - seq::FirstDrum; }
    void sampleService(seq::Groove *g);
    bool sampleChange(seq::Groove *g, int f, int d, float fine);
    void sampleKnob(seq::Groove *g, int i, float d);
    bool sampleAction(seq::Groove *g, int k);
    void sampleDown(seq::Groove *g, const Hit &h, Finger &f, int x, int y);
    void sampleMove(seq::Groove *g, Finger &f, int x, int y);
    void sampleUp(seq::Groove *g, Finger &f, int x, int y);
    void samplePage(int p);
    void selectPad(seq::Groove *g, int n);
    void openFolder(const std::string &path, const std::string &pick = "");
    void filePush(seq::Groove *g);
    void loadPick(seq::Groove *g);
    void lazyEnd();
    void showSlice(int n, bool play);
    void zoomWave(double factor);
    bool trimRegion(int &a, int &b) const;
    void setTrim(int a, int b, int movedDirection);
    double waveX(double frame) const;
    double frameAt(int x) const;
    std::string paramText(int param, float v) const;
    std::string outText(int out) const;
    void drawWave();
    void drawProg(seq::Groove *g);
    void drawTrim(seq::Groove *g);
    void drawFiles(seq::Groove *g);
    void drawNoDrum(seq::Groove *g);
    void drawKeyboard();
  };
}
