// Analisi: LUFS (ITU-R BS.1770-4, EBU R128), picco vero, correlazione, spettro, vettorscopio
#pragma once
#include <atomic>
#include <pthread.h>
#include <stdint.h>
#include <vector>

namespace meter
{
  enum { None = -200 };                              // "ancora niente da misurare", in dB

  // Volume percepito di un flusso stereo. Un solo thread alla volta
  class Loudness
  {
  public:
    explicit Loudness(double rate = 48000);
    void reset();
    void add(const float *l, const float *r, int n);
    float momentary() const { return m_; }           // 400 ms
    float shortTerm() const { return s_; }           // 3 s
    float integrated() const;                        // tutto, senza i silenzi
    float range() const;                             // LRA
    float maxMomentary() const { return topM_; }
    float maxShort() const { return topS_; }
    float truePeak() const;                          // dBTP
    float samplePeak() const;
    double seconds() const { return count_ / rate_; }
  private:
    enum { Bins = 1000 };                            // da -80 a +20, un decimo di LU
    void block();
    double rate_, b_[2][3], a_[2][2], z_[2][2][2];
    float h_[3][12], past_[2][24], tp_, sp_, m_, s_, topM_, topS_;
    int at_, step_, inStep_, steps_;
    double sum_, last_[30];                          // energia di ogni passo da 100 ms
    int64_t count_;
    std::vector<uint32_t> gate_, short_;
    std::vector<double> energy_;
  };

  struct Reading
  {
    enum { Cols = 227, Dots = 512, Past = 600 };
    float m, s, i, range, maxM, maxS, tp, sp, corr, balance;
    double seconds;
    float spec[Cols], hold[Cols];                    // dB, 0 = un seno a fondo scala
    float x[Dots], y[Dots];                          // -1..1 circa: lato e centro
    int past; float every, line[Past];               // volume breve nel tempo; every = secondi per punto
  };

  class Analyzer
  {
  public:
    ~Analyzer();
    void start(double rate);                         // dal thread dello schermo; una volta acceso resta
    bool on() const { return on_; }
    void reset() { reset_ = true; }
    void read(Reading &r);
    std::atomic<int> point{72};                      // canale, ritorno, submix o master, dopo il fader
    std::atomic<bool> onPlay{true};                  // il PLAY fa ripartire la misura
    // Thread audio
    void push(const float *l, const float *r, int n, bool played);
  private:
    enum { Ring = 1 << 16, Fft = 8192, Hop = 2048 };
    std::vector<float> ring_;
    std::atomic<uint32_t> in_{0}, out_{0}, mark_{0};
    std::atomic<bool> on_{false}, quit_{false}, reset_{false}, marked_{false};
    double rate_ = 48000;
    pthread_t thread_;
    pthread_mutex_t lock_ = PTHREAD_MUTEX_INITIALIZER;
    Reading now_;
    static void *run(void *);
    void work();
    void spectrum(const float *l, const float *r, uint32_t end);
    std::vector<float> win_, re_, im_, cs_, sn_, sl_, sr_;
    std::vector<int> rev_;
  };
}
