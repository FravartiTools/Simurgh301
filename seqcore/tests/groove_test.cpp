// Prove del motore Groove (v6)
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
int main() {
  { // LOOP spento: si suona una volta e ci si ferma all'inizio; acceso si ripete; con una battuta scelta solo quella
    Rig r; r.g.addBars(1); r.g.tapNote(0, 0); r.g.tapNote(3840, 1); CHECK(r.st().loop && r.st().loopA == 0 && r.st().loopB == r.st().bars - 1);
    const int bars = r.st().bars;
    r.g.loopHere(true); r.g.loopHere(false); CHECK(!r.st().loop);
    r.g.play(true); r.run(2. * bars - .05); CHECK(r.st().playing); r.run(.1); CHECK(!r.st().playing && r.st().tick == 0); r.run(3); CHECK(r.n(0) == 1 && r.n(1) == 1);
    r.g.play(false); r.run(2. * bars + 1); CHECK(!r.st().playing && r.n(0) == 2 && r.n(1) == 2);
    CHECK(r.g.save("/tmp/loop.groove")); Rig q; CHECK(q.g.load("/tmp/loop.groove")); CHECK(!q.st().loop && q.st().loopFrom == -1);
    r.g.record(2); r.g.play(true); r.run(.5); r.g.pad(5, 1); r.run(.1); r.g.pad(5, 0); r.run(2. * bars - .65); r.g.pad(6, 1); r.run(.02); r.g.pad(6, 0); r.run(1);
    CHECK(!r.st().playing && r.st().rec == 0); int last = -1; for (NoteView &v : r.notes()) if (v.id == 6) last = v.tick; CHECK(last > 3840); 
    r.g.loopHere(true); r.g.loopHere(false); CHECK(r.st().loop && r.st().loopFrom == -1); r.g.play(true); r.run(4. * bars + .5); CHECK(r.st().playing);
    r.g.stop(); r.g.addLoopTo(-1); CHECK(r.st().loop && r.st().loopFrom == 0 && r.st().loopTo == bars - 2); r.g.addLoopTo(1); CHECK(r.st().loopFrom == -1);
    r.g.addLoopFrom(1); CHECK(r.st().loopFrom == 1); r.g.loopHere(true); r.g.loopHere(false); CHECK(!r.st().loop && r.st().loopFrom == -1 && r.st().loopA == 1);
    r.g.loopHere(true); r.g.loopHere(false); CHECK(r.st().loopFrom == 1); r.g.loopHere(true); r.g.loopHere(false);
    // tenuto mentre suona: dalla battuta in cui si preme a quella in cui si lascia
    r.g.play(true); r.run(.2); r.g.loopHere(true); r.run(1.5); r.g.loopHere(false); CHECK(r.st().loopFrom == 0 && r.st().loopTo == 0); r.run(6); CHECK(r.st().playing && r.st().bar == 0); r.g.stop();
    // in una song conta la song
    r.g.loopHere(true); r.g.loopHere(false); CHECK(!r.st().loop); Song g; g.steps = {{0, 3, false, 0}}; g.loopTo = -1; r.g.setSong(0, g); r.g.setSongOn(true); r.g.play(true); r.run(2. * bars * 2.5); CHECK(r.st().playing); r.run(2. * bars); CHECK(!r.st().playing); }
  { // il cambio sequenza in attesa vale anche con LOOP spento
    Rig r; r.g.tapNote(0, 0); r.g.loopHere(true); r.g.loopHere(false); r.g.setPadMode(Groove::NextSeq); r.g.play(true); r.run(.2); r.g.addWhen(0); r.g.pad(3, 1); r.run(8); CHECK(r.st().playing && r.st().sequence == 3); r.g.stop(); }
  { // tempo di piu' battute insieme: note perse contate, UNDO le riporta tutte
    Rig r; r.g.addBars(2); const int bars = r.st().bars; for (int b = 0; b < bars; b++) { r.g.tapNote(b * 3840, 0); r.g.tapNote(b * 3840 + 2880, 1); }
    bool ch; CHECK(r.g.setSignature(0, 99, TimeSig(4, 4), &ch) == 0 && !ch); CHECK(r.g.setSignature(1, 99, TimeSig(3, 4), &ch) == bars - 1 && ch);
    CHECK(r.g.signature(0).num == 4 && r.g.signature(1).num == 3 && r.g.barStart(2) == 3840 + 2880); CHECK(r.notes().size() == (size_t)bars + 1);
    r.g.undo(); CHECK(r.notes().size() == (size_t)bars * 2 && r.g.signature(1).num == 4); CHECK(r.g.setSignature(0, 0, TimeSig(7, 8), 0) == 0); CHECK(r.g.barStart(1) == 3360);
    CHECK(r.g.goBar(1) && r.st().bar == 1 && r.st().tick == 3360); CHECK(r.g.goBar(-5) && r.st().bar == 0); r.g.play(true); r.run(.1); CHECK(!r.g.goBar(1)); }
  { // RATCHET: parti uguali e a tempo, avanti e indietro, velocity, UNDO, gruppi riconosciuti dopo, salvati, spostati e quantizzati insieme
    Rig r; r.g.addBpm(0); CHECK(r.g.ratchet(1) == 0); r.g.tapNote(0, 2); const NoteView was = r.notes()[0]; CHECK(r.g.ratchet(0) == 1 && r.g.ratchet(3) == 4); std::vector<NoteView> v = r.notes(); CHECK(v.size() == 4 && v[1].tick == 60 && v[3].tick == 180 && v[3].dur == 54 && v[2].selected); CHECK(r.g.ratchet(-1) == 3 && r.notes()[1].tick == 80); CHECK(r.g.ratchet(50) == 16 && r.notes().size() == 16 && r.notes()[15].tick == 225); CHECK(r.g.ratchet(-50) == 1 && r.notes().size() == 1 && r.notes()[0].dur == was.dur && r.notes()[0].tick == 0 && !r.notes()[0].parts);
    r.g.ratchet(3); r.g.play(true); r.run(.6); CHECK(r.n(2) == 4 && near(r.rises[2][1] - r.rises[2][0], 1500, 4) && near(r.rises[2][3] - r.rises[2][0], 4500, 4)); r.g.stop(); r.g.stop();
    r.g.tapNote(960, 5); r.g.pickNote(125, 2, false); r.g.nudge(Groove::Velocity, -40); CHECK(r.g.ratchet(4) == 8); v = r.notes(); CHECK(v.size() == 9 && v[4].vel < v[0].vel - .2f && v[5].vel == v[4].vel && v[6].vel == v[0].vel);
    CHECK(r.g.save("/tmp/ratchet.txt")); Rig q; CHECK(q.g.load("/tmp/ratchet.txt")); q.g.pickNote(35, 2, false); CHECK(q.g.ratchet(-6) == 2 && q.notes().size() == 3 && q.g.ratchet(-1) == 1 && q.notes()[0].dur == was.dur);
    r.g.nudge(Groove::Shift, 13); v = r.notes(); CHECK(v[0].tick == 13 && v[1].tick == 43 && v[7].tick == 223); r.g.quantize(100); v = r.notes(); CHECK(v.size() == 9 && v[0].tick == 0 && v[1].tick == 30 && v[7].tick == 210); r.g.moveSelection(1, 1); CHECK(r.notes()[0].tick == 240 && r.notes()[7].id == 3 && r.g.ratchet(-7) == 1); r.g.undo(); CHECK(r.notes().size() == 9); }
  { // piu' note insieme; una nota lunga suonata a tastiera; la probabilita' vale per tutte le parti; la nota dopo non si copre
    Rig r; for (int i = 0; i < 16; i++) r.g.tapNote(i * 240, 0); r.g.selectAll(); CHECK(r.g.ratchet(1) == 2 && r.notes().size() == 32 && r.notes()[1].tick == 120); r.g.nudge(Groove::Chance, -50); r.g.play(true); r.run(8.0 - .01); int pairs = 0, odd = 0; for (size_t i = 0; i < r.n(0); i++) { const int64_t at = (r.rises[0][i] - r.rises[0][0]) / 3000; bool mate = false; const int64_t slot = (r.rises[0][i] + 50) / 3000; for (size_t k = 0; k < r.n(0); k++) mate |= (r.rises[0][k] + 50) / 3000 == (slot ^ 1); mate ? pairs++ : odd++; (void)at; } CHECK(pairs > 20 && pairs < 110 && !odd);
    Rig k; k.g.setProgram(1); k.g.tapNote(0, 60); k.g.nudge(Groove::Duration, 200); CHECK(k.g.ratchet(4) == 5); std::vector<NoteView> v = k.notes(); CHECK(v.size() == 5 && v[1].tick == 432 && v[4].tick == 1728); k.g.play(true); k.run(3); CHECK(k.n(16) == 5); }
  { Rig r; r.hit(3); CHECK(r.n(3) == 1 && r.n(4) == 0); r.hit(0, .33f); CHECK(fabs(r.vels[0][0] - .33f) < 1e-6);
    r.g.setTrack(1); r.hit(0); CHECK(r.n(16) == 1 && fabs(r.cvs[0][0]) < 1e-6); r.hit(12); CHECK(fabs(r.cvs[0][1] - .1f) < 1e-6); r.g.setBank(1); r.hit(0); CHECK(fabs(r.cvs[0][2] - 16 / 120.f) < 1e-6);
    r.g.setTrack(8); r.g.setBank(0); r.hit(0); CHECK(r.n(23) == 1); }                                       // traccia 9 -> KEY 8
  { // step recording
    Rig r; r.g.record(2); r.hit(0); r.hit(0); r.g.rest(); r.hit(0); CHECK(r.st().tick == 960 && r.notes().size() == 3); r.g.back(); CHECK(r.st().tick == 720);
    r.rises[0].clear(); r.g.play(true); int64_t t0 = r.t; r.run(3.99); CHECK(r.n(0) == 3 && near(r.rises[0][1] - t0, 6000) && near(r.rises[0][2] - t0, 18000)); r.g.stop(); }
  { // overdub dal vivo: suona una volta, poi quantizzato
    for (int late = 0; late < 2; late++) { Rig r; r.g.record(2); r.g.play(true); r.run(late ? 1.02 : .98); r.g.pad(5, 1); r.run(.05); r.g.pad(5, 0); r.run(2.8);
      CHECK(r.n(5) == 1); r.run(4); CHECK(r.n(5) == 2); CHECK(r.rises[5][1] % 6000 < 2 || r.rises[5][1] % 6000 > 5998); } }
  { // swing: il secondo sedicesimo ritarda, il primo no; scrittura intatta; registrazione coerente
    Rig r; r.g.tapNote(0, 0); r.g.tapNote(240, 0); r.g.tapNote(480, 0); for (int i = 0; i < 16; i++) r.g.addSwing(1); CHECK(r.st().swing == 66); r.g.play(true); r.run(.6);
    CHECK(r.n(0) == 3 && near(r.rises[0][0], 0) && near(r.rises[0][1], 316 * 25) && near(r.rises[0][2], 12000)); CHECK(r.notes()[1].tick == 240); r.g.stop();
    Rig q; for (int i = 0; i < 16; i++) q.g.addSwing(1); q.g.record(2); q.g.play(true); q.run(316 * 25 / 48000. + .004); q.g.pad(2, 1); q.run(.02); q.g.pad(2, 0); CHECK(q.notes().size() == 1 && q.notes()[0].tick == 240); }
  { // warp e unwarp: monotoni, coerenti sulla griglia, con tutte le segnature
    int bad = 0; for (int sw = 50; sw <= 75; sw++) for (int g = 0; g < 2; g++) for (int n = 1; n < 10; n++) { Sequence s(2, TimeSig(n, 16)); s.swing = sw; s.swingGrid = g ? 480 : 240; int p = -1;
      for (int t = 0; t < s.length(); t++) { int w = s.warp(t); if (w < p || w >= s.length() || s.barAt(w) != s.barAt(t)) bad++; p = w; } } CHECK(!bad); }
  { // probabilita': 0 mai, 50 circa meta', condizioni a:b esatte
    Rig r; r.g.addBars(-1); r.g.addBpm(180); r.g.tapNote(0, 0); r.g.nudge(Groove::Chance, -100); r.g.tapNote(0, 1); r.g.nudge(Groove::Chance, -50); r.g.tapNote(0, 2); r.g.nudge(Groove::Chance, 6); r.g.tapNote(0, 3); r.g.nudge(Groove::Chance, 2);
    int a, b; CHECK(condition(106, a, b) && a == 1 && b == 4); CHECK(condition(117, a, b) && a == 8 && b == 8); CHECK(!condition(118, a, b) && !condition(100, a, b));
    r.g.play(true); r.run(.8 * 400 - .01); CHECK(r.n(0) == 0); CHECK(r.n(1) > 160 && r.n(1) < 240); CHECK(r.n(2) == 100); CHECK(r.n(3) == 200);
    bool ok = true; for (size_t i = 0; i < r.n(2); i++) ok &= near(r.rises[2][i], (int64_t)i * 4 * 38400, 3); CHECK(ok); CHECK(near(r.rises[3][0], 38400, 3)); }
  { // "Fissa": la copia contiene cio' che si e' sentito nell'ultimo giro
    Rig r; for (int i = 0; i < 32; i++) r.g.tapNote(i * 240, 0); r.g.selectAll(); r.g.nudge(Groove::Chance, -50); r.g.play(true); r.run(7.99); size_t second = 0; for (size_t i = 0; i < r.n(0); i++) second += r.rises[0][i] >= 191990;
    r.g.stop(); int to = r.g.freeze(); CHECK(to == 1); r.g.select(1); CHECK(r.notes().size() == second && second > 5 && second < 27); bool all = true; for (NoteView &v : r.notes()) all &= v.chance == 100; CHECK(all); CHECK(!strcmp(r.st().seqName, "Sequence01 F")); }
  { // note repeat: fermi (subito), in play (a griglia), agganciato, registrato
    Rig r; r.g.setRepeat(true); r.g.pad(0, .7f); r.run(.49); CHECK(r.n(0) == 4 && r.rises[0][0] < 256 && near(r.rises[0][1] - r.rises[0][0], 6000)); r.g.setRepeat(false); r.run(.5); CHECK(r.n(0) == 4 && !r.last[0]);
    r.g.latchNext(true); r.g.pad(1, 1); r.g.pad(1, 0); r.g.latchNext(false); r.run(1); CHECK(r.n(1) >= 7); r.g.pad(1, 1); r.g.pad(1, 0); size_t n = r.n(1); r.run(.5); CHECK(r.n(1) <= n + 1 && !r.last[1]);
    r.g.record(2); r.g.play(true); int64_t t0 = r.t; r.run(.1); r.g.setRepeat(true); r.g.pad(4, .6f); r.run(.5); r.g.pad(4, 0); r.g.setRepeat(false); CHECK(r.notes().size() == 4 && r.notes()[0].tick == 240); CHECK(r.n(4) == 4 && near(r.rises[4][0] - t0, 6000, 3)); r.run(4); CHECK(r.n(4) == 8); }
  { // REC sostituisce il primo giro, poi sovrappone; ERASE+pad cancella solo dove passa
    Rig r; for (int i = 0; i < 32; i++) r.g.tapNote(i * 240, 0); r.g.record(1); r.g.play(true); r.run(2.02); r.g.pad(3, 1); r.run(.03); r.g.pad(3, 0); r.run(1.8); CHECK(r.notes().size() == 1 + 1); r.run(.3); CHECK(r.st().rec == 2); r.run(4); CHECK(r.notes().size() == 1); CHECK(r.n(3) == 2);
    r.g.undo(); CHECK(r.notes().size() >= 31); r.g.stop(); r.g.setErase(true); r.g.play(true); r.run(.51); r.g.pad(0, 1); r.run(.5); r.g.pad(0, 0); r.g.setErase(false); int left = 0; for (NoteView &v : r.notes()) left += v.id == 0; CHECK(left == 28);
    r.g.stop(); r.g.setErase(true); r.g.pad(0, 1); r.g.pad(0, 0); r.g.setErase(false); left = 0; for (NoteView &v : r.notes()) left += v.id == 0; CHECK(left == 0); r.g.undo(); left = 0; for (NoteView &v : r.notes()) left += v.id == 0; CHECK(left == 28); }
  { // conteggio e metronomo
    Rig r(true); r.g.tapNote(0, 0); r.g.record(2); r.run(.01); r.g.play(true); r.run(.001); CHECK(r.st().counting == 4 && !r.st().playing); int64_t t0 = r.t - 128; r.run(3.0); CHECK(r.st().playing && r.n(0) == 1 && near(r.rises[0][0] - t0, 96000, 130)); CHECK(r.clicks.size() >= 6 && near(r.clicks[1] - r.clicks[0], 24000, 3) && near(r.clicks[4] - r.rises[0][0], 0, 4)); r.g.stop(); r.run(1); size_t c = r.clicks.size(); r.run(1); CHECK(r.clicks.size() == c);
    r.g.record(2); r.g.play(true); r.run(1.97); r.g.pad(7, 1); r.run(.02); r.g.pad(7, 0); r.run(1); CHECK(r.n(7) == 1); bool z = false; for (NoteView &v : r.notes()) z |= v.id == 7 && v.tick == 0; CHECK(z); }
  { // loop di battute, NEXT SEQ, muto, solo
    Rig r; r.g.addBars(2); r.g.tapNote(0, 0); r.g.tapNote(3840, 1); r.g.tapNote(7680, 2); r.g.addLoopFrom(1); CHECK(r.st().loopFrom == 1 && r.st().loopTo == 2); r.g.play(true); r.run(7.99); CHECK(r.n(0) == 0 && r.n(1) == 2 && r.n(2) == 2);
    r.g.loopHere(true); r.g.loopHere(false); CHECK(r.st().loopFrom == -1); r.g.stop();
    Rig q; q.g.tapNote(0, 0); q.g.setTrack(9); q.g.tapNote(0, 1); q.g.play(true); q.run(.3); CHECK(q.n(0) == 1 && q.n(1) == 1); q.g.toggleSolo(9); q.run(4); CHECK(q.n(0) == 1 && q.n(1) == 2); q.g.toggleSolo(9); q.g.toggleMute(9); q.run(4); CHECK(q.n(0) == 2 && q.n(1) == 2);
    q.g.setPadMode(Groove::NextSeq); q.g.setBank(2); q.g.pad(3, 1); CHECK(q.st().pending == 35); q.run(.3); CHECK(q.st().sequence == 35); q.g.pad(3, 1); }
  { // modifiche: sposta, copia, incolla, trasponi, quantizza, raddoppia, annulla
    Rig r; r.g.tapNote(0, 0); r.g.tapNote(480, 3); r.g.selectAll(); r.g.copyNotes(); r.g.locate(3840); r.g.pasteNotes(); CHECK(r.notes().size() == 4 && r.notes()[3].tick == 4320); r.g.moveSelection(1, 1); CHECK(r.notes()[2].tick == 4080 && r.notes()[2].id == 1); r.g.undo(); r.g.undo(); CHECK(r.notes().size() == 2); r.g.redo(); r.g.redo(); CHECK(r.notes()[2].tick == 4080);
    r.g.nudge(Groove::Shift, 35); CHECK(r.notes()[2].tick == 4080 + 35); r.g.quantize(50); CHECK(r.notes()[2].tick == 4080 + 18); r.g.quantize(100); CHECK(r.notes()[2].tick == 4080); r.g.doubleSequence(); CHECK(r.st().bars == 4 && r.notes().size() == 8 && r.notes()[4].tick == 7680);
    CHECK(!r.g.tapNote(0, 0)); CHECK(r.notes().size() == 7); r.g.nudge(Groove::Velocity, 500); r.g.selectRect(0, 8000, 0, 15, false); r.g.deleteNotes(); r.g.transpose(100); r.g.pickNote(4000, 2, false); r.g.setField(7680, 0, Groove::Chance, .4f); r.g.insertBar(0); r.g.deleteBar(1); CHECK(r.st().bars == 4); for (int i = 0; i < 40; i++) r.g.undo(); CHECK(r.notes().empty()); }
  { // salvataggio completo e lettura del formato v5
    Rig r; r.g.setSeqName("Strofa A"); r.g.setTrackName("Cassa"); r.g.tapNote(480, 5); r.g.nudge(Groove::Chance, 3); r.g.addNumerator(3); r.g.addBpm(7.5); r.g.addSwing(9); r.g.toggleSwingGrid(); r.g.setTrack(20); r.g.addProgram(4); r.g.tapNote(0, 72); r.g.toggleMute(3); r.g.turn(2, .25f); CHECK(r.g.save("/tmp/g.txt") && !r.g.dirty());
    Rig q; CHECK(q.g.load("/tmp/g.txt")); GrooveState s = q.st(); CHECK(s.track == 20 && s.program == 4 && q.notes().size() == 1 && q.notes()[0].id == 72); q.g.setTrack(0); s = q.st(); CHECK(!strcmp(s.seqName, "Strofa A") && !strcmp(s.trackName, "Cassa") && s.sig.num == 7 && s.bpm == 127.5 && s.swing == 59 && s.swingGrid == 480 && s.trackMuted[3] && s.knob[2] == .25f && q.notes()[0].chance == 103);
    CHECK(q.g.save("/tmp/g2.txt")); CHECK(!system("cmp -s /tmp/g.txt /tmp/g2.txt || (sed s/^active.*// /tmp/g.txt >/tmp/a1; sed s/^active.*// /tmp/g2.txt | cmp - /tmp/a1)")); CHECK(!q.g.load("/tmp/nonesiste"));
    FILE *f = fopen("/tmp/v1.txt", "w"); fputs("GROOVE 1\nbpm 98.00\nnext 3 0\nmuted 2\nknobs 0.1 0 0 0\ncurves 1 0 0 0\n", f); for (int i = 0; i < 16; i++) { fprintf(f, "seq %d 2\nbar 4 4\nbar 7 8\n", i); if (!i) fputs("note 0 240 200 1 0.5\nnote 0 480 200 4 0.5\nnote 1 0 900 60 0.9\n", f); } fputs("end\n", f); fclose(f);
    Rig v; CHECK(v.g.load("/tmp/v1.txt")); s = v.st(); CHECK(s.bpm == 98 && s.when == 3 && !s.from && v.notes().size() == 2 && s.padMute == 2 && s.curve[0] == 1); v.g.setTrack(1); CHECK(v.notes().size() == 1 && v.st().program == 1); CHECK(v.g.signature(1).num == 7 && v.g.dirty());
    const char *bad[] = {"GROOVE 2\nseq 0 2 120 50 240 -1 -1\ntrack 0 0 0 0 0\nn 99999999 1 1 1 1\nend\n", "GROOVE 2\nseq 0 2\ntrack 0 999 0 0 0\nend\n", "GROOVE 2\nseq 5 2\nend\n", "GROOVE 2\nseq 0 2\n", "ciao\n", "GROOVE 2\nseq 0 2\nbar 9 4 4\nend\n"}; for (const char *t : bad) { f = fopen("/tmp/bad.txt", "w"); fputs(t, f); fclose(f); CHECK(!v.g.load("/tmp/bad.txt")); } CHECK(v.st().bpm == 98); }
  { // Q-Link
    Rig r; r.g.turn(0, .5f); for (int c = 0; c < 4; c++) { r.run(.01); const float want[4] = {.5f, .1192f, .8313f, 0.f}; CHECK(fabs(r.b.knob[0][127] - want[c]) < 1e-3f); r.g.nextCurve(0); } }
  { // 16 LEVELS e FULL LEVEL
    Rig r; r.hit(6); r.g.toggleLevels(); r.hit(7); CHECK(r.n(6) == 2 && r.vels[6][1] == .5f); r.g.toggleLevels(); r.g.toggleFull(); r.hit(6, .1f); CHECK(r.vels[6][2] == 1); }
  { // T.C. OFF: la nota resta dove si suona, al tick, non si raddoppia e lo swing non la tocca
    for (int sw = 0; sw < 2; sw++) for (int k = 0; k < 40; k++) { Rig r; r.g.toggleTc(); if (sw) for (int i = 0; i < 16; i++) r.g.addSwing(1); r.g.record(2); r.g.play(true); r.run(.7 + k * .0131); double in = (k % 9) / 9. * 128; double w0 = r.wall(); r.wall() += (in - 64) / 48000; r.g.pad(5, 1); r.wall() = w0; double hit = (r.t + in - 64) / 25.; r.run(.1); r.g.pad(5, 0);
      CHECK(r.notes().size() == 1 && r.notes()[0].free && fabs(r.notes()[0].tick - hit) <= 1.6); CHECK(abs(r.notes()[0].dur - 192) <= 6); int tick = r.notes()[0].tick; r.run(3.2); CHECK(r.n(5) == 1); r.run(4); CHECK(r.n(5) == 2 && near(r.rises[5][1], 192000 + tick * 25, 2)); }
    Rig r; r.g.addStep(-9); r.g.addStep(-1); CHECK(r.st().stepIndex == 0 && r.st().tcOff); r.g.toggleTc(); CHECK(!r.st().tcOff); r.g.toggleTc(); r.g.addStep(1); CHECK(!r.st().tcOff && r.st().stepIndex == 0);
    Rig q; q.g.toggleTc(); q.g.addStep(1); q.g.toggleTc(); q.g.record(2); q.g.play(true); q.run(.01); q.g.pad(1, 1); q.run(.01); q.g.pad(1, 0); q.g.save("/tmp/f.txt"); Rig z; CHECK(z.g.load("/tmp/f.txt") && z.st().tcOff && z.notes().size() == 1 && z.notes()[0].free && z.notes()[0].tick == q.notes()[0].tick); }
  { // correzione offline: forza, swing, shift, ambito, doppioni, annulla
    typedef Groove G; Rig r; r.g.tapNote(0, 0); r.g.tapNote(240, 0); r.g.tapNote(480, 0); r.g.tapNote(4080, 0); G::Correct c = {G::Bars, 0, 0, 240, 100, 66, 240, 0}; CHECK(r.g.correct(c) == 3); std::vector<NoteView> v = r.notes(); CHECK(v[0].tick == 0 && v[1].tick == 316 && v[2].tick == 480 && v[3].tick == 4080 && v[1].free && !v[3].free);
    for (int i = 0; i < 16; i++) r.g.addSwing(1); r.g.play(true); r.run(3); CHECK(near(r.rises[0][1], 316 * 25) && near(r.rises[0][3], (3840 + 316) * 25)); r.g.stop();    // niente doppio swing
    CHECK(r.g.correct(c) == 3 && r.notes()[1].tick == 316);                                                                // ripetere non cambia nulla
    G::Correct back = {G::WholeTrack, 0, 0, 240, 100, 50, 240, 0}; CHECK(r.g.correct(back) == 4); v = r.notes(); CHECK(v[1].tick == 240 && !v[1].free);
    r.g.pickNote(240, 0, false); G::Correct sh = {G::Selected, 0, 0, 0, 100, 50, 240, 13}; CHECK(r.g.correct(sh) == 1 && r.notes()[1].tick == 253 && r.notes()[0].tick == 0); r.g.undo(); CHECK(r.notes()[1].tick == 240);
    G::Correct early = {G::WholeTrack, 0, 0, 0, 100, 50, 240, -30}; r.g.correct(early); CHECK(r.notes()[0].tick == 0 && r.notes()[1].tick == 210); G::Correct none = {G::WholeTrack, 0, 0, 0, 100, 50, 240, 0}; CHECK(r.g.correct(none) == 0);
    Rig q; q.g.tapNote(0, 2); q.g.tapNote(240, 2); q.g.setTrack(9); q.g.tapNote(480, 3); G::Correct all = {G::AllTracks, 0, 0, 960, 100, 50, 240, 0}; CHECK(q.g.correct(all) == 3); q.g.setTrack(0); CHECK(q.notes().size() == 1); q.g.setTrack(9); CHECK(q.notes()[0].tick == 480 || q.notes()[0].tick == 960 || q.notes()[0].tick == 0);
    Rig h; h.g.toggleTc(); h.g.record(2); h.g.play(true); h.run(.55); h.g.pad(0, 1); h.run(.02); h.g.pad(0, 0); h.g.stop(); int t0 = h.notes()[0].tick; G::Correct half = {G::WholeTrack, 0, 0, 240, 50, 50, 240, 0}; h.g.correct(half); int q0 = (t0 + 120) / 240 * 240; CHECK(abs(h.notes()[0].tick - (t0 + q0) / 2) <= 1 && h.notes()[0].free); }
  { // clock per l'ER-301: dritti anche con lo swing, fermi da fermo
    Rig r; for (int i = 0; i < 20; i++) r.g.addSwing(1); r.run(1); for (int c = 0; c < Clocks; c++) CHECK(r.clk[c].empty()); int64_t t0 = r.t; r.g.play(true); r.run(7.99); const int per[Clocks] = {96000, 24000, 12000, 6000, 3000, 8000, 4000, 1000, 0, 192000, 0};
    for (int c = 0; c <= ClockRun; c++) { size_t want = per[c] ? (383500 + per[c] - 1) / per[c] : 1; CHECK(r.clk[c].size() == want); for (size_t i = 0; i < r.clk[c].size(); i++) if (!near(r.clk[c][i] - t0, (int64_t)i * per[c])) { CHECK(!"clock"); break; } } r.g.stop(); r.run(.1); for (int c = 0; c < Clocks; c++) CHECK(!r.lastClk[c]); r.g.play(true); r.run(.1); CHECK(r.clk[8].size() == 2); }
  { Rig r; r.g.tapNote(0, 0); r.g.addBpm(9); r.g.setTrack(3); r.g.clearAll(); GrooveState s = r.st(); CHECK(s.track == 0 && s.bpm == 120 && !s.undo && r.notes().empty() && r.g.dirty()); }
  { // battute: copia, inserisci, cancella, loop, annulla; e trascinamento delle note
    Rig r; r.g.addBars(2); r.g.addBars(1); CHECK(r.st().bars == 4); r.g.tapNote(0, 0); r.g.tapNote(3840, 1); r.g.tapNote(3840 * 2 + 240, 2); r.g.setTrack(7); r.g.tapNote(3840 + 480, 3);
    CHECK(r.g.copyBars(1, 2, 4, 2) == 4 && r.st().bars == 8); r.g.setTrack(0); std::vector<NoteView> v = r.notes(); CHECK(v.size() == 7 && v[3].tick == 4 * 3840 && v[4].tick == 5 * 3840 + 240 && v[5].tick == 6 * 3840 && v[6].tick == 7 * 3840 + 240 && v[6].id == 2); r.g.setTrack(7); v = r.notes(); CHECK(v.size() == 3 && v[1].tick == 4 * 3840 + 480 && v[2].tick == 6 * 3840 + 480); r.g.undo(); CHECK(r.st().bars == 4 && r.notes().size() == 1);
    r.g.setTrack(0); CHECK(r.g.copyBars(0, 0, 0, 1) == 1); v = r.notes(); CHECK(v.size() == 4 && v[0].tick == 0 && v[1].tick == 3840 && v[2].tick == 7680); r.g.undo();
    CHECK(r.g.copyBars(0, 1, 1, 1) == 2); v = r.notes(); CHECK(v.size() == 5 && v[0].tick == 0 && v[1].tick == 3840 && v[2].tick == 7680 && v[2].id == 1 && v[3].tick == 11520 && v[3].id == 1); r.g.undo();       // destinazione dentro l'originale
    r.g.addLoopFrom(2); r.g.addLoopTo(3 - r.st().bars); CHECK(r.st().loopFrom == 2 && r.st().loopTo == 2); CHECK(r.g.insertEmpty(1, 2) == 2); CHECK(r.st().loopFrom == 4 && r.st().loopTo == 4); v = r.notes(); CHECK(v[0].tick == 0 && v[1].tick == 3 * 3840); CHECK(r.g.deleteRange(1, 2) == 2 && r.st().loopFrom == 2); CHECK(r.g.deleteRange(2, 2) == 1 && r.st().loopFrom == -1 && r.notes().size() == 2);
    CHECK(!r.g.deleteRange(0, 2) && !r.g.copyBars(0, 3, 0, 1) && !r.g.copyBars(0, 0, 0, 2000) && !r.g.insertEmpty(9, 1)); int c[4]; r.g.barNotes(c, 4); CHECK(c[0] == 1 && c[1] == 2 && c[2] == 0);
    Rig d; d.g.tapNote(0, 0); d.g.tapNote(480, 0); d.g.tapNote(480, 1); d.g.pickNote(0, 0, false); d.g.beginDrag(); CHECK(d.g.moveSelection(1, 0, true) && d.g.moveSelection(1, 0, true) && !d.g.moveSelection(0, -1, true)); CHECK(d.notes().size() == 3); d.g.dropSelection(); v = d.notes(); CHECK(v.size() == 2 && v[0].tick == 480 && v[1].tick == 480); d.g.undo(); CHECK(d.notes().size() == 3 && d.notes()[0].tick == 0); d.g.undo(); CHECK(d.notes().size() == 2); }
  // clock con lo swing: cade dove si sentono le note, quello dritto non si muove, e i colpi sono sempre altrettanti
  for (int grid = 0; grid < 2; grid++) for (int sw : {50, 58, 66, 75}) {
    Rig r; if (grid) r.g.toggleSwingGrid(); r.g.addSwing(sw - 50); r.g.addStep(-9); r.g.addStep(3); for (int i = 0; i < 32; i++) r.g.tapNote(i * 240, 0);
    struct Hit { double at; int kind, value; }; std::vector<Hit> got[2]; auto run = [&](double sec) { for (int64_t end = r.t + (int64_t)(sec * 48000); r.t < end;) { const int64_t t = r.t; r.run(127 / 48000.); int n; const ClockHit *c = r.g.clock(n); for (int k = 0; k < n; k++) for (int w = 0; w < 2; w++) if (c[k].which >> w & 1) got[w].push_back({(double)(t + c[k].frame), c[k].kind, c[k].value}); } };
    r.g.play(true); run(3.99); CHECK(r.n(0) == 32 && r.clk[12].size() == 32 && r.clk[3].size() == 32 && r.clk[11].size() == 16 && r.clk[13].size() == 64 && r.clk[14].size() == 192);
    for (size_t i = 0; i < 32 && i < r.clk[12].size(); i++) CHECK(near(r.clk[12][i], r.rises[0][i]) && near(r.clk[3][i] - r.clk[3][0], (int64_t)i * 6000) && (i & 1 || near(r.clk[11][i / 2], r.rises[0][i])));
    for (int w = 0; w < 2; w++) { CHECK(got[w].size() == 193 && got[w][0].kind == ClockStart); for (size_t i = 1; i < got[w].size(); i++) { CHECK(got[w][i].kind == ClockTick); if (w && (i - 1) % 6 == 0) CHECK(near(got[w][i].at, r.rises[0][(i - 1) / 6])); if (!w) CHECK(near(got[w][i].at - got[w][1].at, (int64_t)(i - 1) * 1000)); } }
    // cambiando swing, griglia, sequenza e giro mentre suona non si perde e non si aggiunge un colpo
    for (int k = 0; k < 40; k++) { run(.173); r.g.addSwing(k % 3 ? 7 : -19); if (k % 5 == 0) r.g.toggleSwingGrid(); if (k % 7 == 0) r.g.addLoopFrom(k & 1 ? 1 : -1); if (k == 20) r.g.addSwing(-30); if (k == 25) r.g.addSwing(16); if (k == 38) r.g.addSwing(-30); } run(.5);
    CHECK(abs((int)got[0].size() - (int)got[1].size()) <= 1); bool fine = true; double last = 0; for (size_t i = 1; i < got[1].size(); i++) { fine &= got[1][i].kind == ClockTick && (i == 1 || got[1][i].at > last); last = got[1][i].at; } CHECK(fine);
    // partenza a meta': posizione, e CONTINUE proprio prima di un sedicesimo
    r.g.stop(); run(.1); r.g.locate(500); if (sw > 50) r.g.addSwing(sw - 50); for (int w = 0; w < 2; w++) got[w].clear(); r.g.play(false); run(1); for (int w = 0; w < 2; w++) { size_t k = 0; while (k < got[w].size() && got[w][k].kind != ClockPosition) k++; CHECK(k < got[w].size() && got[w][k].value >= 2 && got[w][k].value <= 3); while (k < got[w].size() && got[w][k].kind != ClockContinue) k++; CHECK(k + 1 < got[w].size() && got[w][k + 1].kind == ClockTick && got[w][k + 1].at == got[w][k].at); } }
  Groove::now = [] { return clock() / (double)CLOCKS_PER_SEC; }; Rig::real() = true;
  { // keygroup: i pad sono una tastiera, piu' note insieme, ognuna con il suo rilascio; si registrano come note
    Rig r; r.g.setProgram(FirstKeygroup + 1); GrooveState s; r.g.state(s); int lo = 12 * (s.octave + 1) + 16 * s.bank; std::vector<DrumHit> h; auto go = [&](int n) { for (int i = 0; i < n; i++) { r.g.process(128, r.b); int c; const DrumHit *d = r.g.drums(c); h.insert(h.end(), d, d + c); Rig::wall() += 128 / 48000.; } };
    r.g.pad(0, .5f); r.g.pad(4, .7f); r.g.pad(7, .9f); go(4); CHECK(h.size() == 3 && h[1].program == DrumPrograms + 1 && h[0].pad == lo && h[1].pad == lo + 4 && h[2].vel == .9f); r.g.pad(4, 0); go(4); CHECK(h.size() == 4 && h[3].pad == lo + 4 && h[3].vel == 0); r.g.pad(0, 0); r.g.pad(7, 0); go(4); CHECK(h.size() == 6);
    r.g.state(s); CHECK(s.padSelected == lo + 7 && isMelodic(s.program) && !isDrum(s.program) && topNote(s.program) == 127); CHECK(r.g.tapNote(0, 100) && r.g.tapNote(0, 104)); h.clear(); r.g.play(true); go(40); r.g.stop(); go(4); int on = 0, off = 0; for (auto &x : h) { (x.vel > 0 ? on : off)++; CHECK(x.pad == 100 || x.pad == 104 || x.program < 0); } CHECK(on == 2 && off >= 1);
    CHECK(r.g.save("/tmp/kg.txt")); static Groove g2(48000); CHECK(g2.load("/tmp/kg.txt")); g2.state(s); CHECK(s.program == FirstKeygroup + 1); r.g.setProgram(Programs); r.g.state(s); CHECK(s.program == FirstKeygroup + 1); }
  { // comandi casuali da due thread durante l'audio: nessuna nota appesa, nessun errore di memoria
    Rig r; std::atomic<int> done(0); pthread_t th[2]; struct A { Groove *g; std::atomic<int> *d; unsigned s; } a[2] = {{&r.g, &done, 7}, {&r.g, &done, 99}};
    for (int k = 0; k < 2; k++) pthread_create(&th[k], 0, [](void *p) -> void * { A *a = (A *)p; Groove *g = a->g; unsigned &s = a->s; static thread_local GrooveState gs; static thread_local NoteView nv[512]; TrackView tv; SeqView sv; for (int i = 0; i < 40000; i++) { int x = rand_r(&s) % 16, y = rand_r(&s) % 200 - 100; float v = rand_r(&s) & 1; int d = v ? 1 : -1;
      switch (rand_r(&s) % 71) { case 0: g->play(v); break; case 1: g->stop(); break; case 2: case 3: g->record(1 + (x & 1)); break; case 4: g->setPadMode(x % 5); break; case 5: g->addBars(d); break; case 6: g->addNumerator(d); break; case 7: g->addDenominator(d); break; case 8: g->addStep(d); break;
        case 9: g->tapNote(rand_r(&s) % 9000, x); break; case 10: g->select(x); break; case 11: g->addWhen(1); break; case 12: g->rest(); break; case 13: g->back(); break; case 14: g->setErase(v && x < 3); break; case 15: g->setRepeat(v); break; case 16: g->latchNext(v && x < 4); break; case 17: g->undo(); break; case 18: g->redo(); break;
        case 19: g->selectRect(0, rand_r(&s) % 9000, 0, 100, v); break; case 20: case 21: g->nudge(x % 4, y); break; case 22: g->moveSelection(d, x % 3 - 1); break; case 23: g->copyNotes(); break; case 24: g->pasteNotes(); break; case 25: g->deleteNotes(); break; case 26: if (x < 3) g->freeze(); break; case 27: if (x < 3) g->doubleSequence(); break;
        case 28: g->insertBar(x % 4); break; case 29: g->deleteBar(x % 4); break; case 30: g->setTrack(x % 5); break; case 31: g->addProgram(d); break; case 32: g->copyTrack(x % 5); break; case 33: if (!x) g->clearTrack(); break; case 34: g->transpose(d); break; case 35: g->quantize(50); break; case 36: g->addSwing(y); break; case 37: g->toggleSwingGrid(); break;
        case 38: g->addLoopFrom(d); break; case 39: g->addLoopTo(d); break; case 40: g->loopHere(v); break; case 41: g->copySequence(x); break; case 42: if (!x) g->clearSequence(); break; case 43: g->toggleSolo(x % 5); break; case 44: g->state(gs); g->notes(nv, 512, 0, 99999); g->trackView(x, tv); g->seqView(x, sv); break; case 45: g->moveCursor(d); break;
        case 46: g->setField(rand_r(&s) % 40 * 240, x, x % 4, .5f); break; case 47: g->addBpm(y / 10.); break; case 48: g->toggleTempoSource(); break; case 49: g->toggleLevels(); break; case 50: g->muteAll(); g->unmuteAll(); break; case 51: g->sudden(); break; case 52: g->toggleHold(); break; case 53: if (x < 2) { g->save(a->s & 1 ? "/tmp/r1.txt" : "/tmp/r2.txt"); } break; case 65: g->copyBars(x % 3, x % 3 + x % 2, x % 4, 1 + x % 2); break; case 66: g->insertEmpty(x % 3, 1 + x % 3); break; case 67: case 68: g->deleteRange(x % 3, x % 3 + x % 4); break; case 69: g->beginDrag(); g->moveSelection(x - 5, y % 3 - 1, true); g->dropSelection(); break; case 70: { static thread_local int c[128]; g->barNotes(c, 128); } break; case 55: g->toggleTc(); break; case 56: { Groove::Correct c = {x % 4, x % 3, x % 5, x & 1 ? 240 : 0, y + 100, 50 + x, x & 2 ? 480 : 240, y}; g->correct(c); } break; case 57: if (x == 3) g->clearAll(); break; case 54: if (!x) g->load("/tmp/g.txt"); break; default: g->pad(x, v); } } ++*a->d; return 0; }, &a[k]);
    while (done < 2) r.run(.01); for (int k = 0; k < 2; k++) pthread_join(th[k], 0); r.g.latchNext(false); r.g.setRepeat(false); r.g.setPadMode(Groove::Play); r.g.stop(); for (int i = 0; i < 16; i++) { r.g.pad(i, 0); } r.g.stop(); r.run(.1); int hung = 0; for (int i = 0; i < 24; i++) hung += r.last[i]; CHECK(!hung); CHECK(r.g.save("/tmp/r.txt")); Rig q; CHECK(q.g.load("/tmp/r.txt")); }
  printf("groove: %d checks, %d failed\n", checks, fails); return fails != 0;
}
