// La scala di una melodia registrata, e le scale di fabbrica che le somigliano.
// Il motore e' libs/estraiscala/estrai_scala.hpp ("Estrai Scala" di Giona Vinti), usato com'e'. Lavora per secondi: mai nel thread audio.
#pragma once
#include <functional>
#include <od/scale/Scale.h>
#include <string>
#include <vector>

namespace tune
{
  struct Found
  {
    struct Degree
    {
      double cents = 0, seconds = 0, spread = 0;     // dalla tonica; quanto e' durato; quanto oscilla chi suona
      int count = 0;
      bool on = true;
      std::string ratio;                             // proposta, vuota se nessun rapporto e' abbastanza vicino
      int sure() const { return count >= 6 && spread <= 12 ? 2 : count >= 3 && spread <= 20 ? 1 : 0; }
    };
    double tonic = 0, steady = 0;                    // Hz; parte del tempo con una nota tenuta, 0..1
    std::vector<Degree> degrees;                     // il primo e' la tonica
    std::vector<float> density;                      // 1200 valori 0..1, da Do: quanto si e' suonato ogni cent
    std::string error;
    int key() const;                                 // il tasto MIDI piu' vicino alla tonica
    double fine() const;                             // e quanti cent ne dista
    void setTonic(int i);
    void ratios();
    Scale scale(const std::string &name) const;      // solo i gradi accesi
    std::string scl(const std::string &name) const, kbm(const std::string &name) const;
  };
  // false da progress (0..1) = basta
  Found findScale(const std::vector<float> &mono, double rate, const std::function<bool(double)> &progress);

  struct Match { int scale, missing; double worst, rms; };   // in builtin(); note della scala che nella melodia non ci sono; cent
  // Dalla piu' vicina. missing = 0: le stesse note. Altrimenti la melodia ne usa solo una parte, e le candidate sono di solito piu' d'una
  std::vector<Match> similar(const Found &f);
}
