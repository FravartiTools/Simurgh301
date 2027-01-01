// Un sample in memoria (float, 1 o 2 canali) e i file audio da cui si legge o in cui si scrive.
// Una volta costruito non cambia piu': ogni modifica ne crea un altro.
#pragma once
#include <memory>
#include <stdint.h>
#include <string>
#include <vector>

namespace smp
{
  struct Data
  {
    enum { Pad = 4, Bin = 64 };                    // fotogrammi vuoti ai bordi; fotogrammi per ogni coppia min/max
    int channels = 1, rate = 48000, frames = 0;
    std::vector<float> raw, peaks;
    int root = -1, loopFrom = -1, loopTo = -1, loopKind = 0;   // cio' che il file dice di se': nota, giro (1 avanti, 2 avanti e indietro)
    Data(int ch, int sr, int n) : channels(ch), rate(sr), frames(n), raw((size_t)(n + 2 * Pad) * ch, 0.0f) {}
    float *at(int frame) { return &raw[(size_t)(frame + Pad) * channels]; }
    const float *at(int frame) const { return &raw[(size_t)(frame + Pad) * channels]; }
    float sum(int frame) const { const float *p = at(frame); return channels > 1 ? 0.5f * (p[0] + p[1]) : p[0]; }
    size_t bytes() const { return raw.size() * sizeof(float); }
    void measure();                                // riempie peaks
    void range(int from, int to, float &lo, float &hi) const;
  };
  typedef std::shared_ptr<const Data> DataRef;

  // Un file letto a pezzi, per quelli troppo lunghi per la memoria. Con piu' di due canali si prendono i primi due
  struct AudioFile
  {
    int channels = 0, rate = 0;                    // 1 o 2
    int64_t frames = 0;
    int root = -1, loopKind = 0, loop[2] = {-1, -1};
    AudioFile() {}
    ~AudioFile();
    bool open(const std::string &path, std::string &error);
    bool skip(int64_t n);                          // avanti di n fotogrammi, senza leggerli
    int read(float *out, int n);                   // fotogrammi letti, intrecciati; 0 = finito o disco che non risponde
  private:
    AudioFile(const AudioFile &);
    void *f_ = 0; int width_ = 0, all_ = 0; bool real_ = false, little_ = true, wav_ = true; int64_t at_ = 0;
    std::vector<uint8_t> buf_;
  };
  std::shared_ptr<Data> readAudio(const std::string &path, std::string &error);   // WAV e AIFF
  // Un tratto di un file, come lo suona una traccia AUDIO: livello e dissolvenze (in fotogrammi) compresi
  std::shared_ptr<Data> readPart(const std::string &path, int64_t from, int64_t to, int in, int out, float gain, std::string &error);
  bool writeWav(const std::string &path, const Data &d);                          // 24 bit, mai a meta'
  bool isAudio(const std::string &name);
}
