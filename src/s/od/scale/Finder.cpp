#include <od/scale/Finder.h>
#include "../../libs/estraiscala/estrai_scala.hpp"

namespace tune
{
  int Found::key() const { return tonic > 0 ? scala::midiNearest(tonic) : 60; }
  double Found::fine() const { return tonic > 0 ? scala::hzToCents(tonic) - 100.0 * (key() - 69) : 0; }

  void Found::setTonic(int i)
  {
    if (i < 1 || i >= (int)degrees.size()) return;
    const double c = degrees[i].cents;
    tonic *= std::pow(2.0, c / 1200);
    for (Degree &d : degrees) d.cents = scala::pmod(d.cents - c, 1200), d.on = d.on || d.cents < 1e-6;
    std::sort(degrees.begin(), degrees.end(), [](const Degree &a, const Degree &b) { return a.cents < b.cents; });
    degrees[0].cents = 0, degrees[0].on = true;
    ratios();
  }
  void Found::ratios()
  {
    std::vector<double> c;
    std::vector<Degree *> to;
    for (Degree &d : degrees)
    {
      d.ratio = &d == &degrees[0] ? "1/1" : "";
      if (&d != &degrees[0] && d.on) c.push_back(d.cents), to.push_back(&d);
    }
    if (c.empty() || c.size() > 14) return;
    const auto p = scala::proposeRatios(c);
    for (size_t i = 0; i < p.size(); i++)
      if (p[i].choice >= 0) to[i]->ratio = p[i].options[p[i].choice].text();
  }
  Scale Found::scale(const std::string &name) const
  {
    Scale s;
    s.name = name, s.about = "Found in a recording";
    for (size_t i = 1; i < degrees.size(); i++) if (degrees[i].on) s.cents.push_back(degrees[i].cents);
    s.cents.push_back(1200);
    return s;
  }
  std::string Found::scl(const std::string &name) const
  {
    std::vector<std::string> v;
    for (size_t i = 1; i < degrees.size(); i++) if (degrees[i].on) v.push_back(scala::fixed(degrees[i].cents, 2));
    return scala::sclText(name, v, {"Found in a recording by Simurgh301", "The first note is " + scala::fixed(tonic, 3) + " Hz"});
  }
  std::string Found::kbm(const std::string &name) const { return scala::kbmText(name, key(), tonic); }

  Found findScale(const std::vector<float> &mono, double rate, const std::function<bool(double)> &progress)
  {
    Found f;
    bool stopped = false;
    const auto r = scala::analyze(mono, rate, {}, [&](double p) { const bool on = !progress || progress(p); stopped |= !on; return on; });
    if (stopped) { f.error = "STOPPED"; return f; }
    if (!r) { f.error = "NO STEADY NOTES HERE"; return f; }
    f.tonic = r->tonicHz;
    for (const auto &d : r->degrees)
    {
      Found::Degree x;
      x.cents = d.cents, x.seconds = d.seconds, x.count = d.count, x.spread = d.spread;
      f.degrees.push_back(x);
    }
    double held = 0;
    for (const auto &n : r->notes) held += n.length;
    f.steady = std::min(1.0, held * rate / std::max<double>(1, mono.size()));
    const auto d = scala::density(r->notes, -900);   // 440 Hz = La: da Do
    const double top = std::max(1e-9, *std::max_element(d.begin(), d.end()));
    for (double v : d) f.density.push_back((float)(v / top));
    f.ratios();
    return f;
  }

  std::vector<Match> similar(const Found &f)
  {
    std::vector<Match> out;
    std::vector<double> d;
    for (const Found::Degree &x : f.degrees) if (x.on) d.push_back(x.cents);
    if (d.size() < 4) return out;                    // con tre note somiglia a tutto
    const std::vector<Scale> &all = builtin();
    for (size_t i = 0; i < all.size(); i++)
    {
      const Scale &s = all[i];
      if (std::abs(s.cents.back() - 1200) > 0.01) continue;
      const int n = (int)s.cents.size();             // con la nota di partenza al posto dell'ottava
      if (n > 12 || (n > 8 && d.size() < 9)) continue;       // le accordature di dodici note contengono quasi ogni melodia
      if ((int)d.size() > n) continue;
      std::vector<double> off;
      std::vector<bool> used(n, false);
      bool twice = false;
      for (double c : d)
      {
        int best = 0;
        double dist = 1e9;
        for (int k = 0; k < n; k++)
        {
          const double e = scala::circDiff(c, k ? s.cents[k - 1] : 0);
          if (std::abs(e) < std::abs(dist)) dist = e, best = k;
        }
        twice |= used[best], used[best] = true;
        off.push_back(dist);
      }
      if (twice) continue;
      // La tonica misurata puo' essere lei quella un po' fuori: si guarda la scala intera
      const double lo = *std::min_element(off.begin(), off.end()), hi = *std::max_element(off.begin(), off.end());
      const double mid = std::min(10.0, std::max(-10.0, (lo + hi) / 2));
      Match m = {(int)i, n - (int)d.size(), 0, 0};
      for (double e : off) m.worst = std::max(m.worst, std::abs(e - mid)), m.rms += (e - mid) * (e - mid);
      m.rms = std::sqrt(m.rms / off.size());
      if (m.worst <= 25 && m.rms <= 15) out.push_back(m);
    }
    std::stable_sort(out.begin(), out.end(), [](const Match &a, const Match &b) { return a.missing != b.missing ? a.missing < b.missing : a.rms < b.rms; });
    return out;
  }
}
