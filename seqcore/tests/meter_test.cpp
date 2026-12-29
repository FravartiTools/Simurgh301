// Prove dell'analisi: i segnali della norma EBU Tech 3341/3342, picco vero, correlazione, spettro
#include <od/mixer/Meter.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <unistd.h>
using namespace meter;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
static const double R = 48000;
struct Gen { Loudness l; double t = 0; void sine(double dBFS, double sec, double hz = 1000, double right = 1) { float a[480], b[480]; const double g = pow(10, dBFS / 20); for (int n = (int)(sec * 100); n; n--) { for (int i = 0; i < 480; i++, t++) a[i] = g * sin(2 * M_PI * hz * t / R), b[i] = a[i] * right; l.add(a, b, 480); } } };
#define NEAR(a, b, e) CHECK(fabs((a) - (b)) <= (e))
int main() {
  { Gen g; CHECK(g.l.integrated() == None); g.sine(-23, 20); NEAR(g.l.integrated(), -23, .1); NEAR(g.l.momentary(), -23, .1); NEAR(g.l.shortTerm(), -23, .1); NEAR(g.l.truePeak(), -23, .1); g.l.reset(); g.sine(-33, 20); NEAR(g.l.integrated(), -33, .1); }
  { Gen g; g.sine(-36, 10); g.sine(-23, 60); g.sine(-36, 10); NEAR(g.l.integrated(), -23, .1); }                                        // 3341, caso 3
  { Gen g; g.sine(-72, 10); g.sine(-36, 10); g.sine(-23, 60); g.sine(-36, 10); g.sine(-72, 10); NEAR(g.l.integrated(), -23, .1); }      // caso 4
  { Gen g; g.sine(-26, 20); g.sine(-20, 20.1); g.sine(-26, 20); NEAR(g.l.integrated(), -23, .1); }                                      // caso 5
  { Gen g; g.sine(-20, 20); g.sine(-30, 20); NEAR(g.l.range(), 10, 1); } { Gen g; g.sine(-20, 20); g.sine(-15, 20); NEAR(g.l.range(), 5, 1); } { Gen g; g.sine(-40, 20); g.sine(-20, 20); NEAR(g.l.range(), 20, 1); }   // 3342
  { Gen g; g.sine(-50, 20); g.sine(-35, 20); g.sine(-20, 20); g.sine(-35, 20); g.sine(-50, 20); NEAR(g.l.range(), 15, 1); }
  { Gen g; g.sine(-6, 5, 1000, 0); NEAR(g.l.integrated(), -6 - 3.01, .1); }                                                            // un lato solo
  { Loudness l; float a[480]; for (int n = 0; n < 200; n++) { for (int i = 0; i < 480; i++) a[i] = .5f * sin(2 * M_PI * 12000 * (n * 480 + i) / R + M_PI / 4); l.add(a, a, 480); } NEAR(l.samplePeak(), -9.03, .05); NEAR(l.truePeak(), -6.02, .4); }   // il picco cade fra due campioni
  { std::unique_ptr<Analyzer> m(new Analyzer); float a[128], b[128]; m->push(a, b, 128, false); m->start(R); CHECK(m->on()); static Reading r; double t = 0; auto go = [&](double sec, double hz, double g, double right, bool played) { for (int n = (int)(sec * 375); n; n--) { for (int i = 0; i < 128; i++, t++) a[i] = g * sin(2 * M_PI * hz * t / R), b[i] = right * a[i]; m->push(a, b, 128, played); played = false; if (n % 100 == 0) usleep(25000); } usleep(120000); m->read(r); };
    go(4, 1000, .5, 1, false); NEAR(r.i, -6.02, .15); NEAR(r.corr, 1, .001); NEAR(r.balance, 0, .01); int best = 0; for (int i = 0; i < Reading::Cols; i++) if (r.spec[i] > r.spec[best]) best = i; NEAR(20 * pow(1000, (best + .5) / Reading::Cols), 1000, 40); NEAR(r.spec[best], -6.02, 1.5); CHECK(r.spec[20] < -90 && r.spec[200] < -90); NEAR(r.past, 8, 1); CHECK(fabsf(r.x[9]) < 1e-3f);
    go(4, 60, .25, -1, true); NEAR(r.corr, -1, .001); NEAR(r.seconds, 4, .1); best = 0; for (int i = 0; i < Reading::Cols; i++) if (r.spec[i] > r.spec[best]) best = i; NEAR(20 * pow(1000, (best + .5) / Reading::Cols), 60, 4); CHECK(fabsf(r.y[9]) < 1e-3f);
    go(3, 500, .25, 0, true); NEAR(r.corr, 0, .01); NEAR(r.balance, -24, .01); m->onPlay = false; go(1, 500, .25, 0, true); NEAR(r.seconds, 4, .1); m->reset(); usleep(60000); go(1, 500, .25, 0, false); NEAR(r.seconds, 1, .1); m->point = 3; usleep(60000); go(1, 500, .25, 0, false); NEAR(r.seconds, 1, .1);
    m->onPlay = true; go(700, 500, .25, 1, true); CHECK(r.every == 2 && r.past > 300 && r.past < 380); NEAR(r.line[100], r.s, .05); }
  printf("meter: %d checks, %d failed\n", checks, fails); return fails != 0;
}
