// Prove dell'arpeggiatore
#include <od/groove/Groove.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <atomic>
#include <unistd.h>
using namespace seq;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
struct Rig {
  Groove g; std::vector<int64_t> clk[Clocks]; bool lastClk[Clocks]; float buf[90][128]; Groove::Buffers b; std::vector<int64_t> rises[24], clicks; std::vector<float> vels[24], cvs[8]; bool last[24]; float lastClick; int64_t t;
  static double &wall() { static double w = 0; return w; }   // orologio finto
  static bool &real() { static bool r = false; return r; }
  Rig(bool count = false) : g(48000), lastClick(0), t(0) {
    if (!real()) Groove::now = [] { return wall(); };
    int k = 0;
    for (int i = 0; i < 16; i++) { b.gate[i] = buf[k++]; b.vel[i] = buf[k++]; }
    for (int i = 0; i < 8; i++) { b.keyCv[i] = buf[k++]; b.keyGate[i] = buf[k++]; b.keyVel[i] = buf[k++]; }
    for (int i = 0; i < 4; i++) b.knob[i] = buf[k++];
    b.click = buf[k++];
    for (int i = 0; i < Clocks; i++) { b.clock[i] = buf[k++]; lastClk[i] = false; }
    for (int i = 0; i < 24; i++) last[i] = false;
    if (!count) g.toggleCountIn();
  }
  void run(double sec) { for (int64_t end = t + (int64_t)(sec * 48000 + .5); t < end; t += 128) {
    g.process(128, b); wall() += 64 / 48000.;
    for (int c = 0; c < Clocks; c++) for (int i = 0; i < 128; i++) { bool h = b.clock[c][i] > .5f; if (h && !lastClk[c]) clk[c].push_back(t + i); lastClk[c] = h; }
    for (int p = 0; p < 24; p++) for (int i = 0; i < 128; i++) { bool h = (p < 16 ? b.gate[p] : b.keyGate[p - 16])[i] > .5f;
      if (h && !last[p]) { rises[p].push_back(t + i); vels[p].push_back((p < 16 ? b.vel[p] : b.keyVel[p - 16])[i]); if (p > 15) cvs[p - 16].push_back(b.keyCv[p - 16][i]); } last[p] = h; }
    for (int i = 0; i < 128; i++) { if (lastClick == 0 && b.click[i] != 0) clicks.push_back(t + i); lastClick = b.click[i]; } } }
  GrooveState st() { static GrooveState s; g.state(s); return s; }
  std::vector<NoteView> notes() { static NoteView v[4096]; int n = g.notes(v, 4096, 0, 1 << 30); return std::vector<NoteView>(v, v + n); }
  void hit(int p, float v = .8f) { g.pad(p, v); run(.02); g.pad(p, 0); run(.02); }
  size_t n(int p) { return rises[p].size(); }
};
static bool near(int64_t a, int64_t b, int d = 2) { return llabs(a - b) <= d; }

static std::string run(int mode, std::vector<int> n, int steps, int oct = 1) {
  ArpSet a; a.mode = mode; a.octaves = oct; int out[32], last = -1; std::string r;
  for (int i = 0; i < steps; i++) { int k = arpStep(a, n.data(), n.size(), 12, i, i * 7919u, last, out); for (int j = 0; j < k; j++) r += (j ? "+" : i ? " " : "") + std::to_string(out[j]); }
  return r;
}
struct Midi { int64_t t; int id; float v; };
int main() {
  typedef ArpSet A;
  const std::vector<int> c = {64, 60, 71, 67};     // MI DO SI SOL: suonate in quest'ordine
  CHECK(run(A::Up, c, 5) == "60 64 67 71 60"); CHECK(run(A::Down, c, 5) == "71 67 64 60 71");
  CHECK(run(A::UpDown, c, 8) == "60 64 67 71 67 64 60 64");
  CHECK(run(A::PinkyUpDown, c, 10) == "60 71 64 71 67 71 64 71 60 71"); CHECK(run(A::ThumbUpDown, c, 10) == "60 64 60 67 60 71 60 67 60 64");
  CHECK(run(A::AsPlayed, c, 5) == "64 60 71 67 64"); CHECK(run(A::Chord, {60, 64}, 3, 2) == "60+64 72+76 60+64");
  CHECK(run(A::Up, {60, 72}, 4, 2) == "60 72 84 60"); CHECK(run(A::AsPlayed, {64, 60}, 5, 2) == "64 60 76 72 64"); CHECK(run(A::Up, {120}, 3, 4) == "120 120 120");
  for (int m = 0; m < A::NModes; m++) for (int n = 1; n < 6; n++) for (int o = 1; o < 5; o++) { std::vector<int> v; for (int i = 0; i < n; i++) v.push_back(100 + i * 5); CHECK(run(m, v, 40, o).size() > 0); }
  { ArpSet a; a.mode = A::Random; int out[32], last = -1, was = -1, same = 0; bool seen[4] = {}; for (int i = 0; i < 400; i++) { arpStep(a, c.data(), 4, 12, i, rand(), last, out); same += out[0] == was; was = out[0]; seen[out[0] == 60 ? 0 : out[0] == 64 ? 1 : out[0] == 67 ? 2 : 3] = true; } CHECK(!same && seen[0] && seen[1] && seen[2] && seen[3]); }

  ArpSet on; on.on = true; on.rate = 5; on.gate = 50;
  { // dal vivo in PLAY: sulla griglia dei sedicesimi (6000 campioni), si registra l'accordo e al giro dopo suona uguale
    Rig r; r.g.setTrack(1); r.g.setArp(on); r.g.record(2); r.g.play(true); r.run(.496); r.g.pad(0, 1); r.g.pad(4, .5f); r.g.pad(7, .7f); r.run(.99); r.g.pad(0, 0); r.g.pad(4, 0); r.g.pad(7, 0); r.run(.4);
    CHECK(r.n(16) == 8); bool ok = true; for (size_t i = 0; i < r.n(16); i++) ok &= near(r.rises[16][i], 24000 + 6000 * i, 40); CHECK(ok);
    CHECK(fabs(r.cvs[0][0]) < 1e-6 && fabs(r.cvs[0][1] - 4 / 120.f) < 1e-6 && fabs(r.cvs[0][2] - 7 / 120.f) < 1e-6 && fabs(r.cvs[0][3]) < 1e-6); CHECK(fabs(r.vels[16][1] - .5f) < 1e-6);
    auto v = r.notes(); CHECK(v.size() == 3); for (auto &q : v) CHECK(q.tick == 960 && abs(q.dur - 1900) < 60);
    r.g.record(2); const size_t before = r.n(16); r.run(4); CHECK(r.n(16) - before == 8); CHECK(near(r.rises[16][before], 192000 + 24000, 2)); CHECK(r.notes().size() == 3);
    r.g.stop(); const size_t end = r.n(16); r.run(.5); CHECK(r.n(16) == end); }
  { // da fermi parte subito (12 ms per l'accordo) e tace quando si lascia
    Rig r; r.g.setTrack(1); on.mode = A::Down; r.g.setArp(on); r.run(.1); const int64_t t0 = r.t; r.g.pad(0, 1); r.run(.004); r.g.pad(5, 1); r.run(.6); r.g.pad(0, 0); r.g.pad(5, 0); r.run(1);
    CHECK(r.n(16) == 5 && near(r.rises[16][0] - t0, 576, 130) && fabs(r.cvs[0][0] - 5 / 120.f) < 1e-6 && fabs(r.cvs[0][1]) < 1e-6 && near(r.rises[16][1] - r.rises[16][0], 6000, 3)); on.mode = A::Up; }
  { // LATCH: continua, un accordo nuovo lo sostituisce, STOP lo spegne
    Rig r; ArpSet q = on; q.latch = true; r.g.setTrack(1); r.g.setArp(q); r.hit(0); r.run(1); size_t n = r.n(16); CHECK(n >= 8); r.hit(3); r.run(.5); CHECK(fabs(r.cvs[0].back() - 3 / 120.f) < 1e-6);
    r.g.setTrack(2); r.run(.5); CHECK(r.n(16) > n + 5); r.g.stop(); n = r.n(16); r.run(.5); CHECK(r.n(16) == n);
    r.g.setTrack(1); r.hit(0); r.run(.3); n = r.n(16); q.latch = false; r.g.setArp(q); r.run(.5); CHECK(r.n(16) <= n + 1);
    q.latch = true; r.g.setArp(q); r.hit(0); r.run(.3); q.on = false; r.g.setArp(q); n = r.n(16); r.run(.5); CHECK(r.n(16) == n); }
  { // appena dopo la griglia: non si aspetta il passo dopo. Lontano: si aspetta
    Rig r; ArpSet q = on; q.rate = 3; r.g.setTrack(1); r.g.setArp(q); r.g.play(true); r.run(.52); const int64_t t = r.t; r.g.pad(0, 1); r.run(.3); CHECK(r.n(16) == 2 && r.rises[16][0] - t < 1000 && near(r.rises[16][1], 36000)); r.g.pad(0, 0); r.run(.35);
    const size_t n = r.n(16); r.g.pad(0, 1); r.run(.3); CHECK(r.n(16) >= n + 1 && r.rises[16][n] % 12000 < 3); r.g.stop(); }
  { // swing, salvataggio, undo, copia
    Rig r; r.g.setTrack(1); r.g.setArp(on); for (int i = 0; i < 16; i++) r.g.addSwing(1); r.g.pad(0, 1); r.g.play(true); r.run(.6); CHECK(r.n(16) >= 4 && near(r.rises[16][1], 316 * 25, 30) && near(r.rises[16][2], 12000, 30)); r.g.pad(0, 0); r.g.stop();
    ArpSet q = on; q.mode = A::ThumbUpDown; q.octaves = 3; q.gate = 100; q.latch = true; r.g.setArp(q); CHECK(r.g.save("/tmp/arp.txt")); Rig z; CHECK(z.g.load("/tmp/arp.txt")); z.g.setTrack(1); ArpView v; z.g.arpView(v); CHECK(v.set == q && v.can); z.g.setTrack(0); z.g.arpView(v); CHECK(v.set == ArpSet() && !v.can);
    r.g.undo(); r.g.arpView(v); CHECK(!(v.set == q)); r.g.redo(); r.g.arpView(v); CHECK(v.set == q); r.g.copyTrack(5); r.g.setTrack(5); r.g.arpView(v); CHECK(v.set == q); }
  { // MIDI: ogni nota accesa si spegne, con ogni modo, gate e cambio in corsa
    for (int m = 0; m < A::NModes; m++) for (int g = 0; g < 3; g++) { Rig r; ArpSet q = on; q.mode = m; q.gate = g == 0 ? 20 : g == 1 ? 90 : 100; q.octaves = 1 + g; q.latch = m & 1; r.g.setTrack(1); r.g.setProgram(FirstMidi); r.g.setArp(q);
      int open[128] = {}, bad = 0, ons = 0; auto go = [&](int blocks) { for (int i = 0; i < blocks; i++) { r.g.process(128, r.b); r.wall() += 128 / 48000.; int n; const MidiHit *h = r.g.midi(n); for (int k = 0; k < n; k++) if (h[k].kind == MidiNote) { if (h[k].value > 0) { ons++; if (open[h[k].id]++) bad++; } else if (open[h[k].id]) open[h[k].id]--; } } };
      r.g.play(true); go(50); r.g.pad(0, 1); r.g.pad(4, 1); r.g.pad(7, 1); go(300); r.g.pad(4, 0); r.g.pad(9, 1); go(200); r.g.setTrack(3); go(100); if (g == 1) { r.g.setTrack(1); r.g.setProgram(FirstMidi + 1); } r.g.pad(0, 0); r.g.pad(7, 0); r.g.pad(9, 0); go(400); r.g.stop(); go(20);
      int left = 0; for (int x : open) left += x; CHECK(!bad && !left && ons > 10); } }
  { // cambio di sequenza: le note scritte non restano appese, LATCH non passa
    Rig r; ArpSet q = on; q.latch = true; r.g.setTrack(1); r.g.setArp(q); r.g.tapNote(0, 60); r.g.tapNote(0, 64); r.g.play(true); r.run(3); CHECK(r.n(16) > 20); r.g.select(1); r.run(3.1); const size_t n = r.n(16); r.run(3); CHECK(r.st().sequence == 1 && r.n(16) == n); }
  { // muta: niente note
    Rig r; ArpSet q = on; q.latch = true; r.g.setTrack(1); r.g.setArp(q); r.g.tapNote(0, 60); r.g.play(true); r.run(1); CHECK(r.n(16) >= 8); r.g.toggleMute(1); const size_t n = r.n(16); r.run(1); CHECK(r.n(16) <= n + 1); }
  printf("arp: %d checks, %d failed\n", checks, fails); return fails != 0;
}
