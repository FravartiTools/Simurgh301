#include <od/mixer/Mixer.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
using namespace mix;
static int total, failed;
#define CHECK(x) do { total++; if (!(x)) { failed++; printf("riga %d: %s\n", __LINE__, #x); } } while (0)
static float er[128 * 4], inL[128], inR[128], click[128];
static bool eq(float a, float b, float t = 1e-4f) { return fabsf(a - b) < t; }
static void go(Mixer &m, int k = 240) { for (; k; k--) m.process(er, inL, inR, click, 128); }
static float o(Mixer &m, int c) { return m.out(c)[100]; }
int main() {
  for (int i = 0; i < 128; i++) { er[i * 4] = .1f; er[i * 4 + 1] = .2f; er[i * 4 + 2] = .4f; er[i * 4 + 3] = .8f; inL[i] = .3f; inR[i] = .5f; }
  static Mixer m; go(m);
  CHECK(eq(o(m, 0), .25f) && eq(o(m, 1), .5f)); for (int c = 2; c < 6; c++) CHECK(o(m, c) == 0);          // come prima: (1+3)/2 e (2+4)/2
  m.strip[4].mute = false; go(m); CHECK(eq(o(m, 0), .55f) && eq(o(m, 1), 1.f)); m.strip[4].mute = true;
  m.strip[2].output = Out34; m.strip[3].output = Out56; go(m); CHECK(eq(o(m, 0), .05f) && eq(o(m, 1), .1f) && eq(o(m, 2), .2f) && o(m, 3) == 0 && o(m, 4) == 0 && eq(o(m, 5), .4f));
  m.strip[0].pan = 0; go(m); CHECK(eq(o(m, 0), .05f * .70711f) && eq(o(m, 1), .1f + .05f * .70711f)); m.strip[0].pan = -1;
  m.strip[1].solo = true; go(m); CHECK(o(m, 0) == 0 && eq(o(m, 1), .1f) && o(m, 2) == 0); m.strip[1].solo = false;
  // submix, mandata pre/post, verso l'esterno, ritorno
  m.strip[0].output = ToSub2; m.strip[FirstSub + 1].output = Out56; m.strip[FirstSub + 1].level = 1; go(m); CHECK(o(m, 0) == 0 && eq(o(m, 4), .05f * 1.99526f) && eq(m.subBus(1, 0)[5], .05f));
  m.strip[1].send[2] = Mixer::Unity; go(m); CHECK(eq(m.sendBus(2, 1)[9], .1f) && m.sendBus(2, 0)[9] == 0); m.strip[1].level = 0; go(m); CHECK(m.sendBus(2, 1)[9] == 0); m.strip[1].pre[2] = true; go(m); CHECK(eq(m.sendBus(2, 1)[9], .1f)); m.strip[FirstReturn + 2].output = Out34; go(m); CHECK(eq(o(m, 3), .1f) && eq(o(m, 2), .2f) && o(m, 1) == 0);
  m.strip[FirstReturn + 2].level = 0; go(m); CHECK(o(m, 3) == 0 && eq(m.sendBus(2, 1)[9], .1f)); m.strip[FirstReturn + 2].level = Mixer::Unity; m.strip[FirstReturn + 2].mute = true; go(m); CHECK(o(m, 3) == 0 && eq(m.sendBus(2, 1)[9], .1f)); m.strip[FirstReturn + 2].mute = false;
  m.strip[1].mute = true; go(m); CHECK(m.sendBus(2, 1)[9] == 0);
  m.strip[4].mute = false; m.strip[4].output = NoOutput; m.strip[4].send[0] = Mixer::Unity; m.strip[FirstReturn].input = Er1; m.strip[FirstReturn].pan = .5f; go(m); CHECK(eq(o(m, 0), .15f) && eq(o(m, 1), .5f));   // solo la sua mandata, qualunque cosa ci sia in input
  m.strip[4].send[1] = Mixer::Unity; m.strip[FirstReturn + 1].output = ToSub2; go(m); CHECK(eq(m.subBus(1, 1)[5], .5f)); m.strip[4].send[1] = 0; go(m);
  m.strip[Master].output = Out34; go(m); CHECK(o(m, 0) == 0 && eq(o(m, 2), .15f + .2f));
  // file
  CHECK(m.save("/tmp/mx.txt")); static Mixer q; CHECK(q.load("/tmp/mx.txt") && q.strip[1].send[2] == Mixer::Unity && q.strip[1].pre[2] && !q.strip[1].pre[1] && !q.strip[0].pre[2] && q.strip[FirstReturn + 2].output == Out34 && q.strip[FirstReturn].input == NoInput && q.strip[Master].output == Out34 && eq(q.strip[FirstReturn].pan, .5f)); go(q); go(m); for (int c = 0; c < 6; c++) CHECK(eq(o(q, c), o(m, c)));
  CHECK(!q.load("/tmp/nonesiste")); FILE *f = fopen("/tmp/mx.txt", "w"); fputs("MIXER 1\nstrip 0 99 -4 nan 7 1 1 9 9 9 9\nstrip 24 0 1 .5 0 0 0 0 0 0 0\nend\n", f); fclose(f); CHECK(q.load("/tmp/mx.txt") && q.strip[0].input == NoInput && q.strip[0].output == ToMaster && q.strip[Master].output == Out12 && q.strip[0].level == 0 && q.strip[0].pan == 1);
  { static Mixer z; FILE *f = fopen("/tmp/mx.txt", "w"); fputs("MIXER 1\nstrip 3 4 1 .8 0 0 0 .5 0 0 0\nstrip 16 7 1 .8 0 0 0 0 0 0 0\nbus 0 1 7\nend\n", f); fclose(f); CHECK(z.load("/tmp/mx.txt") && z.strip[3].pre[0] && !z.strip[3].pre[1] && z.strip[FirstReturn].output == Out34 && z.strip[FirstReturn].input == NoInput); }   // file della versione 9
  { static Mixer z; static float u[128]; for (float &x : u) x = .5f; const float *dr[72][2] = {{0}}; static float zero[512]; z.process(zero, zero, zero, zero, 128, dr); dr[6][0] = dr[6][1] = u; z.strip[6].send[1] = Mixer::Unity; z.process(zero, zero, zero, zero, 128, dr); CHECK(eq(z.sendBus(1, 0)[0], .25f) && eq(z.out(0)[0], .5f) && eq(z.out(1)[127], .5f)); // attacco intero dal primo campione: canale + ritorno
    z.strip[6].mute = true; z.process(zero, zero, zero, zero, 128, dr); z.process(zero, zero, zero, zero, 128, dr); CHECK(z.out(0)[9] == 0); dr[6][0] = dr[6][1] = 0; dr[64][0] = dr[65][1] = dr[70][0] = u; dr[64][1] = dr[65][0] = dr[70][1] = zero; z.process(zero, zero, zero, zero, 128, dr); CHECK(eq(z.out(0)[50], .25f) && eq(z.subBus(0, 1)[50], .25f) && eq(z.out(2)[50], .25f)); }
  // 64 canali: i numeri nei file di prima restano validi
  { static Mixer a, b; a.strip[3].level = .3f; a.strip[16].level = .4f; a.strip[63].level = .5f; a.strip[63].pre[2] = true; a.strip[FirstReturn + 1].level = .6f; a.strip[Master].level = .7f; CHECK(a.save("/tmp/mx64.txt") && b.load("/tmp/mx64.txt")); CHECK(eq(b.strip[3].level, .3f) && eq(b.strip[16].level, .4f) && eq(b.strip[63].level, .5f) && b.strip[63].pre[2] && eq(b.strip[FirstReturn + 1].level, .6f) && eq(b.strip[Master].level, .7f));
    FILE *f = fopen("/tmp/mx64.txt", "w"); fputs("MIXER 1\nstrip 17 0 1 .2 0 0 0 0 0 0 0\nstrip 24 0 7 .25 0 0 0 0 0 0 0\nend\n", f); fclose(f); static Mixer c; CHECK(c.load("/tmp/mx64.txt") && eq(c.strip[FirstReturn + 1].level, .2f) && eq(c.strip[Master].level, .25f) && c.strip[Master].output == Out34 && eq(c.strip[17].level, Mixer::Unity)); }
  CHECK(!Mixer::allowed(FirstSub, ToSub3) && !Mixer::allowed(Master, ToMaster) && Mixer::allowed(FirstReturn, ToSub1)); CHECK(eq(Mixer::gain(Mixer::Unity), 1) && Mixer::gain(0) == 0);
  { static Mixer z; go(z); float last = o(z, 1); z.strip[1].mute = true; z.process(er, inL, inR, click, 128); float top = 0; for (int i = 1; i < 128; i++) top = fmaxf(top, fabsf(z.out(1)[i] - z.out(1)[i - 1])); CHECK(top < .002f && fabsf(z.out(1)[0] - last) < .002f); }   // muto senza scatto
  { static Mixer z; static volatile bool run = true; pthread_t t; pthread_create(&t, 0, [](void *) -> void * { unsigned s = 1; for (int i = 0; i < 300000; i++) { Strip &x = z.strip[rand_r(&s) % Strips]; x.level = (rand_r(&s) % 100) / 99.f; x.pan = (rand_r(&s) % 21 - 10) / 10.f; int k = &x - z.strip, u = rand_r(&s) % NOutputs; if (Mixer::allowed(k, u)) x.output = u; if (k < Channels) x.input = rand_r(&s) % NInputs; x.send[i & 3] = (rand_r(&s) % 100) / 99.f; x.pre[i & 3] = i & 8; x.mute = i & 1; if (i % 20000 == 0) { z.save("/tmp/mz.txt"); z.load("/tmp/mz.txt"); } } run = false; return 0; }, 0);
    bool fine = true; while (run) { z.process(er, inL, inR, click, 128); for (int c = 0; c < 6; c++) fine &= std::isfinite(o(z, c)) && fabsf(o(z, c)) < 200; } pthread_join(t, 0); CHECK(fine); }
  { static Mixer z; static float k[128]; for (float &x : k) x = .2f; z.strip[Master].level = .6f; z.strip[Master].output = Out34; for (int i = 0; i < 2; i++) z.process(er, inL, inR, k, 128); z.printing = true; for (int i = 0; i < 2; i++) z.process(er, inL, inR, k, 128); bool same = true; for (int c = 0; c < 2; c++) for (int i = 0; i < 128; i++) same &= eq(z.print(c)[i], z.out(2 + c)[i] - .1f) && z.print(c)[i] > .01f; CHECK(same); z.strip[Master].output = Out12; z.strip[Master].mute = true; for (int i = 0; i < 2; i++) z.process(er, inL, inR, k, 128); CHECK(z.print(0)[60] == 0); }   // esportazione: master dopo il fader, senza metronomo
  // Il volume che salta non fa click: basso a 60 Hz, il fader va di colpo altrove; nessuna piega brusca, e in 50 ms si arriva
  for (int what = 0; what < 3; what++) { static Mixer z; static float u[128], none[512]; const float *dr[72][2] = {{0}}; dr[6][0] = dr[6][1] = u; Strip &x = z.strip[what == 1 ? (int)Master : 6]; x.level = .8f; x.pan = 0; long t = 0; float q[3] = {0}, bend = 0, still = 0;
    for (int b = 0; b < 200; b++) { if (b == 100) { if (what == 2) x.pan = -1; else x.level = .4f; } for (float &v : u) v = .5f * sinf(6.2831853f * 60 * t++ / 48000); z.process(none, none, none, none, 128, dr);
      for (int i = 0; i < 128; i++) { q[0] = q[1], q[1] = q[2], q[2] = z.out(1)[i]; if (b > 1) (b < 100 ? still : bend) = fmaxf(b < 100 ? still : bend, fabsf(q[2] - 2 * q[1] + q[0])); } }
    CHECK(still > 0 && bend < still * 8 + 2e-6f); CHECK(eq(z.strip[6].peakR.exchange(0) >= 0, 1)); }
  printf("mixer: %d checks, %d failed\n", total, failed); return failed != 0; }
