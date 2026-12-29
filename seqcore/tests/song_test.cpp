// Prove della song: ordine, ripetizioni, muti, fine e giro, modifiche mentre suona, posizione, conversione, file
#include <od/groove/Groove.h>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <pthread.h>
#include <atomic>
using namespace seq;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
static double wall = 100;
struct Rig {
  Groove g; float buf[90][128]; Groove::Buffers b; int64_t frame = 0; std::vector<std::pair<double, int>> hits; std::vector<std::pair<int, int>> clk;
  Rig() : g(48000) { int k = 0; for (int i = 0; i < 16; i++) { b.gate[i] = buf[k++]; b.vel[i] = buf[k++]; } for (int i = 0; i < 8; i++) { b.keyCv[i] = buf[k++]; b.keyGate[i] = buf[k++]; b.keyVel[i] = buf[k++]; } for (int i = 0; i < 4; i++) b.knob[i] = buf[k++]; b.click = buf[k++]; for (int i = 0; i < Clocks; i++) b.clock[i] = buf[k++]; g.toggleCountIn();
    // sequenza n: una battuta, nota 60+n sul primo movimento in traccia 1, nota 40+n sul secondo in traccia 2
    for (int n = 0; n < 4; n++) { g.select(n); g.addBars(-1); g.setTrack(0); g.setProgram(FirstMidi); g.tapNote(0, 60 + n); g.setTrack(1); g.setProgram(FirstMidi + 1); g.tapNote(960, 40 + n); } g.select(0); g.setTrack(0); }
  void run(double bars) { for (int i = 0, n = (int)(bars * 750 + .5); i < n; i++) { g.process(128, b); int c; const MidiHit *m = g.midi(c); for (int k = 0; k < c; k++) if (m[k].kind == MidiNote && m[k].value > 0) hits.push_back({(frame + m[k].frame) / 96000., m[k].id}); const ClockHit *q = g.clock(c); for (int k = 0; k < c; k++) if (q[k].kind != ClockTick) clk.push_back({q[k].kind, q[k].value}); frame += 128; wall += 128 / 48000.; } }
  std::vector<int> ids(int lo, int hi) { std::vector<int> v; for (auto &h : hits) if (h.second >= lo && h.second < hi) v.push_back(h.second); return v; }
  GrooveState st() { GrooveState s; g.state(s); return s; }
};
typedef std::vector<int> V;
static std::atomic<bool> go(true);
static void *hammer(void *p) { Rig *r = (Rig *)p; unsigned q = 8; while (go) { Song s = r->g.song(0); switch (rand_r(&q) % 7) { case 0: s.steps.push_back({(int)(rand_r(&q) % 4), 1, (rand_r(&q) & 1) != 0, rand_r(&q)}); break; case 1: if (!s.steps.empty()) s.steps.erase(s.steps.begin() + rand_r(&q) % s.steps.size()); break; case 2: s.loopTo = (int)(rand_r(&q) % 5) - 1; break; case 3: r->g.play(rand_r(&q) & 1); break; case 4: if (!(rand_r(&q) % 4)) r->g.stop(); break; case 5: r->g.songCue(rand_r(&q) % 4); r->g.toggleMute(1); break; default: r->g.setSongOn(rand_r(&q) & 1); r->g.select(rand_r(&q) % 4); } r->g.setSong(0, s); r->st(); } return 0; }
int main() {
  Groove::now = [] { return wall; };
  { Rig r; Song s; s.name = "Prova"; s.steps = {{0, 2, false, 0}, {1, 1, false, 0}, {0, 1, true, 1}, {3, 3, true, 2}}; r.g.setSong(0, s); r.g.play(true); r.run(3); CHECK(r.ids(60, 70) == (V{60, 60, 60})); r.g.stop(); r.g.stop(); r.run(.1); r.hits.clear(); r.frame = 0; r.g.setSongOn(true); CHECK(r.st().songOn && !r.st().songPlays); r.clk.clear(); r.g.play(true); r.run(.1); CHECK(r.st().songPlays && r.st().songStep == 0 && r.st().songReps == 2); r.run(8);
    CHECK(r.ids(60, 70) == (V{60, 60, 61, 63, 63, 63})); CHECK(r.ids(40, 50) == (V{40, 40, 41, 40})); for (auto &h : r.hits) CHECK(fabs(h.first * 4 - round(h.first * 4)) < .002); CHECK(fabs(r.hits.back().first - 6) < .001);
    CHECK(!r.g.running() && !r.st().songPlays && r.st().songStep == 0 && r.st().sequence == 0); int stops = 0; for (auto &c : r.clk) stops += c.first == ClockStop; CHECK(stops == 1);
    // giro: finita, si torna al passo indicato
    s.loopTo = 1; r.g.setSong(0, s); r.hits.clear(); r.g.play(true); r.run(9.1); CHECK(r.ids(60, 70) == (V{60, 60, 61, 63, 63, 63, 61, 63})); CHECK(r.st().songStep == 3 && r.st().songRep == 0);
    // STOP a meta' e PLAY: si riprende da li', con la posizione giusta per chi segue il clock
    r.g.stop(); r.run(.1); r.hits.clear(); r.clk.clear(); r.g.play(false); r.run(1); CHECK(r.ids(60, 70) == (V{63})); CHECK(!r.clk.empty() && r.clk[0].first == ClockPosition && abs(r.clk[0].second - (4 * 16 + 2)) <= 1); r.g.stop(); r.g.stop(); CHECK(r.st().songStep == 0 && r.st().sequence == 0);
    // da un passo scelto
    r.run(.1); r.g.songCue(2); r.hits.clear(); r.g.play(false); r.run(1.1); CHECK(r.ids(60, 70) == (V{63})); CHECK(r.ids(40, 50) == (V{40})); }
  // la sequenza con un loop suona intera; NEXT SEQ non disturba; HOLD ripete finche' si vuole
  { Rig r; r.g.addBars(1); r.g.tapNote(3840, 65); r.g.addLoopFrom(1); Song s; s.steps = {{0, 1, false, 0}, {1, 1, false, 0}}; r.g.setSong(0, s); r.g.setSongOn(true); r.g.play(true); r.run(.5); r.g.select(3); r.g.toggleHold(); r.run(4); CHECK(r.ids(60, 70) == (V{60, 65, 60, 65, 60})); r.g.toggleHold(); r.run(3); CHECK(r.ids(60, 70) == (V{60, 65, 60, 65, 60, 65, 61})); CHECK(!r.g.running()); }
  // modifiche mentre suona: aggiungere in fondo, togliere tutto; i muti toccati restano nel passo
  { Rig r; Song s; s.steps = {{0, 1, true, 0}}; r.g.setSong(0, s); r.g.setSongOn(true); r.g.play(true); r.run(.1); r.g.toggleMute(1); CHECK(r.g.song(0).steps[0].mutes == 2 && r.st().trackMuted[1]); s = r.g.song(0); s.steps.push_back({2, 2, false, 0}); r.g.setSong(0, s); r.run(2.2); CHECK(r.ids(60, 70) == (V{60, 62, 62}) && r.ids(40, 50) == (V{42, 42})); r.g.setSong(0, Song()); r.run(1.2); CHECK(!r.g.running()); r.g.play(true); r.run(.1); CHECK(r.g.running() && !r.st().songPlays); r.g.stop(); TrackView v; r.g.trackView(1, v); CHECK(!v.muted); }
  // orologio esterno: posizione dentro la song
  { Rig r; Song s; s.steps = {{0, 2, false, 0}, {1, 1, false, 0}, {2, 1, false, 0}}; r.g.setSong(0, s); r.g.setSongOn(true); r.g.cue(2 * 16 + 4); CHECK(r.st().songStep == 1 && r.st().sequence == 1 && r.st().tick == 960); r.g.cue(16); CHECK(r.st().songStep == 0 && r.st().songRep == 1); r.g.cue(9999); CHECK(r.st().songStep == 2); r.g.cue(0); r.g.follow(true); r.run(3.1); CHECK(r.ids(60, 70) == (V{60, 60, 61, 62})); }
  // con il tempo delle sequenze
  { Rig r; r.g.toggleTempoSource(); r.g.select(1); r.g.addBpm(120); r.g.select(0); Song s; s.steps = {{0, 1, false, 0}, {1, 2, false, 0}, {0, 1, false, 0}}; r.g.setSong(0, s); r.g.setSongOn(true); r.frame = 0; r.hits.clear(); r.g.play(true); r.run(3); double t[4]; int n = 0; for (auto &h : r.hits) if (h.second >= 60 && n < 4) t[n++] = h.first; CHECK(n == 4 && fabs(t[1] - 1) < .002 && fabs(t[2] - 1.5) < .002 && fabs(t[3] - 2) < .002); }
  // conversione: le stesse note negli stessi istanti
  { Rig r; r.g.select(1); r.g.setTrack(0); r.g.addSwing(12); r.g.tapNote(240, 70); r.g.addNumerator(-1); r.g.select(0); Song s; s.name = "Tutta"; s.steps = {{0, 2, false, 0}, {1, 2, true, 2}, {2, 1, true, 1}}; r.g.setSong(0, s); r.g.setSongOn(true); r.frame = 0; r.hits.clear(); r.g.play(true); r.run(5); auto a = r.hits; bool mixed; const int to = r.g.songToSequence(&mixed); CHECK(to == 4 && !mixed); SeqView v; r.g.seqView(to, v); CHECK(v.bars == 5 && !strcmp(v.name, "Tutta")); r.g.setSongOn(false); r.g.select(to); r.run(.01); r.frame = 0; r.hits.clear(); r.g.play(true); r.run(4.4); CHECK(a.size() == r.hits.size()); for (size_t i = 0; i < a.size() && i < r.hits.size(); i++) CHECK(a[i].second == r.hits[i].second && fabs(a[i].first - r.hits[i].first) < .001); r.g.stop(); r.g.undo(); r.g.seqView(to, v); CHECK(!v.used); s.steps[0].reps = 99, s.steps[1].reps = 99; for (int i = 0; i < 10; i++) s.steps.push_back(s.steps[0]); r.g.setSong(0, s); CHECK(r.g.songToSequence() == -2); r.g.setSong(0, Song()); CHECK(r.g.songToSequence() == -3); }
  // una traccia che cambia program: ogni nota col suo
  { Rig r; r.g.select(1); r.g.setTrack(0); r.g.setProgram(FirstMidi + 5); r.g.select(0); Song s; s.steps = {{0, 1, false, 0}, {1, 1, false, 0}, {0, 1, false, 0}, {1, 1, false, 0}}; r.g.setSong(0, s); bool mixed; const int to = r.g.songToSequence(&mixed); CHECK(to >= 0 && !mixed); r.g.select(to); r.g.play(true); std::vector<std::pair<int, int>> who; for (int i = 0; i < 3100; i++) { r.g.process(128, r.b); int c; const MidiHit *m = r.g.midi(c); for (int k = 0; k < c; k++) if (m[k].kind == MidiNote && m[k].value > 0 && m[k].id >= 60 && who.size() < 4) who.push_back({m[k].id, m[k].program}); } CHECK(who == (std::vector<std::pair<int, int>>{{60, 0}, {61, 5}, {60, 0}, {61, 5}})); }
  // file
  { Rig r; Song s; s.name = "Uno due"; s.loopTo = 1; s.steps = {{0, 2, false, 0}, {63, 99, true, ~0ull}, {5, 200, false, 0}, {99, 0, false, 0}}; r.g.setSong(7, s); r.g.selectSong(7); r.g.setSongOn(true); CHECK(r.g.save("/tmp/song.txt")); Rig q; CHECK(q.g.load("/tmp/song.txt")); Song t = q.g.song(7); CHECK(t.name == "Uno due" && t.loopTo == 1 && t.steps.size() == 4 && t.steps[1].seq == 63 && t.steps[1].own && t.steps[1].mutes == ~0ull && t.steps[2].reps == 99 && t.steps[3].seq == 63 && t.steps[3].reps == 1); CHECK(q.st().songOn && q.st().song == 7); q.g.clearAll(); CHECK(!q.st().songOn && q.g.song(7).steps.empty()); }
  { Rig r; r.g.setSongOn(true); pthread_t t; pthread_create(&t, 0, hammer, &r); r.run(30); go = false; pthread_join(t, 0); r.g.stop(); r.run(.1); CHECK(!r.g.running()); }
  printf("song: %d checks, %d failed\n", checks, fails); return fails != 0;
}
