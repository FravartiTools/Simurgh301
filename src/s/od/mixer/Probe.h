// La sonda di uno slot degli effetti: cio' che entra e cio' che esce, per lo spettro dell'EQ e per lo SCOPE.
// Lavora solo mentre qualcuno guarda. Il thread audio copia e non aspetta mai; tutti i conti sono dello schermo.
#pragma once
#include <atomic>
#include <stdint.h>
#include <vector>

namespace fx
{
  struct Slot;

  class Probe
  {
  public:
    enum { Ring = 1 << 19, Block = 32, Blocks = Ring / Block, Marks = 256 };   // quasi undici secondi
    static Probe &get();
    // ---- schermo
    void watch(const Slot *s);                       // 0 = nessuno. La prima volta prende la memoria
    std::atomic<const Slot *> slot{0};
    std::atomic<bool> hold{false};                   // FREEZE: cio' che c'e' resta dov'e'
    uint32_t end() const { return in_.load(std::memory_order_acquire); }
    uint32_t have() const { const uint32_t n = end() - from_.load(); return n < Ring - 8192 ? n : Ring - 8192; }   // campioni buoni prima di end()
    float in(uint32_t at, int c) const { return ring_[(at & (Ring - 1)) * 4 + c]; }
    float out(uint32_t at, int c) const { return ring_[(at & (Ring - 1)) * 4 + 2 + c]; }
    void range(uint32_t a, uint32_t b, int c, float &lo, float &hi) const;      // minimo e massimo in uscita fra a e b
    // L'ultimo inizio di un periodo di "beats" quarti e la sua lunghezza in campioni; falso se il sequencer e' fermo
    bool period(double beats, double rate, uint32_t &start, double &length) const;
    // Dove far cominciare la finestra di n campioni perche' l'onda stia ferma: rende la posizione, con la frazione di campione
    double trigger(int n, bool rising, float level) const;
    float peak(int n, int c) const;
    // ---- audio
    void push(const float *il, const float *ir, const float *ol, const float *or_, int n, double beat, double bpm);

  private:
    std::vector<float> ring_, low_, high_;           // low_, high_: a blocchi, per le finestre lunghe
    std::atomic<uint32_t> in_{0}, from_{0};
    std::atomic<bool> ready_{false}, busy_{false};
    struct Mark { std::atomic<uint32_t> at{0}; std::atomic<float> beat{-1}, bpm{120}; } mark_;
    float lo_[2] = {0, 0}, hi_[2] = {0, 0};
  };

  // Lo spettro, una trasformata da 4096 per volta: prima e dopo si alternano
  class Spectrum
  {
  public:
    enum { Fft = 4096, Cols = 312 };
    Spectrum();
    float before[Cols], after[Cols];                 // dB, 0 = un seno a fondo scala
    void clear();
    void step(const Probe &p, double rate);          // una volta per fotogramma
  private:
    std::vector<float> win_, re_, im_, cs_, sn_;
    std::vector<int> rev_;
    bool turn_ = false;
    uint32_t seen_ = 0;
    int still_ = 0;
  };
}
