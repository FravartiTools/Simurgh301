// Le tracce AUDIO: otto lettori che suonano file lunghi dal disco, e un registratore che li scrive.
// process() gira nel thread audio e non aspetta mai. Un thread legge in anticipo (a pezzi da un terzo di secondo), un altro scrive.
#pragma once
#include <od/groove/Groove.h>
#include <atomic>
#include <map>
#include <pthread.h>
#include <string>
#include <vector>

namespace smp
{
  class Reel
  {
  public:
    enum { Slots = seq::AudioPrograms, MaxFrames = 256, Piece = 16384, Cache = 224, Bin = 512 };
    enum Monitor { MonitorOff, MonitorRec, MonitorOn };
    struct Strip { std::string name; int out = 0, source = 0, monitor = MonitorOff; bool stereo = true; int gain = 0; };   // out come nel Kit: 0 = nessuna, poi 1 + Bus; gain in dB, dell'ingresso
    struct Take { std::string path; int channels = 2; int64_t frames = 0; bool missing = false, live = false; };
    enum State { Idle, Ready, Rolling, Closing };

    explicit Reel(int rate);
    ~Reel();
    int (*ahead)(void *who, seq::AudioWant *out, int max) = 0; void *who = 0;   // chi sa che cosa servira'
    void start();                                    // i due thread

    // ---- thread dello schermo
    Strip strip[Slots];                              // dopo una modifica: changed(); il nome si cambia con rename()
    void rename(int slot, const std::string &name);
    void changed();
    std::string label(int slot) const { return strip[slot].name.empty() ? "AUDIO " + std::to_string(slot + 1) : strip[slot].name; }
    int offset = 0;                                  // correzione a mano del ritardo di registrazione, in campioni
    bool dirty = false;
    void prepare(const std::string &dir);            // un file pronto da registrare in quella cartella
    int ready() const { return state_ == Ready ? recId_.load() : 0; }
    State state() const { return (State)state_.load(); }
    double seconds() const { return recFrames_ / (double)rate_; }
    bool take(int id, Take &t);
    // Un file audio qualunque; 0 = no. Un WAV a 48 kHz si legge dov'e'; gli altri si convertono in un file nuovo nella cartella delle registrazioni,
    // mentre si usa: la parte pronta si vede e si sente subito
    int add(const std::string &path, std::string &error);
    int importing();                                 // quanto manca, in percento fatto; -1 = niente in corso
    std::string recordDir() { return recDir_.empty() ? folder + "/Audio" : recDir_; }
    // Disegno: minimo e massimo fra due campioni; falso = non ancora letto
    bool shape(int id, int64_t from, int64_t to, float &lo, float &hi);
    bool save(const std::string &file, const std::string &home = "", const std::string &work = "", bool collect = false, const std::vector<int> *used = 0);
    // home: la cartella del progetto, dove i file registrati in work si spostano (con collect si copiano anche gli altri)
    bool load(const std::string &file);
    void clear();
    bool saving() const { return jobs_ > 0; }
    void wait();
    std::string error();                             // l'ultimo problema, una volta sola
    std::atomic<int> watch{-1}, aim{0};              // lo slot di cui si ascolta l'ingresso; quello che si registrerebbe adesso
    std::atomic<int> outs[Slots], sources[Slots], gains[Slots];   // copie per il thread audio
    std::atomic<float> level[2];                     // dell'ingresso, massimo dall'ultima lettura
    int late() const { return late_; }               // blocchi in cui il disco non ha fatto in tempo
    std::string folder;                              // cartella di lavoro, per i nomi relativi

    // ---- thread audio
    // read, prima del mixer: mask = gli slot che si sentono; watch = lo slot di cui si ascolta l'ingresso (l, r), -1 = nessuno
    // record, dopo il mixer: la sorgente puo' essere un suo punto
    void setTempo(double bpm) { if (bpm > 0) bpm_ = bpm; }          // per i pezzi con TEMPO LOCK
    void read(const seq::AudioHit *hits, int count, unsigned mask, const float *l, const float *r, int watch, int n);
    void record(const seq::Taping &tape, const float *l, const float *r, int n);
    const float *out(int slot, int side) const { return used_[slot] ? bus_[slot][side] : 0; }

  private:
    enum { Ring = 1 << 19, Ramp = 96 };
    struct File { int fd = -1; int64_t data = 0; int bytes = 3; bool real = false; uint32_t used = 0; std::string path; };
    struct Item : Take { std::vector<int8_t> peaks; int64_t seen = 0, made = -1; bool scanned = false; std::string source; };   // made: fotogrammi gia' convertiti, -1 = non e' una conversione
    struct Import { std::string from; int id; };
    struct Box { std::atomic<uint64_t> key{0}; std::atomic<int> readers{0}; float *data = 0; uint32_t age = 0; };
    struct Voice { bool on = false; seq::Clip c; int64_t pos = 0; double part = 0; float ramp = 0; int tail = -1; float last[2] = {0, 0}; int box = 0; };
    const int rate_;
    pthread_mutex_t mutex_;                          // elenco dei file e lavori; mai preso dal thread audio
    std::map<int, Item> items_;
    std::map<int, File> files_;                      // solo thread di lettura
    int next_ = 1;
    std::atomic<int> state_{Idle}, recId_{0}, jobs_{0}, late_{0};
    std::atomic<int64_t> recFrames_{0}, written_{0};
    std::atomic<bool> stop_{false}, clean_{false}, purge_{false}, stereo_[Slots];
    std::string recDir_, error_;
    bool running_ = false, recStereo_ = true;
    int recSlot_ = 0;
    pthread_t reader_, writer_, importer_;
    std::vector<Import> imports_;
    std::atomic<bool> drop_{false};                  // si cambia progetto: le conversioni in corso non servono piu'
    static void *importRun(void *);
    void importLoop();
    void convert(const Import &j);
    // cache
    Box box_[Cache];
    std::vector<float> pool_;
    std::atomic<bool> pooled_{false};
    uint32_t clock_ = 0;
    // registrazione: coda fra thread audio e scrittura
    std::vector<float> ring_;
    std::atomic<bool> ringed_{false};
    std::atomic<uint32_t> in_{0}, outAt_{0};
    std::atomic<int> tail_{0}, slot_{0};             // campioni ancora da prendere dopo la fine
    std::atomic<bool> tooSlow_{false};
    // thread audio
    Voice voice_[Slots][2];                          // quella che suona e quella che sfuma
    float gate_[Slots] = {0}, watch_[Slots] = {0};
    float bus_[Slots][2][MaxFrames];
    bool used_[Slots] = {false};
    struct Job { std::string from, to; int id; bool move; };
    std::vector<Job> todo_;
    struct Late { std::string file, home; };
    std::vector<Late> rewrite_;                      // elenchi da riscrivere quando i file sono al loro posto
    static void *readRun(void *);
    static void *writeRun(void *);
    void reading();
    void writing();
    bool fetch(int id, int piece, float *to, bool &whole);
    bool open(int id, File &f);
    bool scan();                                     // un tratto di forma d'onda di un file che non ce l'ha
    int find(uint64_t key, int hint) const { if (box_[hint].key.load(std::memory_order_relaxed) == key) return hint; for (int i = 0; i < Cache; i++) if (box_[i].key.load(std::memory_order_relaxed) == key) return i; return -1; }
    void play(Voice &v, float *l, float *r, int from, int to);
    void bend(Voice &v, float *l, float *r, int from, int to);       // lo stesso, a una velocita' qualunque
    bool copy(Voice &v, int64_t from, int n, float *to);
    double bpm_ = 120;                               // del blocco
    void hit(const seq::AudioHit &h);
    void put(const float *l, const float *r, int a, int b);
    void fail(const std::string &e);
    std::string text(const std::string &base);
    bool write(const std::string &file, const std::string &base);
    static bool header(int fd, int channels, int rate, int64_t frames);
    static void peak(Item &t, int64_t at, const float *x, int n);     // x: stereo intrecciato
  };
}
