#include <od/sampler/Home.h>
#include <stdlib.h>
#include <od/sampler/Recorder.h>
#include <od/mixer/Mixer.h>
#include <atomic>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
using namespace smp;
static int total, failed;
#define CHECK(x) do { total++; if (!(x)) { failed++; printf("riga %d: %s\n", __LINE__, #x); } } while (0)
static Recorder r; static int64_t t; static int barEvery = 0; static float amp = .5f;
static void run(int blocks) { float a[128], b[128], c[128]; for (; blocks; blocks--) { for (int i = 0; i < 128; i++, t++) { a[i] = amp * (1 + t % 1000) / 1000; b[i] = -a[i]; c[i] = barEvery && t % barEvery < 240; } r.process(a, b, c, 128); } }
int main() {
  // subito, a mano
  CHECK(r.arm(Recorder::Now, 0, 0, false, 48000, 60)); run(1000); CHECK(r.state() == Recorder::Recording && r.frames() == 128000); r.stop(); run(1); CHECK(r.state() == Recorder::Done && !r.arm(0, 0, 0, false, 48000, 60)); auto d = r.take(); CHECK(d && d->frames == 128000 && d->channels == 2 && r.state() == Recorder::Idle); bool ok = true; for (int i = 0; i < 128000; i++) ok &= fabsf(d->at(i)[0] - .5f * (1 + i % 1000) / 1000) < 1e-6 && d->at(i)[1] == -d->at(i)[0]; CHECK(ok);
  // battute: inizio e fine esatti al campione
  barEvery = 96000; t = 5000; CHECK(r.arm(Recorder::OnBar, 0, 2, true, 48000, 60)); run(500); CHECK(r.state() == Recorder::Waiting); for (int i = 0; i < 40; i++) { run(50); r.service(); } CHECK(r.state() == Recorder::Done); d = r.take(); CHECK(d->frames == 192000 && d->channels == 1);
  // armato mentre l'impulso e' alto: aspetta la battuta dopo
  t = 96000 * 3 + 100; r.arm(Recorder::OnBar, 0, 1, false, 48000, 60); run(3); CHECK(r.state() == Recorder::Waiting); r.stop(); run(1); CHECK(r.state() == Recorder::Idle && !r.take()); barEvery = 0;
  // soglia, con un decimo di secondo prima
  amp = .01f; t = 0; r.arm(Recorder::OnLevel, .2f, 0, false, 48000, 60); run(100); CHECK(r.state() == Recorder::Waiting); amp = 1; run(100); r.stop(); run(1); d = r.take(); CHECK(d && d->frames > 4800 && fabsf(d->at(4799)[0]) < .2f && fabsf(d->at(4800)[0]) >= .2f);
  // guadagno solo sugli ingressi; limite di tempo; mono da una sorgente mono
  amp = .5f; r.gain = 2; r.peakL = 0; r.arm(0, 0, 0, false, 48000, 1); run(400); CHECK(r.state() == Recorder::Done && r.cut()); d = r.take(); CHECK(d->frames == 48000 && fabsf(r.peakL - 1) < .01); r.source = Recorder::Channel1; r.peakL = 0; r.arm(0, 0, 0, false, 48000, 1); run(10); CHECK(fabsf(r.peakL - .5f) < .01); r.stop(); run(1); r.take(); r.gain = 1; r.source = Recorder::Er2; r.arm(0, 0, 0, false, 48000, 9); run(10); r.stop(); run(1); CHECK(r.take()->channels == 1); r.source = 0;
  // se lo schermo resta fermo, la registrazione si chiude senza perdere cio' che c'e'
  r.arm(0, 0, 0, false, 48000, 100); run(4000); CHECK(r.state() == Recorder::Done && r.cut()); d = r.take(); CHECK(d->frames == 48000 * 8);
  r.arm(0, 0, 0, false, 48000, 100, 77777); run(300); r.service(); run(400); CHECK(r.state() == Recorder::Done && !r.cut() && r.take()->frames == 77777);
  // file con picchi oltre lo zero
  { Data x(2, 48000, 1001); x.at(5)[1] = 1.7f; x.at(6)[0] = -1.2f; std::string e; CHECK(writeWav("/tmp/fl.wav", x)); auto y = readAudio("/tmp/fl.wav", e); CHECK(y && y->frames == 1001 && y->at(5)[1] == 1.7f && y->at(6)[0] == -1.2f); }
  // punto del mixer: dopo il fader, e somma del campionatore
  { static mix::Mixer m; static float er[512], z[128], u[128]; for (float &v : er) v = .4f; for (float &v : u) v = .3f; m.tap = 1; m.strip[1].level = mix::Mixer::Unity; m.process(er, z, z, z, 128); m.process(er, z, z, z, 128); CHECK(fabsf(m.tapBus(1)[60] - .2f) < 1e-5 && m.tapBus(0)[60] == 0); m.strip[1].mute = true; m.process(er, z, z, z, 128); m.process(er, z, z, z, 128); CHECK(m.tapBus(1)[60] == 0); m.tap = mix::Master; m.process(er, z, z, z, 128); CHECK(fabsf(m.tapBus(0)[60] - m.out(0)[60]) < 1e-6 && m.out(0)[60] > .1f); m.strip[1].mute = false; m.strip[1].send[2] = mix::Mixer::Unity; m.tap = mix::FirstReturn + 2; for (int i = 0; i < 60; i++) m.process(er, z, z, z, 128); m.process(er, z, z, z, 128); CHECK(fabsf(m.tapBus(1)[60] - .2f) < 1e-5); }
  { static mix::Mixer m; static float er[512], z[128], u[128]; for (float &v : u) v = .3f; m.process(er, z, z, z, 128); m.listen(u, u, 2); m.process(er, u, u, z, 128); CHECK(m.out(0)[0] < .02f && m.out(0)[127] > .55f); m.listen(u, u, 2); m.process(er, u, u, z, 128); CHECK(fabsf(m.out(1)[60] - .6f) < 1e-5); m.listen(u, u, 0); m.process(er, u, u, z, 128); m.listen(u, u, 0); m.process(er, u, u, z, 128); CHECK(m.out(0)[60] == 0); }   // ascolto diretto, senza scatti
  // due thread
  { static std::atomic<bool> go(true); pthread_t th; pthread_create(&th, 0, [](void *) -> void * { while (go) { run(1); usleep(50); } return 0; }, 0); for (int i = 0; i < 40; i++) { r.arm(i % 2 ? 0 : 1, .1f, 0, i & 2, 48000, 100); for (int k = 0; k < 20; k++) { r.service(); float lo, hi; r.shape(k, 20, 48000, lo, hi); usleep(100); } r.stop(); while (r.state() == Recorder::Waiting || r.state() == Recorder::Recording) usleep(50); r.take(); } go = false; pthread_join(th, 0); CHECK(r.state() == Recorder::Idle); }
  { // la cartella dell'app ha cambiato nome: cio' che stava in home/front si ritrova
    if (system("rm -rf /tmp/sim && mkdir -p '/tmp/sim/New/home/front/Rec' && touch '/tmp/sim/New/home/front/Rec/a b.wav' /tmp/sim/x.wav")) return 1;
    smp::home = ""; CHECK(smp::found("/tmp/sim/Old/home/front/Rec/a b.wav") == "/tmp/sim/Old/home/front/Rec/a b.wav"); smp::home = "/tmp/sim/New/home/front";
    CHECK(smp::found("/tmp/sim/Old/home/front/Rec/a b.wav") == "/tmp/sim/New/home/front/Rec/a b.wav" && smp::found("/tmp/sim/Old/home/front/Rec/c.wav") == "/tmp/sim/Old/home/front/Rec/c.wav" && smp::found("/tmp/sim/x.wav") == "/tmp/sim/x.wav" && smp::found("").empty() && smp::found("rel/home/front/Rec/a b.wav") == "rel/home/front/Rec/a b.wav"); smp::home = ""; }
  printf("recorder: %d checks, %d failed\n", total, failed); return failed != 0; }
