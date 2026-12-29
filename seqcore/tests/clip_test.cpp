// Prove delle tracce AUDIO, lato sequencer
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

struct Hit { int64_t t; int slot, take; int64_t from, to, skip; };
struct Tape : Rig {
  std::vector<Hit> hits; int64_t start = -1, end = -1; int take = 0; unsigned mask = 0;
  void go(double sec) { for (int64_t stop = t + (int64_t)(sec * 48000 + .5); t < stop; t += 128) { g.process(128, b); wall() += 128 / 48000.; int n; const AudioHit *h = g.audio(n); for (int i = 0; i < n; i++) hits.push_back({t + h[i].frame, h[i].slot, h[i].clip.take, h[i].clip.from, h[i].clip.to, h[i].skip}); const Taping &q = g.tape(); if (q.from >= 0) start = t + q.from, take = q.take; if (q.to >= 0) end = t + q.to; mask = g.audioMask(); } }
  std::vector<ClipView> clips() { static ClipView v[256]; int n = g.clips(v, 256); return std::vector<ClipView>(v, v + n); }
  std::vector<Hit> on() { std::vector<Hit> o; for (auto &h : hits) if (h.take) o.push_back(h); return o; }
};
int main() {
  const double per = 48000 * 60 / (120. * PPQ);       // 25 campioni per tick
  { // lay: accorcia, divide, cancella
    Track t; auto C = [](int take, int tick, int64_t a, int64_t b) { Clip c = {take, tick, a, b, 0, 0, 1}; return c; };
    t.lay(C(1, 0, 0, 96000), per); t.lay(C(2, 960, 500, 24500), per); CHECK(t.clips.size() == 3 && t.clips[0].to == 24000 && t.clips[1].take == 2 && t.clips[2].tick == 1920 && t.clips[2].from == 48000 && t.clips[2].to == 96000);
    t.lay(C(3, 0, 0, 96000), per); CHECK(t.clips.size() == 1 && t.clips[0].take == 3); t.lay(C(4, 3000, 0, 48000), per); CHECK(t.clips.size() == 2 && t.clips[0].to == 75000); t.lay(C(5, 3840, 0, 100), per); CHECK(t.clips.size() == 4 - 0 && t.clips[1].take == 4); }
  { // registrazione: START senza conteggio, esatta al campione, si chiude a fine giro e si risente
    Tape r; r.g.setTrack(3); r.g.setProgram(FirstAudio + 2); r.g.offerTake(7, 508); r.g.record(1); r.go(.1); CHECK(r.start < 0 && r.st().rec == 1); r.g.play(true); const int64_t t0 = r.t; r.go(4.2);
    CHECK(r.start == t0 && r.take == 7 && near(r.end - t0, 192000, 1)); auto c = r.clips(); CHECK(c.size() == 1 && c[0].clip.take == 7 && c[0].clip.tick == 0 && c[0].clip.from == 508 && near(c[0].clip.to, 192508, 1)); CHECK(r.st().rec == 0);
    auto h = r.on(); CHECK(h.size() == 1 && h[0].slot == 2 && near(h[0].t - t0, 192000, 1) && h[0].skip == 0 && r.mask & 4); r.go(4); CHECK(r.on().size() == 2);
    r.g.undo(); CHECK(r.clips().empty()); r.g.redo(); CHECK(r.clips().size() == 1); r.g.stop(); r.go(.01); CHECK(r.hits.back().take == 0); }
  { // a meta': punch in e out, con conteggio, e STOP
    Tape r; r.g.setTrack(1); r.g.setProgram(FirstAudio); r.g.offerTake(1, 0); r.g.play(true); const int64_t t0 = r.t; r.go(1.003); r.g.record(2); r.go(.5); const int64_t a = r.start; CHECK(a > t0 + 48000); r.g.record(2); r.go(.1); auto c = r.clips(); CHECK(c.size() == 1);
    CHECK(fabs((c[0].clip.tick * per - c[0].clip.from) - (a - t0)) < 1.5); CHECK(near(c[0].clip.to, r.end - a, 1)); r.g.offerTake(2, 0); r.g.record(2); r.go(.2); r.g.stop(); r.go(.1); c = r.clips(); CHECK(c.size() == 2 && c[1].clip.take == 2 && near(c[1].clip.to, r.end - r.start, 1) && r.st().rec == 0);
    r.g.offerTake(3, 0); r.g.toggleCountIn(); r.g.record(1); r.g.play(true); const int64_t t1 = r.t; r.go(1.9); CHECK(r.start < t1); r.go(.3); CHECK(near(r.start - t1, 96000, 26)); r.g.stop(); r.go(.1); c = r.clips(); CHECK(c[0].clip.take == 3 && c[0].clip.tick == 0); }
  { // senza file pronto non si registra; le note restano fuori; niente step recording
    Tape r; r.g.setProgram(FirstAudio); r.g.record(1); r.hit(3); CHECK(r.notes().empty() && r.st().tick == 0); r.g.play(true); r.go(1); CHECK(r.start < 0 && r.clips().empty()); r.g.stop(); r.g.setTrack(2); r.g.record(1); r.hit(0); CHECK(r.notes().size() == 1); r.g.setTrack(0); CHECK(r.st().rec == 1); r.hit(0); CHECK(r.clips().empty() && r.notes().empty()); }
  { // riproduzione: da meta', loop di battute, salto di sequenza, muto e solo
    Tape r; r.g.setProgram(FirstAudio); CHECK(r.g.clipAdd(5, 1000, 1000 + 144000, 960) == 0); r.g.play(true); const int64_t t0 = r.t; r.go(4.1); auto h = r.on(); CHECK(h.size() == 1 && h[0].t - t0 == 24000 && h[0].from == 1000 && h[0].skip == 0); r.g.stop(); r.go(.01); r.hits.clear();
    r.g.locate(1920); r.g.play(false); r.go(.1); h = r.on(); CHECK(h.size() == 1 && near(h[0].skip, 24000, 1)); r.g.toggleMute(0); r.go(.01); CHECK(!(r.mask & 1)); r.g.toggleMute(0); r.go(.01); CHECK(r.mask & 1); r.g.toggleSolo(5); r.go(.01); CHECK(!(r.mask & 1)); r.g.toggleSolo(5); r.g.stop(); r.go(.01);
    r.g.addLoopFrom(2); r.hits.clear(); r.g.play(true); r.go(4.05); h = r.on(); CHECK(h.size() == 3 && near(h[0].skip, 72000, 1) && near(h[1].skip, 72000, 1)); r.g.select(1); r.go(.01); r.g.sudden(); r.go(.05); CHECK(r.hits.back().take == 0 && r.st().sequence == 1); r.g.stop(); }
  { // modifiche
    Tape r; r.g.setProgram(FirstAudio); r.g.clipAdd(5, 0, 96000, 0); CHECK(r.g.clipCut(1920) == 1); auto c = r.clips(); CHECK(c.size() == 2 && c[0].clip.to == 48000 && c[1].clip.from == 48000 && c[1].clip.tick == 1920); CHECK(r.g.clipCut(1920) == -1 && r.g.clipCut(7000) == -1);
    CHECK(r.g.clipMove(1, 5760) == 1); c = r.clips(); CHECK(c[1].clip.tick == 5760 && fabs(c[1].end - 7680) < .01); CHECK(r.g.clipMove(0, 5760) == 0); c = r.clips(); CHECK(c.size() == 1 && c[0].clip.from == 0); r.g.undo(); CHECK(r.clips().size() == 2);
    CHECK(r.g.clipEdit(0, Groove::ClipStart, 12000) == 0); c = r.clips(); CHECK(c[0].clip.tick == 480 && c[0].clip.from == 12000 && c[0].clip.to == 48000); r.g.clipEdit(0, Groove::ClipStart, -99999); c = r.clips(); CHECK(c[0].clip.tick == 0 && c[0].clip.from == 0);
    r.g.clipEdit(0, Groove::ClipIn, 5000); r.g.clipEdit(0, Groove::ClipOut, 100000); c = r.clips(); CHECK(c[0].clip.in == 5000 && c[0].clip.out == 43000); r.g.clipEdit(0, Groove::ClipGain, 0, -6); CHECK(fabs(r.clips()[0].clip.gain - .501f) < .01); r.g.clipEdit(0, Groove::ClipEnd, -10000); CHECK(r.clips()[0].clip.to == 38000);
    r.g.clipCopy(0); CHECK(r.g.clipPaste(2880) == 1); CHECK(r.clips().size() == 3); r.g.clipDelete(1); CHECK(r.clips().size() == 2);
    // battute: copia, inserisci, cancella, raddoppia; salva e rileggi
    CHECK(r.g.copyBars(0, 0, 2, 1) == 1); c = r.clips(); CHECK(c.size() == 3 && c[2].clip.tick == 7680); CHECK(r.g.insertEmpty(0, 1)); c = r.clips(); CHECK(c[0].clip.tick == 3840); CHECK(r.g.deleteRange(0, 0)); c = r.clips(); CHECK(c[0].clip.tick == 0); r.g.doubleSequence(); CHECK(r.clips().size() == 6 && r.st().bars == 6);
    CHECK(r.g.save("/tmp/clip.txt")); Tape z; CHECK(z.g.load("/tmp/clip.txt")); auto d = z.clips(); c = r.clips(); CHECK(d.size() == c.size()); for (size_t i = 0; i < d.size(); i++) CHECK(d[i].clip.take == c[i].clip.take && d[i].clip.tick == c[i].clip.tick && d[i].clip.from == c[i].clip.from && d[i].clip.to == c[i].clip.to && d[i].clip.in == c[i].clip.in && fabs(d[i].clip.gain - c[i].clip.gain) < 1e-3);
    std::vector<int> u; r.g.usedTakes(u); CHECK(u.size() == 1 && u[0] == 5); }
  { // 999 battute, e la song che diventa sequenza
    Tape r; CHECK(r.g.insertEmpty(2, 997) == 997 && r.g.bars() == 999 && !r.g.insertEmpty(0, 1)); r.g.addBars(1); CHECK(r.g.bars() == 999); CHECK(r.g.save("/tmp/long.txt")); Rig z; CHECK(z.g.load("/tmp/long.txt") && z.g.bars() == 999);
    Tape q; q.g.setProgram(FirstAudio); q.g.clipAdd(5, 0, 400000, 0); Song s; s.steps.push_back({0, 3, false, 0}); q.g.setSong(0, s); CHECK(q.g.songToSequence(0, 4) == 4); q.g.select(4); auto c = q.clips(); CHECK(c.size() == 3 && c[1].clip.tick == 7680 && c[1].clip.to == 192000 && q.g.bars() == 6); }
  { // che cosa leggere prima
    Tape r; r.g.setProgram(FirstAudio); r.g.clipAdd(5, 0, 96000, 0); r.g.clipAdd(6, 0, 96000, 3840); static AudioWant w[256]; int n = r.g.ahead(w, 256); CHECK(n > 0 && w[0].take == 5 && w[0].from == 0); r.g.play(true); r.go(3); n = r.g.ahead(w, 256); CHECK(w[0].take == 6 && w[0].from >= 47000 && w[0].from <= 48000); bool wrap = false; for (int i = 0; i < n; i++) wrap |= w[i].take == 5 && w[i].from == 0; CHECK(wrap); r.g.stop(); }
  printf("clip: %d checks, %d failed\n", checks, fails); return fails != 0;
}
