// Scale e accordature: file Scala (.scl, .kbm), scale di fabbrica, e per ogni program quale altezza ha ogni tasto.
// Tutto dal thread dello schermo; al suono arriva solo la tabella dei 128 tasti.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace tune
{
  const float Mute = -1000;                        // tasto che la mappa lascia vuoto

  struct Scale
  {
    std::string name, about;
    std::vector<double> cents;                     // come nel file: senza la nota di partenza, l'ultima e' dove la scala si ripete
    bool parse(const std::string &text, std::string *why = 0);
    bool read(const std::string &path, std::string *why = 0);
    bool lastIsTop() const;                        // l'ultima nota e' la piu' alta: una scala vera, e non un elenco di suoni
  };
  const std::vector<Scale> &builtin();             // la prima e' il temperamento equabile

  struct Map                                       // tastiera .kbm
  {
    std::string name;
    int size = 0, low = 0, high = 127, middle = 60, reference = 69, octave = 0;
    double hertz = 440;
    std::vector<int> key;                          // grado di ogni tasto; -1 = vuoto
    bool parse(const std::string &text, std::string *why = 0);
    bool read(const std::string &path, std::string *why = 0);
  };

  struct Tuning
  {
    enum Keys { OneByOne, Nearest, ByMap, NKeys };
    Scale scale = builtin()[0];
    int root = 60;                                 // tasto da cui comincia la scala
    float fine = 0;                                // centesimi
    int keys = OneByOne;                           // un tasto per nota; o il tasto suona la nota piu' vicina; o la mappa
    bool sorted = false, octave = false;           // dal grave all'acuto; si ripete all'ottava invece che all'ultima nota
    Map map;
    bool plain() const;                            // dodici note uguali: come se non ci fosse niente
    void take(const Scale &s);                     // scala nuova: ordine e ripetizione di partenza si scelgono da soli
    void degrees(std::vector<double> &notes, double &period) const;   // centesimi; la prima e' 0
    int count() const;
    void table(float *pitch) const;                // 128 altezze in semitoni, 60 = C4
    int degree(int key) const;                     // da 0; -1 = non ha senso
  };

  // La scala del progetto vale per tutti; un program puo' averne una sua. Come suonano i tasti (keys) lo decide sempre ogni program
  class Book
  {
  public:
    bool dirty = false;
    const Tuning &of(int program) const;           // quella che si sente
    const Tuning &project() const { return main_; }
    bool own(int program) const { return own_.count(program) != 0; }
    void setOwn(int program, bool on);             // acceso: parte da quella del progetto
    void set(int program, const Tuning &t);        // la sua, o quella del progetto se la segue
    void mapAll();                                 // chi segue il progetto usa la mappa di tasti
    void follow() { own_.clear(); seen_.clear(); dirty = true; }   // nessuna eccezione
    void clear();
    bool save(const char *path);
    bool load(const char *path);
    template <class G> void send(G *g, int p) const { Table t; make(of(p), t); give(g, p, t); }
    // Dopo una modifica: solo quel program, o tutti quelli che seguono il progetto. "list" dice quali program hanno una melodia
    template <class G, class M> void apply(G *g, int programs, M melodic) const
    {
      Table ready[Tuning::NKeys];
      bool have[Tuning::NKeys] = {false};
      for (int p = 0; p < programs; p++)
      {
        if (!melodic(p)) continue;
        if (own(p)) { send(g, p); continue; }
        const Tuning &t = of(p);
        if (!have[t.keys]) make(t, ready[t.keys]), have[t.keys] = true;
        give(g, p, ready[t.keys]);
      }
    }
  private:
    struct Table { float pitch[128]; int root, notes; };
    static void make(const Tuning &t, Table &o) { const bool one = t.keys == Tuning::OneByOne; t.table(o.pitch); o.root = one ? t.root : 60, o.notes = one ? t.count() : 12; }
    template <class G> static void give(G *g, int p, const Table &t) { g->setPitch(p, t.pitch, t.root, t.notes); }
    Tuning main_;
    std::map<int, Tuning> own_;
    std::map<int, int> keys_;                      // di chi segue il progetto, se diverso
    mutable std::map<int, Tuning> seen_;           // main_ con i tasti di ognuno, gia' pronta
  };
}
