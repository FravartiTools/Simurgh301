// Prove dell'esportazione: durata esatta, contenuto, coda, silenzio, annulla, tutto com'era prima
#include <od/groove/Groove.h>
#include <od/sampler/Bounce.h>
#include <od/sampler/Data.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <unistd.h>
#include <sys/stat.h>
using namespace seq;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
static double wall = 100;
static std::vector<uint8_t> bytes(const char *p) { std::vector<uint8_t> v; if (FILE *f = fopen(p, "rb")) { int c; while ((c = fgetc(f)) != EOF) v.push_back(c); fclose(f); } return v; }
static int le(const std::vector<uint8_t> &b, size_t at, int n) { int v = 0; for (int i = 0; i < n; i++) v |= b[at + i] << (8 * i); return n == 3 ? (v << 8) >> 8 : v; }
struct Rig {
  Groove g; smp::Bounce w; float buf[90][128], l[128], r[128]; Groove::Buffers b; double phase = 0; int note = 0; int64_t t = 0; bool loud = true;
  Rig() : g(48000) { int k = 0; for (int i = 0; i < 16; i++) { b.gate[i] = buf[k++]; b.vel[i] = buf[k++]; } for (int i = 0; i < 8; i++) { b.keyCv[i] = buf[k++]; b.keyGate[i] = buf[k++]; b.keyVel[i] = buf[k++]; } for (int i = 0; i < 4; i++) b.knob[i] = buf[k++]; b.click = buf[k++]; for (int i = 0; i < Clocks; i++) b.clock[i] = buf[k++]; for (int i = 0; i < Autos; i++) b.aux[i] = 0; g.toggleCountIn();
    for (int n = 0; n < 3; n++) { g.select(n); g.addBars(-1); g.setTrack(0); g.setProgram(0); g.tapNote(0, n); } g.select(0); }
  // il "suono" e' il gate dei pad: 1, 2, 3 decimi a seconda del pad
  void run(int blocks) { for (int i = 0; i < blocks; i++) { g.process(128, b); for (int k = 0; k < 128; k++) { l[k] = 0.1f * b.gate[0][k] + 0.2f * b.gate[1][k] + 0.3f * b.gate[2][k]; r[k] = -l[k]; } if (w.wants()) { int from, to; const bool on = g.edges(from, to); w.process(l, r, 128, from, to, on); } wall += 128 / 48000.; if (i % 512 == 511) usleep(60000); } }
  bool wait() { for (int i = 0; i < 300 && w.state() != smp::Bounce::Done && w.state() != smp::Bounce::Failed; i++) { run(1); usleep(5000); } return w.state() == smp::Bounce::Done; }
  GrooveState st() { GrooveState s; g.state(s); return s; }
};
int main() {
  Groove::now = [] { return wall; };
  const char *p = "/tmp/bounce_test.wav"; remove(p);
  // Una sequenza, tre volte, senza coda: 6 secondi esatti a 120
  { Rig r; r.run(7); r.g.select(1); r.g.addLoopFrom(1); CHECK(r.w.open(p, 48000, 0, false)); r.run(3); CHECK(r.w.state() == smp::Bounce::Ready); CHECK(r.g.bounce(false, 3)); CHECK(!r.g.bounce(false, 3)); CHECK(!r.st().songOn && r.st().song == 0); r.run(750 * 3 + 5); CHECK(r.wait()); auto f = bytes(p); CHECK(f.size() == 44 + 288000u * 6); CHECK(le(f, 40, 4) == 288000 * 6 && le(f, 4, 4) == (int)f.size() - 8 && le(f, 24, 4) == 48000 && le(f, 34, 2) == 24);
    for (int k = 0; k < 3; k++) { CHECK(abs(le(f, 44 + (k * 96000 + 2) * 6, 3) - (int)(.2 * 8388608)) < 2); CHECK(abs(le(f, 47 + (k * 96000 + 2) * 6, 3) + (int)(.2 * 8388608)) < 2); if (k) CHECK(le(f, 44 + (k * 96000 - 3) * 6, 3) == 0); } CHECK(fabs(r.w.peak() - .2) < 1e-4); CHECK(r.w.frames() == 288000); CHECK(!r.g.running() && r.st().sequence == 1 && !r.st().songOn); r.w.close(); CHECK(r.w.state() == smp::Bounce::Idle); CHECK(access("/tmp/bounce_test.wav.tmp", F_OK));
    // e la seconda volta, con tempo che non cade sui blocchi
    r.g.addBpm(-23); CHECK(r.w.open(p, 48000, 1000, false)); CHECK(r.g.bounce(false, 1)); r.run(1000); CHECK(r.wait()); const int want = (int)(4 * 60 / 97. * 48000) + 1000; CHECK(abs((int)r.w.frames() - want) < 3); r.w.close(); }
  // La song: giro finale ignorato, song e modo rimessi com'erano; coda fino al silenzio
  { Rig r; Song s; s.name = "X"; s.loopTo = 0; s.steps = {{0, 1, false, 0}, {2, 2, false, 0}, {1, 1, true, 1}}; r.g.setSong(3, s); r.g.selectSong(3); CHECK(r.w.open(p, 48000, 48000 * 10, true)); CHECK(r.g.bounce(true, 9)); r.run(20); { const char *q = "/tmp/bounce_seq.txt"; CHECK(r.g.save(q)); auto t = bytes(q); std::string z(t.begin(), t.end()); CHECK(z.find("songmode 0 3") != std::string::npos); CHECK(z.find("song 16") == std::string::npos); remove(q); } r.run(750 * 4 + 400); CHECK(r.wait()); CHECK(r.w.frames() > 384000 + 24000 && r.w.frames() < 384000 + 24400); auto f = bytes(p); const int v[] = {1, 3, 3, 0}; for (int k = 0; k < 4; k++) CHECK(abs(le(f, 44 + (k * 96000 + 2) * 6, 3) - (int)(v[k] * .1 * 8388608)) < 2); GrooveState g = r.st(); CHECK(!g.songOn && g.song == 3 && g.sequence == 0 && !g.playing); CHECK(r.g.song(3).loopTo == 0); r.w.close();
    r.g.setSongOn(true); CHECK(r.w.open(p, 48000, 0, false)); CHECK(r.g.bounce(false, 1)); r.run(300); CHECK(r.st().songOn); r.g.stop(); r.run(2); CHECK(r.wait()); CHECK(r.w.frames() == 300 * 128); CHECK(r.st().songOn && r.st().song == 3); r.w.close(); r.g.songCue(1); CHECK(r.st().sequence == 2); CHECK(r.w.open(p, 48000, 0, false)); CHECK(r.g.bounce(false, 1)); r.run(760); CHECK(r.wait()); CHECK(r.w.frames() == 96000); CHECK(r.st().sequence == 2 && r.st().songStep == 1); r.w.close(); r.g.play(true); r.run(5); CHECK(r.st().songPlays); r.g.stop(); }
  // Annullare, cartella che non c'e', disco pieno, disco lento, picco oltre il fondo scala
  { Rig r; remove(p); CHECK(r.w.open(p, 48000, 0, false)); CHECK(r.g.bounce(false, 1)); r.run(100); r.g.stop(); r.w.cancel(); CHECK(r.w.state() == smp::Bounce::Idle); CHECK(access(p, F_OK) && access("/tmp/bounce_test.wav.tmp", F_OK)); CHECK(!r.w.open("/tmp/nessuna/x.wav", 48000, 0, false)); CHECK(r.w.state() == smp::Bounce::Failed); r.w.close();
    CHECK(r.w.open(p, 48000, 48000 * 9, false)); CHECK(r.g.bounce(false, 1)); r.run(800); CHECK(r.w.state() == smp::Bounce::Tail); r.w.enough(); CHECK(r.wait()); r.w.close(); }
  { smp::Bounce w; CHECK(w.open(p, 48000, 0, false)); float l[128], q[128]; for (int i = 0; i < 128; i++) l[i] = 1.5f, q[i] = -1.5f; w.process(l, q, 128, 100, -1, true); w.process(l, q, 128, -1, 28, false); for (int i = 0; i < 200 && w.state() != smp::Bounce::Done; i++) usleep(5000); CHECK(w.state() == smp::Bounce::Done && w.frames() == 56 && w.peak() == 1.5f); auto f = bytes(p); CHECK(le(f, 44, 3) == 8388607 && le(f, 47, 3) == -8388608); w.close(); }
  // Un limiter sul master ritarda di 78: il file comincia e finisce lo stesso sulla nota
  { smp::Bounce w; CHECK(w.open(p, 48000, 0, false, 78)); static float x[128 * 60]; for (int i = 0; i < 128 * 60; i++) x[i] = i / 10000.f; const int A = 128 * 3 + 100, B = 128 * 40 + 60; for (int b = 0; b < 60; b++) { const int f = A / 128 == b ? A % 128 : -1, t = B / 128 == b ? B % 128 : -1; if (w.wants()) w.process(x + b * 128, x + b * 128, 128, f, t, b * 128 >= A - 127 && b < B / 128); } for (int i = 0; i < 200 && w.state() != smp::Bounce::Done; i++) usleep(5000); CHECK(w.state() == smp::Bounce::Done && w.frames() == B - A); auto f = bytes(p); CHECK(abs(le(f, 44, 3) / 8388608. - (A + 78) / 10000.) < 1e-4); w.close(); }
  remove(p);
  // sostituire una sequenza scelta: annullabile, mai quella che suona
  { Rig r; SeqView v; r.g.seqView(2, v); CHECK(v.used); CHECK(r.g.freeze(2) == 2); r.g.seqView(2, v); CHECK(!strcmp(v.name, "Sequence01 F")); r.g.undo(); r.g.seqView(2, v); CHECK(!strcmp(v.name, "Sequence03")); r.g.play(true); r.run(3); CHECK(r.g.freeze(0) == -4); CHECK(r.g.freeze(1) == 1); Song s; s.steps = {{0, 2, false, 0}}; r.g.setSong(0, s); CHECK(r.g.songToSequence(0, 0) == -4); CHECK(r.g.songToSequence(0, 5) == 5); r.g.stop(); CHECK(r.g.songToSequence(0, 0) == 0); r.g.seqView(0, v); CHECK(v.bars == 2); r.g.undo(); r.g.seqView(0, v); CHECK(v.bars == 1); CHECK(r.g.freePlace() == 3); }
  printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
