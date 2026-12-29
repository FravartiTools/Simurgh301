// Uscite CV/gate delle MPC che le hanno. Il pannello le riceve sulla porta Private, canale 16: due CC per uscita
// (2n = 7 bit alti, 2n+1 = 7 bit bassi), 0..16383 = 0..5 V. Osservato su MPC Live II; lo stesso formato e' descritto per la XL.
#pragma once
#include <atomic>
#include <stdint.h>

namespace cv
{
  static const int Outs = 8, Full = 16383, MaxBytes = Outs * 6;
  static const int Room = 192;                       // byte in attesa oltre i quali si salta il giro: partiranno i valori piu' nuovi

  int fromVolts(double v);
  double toVolts(int code);
  int message(int out, int code, uint8_t *b);        // 6 byte

  class Box
  {
  public:
    static Box &get();
    // Le prove della pagina CV TEST
    enum Test { Hold, Find, Octaves, Semis, Glide, Lfo, LfoAll, Tests };
    Box();

    // dallo schermo
    std::atomic<bool> open{false};                   // spento: tutte le uscite a 0 V
    int (*tuned)(int out, double volts) = 0; // la taratura, per le prove che suonano un'altezza
    std::atomic<int> hold[Outs], pitch{0}, gate{1}, rate{375};
    void start(int test);                            // Hold = ferma
    int test() const { return running; }
    void zero();
    std::atomic<int> now[Outs];                      // cio' che esce, per lo schermo

    // dal suo thread
    int step(double seconds, int waiting, uint8_t *b, const int *base = 0); // i byte da spedire adesso (0 = niente); base: cio' che esce quando non si prova
    bool idle() const { return !open && !busy; }
    // misura
    std::atomic<uint32_t> ticks{0}, sent{0}, skipped{0};
    std::atomic<int> waitingNow{0}, waitingMost{0};
    void clearMeasure();

  private:
    std::atomic<int> running{0}, turn{0};
    std::atomic<bool> busy{false};
    int seen = 0, last[Outs];
    bool was = false;
    double t0 = 0;
  };
}
