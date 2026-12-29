// Registra in memoria da un punto qualsiasi. process() gira nel thread audio e non aspetta e non alloca mai:
// la memoria arriva a pezzi da un secondo, preparati in anticipo da service() (thread dello schermo).
#pragma once
#include <od/sampler/Data.h>
#include <atomic>

namespace smp
{
  class Recorder
  {
  public:
    // Ingressi, uscite dell'ER-301, poi i punti del mixer: canali, ritorni, submix, master, uscite fisiche
    enum Source { InLR, InL, InR, Er12, Er34, Er1, Er2, Er3, Er4, Channel1, ReturnA = Channel1 + 64, Sub1 = ReturnA + 4, Master = Sub1 + 4, Out12, Out34, Out56, NSources };
    enum State { Idle, Waiting, Recording, Done };
    enum Start { Now, OnLevel, OnBar, NStarts };
    static bool mono(int source) { return source == InL || source == InR || (source >= Er1 && source <= Er4); }
    static bool physical(int source) { return source <= InR; }

    std::atomic<int> source{InLR};
    std::atomic<bool> monitor{false};              // ascolto diretto degli ingressi nel master
    std::atomic<bool> watching{false};             // misura i livelli anche senza registrare
    std::atomic<float> gain{1}, peakL{0}, peakR{0};

    Recorder();
    ~Recorder();
    bool arm(int start, float threshold, int bars, bool asMono, int rate, int maxSeconds, int exact = 0);
    // bars 0 = fino a stop(); exact = durata voluta in fotogrammi, quando non si parte su una battuta
    void stop();                                   // chiude la registrazione, o annulla l'attesa
    void service();
    State state() const { return (State)state_.load(); }
    int frames() const { return frames_; }
    int barsLeft() const { return left_; }
    bool cut() const { return cut_; }              // fermata da sola: memoria finita
    std::shared_ptr<Data> take();                  // dopo Done; torna Idle
    void shape(int column, int columns, int total, float &lo, float &hi) const;   // disegno durante la registrazione

    // l, r = segnale della sorgente; bar = clock delle battute (0/1)
    void process(const float *l, const float *r, const float *bar, int n);

  private:
    enum { ChunkFrames = 48000, MaxChunks = 1200, Before = 4800, Bin = 1024, Ahead = 8 };
    std::atomic<int> state_{Idle}, frames_{0}, left_{0}, ready_{0};
    std::atomic<bool> stop_{false}, cut_{false};
    std::atomic<float *> chunk_[MaxChunks];
    float before_[2][Before];
    int beforeAt_, beforeHave_, start_, bars_, rate_, limit_, exact_;
    float threshold_, lastBar_;
    bool mono_;
    std::vector<float> lo_, hi_;
    bool put(float l, float r);
    void begin(bool withBefore);
    void release();
  };
}
