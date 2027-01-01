// I drum program e i sample del progetto. Tutto si usa da un solo thread (quello dello schermo);
// letture e scritture su disco le fa un thread a parte. Le slice sono solo coppie inizio/fine sul sample.
#pragma once
#include <od/sampler/AutoSampler.h>
#include <od/sampler/Engine.h>
#include <map>
#include <deque>
#include <set>

namespace smp
{
  enum LayerParam { LLevel, LPan, LTune, LFine, LVelFrom, LLoop, LFade, NLayerParams };
  extern const ParamInfo layerParams[NLayerParams];
  enum { NOuts = Buses + 1, MaxSlices = 128 };     // uscite: 0 = quella del program (nel program: il primo canale libero), poi 1 + Bus

  int noteIn(const std::string &name);             // nota scritta nel nome ("Piano C#3"), con C4 = 60 come sullo schermo; -1 = nessuna

  struct Slice { int start, end; };
  struct Layer
  {
    int sample, slice, start, end;                 // sample 0 = vuoto; slice 0 = la parte start-end; end < 0 = fino in fondo
    int loopAt;                                    // dove torna il loop, se acceso
    float v[NLayerParams];
    Layer();
    void put(int id, int sl = 0, int a = 0, int b = -1) { sample = id, slice = sl, start = a, end = b, loopAt = 0, v[LLoop] = 0, v[LFade] = 0; }   // l'audio cambia, il suono resta
  };
  struct Pad
  {
    Layer layer[Layers];
    float v[NParams];
    Pad();
    bool empty() const { for (const Layer &l : layer) if (l.sample) return false; return true; }
    bool uses(int id) const { for (const Layer &l : layer) if (l.sample == id) return true; return false; }
    int count() const { int n = 0; for (const Layer &l : layer) n += l.sample != 0; return n; }
  };
  struct Program { std::string name; int out, poly; bool map; Pad pad[Pads]; float glide = 0; int glideWhen = 0; bool glideSpeed = false, glideSteps = false; };   // nei keygroup i pad sono zone di tasti; poly = voci, 0 = libere; map = i tasti si dividono da soli
  struct Sample
  {
    std::string name, file;                        // file "" = esiste solo in memoria
    bool edited, missing;
    float fade;
    float beat, beats;                             // TEMPO LOCK: il BPM che il sample ha da solo (0 = libero), e i quarti contati per saperlo
    int start, end, loop, loopAt;                  // parte scelta nel pool; un pad la eredita quando riceve il sample
    DataRef data;                                  // 0 = in lettura, o mancante
    std::vector<Slice> slices;
    Sample() : edited(false), missing(false), fade(0), beat(0), beats(0), start(0), end(-1), loop(0), loopAt(0) {}
  };
  struct State { std::map<int, Sample> samples; std::vector<Program> programs; int next; int grain[seq::FoggPrograms]; };   // grain: il sample di ogni program FOGG, 0 = nessuno

  class Kit
  {
  public:
    explicit Kit(Engine &e);
    ~Kit();

    const State &state() const { return s_; }
    const Sample *sample(int id) const { auto i = s_.samples.find(id); return i == s_.samples.end() ? 0 : &i->second; }
    const Pad &pad(int program, int pad) const { return s_.programs[program].pad[pad]; }
    const Layer &layer(int program, int pad, int l) const { return this->pad(program, pad).layer[l]; }
    const Sample *of(int program, int pad, int l = 0) const { return sample(layer(program, pad, l).sample); }
    const Sample *any(int program, int pad) const { for (int l = 0; l < Layers; l++) if (of(program, pad, l)) return of(program, pad, l); return 0; }   // per i nomi sui pad
    bool region(int program, int pad, int &start, int &end, int l = 0) const;   // la parte che il pad suona
    bool sampleRegion(int id, int &start, int &end) const;
    Play playSample(int id) const;                 // com'e', senza pad, verso il master
    void lend(Reader *r) { reader_ = r; feed(); }
    bool together = false;                        // le modifiche vicine nel tempo, qualunque siano, si annullano in un colpo solo
    int grain(int fogg) const { return s_.grain[fogg]; }
    void setGrain(int fogg, int id);               // il sample di un program FOGG
    int foggsWith(int id) const;
    int padsWith(int id) const;                    // quanti pad lo usano, in tutti i program
    std::vector<int> ids() const;                  // i sample del progetto, in ordine
    bool used(int program) const;
    int openChannel() const { return freeChannel(); }   // come valore di uscita: il primo canale del mixer in cui non suona niente
    int freeProgram(bool keys = false) const;      // -1 = tutti occupati
    int zoneAt(int program, int note, int after = -1) const;   // la prima zona con quella nota (dopo "after", in giro); -1 = nessuna
    static int fadeFor(int end, int loopAt, float amount, bool *cut = 0);   // dissolvenza del loop in fotogrammi; cut = manca suono prima del loop
    int fadeFrames(int program, int pad, int l, bool *cut = 0) const;
    Play play(int program, int pad) const;
    bool feeds(int channel) const;                 // qualche pad con un sample esce su quel canale del mixer
    int feeder(int channel, int *more = 0) const;  // il primo program che ci arriva, -1 = nessuno; more = quanti altri
    uint64_t taken = 0;                            // canali con un ingresso proprio: chi cerca un canale libero li salta
    // Program da soli, fuori dal progetto: una cartella con program.txt e, volendo, i suoi sample
    bool saveProgram(int program, const std::string &dir, bool copySamples);
    bool loadProgram(int program, const std::string &path);   // anche .xpm, .pgm, .akp; al posto di quello; falso = non si legge, o e' dell'altro tipo
    struct Card { bool ok, keys; int samples; std::string error, note; };
    static Card peek(const std::string &dir);
    std::string note;                              // una buona notizia, da mostrare e svuotare

    // Pad e program
    void set(int program, int pad, int param, float value, bool all = false);
    void setLayer(int program, int pad, int l, int param, float value, bool all = false);
    void setLoopAt(int program, int pad, int l, int at);
    void setSampleLoop(int id, int kind, int at, float fade);
    void setSample(int program, int pad, int id, int l = 0);
    void setSlice(int program, int pad, int slice, int l = 0);
    void setRegion(int program, int pad, int start, int end, int l = 0);   // della slice, se il layer ne suona una
    void setSampleRegion(int id, int start, int end);
    void lockTempo(int id, float beats, int from, int to);    // da from a to ci sono tanti quarti; 0 = di nuovo libero
    void renameSample(int id, const std::string &name);
    void removeSample(int id);                     // anche dai pad che lo usano
    void clearPad(int program, int pad);
    void copyPad(int program, int from, int to);
    void setPad(int program, int pad, const Pad &p);
    void setOut(int program, int out);
    void nudge(int program, int what, float by);     // tutte le zone insieme, senza perdere le differenze tra loro
    void nudgeLayer(int program, int layer, int what, float by);
    void setPoly(int program, int voices);
    void setGlide(int program, float time, int when, bool speed, bool steps);   // portamento dei keygroup; time 0..1 come gli inviluppi
    int build(const std::string &name, const AutoPlan &plan, const std::vector<AutoTake> &takes);   // un keygroup dalle note di AUTOSAMPLE; -1 = nessuno libero
    bool replace(int program, const std::string &name, const AutoPlan &plan, const AutoTake &t);    // una nota rifatta: il resto del program resta com'e'
    int addZone(int program, int like);            // una zona vuota con il suono di "like"; -1 = tutte usate
    void setMap(int program, bool on);             // tasti divisi a meta' strada tra una nota originale e l'altra
    void shiftRoots(int program, int semis);       // tutte le zone: serve quando i file contano le ottave in un altro modo
    int fillZones(int program, int from, const std::vector<std::string> &paths);   // una zona per file, da "from"
    int rename(int program, const std::string &name);   // in un keygroup, i sample che ne portano il nome (AUTOSAMPLE) lo seguono: quanti
    bool named(const std::string &name) const;     // c'e' gia' un keygroup, o un sample fatto per lui, con questo nome
    void clearProgram(int program);

    // Slice
    int chopEqual(int id, int from, int to, int parts);
    int chopHits(int id, int from, int to, float sensitivity);       // sui transienti
    int mark(int id, int at);                      // aggiunge un taglio; rende la slice che comincia li' (da 1), 0 = niente
    void setMarks(int id, const std::vector<int> &starts, int end);
    void setSliceRange(int id, int slice, int start, int end, bool linked);
    void removeSlice(int id, int slice);           // si unisce a quella prima
    void clearSlices(int id);
    int assign(int program, int pad, int id);      // slice sui pad, da quello indicato; rende quante
    // I pad della pagina TRIM / CHOP suonano il sample aperto, non il program.
    // CHOP: una slice per pad (senza slice, tutti la parte a-b). TRIM: i modi di ascolto qui sotto, dal nono in poi START-END
    enum Listen { FromStart, Looped, BeforeStart, AfterEnd, Backwards, IntoEnd, Everything, NListens };
    void pushChop(int id, int a, int b);
    void pushTrim(int id, int a, int b, int loop, int loopAt, float fade = 0);
    int snap(int id, int at, int direction) const; // passaggio per lo zero piu' vicino (o il prossimo in quella direzione)

    // Modifiche dell'audio: sempre su una copia
    enum Edit { Crop, Normalize, MonoSum, MonoLeft, MonoRight, Flip };
    // CROP: se il sample serve ad altri pad il ritaglio diventa un sample nuovo (made), che va solo al pad indicato
    bool edit(int id, int what, int from, int to, std::string &error, int program = -1, int pad = -1, int *made = 0, int l = 0);
    int duplicate(int id);
    int removeUnused();
    void parts(const std::vector<std::pair<std::string, DataRef>> &v, int loop, int loopAt, float beat, int program);   // STEMS: sample nuovi, e volendo i primi pad di un program; un solo passo di UNDO
    int record(const std::string &name, const DataRef &d, int program, int pad);   // una registrazione; pad -1 = solo nel progetto
    size_t freeMemory() const;

    // File. I risultati arrivano con poll()
    int fill(int program, int pad, const std::vector<std::string> &paths, int l = 0);   // un file per pad; rende quanti
    int add(const std::string &path);              // rende l'id; se c'e' gia' non lo rilegge
    void audition(const std::string &path);        // legge e fa sentire
    void stopAudition();
    std::string auditioning() const { return listen_; }
    bool poll();                                   // vero = qualcosa e' cambiato
    bool loading() const { return pending_ > 0; }
    std::string error;                             // ultimo problema, da mostrare e svuotare

    // workDir: dove finiscono le copie modificate finche' non si salva il progetto
    void open(const std::string &workFile, const std::string &workDir);
    void save(const std::string &file, const std::string &samplesDir, bool collect);
    void autosave();
    bool saving() const { return saving_ > 0; }
    bool saveFailed = false;
    bool load(const std::string &file);            // vero = letto (i sample arrivano dopo)
    void clear();
    void wait();                                   // finisce letture e scritture in corso

    bool dirty = false;
    int undos() const { return (int)undo_.size(); }
    int redos() const { return (int)redo_.size(); }
    bool undo();
    bool redo();
    unsigned version = 0;                          // cresce a ogni modifica

  private:
    struct Job { int kind; std::string path, dir; int id; bool collect, listen; std::shared_ptr<State> state; bool scratch, detached;
      Job(int k, const std::string &p, const std::string &d, int i, bool c, bool l, std::shared_ptr<State> s) : kind(k), path(p), dir(d), id(i), collect(c), listen(l), state(s), scratch(false), detached(false) {} };
    struct Done { std::vector<Slice> cuts; bool detached = false; int kind, id; std::string path, error; DataRef data; bool ok; std::vector<std::pair<DataRef, std::pair<std::string, std::string>>> files; };
    Engine &engine_;
    Reader *reader_ = 0;
    void feed();
    State s_;
    std::vector<State> undo_, redo_;
    int undoKey_; double undoAt_;
    std::vector<DataRef> alive_;
    std::string listen_, work_, workDir_;
    DataRef heard_;
    int pending_, saving_;
    unsigned ticks_ = 0;
    std::set<int> uncut_;                            // sample appena presi da un disco: i tagli scritti nel file valgono solo allora
    mutable unsigned fedAt_ = ~0u; mutable uint64_t fed_ = 0;
    int freeChannel(uint64_t also = 0) const;      // come valore di uscita; 0 = nessuno
    pthread_t thread_;
    pthread_mutex_t mutex_;
    pthread_cond_t wake_, idle_;
    std::deque<Job> jobs_;
    std::deque<Done> done_;
    bool stop_, working_;

    std::string freeName(std::string stem) const;
    int addQuiet(const std::string &path);
    void begin(int key = 0);                       // punto di ritorno; stessa chiave ravvicinata = un solo passo
    void changed();
    void push(int program);
    void pushAll();
    void keep(const DataRef &d);
    void sweep();
    void post(const Job &j);
    static void *run(void *);
    void work();
    void bake(int id, const std::vector<Slice> &old, int keep);
    Program &prog(int p) { return s_.programs[p]; }
    std::set<int> rootless_, fresh_;                          // appena messi in una zona: quando arrivano si leggono nota e loop dal file
    void remap(int program);
    void lay(int program, int zone, const std::string &name, const AutoPlan &plan, const AutoTake &t);
    void adopt(int program, int zone, int l, bool root);
    static State empty();
    static bool readProgram(const std::string &path, State &n, std::string &why, std::string &note);
    static bool parse(const std::string &file, State &s);
    static std::string text(const State &s, const std::string &base);
    void saveJob(const Job &j, Done &d);
  };
}
