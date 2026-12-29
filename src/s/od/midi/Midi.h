// MIDI: i program (dove va una traccia), l'orologio in ingresso, la coda di uscita. Nessuna porta vera qui dentro:
// chi le possiede (emu/MidiPorts) scrive cio' che esce da Hub::run e passa a Hub::receive cio' che arriva.
#pragma once
#include <od/groove/Groove.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>
#include <pthread.h>

namespace midi
{
  enum { Slots = seq::MidiPrograms };
  inline bool pads(int slot) { return slot >= seq::MidiKeys; }

  struct Slot
  {
    std::string name, port;
    int channel, msb, lsb, program, transpose;     // canale da 0; banco e program change: -1 = non si mandano
    uint8_t note[seq::DrumPads];                   // solo quelli a pad
    bool mpe = false; int range = 2;               // note fuori dai semitoni: pitch bend sul canale (una alla volta) o MPE (canale 1, note sui 2-16); semitoni del bend
    int voice() const { return mpe ? 0 : channel; }   // canale di tutto cio' che non e' una nota
    bool plain(int i) const;                       // mai toccato, se non per porta e canale
    int sent(int id) const;                        // nota che esce; -1 = fuori
  };
  struct PortSetup { bool notes = true; int clock = 0, channel = -1; };   // si ascoltano le note; clock mandato: 0 no, 1 dritto, 2 con lo swing; canale ascoltato, -1 = tutti

  // Orologio MIDI in ingresso: 24 colpi per quarto, che arrivano con qualche ms di incertezza. Un anello ad aggancio li liscia
  class ClockIn
  {
  public:
    void clock(double t);                          // un colpo, in secondi
    void restart() { fromZero_ = true; }           // il prossimo colpo e' il tick 0
    bool alive(double t) const { return count_ > 4 && t - at_ < 0.5; }
    double tick(double t) const { return period_ > 0 ? 40 * (n_ + (t - at_) / period_) : 0; }
    double bpm() const { return period_ > 0 ? 60 / (24 * period_) : 120; }
  private:
    double at_ = 0, period_ = 0, last_ = 0, n_ = 0;   // colpo numero n_ all'istante (lisciato) at_
    int count_ = 0;
    bool fromZero_ = false;
  };

  // Gli istanti in cui l'audio chiede i blocchi ballano; la loro cadenza no
  struct Steady
  {
    double t = -1;
    double operator()(double now, double length);
  };

  // Una sessione Ableton Link (emu/LinkPeer). t = secondi, l'orologio di Hub::now. Tutto dal thread audio
  class Session
  {
  public:
    struct State { double beat, bpm; bool playing; int peers; };
    virtual ~Session() {}
    virtual State look(double t, double quantum) = 0;
    virtual void tempo(double bpm, double t) = 0;
    virtual void align(double beat, double t, double quantum) = 0;   // con altri collegati conta solo la posizione nel quantum
    virtual void playing(bool on, double t) = 0;
  };

  struct Bytes { int port; uint8_t n, b[3]; };     // port = indice in Hub::ports

  class Hub
  {
  public:
    Hub();
    static Hub *current();
    seq::Groove *groove = 0;
    static double (*now)();

    // Configurazione, dallo schermo
    Slot slot(int i);
    void set(int i, const Slot &s);                // manda subito banco e program change se sono cambiati
    void clearAll();
    PortSetup port(const std::string &name);
    void setPort(const std::string &name, const PortSetup &p);
    std::atomic<Session *> session{0};
    std::atomic<int> quantum{4};                   // quarti: si parte e si resta insieme ogni tanti
    std::atomic<bool> share{true};                 // START e STOP in comune
    std::atomic<int> peers{0};
    bool linked() { Lock l(mutex_); return sync_ == "LINK"; }
    std::string syncFrom();                        // "LINK" = Ableton Link, "" = orologio interno, "*" = da qualsiasi porta, altrimenti il nome
    void setSyncFrom(const std::string &name);
    std::atomic<int> outDelay{0}, inOffset{0};     // ms
    std::atomic<bool> pcOnPlay{false};
    void sendPrograms(uint64_t which = ~0ull) { pcPending_ |= which; }
    std::atomic<bool> dirty{false}, dirtySetup{false};
    bool saveSlots(const char *path);              // stanno nel progetto
    bool loadSlots(const char *path);
    bool saveSetup(const char *path);              // stanno sulla macchina
    bool loadSetup(const char *path);

    // Le porte presenti adesso; le aggiorna chi le possiede
    void setPorts(const std::vector<std::string> &names);
    std::vector<std::string> ports();
    // Scorrere le destinazioni: porta per porta, 16 canali ciascuna, passando dai program gia' preparati.
    // used(i) = tracce che usano il program i. Rende il program da dare alla traccia, o -1 se non ce ne sono piu' di liberi
    template <class Used> int step(int slot, int d, Used used);
    std::vector<std::string> known();              // DIN A e B, le presenti e quelle nominate nei program

    // Thread audio
    void before(double t, int frames, double sr, seq::ExtSync &sync);
    void after(const seq::MidiHit *h, int nh, const seq::ClockHit *c, int nc);
    static double latency(double sr) { return 304 / sr; }   // coda audio e convertitore: il MIDI parte quando il suono esce

    // Thread MIDI
    void run(double t, std::vector<Bytes> &out);   // cio' che va mandato entro t
    double next();                                 // istante del prossimo messaggio, o un tempo lontano
    void receive(int port, uint8_t byte, double t, std::vector<Bytes> &out);
    void panic(std::vector<Bytes> &out);
    void askPanic() { panic_ = true; }
    void direct(const std::string &port, int channel, int note, int velocity);   // una nota subito, senza program ne' scala (AUTOSAMPLE); dallo schermo

    // MIDI LEARN: manopole di un controller legate a parametri fissi. Chi le riceve le mette da parte, chi le applica e' lo schermo (come i Q-Link)
    struct Link { std::string port; int channel, cc, program, target; float lo, hi; };   // program: di chi e' il parametro, -1 = di nessuno (mixer, effetti, auto); lo > hi = al contrario
    struct Move { std::string port; int channel, cc, value; };
    enum { MaxLinks = 256, LastCc = 119 };
    std::vector<Link> links() { Lock l(mutex_); return links_; }
    void setLinks(const std::vector<Link> &v) { Lock l(mutex_); links_ = v; if (links_.size() > MaxLinks) links_.resize(MaxLinks); dirty = true; }
    void moves(std::vector<Move> &out);            // dall'ultima volta; della stessa manopola resta solo l'ultimo valore
    std::atomic<bool> learning{false};             // tutte le manopole vanno allo schermo, nessuna allo strumento
    std::atomic<bool> jumps{false};                // il parametro salta subito dov'e' la manopola, invece di aspettare che ci passi

    // Per lo schermo
    struct Light { std::atomic<uint32_t> in{0}, out{0}; };
    enum { MaxPorts = 16 };
    Light light[MaxPorts];
    bool synced(double *bpm = 0);
    std::atomic<int> lost{0};

  private:
    struct Lock { pthread_mutex_t &m; explicit Lock(pthread_mutex_t &x) : m(x) { pthread_mutex_lock(&m); } ~Lock() { pthread_mutex_unlock(&m); } };
    struct Item { double when; bool clock; int program, kind, id; float value, bend; };
    struct On { int port, channel, note; };        // cosa sta suonando, per spegnere la nota giusta anche se il program cambia
    struct In { uint8_t status = 0, data[2]; int have = 0; bool sysex = false, cc = false; };
    pthread_mutex_t mutex_;                        // sezioni di pochi microsecondi
    std::vector<Slot> slots_;
    std::map<std::string, PortSetup> setup_;
    std::vector<std::string> ports_;
    std::string sync_;
    ClockIn in_;
    bool linkOn_ = false, linkPlays_ = false; std::atomic<int> go_{0};   // go_: 1 = qualcuno e' partito, 2 = si e' fermato
    double at_ = 0;
    int follow_ = 0;                               // 1 = START, 2 = CONTINUE, al prossimo colpo
    std::atomic<uint64_t> pcPending_{0};
    std::atomic<bool> panic_{false};
    enum { Ring = 4096 };
    Item ring_[Ring];
    std::atomic<uint32_t> head_{0}, tail_{0};
    Steady steady_;
    double blockAt_ = 0, sr_ = 48000;
    std::vector<Link> links_; std::vector<Move> moves_; std::atomic<bool> moved_{false};
    bool taken(int port, int channel, int cc, int value);
    std::vector<Bytes> direct_; std::atomic<bool> directs_{false};
    std::vector<Item> queue_;                      // solo thread MIDI, in ordine di tempo
    On on_[Slots][128];
    int bent_[MaxPorts][16], wheel_[Slots], tuned_[Slots];   // ultimo bend uscito; la rotella; quanto ne chiede la scala
    uint32_t used_[MaxPorts][16] = {{0}}, turn_ = 0;
    void bendTo(std::vector<Bytes> &out, int port, int channel, int value);
    In parse_[MaxPorts];

    void push(const Item &i);
    int portOf(const std::string &name) const;
    void send(const Item &i, std::vector<Bytes> &out);
    void put(std::vector<Bytes> &out, int port, int n, int a, int b = 0, int c = 0);
    void message(int port, uint8_t status, uint8_t a, uint8_t b, std::vector<Bytes> &out);
    bool hears(int port) const;                    // e' la porta che comanda il tempo?
    static void blank(Slot &s, int i);
  };

  template <class Used> int Hub::step(int slot, int d, Used used)
  {
    if (slot < 0 || slot >= Slots || !d)
      return slot;
    const std::vector<std::string> p = known();
    const int from = pads(slot) ? (int)seq::MidiKeys : 0, to = pads(slot) ? (int)Slots : (int)seq::MidiKeys;
    bool busy[Slots];
    for (int i = from; i < to; i++)
      busy[i] = i != slot && used(i);
    Slot now = this->slot(slot);
    const bool mine = now.plain(slot) && used(slot) <= 1;   // si puo' spostare senza disturbare nessuno
    // Ogni destinazione vale un passo; se piu' program preparati ci vanno, un passo ciascuno
    struct Stop { int slot, port, channel; };
    std::vector<Stop> stops;
    int at = -1;
    for (int k = 0; k < (int)p.size(); k++)
      for (int c = 0; c < 16; c++)
      {
        bool any = false;
        for (int i = from; i < to; i++)
        {
          const Slot q = i == slot ? now : this->slot(i);
          if (q.port != p[k] || q.channel != c || (i != slot && !busy[i] && q.plain(i)))
            continue;
          if (i == slot) at = (int)stops.size();
          stops.push_back({i, k, c}), any = true;
        }
        if (!any) stops.push_back({-1, k, c});
      }
    if (at < 0) at = 0;
    const Stop s = stops[std::min(std::max(at + d, 0), (int)stops.size() - 1)];
    if (s.slot >= 0)
      return s.slot;
    int free = mine ? slot : -1;
    for (int i = from; i < to && free < 0; i++)
      if (i != slot && !busy[i] && this->slot(i).plain(i)) free = i;
    if (free < 0)
      return -1;
    Slot q = this->slot(free);
    q.port = p[s.port], q.channel = s.channel;
    set(free, q);
    return free;
  }
}
