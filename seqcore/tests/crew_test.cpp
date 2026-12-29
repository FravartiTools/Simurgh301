// Il mixer con uno o piu' core: lo stesso suono, bit per bit. Con -DOLD si compila con la versione di prima, per confrontare le impronte
#include <od/mixer/Mixer.h>
#ifndef OLD
#include <od/mixer/Crew.h>
#endif
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vector>
using namespace mix;
static uint32_t seed; static uint32_t rnd() { seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5; return seed; }
static float unit() { return (rnd() & 0xFFFF) / 65536.0f; }
static uint64_t mixUp(uint64_t h, const void *p, size_t n) { const uint8_t *b = (const uint8_t *)p; for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull; return h; }
static void shake(Mixer &m, bool all) {
  for (int i = 0; i < Strips; i++) {
    if (!all && rnd() % 12) continue;
    const bool use = i >= Channels || i < 6 || rnd() % 4 == 0; Strip &s = m.strip[i];
    if (i < Channels) s.input = use ? (int)(rnd() % NInputs) : (int)NoInput;
    int o = rnd() % NOutputs; s.output = Mixer::allowed(i, o) ? o : i == Master ? (int)Out12 : (int)ToMaster; s.level = unit(); s.pan = unit() * 2 - 1; s.mute = rnd() % 9 == 0; s.solo = rnd() % 60 == 0;
    for (int k = 0; k < Sends; k++) s.send[k] = rnd() % 3 ? 0 : unit(), s.pre[k] = rnd() & 1;
    if (use) for (int k = 0; k < fx::Slots; k++) { if (rnd() % 2) { m.rack[i].slot[k].v[rnd() % 6] = unit(); continue; } const int t = rnd() % 3 ? 0 : rnd() % fx::NTypes; m.rack[i].put(k, t); if (t) for (int p = 0; p < fx::info(t).params; p++) if (rnd() % 3 == 0) m.rack[i].slot[k].v[p] = unit(); m.rack[i].slot[k].on = rnd() % 8 != 0; }
  } }
static uint64_t play(int s, int blocks, int slow) {
  seed = 7919 * s + 13; Mixer *m = new Mixer; m->reset(); shake(*m, true); uint64_t h = 14695981039346656037ull;
  static float er[512], l[128], r[128], click[128], drum[72][2][128]; const float *d[72][2]; int64_t t = 0;
  fx::Rack::bpm = 120; 
  for (int b = 0; b < blocks; b++, t += 128) {
    if (b % 25 == 24) shake(*m, false); m->tap = (int)(rnd() % (Strips + 1)) - 1; m->looking = (int)(rnd() % (Strips + 1)) - 1; m->printing = rnd() & 1; fx::Rack::beat = b * .0053;
    for (int i = 0; i < 128; i++) { const float q = b % 90 > 70 ? 0 : 1; for (int c = 0; c < 4; c++) er[i * 4 + c] = q * .6f * (float)sin((t + i) * (.01 + .004 * c)); l[i] = q * .3f * (float)sin((t + i) * .05), r[i] = q * .3f * (unit() - .5f), click[i] = i < 4 && b % 8 == 0; }
    for (int k = 0; k < 72; k++) { const bool on = (k * 7 + b / 40) % 5 == 0; for (int c = 0; c < 2; c++) { for (int i = 0; on && i < 128; i++) drum[k][c][i] = .5f * (float)sin((t + i) * (.003 * (k + 1) + .001 * c)); d[k][c] = on ? drum[k][c] : 0; } }
#ifdef OLD
    m->process(er, l, r, click, 128, d);
#else
    // come nel programma: gli altri cominciano mentre l'ER-301 suona
    struct Job { Mixer *m; const float *l, *r; const float *(*d)[2]; std::atomic<bool> taken{false}, ready{false}; static void go(void *p) { Job &j = *(Job *)p; if (!j.taken.exchange(true)) j.m->begin(j.l, j.r, 128, j.d), j.ready = true; else for (int k = 0; !j.ready;) crew::rest(k); j.m->serve(); } } j; j.m = m, j.l = l, j.r = r, j.d = d;
    crew::call(Job::go, &j); const int pause = rnd() % 20000; if (slow) for (volatile int w = 0; w < pause % slow; w++) {}
    if (!j.taken.exchange(true)) m->begin(l, r, 128, d), j.ready = true; else for (int k = 0; !j.ready;) crew::rest(k);
    m->end(er, click);
#endif
#ifdef OLD
    rnd();
#endif
    for (int c = 0; c < Outs; c++) h = mixUp(h, m->out(c), 512); for (int c = 0; c < 2; c++) { for (int k = 0; k < 4; k++) h = mixUp(h, m->sendBus(k, c), 512), h = mixUp(h, m->subBus(k, c), 512); if (m->tap >= 0) h = mixUp(h, m->tapBus(c), 512); if (m->looking >= 0) h = mixUp(h, m->look(c), 512); if (m->printing) h = mixUp(h, m->print(c), 512); }
    for (int i = 0; i < Strips; i++) m->rack[i].sweep();
  }
  delete m; return h;
}
int main(int argc, char **argv) {
  const int games = argc > 1 ? atoi(argv[1]) : 40, blocks = 200; int fails = 0;
#ifdef OLD
  for (int g = 0; g < games; g++) printf("%016llx\n", (unsigned long long)play(g, blocks, 0));
#else
  std::vector<uint64_t> one; crew::cores = 1; for (int g = 0; g < games; g++) one.push_back(play(g, blocks, 0)); if (argc > 2) { for (uint64_t h : one) printf("%016llx\n", (unsigned long long)h); return 0; }
  const int n = crew::hire(); crew::cores = 3; for (int g = 0; g < games; g++) if (play(g, blocks, g % 3 ? 20000 : 0) != one[g]) { fails++; printf("  FAILED: game %d differs\n", g); }
  crew::Log l = crew::log(); printf("  helpers %d, entered %d of %d\n", n, l.calls * n - l.missed, l.calls * n);
  // si passa da uno a piu' core mentre suona
  for (int g = 0; g < 5; g++) { crew::cores = g & 1 ? 1 : 3; if (play(g, blocks, 1000) != one[g]) fails++, printf("  FAILED: switching, game %d\n", g); }
  printf("crew: %d checks, %d failed\n", games + 5, fails); return fails != 0;
#endif
}
