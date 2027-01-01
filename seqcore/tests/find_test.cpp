// FIND SCALE: la registrazione vera, e melodie di cui si sa la risposta
#include <od/scale/Finder.h>
#include <od/sampler/Data.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static int checks = 0, fails = 0;
#define CHECK(x) do { checks++; if (!(x)) fails++, printf("FAILED line %d: %s\n", __LINE__, #x); } while (0)
static unsigned seed = 7;
static double rnd() { seed = seed * 1103515245u + 12345u; return ((seed >> 8) & 0xffff) / 65535.0 * 2 - 1; }
// voce finta: armoniche, un po' di vibrato e di imprecisione
static std::vector<float> sing(const std::vector<double> &cents, double tonic, double loose, int rounds, double rate = 48000)
{
  std::vector<float> v; double ph = 0;
  auto note = [&](double c, double sec) { const double off = loose * rnd(); const int n = (int)(sec * rate); for (int i = 0; i < n; i++) {
      const double t = i / rate, hz = tonic * pow(2, (c + off + 6 * sin(2 * M_PI * 5.5 * t)) / 1200); ph += 2 * M_PI * hz / rate;
      const double e = std::min(1.0, std::min(t / .02, (sec - t) / .03)); v.push_back((float)(e * (.3 * sin(ph) + .15 * sin(2 * ph) + .08 * sin(3 * ph)))); } for (int i = 0; i < rate * .03; i++) v.push_back(0); };
  for (int r = 0; r < rounds; r++) { note(0, .5); for (double c : cents) note(c, .3); note(1200, .3); for (size_t i = cents.size(); i-- > 0;) note(cents[i], .3); }
  note(0, 1); return v;
}
static std::vector<double> steps(const char *t) { std::vector<double> v; int n, k = 0; while (sscanf(t, "%d%n", &n, &k) == 1) v.push_back(n * 100), t += k; return v; }
static std::string name(const tune::Match &m) { return tune::builtin()[m.scale].name; }
int main(int argc, char **argv)
{
  if (argc > 1)
  {
    std::string e; auto d = smp::readAudio(argv[1], e); CHECK(d); if (!d) return 1;
    std::vector<float> m; for (int i = 0; i < d->frames; i++) m.push_back(d->sum(i));
    double last = -1; const tune::Found f = tune::findScale(m, d->rate, [&](double p) { CHECK(p >= last && p <= 1); last = p; return true; });
    const double want[] = {0, 231.23, 462.42, 497.99, 702.00, 933.15, 1163.47}; const char *r[] = {"1/1", "8/7", "64/49", "4/3", "3/2", "12/7", "96/49"};
    CHECK(f.error.empty() && f.degrees.size() == 7 && fabs(f.tonic - 370.3118) < .001 && f.key() == 66 && fabs(f.fine() - 1.5) < .5 && f.steady > .4);
    for (size_t i = 0; i < f.degrees.size() && i < 7; i++) CHECK(fabs(f.degrees[i].cents - want[i]) < .02 && f.degrees[i].ratio == r[i]);
    for (auto &m : tune::similar(f)) printf("al-Farabi close to %s?\n", name(m).c_str()); CHECK(tune::similar(f).empty());
    // si salva e si rilegge
    tune::Scale s; std::string why; CHECK(s.parse(f.scl("oud"), &why) && s.cents.size() == 7 && fabs(s.cents[1] - 462.42) < .006 && s.cents[6] == 1200); tune::Map k; CHECK(k.parse(f.kbm("oud"), &why) && k.middle == 66 && k.reference == 66 && fabs(k.hertz - 370.3118) < 1e-3);
    // un'altra tonica e ritorno
    tune::Found g = f; g.setTonic(4); CHECK(fabs(g.tonic - 370.3118 * pow(2, 702.0 / 1200)) < .02 && g.degrees[0].cents == 0 && g.degrees.size() == 7); for (size_t i = 1; i < 7; i++) CHECK(g.degrees[i].cents > g.degrees[i - 1].cents);
    g.degrees[2].on = false; CHECK(g.scale("x").cents.size() == 6);
  }
  struct { const char *steps, *want; double hz, loose; } t[] = {
    {"2 4 5 7 9 11", "MAJOR", 261.63, 6}, {"2 3 5 7 9 10", "DORIAN", 293.66, 6}, {"1 4 5 7 8 10", "PHRYGIAN DOMINANT", 220, 6}, {"2 3 5 7 8 11", "HARMONIC MINOR", 246.94, 8}, {"3 5 7 10", "MINOR PENTATONIC", 196, 8}, {"2 4 6 7 9 11", "LYDIAN", 185, 0}, {"3 5 6 7 10", "BLUES", 164.8, 5}};
  for (auto &q : t)
  {
    const tune::Found f = tune::findScale(sing(steps(q.steps), q.hz, q.loose, 3), 48000, nullptr); const auto m = tune::similar(f);
    printf("%-18s tonic %.1f (%.1f), %d notes:", q.want, f.tonic, q.hz, (int)f.degrees.size()); for (auto &x : m) printf("  %s -%d %.0f", name(x).c_str(), x.missing, x.worst); puts("");
    CHECK(fabs(1200 * log2(f.tonic / q.hz)) < 12 && !m.empty() && m[0].missing == 0); bool in = false; for (auto &x : m) in |= !x.missing && name(x) == q.want; CHECK(in);
  }
  { // poche note: piu' candidate, nessuna certa
    const tune::Found f = tune::findScale(sing(steps("2 5 7"), 220, 5, 4), 48000, nullptr); const auto m = tune::similar(f); CHECK(m.size() > 2 && m[0].missing > 0); }
  { // giusta intonazione: vince quella pura
    const tune::Found f = tune::findScale(sing({203.91, 386.31, 498.04, 701.96, 884.36, 1088.27}, 240, 0, 3), 48000, nullptr); const auto m = tune::similar(f); CHECK(!m.empty() && name(m[0]) == "JUST MAJOR"); }
  { // quarti di tono (rast): non e' una scala maggiore
    const tune::Found f = tune::findScale(sing({200, 350, 500, 700, 900, 1050}, 240, 5, 3), 48000, nullptr); for (auto &x : tune::similar(f)) printf("rast close to %s, %.0f\n", name(x).c_str(), x.worst); CHECK(tune::similar(f).empty() && f.degrees.size() == 7); }
  { // silenzio, rumore, niente, fermato
    CHECK(!tune::findScale(std::vector<float>(48000, 0), 48000, nullptr).error.empty()); CHECK(!tune::findScale({}, 48000, nullptr).error.empty()); std::vector<float> z(96000); for (float &x : z) x = (float)rnd() * .3f; CHECK(!tune::findScale(z, 48000, nullptr).error.empty());
    CHECK(tune::findScale(sing({200, 400}, 240, 0, 9), 48000, [](double) { return false; }).error == "STOPPED"); }
  printf("find: %d checks, %d failed\n", checks, fails); return fails != 0;
}
