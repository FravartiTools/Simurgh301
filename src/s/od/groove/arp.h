// Arpeggiatore di una traccia: impostazioni e ordine delle note. Chi suona e quando sta in Groove.
#pragma once
#include <algorithm>
#include <stdint.h>

namespace seq {

struct ArpSet {
  enum Mode { Up, Down, UpDown, PinkyUpDown, ThumbUpDown, AsPlayed, Random, Chord, NModes };
  enum { MaxOctaves = 4, NRates = 9, MaxNotes = 32, MaxSteps = MaxNotes * MaxOctaves };
  bool on = false, latch = false;
  uint8_t mode = Up, rate = 5, octaves = 1, gate = 60;       // gate in % del passo; 100 = le note si toccano, per LEGATO e SLIDE
  bool operator==(const ArpSet &o) const { return on == o.on && latch == o.latch && mode == o.mode && rate == o.rate && octaves == o.octaves && gate == o.gate; }
  int ticks() const { static const int r[NRates] = {1920, 960, 640, 480, 320, 240, 160, 120, 80}; return r[rate]; }
  static const char *rateName(int i) { static const char *n[NRates] = {"1/2", "1/4", "1/4 T", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/32 T"}; return n[i]; }
};

// Su e poi giu' su n gradini, senza ripetere gli estremi
inline int upDown(int step, int n) { if (n < 2) return 0; const int m = 2 * n - 2, k = step % m; return k < n ? k : m - k; }

// Le note del passo. played: le note tenute, nell'ordine in cui sono arrivate; shift: quanti tasti ha un'ottava (nelle scale non sono 12).
// Rende quante ne ha messe in out: 1, o tutto l'accordo con Chord. last = l'ultima scelta da Random, per non ripeterla.
inline int arpStep(const ArpSet &a, const int *played, int n, int shift, int step, uint32_t dice, int &last, int *out) {
  if (n < 1) return 0;
  n = std::min(n, (int)ArpSet::MaxNotes);
  int all[ArpSet::MaxSteps], N = 0;
  const int octaves = std::min(std::max((int)a.octaves, 1), (int)ArpSet::MaxOctaves);
  for (int o = 0; o < octaves; o++) for (int i = 0; i < n; i++) if (played[i] + o * shift <= 127) all[N++] = played[i] + o * shift;
  if (a.mode == ArpSet::AsPlayed) { out[0] = all[step % N]; return 1; }
  if (a.mode == ArpSet::Chord) {
    int k = 0;
    const int o = step % octaves;
    for (int i = 0; i < n; i++) if (played[i] + o * shift <= 127) out[k++] = played[i] + o * shift;
    if (!k) for (int i = 0; i < n; i++) out[k++] = played[i];
    return k;
  }
  std::sort(all, all + N);
  N = (int)(std::unique(all, all + N) - all);
  int k = 0;
  switch (a.mode) {
    case ArpSet::Up: k = step % N; break;
    case ArpSet::Down: k = N - 1 - step % N; break;
    case ArpSet::UpDown: k = upDown(step, N); break;
    // Il mignolo: ogni nota del giro e' seguita dalla piu' alta. Il pollice: ognuna e' preceduta dalla piu' bassa
    case ArpSet::PinkyUpDown: k = N < 2 || step & 1 ? N - 1 : upDown(step / 2, N - 1); break;
    case ArpSet::ThumbUpDown: k = N < 2 || !(step & 1) ? 0 : 1 + upDown(step / 2, N - 1); break;
    case ArpSet::Random: k = (int)(dice % (uint32_t)N); if (N > 1 && all[k] == last) k = (k + 1) % N; last = all[k]; break;
  }
  out[0] = all[k];
  return 1;
}

}  // namespace seq
