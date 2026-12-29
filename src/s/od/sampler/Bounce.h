// Esportazione in .wav, in tempo reale: il master scritto sul disco mentre suona, 24 bit.
// process() gira nel thread audio e non aspetta mai; un thread suo svuota la coda e scrive il file.
#pragma once
#include <atomic>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string>
#include <vector>

namespace smp
{
  class Bounce
  {
  public:
    enum State { Idle, Ready, Rolling, Tail, Closing, Done, Failed };
    enum Why { None, NoFile, DiskFull, DiskSlow, TooLong };
    Bounce() {}
    ~Bounce() { cancel(); }
    // Dal thread dello schermo. tail = fotogrammi dopo la fine; quiet: prima, se si fa silenzio
    // late = campioni di ritardo del master (limiter): il file comincia e finisce lo stesso sulla nota
    bool open(const std::string &path, int rate, int tail, bool quiet, int late = 0);
    void enough() { enough_ = true; }              // basta coda: si chiude il file adesso
    void cancel();                                 // butta via il file
    void close();                                  // dopo Done o Failed: torna Idle

    State state() const { return (State)state_.load(); }
    Why why() const { return (Why)why_.load(); }
    int64_t frames() const { return frames_; }
    float loudness() const { return lufs_; }       // LUFS e picco vero del file, quando e' finito; -200 = silenzio
    float truePeak() const { return true_; }
    float peak() const { return peak_; }           // 1 = fondo scala
    float takeLevel(int side) { return level_[side].exchange(0); }

    bool wants() const { const int s = state_; return s >= Ready && s <= Tail; }
    // from, to = dove il sequencer parte e si ferma in questo blocco (-1 = no); on = suona alla fine del blocco
    void process(const float *l, const float *r, int n, int from, int to, bool on);

  private:
    enum { Ring = 1 << 19 };                       // quasi undici secondi: un disco lento non si sente
    std::atomic<int> state_{Idle}, why_{None};
    std::atomic<int64_t> frames_{0};
    std::atomic<uint32_t> in_{0}, out_{0};
    std::atomic<bool> enough_{false}, drop_{false}, busy_{false};
    std::atomic<float> lufs_{-200}, true_{-200}, peak_{0}, level_[2]{{0}, {0}};
    std::vector<float> ring_;
    std::string path_;
    FILE *file_ = 0;
    pthread_t thread_;
    bool joined_ = true, quiet_ = false;
    int rate_ = 48000, tail_ = 0, left_ = 0, silent_ = 0, late_ = 0, from_ = -1, to_ = -1;
    static void *run(void *);
    void write();
    void join();
    bool put(const float *l, const float *r, int a, int b);
    bool header(int64_t frames);
  };
}
