#include <od/midi/Cv.h>
#include <algorithm>
#include <math.h>

namespace cv
{
  int fromVolts(double v) { return (int)lround(std::min(std::max(v, 0.0), 5.0) / 5 * Full); }
  double toVolts(int code) { return code * 5.0 / Full; }
  int message(int out, int code, uint8_t *b)
  {
    const uint8_t m[6] = {0xBF, (uint8_t)(out * 2), (uint8_t)(code >> 7 & 127), 0xBF, (uint8_t)(out * 2 + 1), (uint8_t)(code & 127)};
    std::copy(m, m + 6, b);
    return 6;
  }

  Box &Box::get() { static Box b; return b; }
  Box::Box() { for (int i = 0; i < Outs; i++) hold[i] = 0, now[i] = 0, last[i] = 0; }
  void Box::start(int t) { running = t, turn++; clearMeasure(); }
  void Box::zero() { running = Hold; for (auto &h : hold) h = 0; }
  void Box::clearMeasure() { ticks = 0, sent = 0, skipped = 0, waitingMost = 0; }

  int Box::step(double t, int waiting, uint8_t *b, const int *base)
  {
    const bool on = open;
    if (on && !was) for (int &l : last) l = -1;      // appena aperta si dice tutto da capo
    was = on;
    if (seen != turn) seen = turn, t0 = t;
    t -= t0;
    int out[Outs];
    for (int i = 0; i < Outs; i++) out[i] = on ? hold[i].load() : base ? base[i] : 0;
    auto tune = [&](int o, double v) { return tuned ? tuned(o, v) : fromVolts(v); };
    const int p = pitch, g = gate, k = running;
    if (on && k == Find)
    {
      // Uscita 1 un impulso, uscita 2 due... poi una pausa
      for (int &o : out) o = 0;
      double at = 0, total = 0;
      for (int i = 0; i < Outs; i++) total += (i + 1) * 0.2 + 0.8;
      at = fmod(t, total);
      for (int i = 0; i < Outs; i++)
      {
        const double mine = (i + 1) * 0.2;
        if (at >= 0 && at < mine) out[i] = fmod(at, 0.2) < 0.1 ? Full : 0;
        at -= mine + 0.8;
      }
    }
    if (on && (k == Octaves || k == Semis))
    {
      const double each = k == Octaves ? 1.0 : 0.4;
      const int n = (int)floor(t / each), semis = k == Octaves ? n % 6 * 12 : n % 25;
      out[p] = tune(p, semis / 12.0);
      if (g != p) out[g] = t - n * each < each * 0.7 ? Full : 0;
    }
    if (on && k == Glide)
    {
      out[p] = tune(p, fmod(t, 10) / 2);
      if (g != p) out[g] = Full;
    }
    if (on && k == Lfo) out[p] = fromVolts(2.5 - 2.5 * cos(2 * M_PI * t));
    if (on && k == LfoAll) for (int i = 0; i < Outs; i++) out[i] = fromVolts(2.5 - 2.5 * cos(2 * M_PI * (t + i / 8.0)));

    ticks++;
    waitingNow = waiting;
    if (waiting > waitingMost) waitingMost = waiting;
    int n = 0;
    bool late = false;
    for (int i = 0; i < Outs; i++)
    {
      now[i] = out[i];
      if (out[i] == last[i]) continue;
      if (waiting > Room) { late = true; continue; }
      n += message(i, out[i], b + n);
      last[i] = out[i];
    }
    if (late) skipped++;
    sent += n / 6;
    busy = late;
    return n;
  }
}
