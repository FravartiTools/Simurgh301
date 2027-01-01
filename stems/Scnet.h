// STEMS: batteria, basso, il resto e voce di un loop. La rete e' SCNet (Tong e altri, ICASSP 2024; pesi di starrytong, MIT);
// il motore e' scritto per il Cortex-A17: un solo nucleo di calcolo, 4 righe per 8 colonne, e tutto passa di li'.
// Il loop si legge in giro, cosi' la sua giuntura resta una giuntura. Le quattro parti sommate ridanno l'originale.
#pragma once
#include <atomic>
#include <functional>
#include <stdint.h>
#include <string>
#include <vector>

namespace stems
{
  enum { Drums, Bass, Other, Vocals, Parts };
  extern const char *const names[Parts];
  struct Audio { int channels = 2, rate = 48000, frames = 0; std::vector<float> x; };       // intrecciati
  struct Job
  {
    std::string model;                               // il file scnet.stem
    int threads = 3;
    std::function<bool(double)> go;                  // 0..1; falso = basta
    std::string error;
    double net = 0, rest = 0;                        // secondi, per le misure
    double part[4] = {0};                            // dentro la rete: codifica, LSTM in frequenza, LSTM nel tempo, decodifica
  };
  bool split(const Audio &in, Audio out[Parts], Job &job);
  int ways(); void use(int way);                     // i modi di fare i conti
  int cores(); bool allCores();
  extern std::atomic<bool> gentle;                   // lavora un millesimo di secondo e ne riposa uno
  extern std::atomic<int> allowed;                   // quanti lavoratori vanno avanti: si cambia anche a meta' lavoro
  void onCores(const std::vector<int> &v);           // un lavoratore per core, nell'ordine
  double speed(int threads);                         // miliardi di prodotti al secondo del nucleo di calcolo

  typedef std::vector<float> Vec;
  struct Map { int f, t, c; Vec x; Map(int F = 0, int T = 0, int C = 0) : f(F), t(T), c(C), x((size_t)F * T * C, 0.0f) {} float *at(int i, int j) { return &x[((size_t)i * t + j) * c]; } const float *at(int i, int j) const { return &x[((size_t)i * t + j) * c]; } };
  struct Net
  {
    std::vector<float> w;
    size_t pos = 0;
    Job *job = 0;
    double done = 0, all = 1;
    bool stop = false;
    bool load(const std::string &file);
    const float *take(size_t n) { const float *p = &w[pos]; pos += n; return p; }
    bool tick(double units);
    Map run(Map x);                                  // 2049 x T x 4 -> 2049 x T x 16
    Map encode(const Map &x, Map &skip, int len[3], int was[3]);
    void paths(Map &x);
    Map decode(const Map &x, const Map &skip, const int len[3], const int was[3]);
    Map encoded, separated;                          // per le prove
    bool keep = false;
  };
}
