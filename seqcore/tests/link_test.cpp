// Prove di Link. Senza argomenti: sessione finta, orologio finto. Con "vero": due istanze della libreria di Ableton sulla rete
#include <od/midi/Midi.h>
#ifdef VERO
#include <emu/LinkPeer.h>
#endif
#include <cstdio>
#include <cmath>
#include <cstring>
#include <unistd.h>
using namespace seq;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
static double wall = 100;
// Una linea del tempo comune, come quella di Link: beat = base + (t - t0) * bpm / 60
struct World { double base = 0.37, t0 = 0, bpm = 120; bool play = false; int others = 1; double at(double t) const { return base + (t - t0) * bpm / 60; } void set(double b, double t) { base = at(t), t0 = t, bpm = b; } };
struct Fake : midi::Session { World &w; double shift = 0; Fake(World &x) : w(x) {} State look(double t, double) override { return {w.at(t) + shift, w.bpm, w.play, w.others}; } void tempo(double b, double t) override { w.set(b, t); }
  void align(double beat, double t, double q) override { if (!w.others) { w.base = beat, w.t0 = t; shift = 0; return; } double d = beat - w.at(t) - shift; shift += q * floor(d / q + .5); } void playing(bool on, double) override { w.play = on; } };
struct Rig {
  Groove g; midi::Hub h; float buf[90][128]; Groove::Buffers b; double next; std::vector<double> hits; int clocks[5] = {0};
  Rig(midi::Session *s) : g(48000), next(wall) { int k = 0; for (int i = 0; i < 16; i++) { b.gate[i] = buf[k++]; b.vel[i] = buf[k++]; } for (int i = 0; i < 8; i++) { b.keyCv[i] = buf[k++]; b.keyGate[i] = buf[k++]; b.keyVel[i] = buf[k++]; } for (int i = 0; i < 4; i++) b.knob[i] = buf[k++]; b.click = buf[k++]; for (int i = 0; i < Clocks; i++) b.clock[i] = buf[k++];
    h.groove = &g; h.session = s; h.setSyncFrom("LINK"); g.toggleCountIn(); g.setProgram(FirstMidi); g.tapNote(0, 60); for (int i = 1; i < 8; i++) g.tapNote(i * 960, 60 + (i % 4 == 0 ? 0 : 1)); }
  // l'istante in cui la nota 60 (inizio battuta) si sentira'
  void block() { ExtSync x; h.before(midi::Hub::now(), 128, 48000, x); const double at = next + midi::Hub::latency(48000); g.process(128, b, &x); int nh, nc; const MidiHit *m = g.midi(nh); const ClockHit *c = g.clock(nc); for (int i = 0; i < nh; i++) if (m[i].kind == MidiNote && m[i].value > 0 && m[i].id == 60) hits.push_back(at + m[i].frame / 48000.); for (int i = 0; i < nc; i++) if (c[i].which & Straight) clocks[c[i].kind]++; h.after(m, nh, c, nc); std::vector<midi::Bytes> o; h.run(midi::Hub::now(), o); next += 128 / 48000.; }
  GrooveState st() { GrooveState s; g.state(s); return s; }
};
static double phase(double beat, double q) { return beat - q * floor(beat / q + .5); }
int main() {
#ifndef VERO
  Groove::now = midi::Hub::now = [] { return wall; };
  auto run = [&](std::vector<Rig *> r, double sec) { for (int i = 0, n = (int)(sec * 375); i < n; i++) { for (Rig *x : r) x->block(); wall += 128 / 48000.; } };
  // si parte sulla battuta degli altri, e ci si resta anche quando qualcuno cambia il tempo
  { World w; w.t0 = wall; Fake f(w); Rig r(&f); run({&r}, .3); r.g.play(true); run({&r}, .01); CHECK(r.st().waiting && !r.g.running()); run({&r}, 2.1); CHECK(r.g.running() && r.hits.size() == 1 && fabs(phase(w.at(r.hits[0]), 4)) < .0005); w.set(133, wall); run({&r}, 8); double worst = 0; for (size_t i = 1; i < r.hits.size(); i++) worst = fmax(worst, fabs(phase(w.at(r.hits[i]), 4)) * 60 / w.bpm); CHECK(r.hits.size() >= 5 && worst < .003); printf("  in fase entro %.2f ms dopo un cambio di tempo\n", worst * 1000); CHECK(fabs(r.st().bpm - 133) < 1e-6);
    // il tempo cambiato qui arriva agli altri
    r.g.addBpm(7); run({&r}, .02); CHECK(fabs(w.bpm - 140) < 1e-6); r.hits.clear(); run({&r}, 4); for (double t : r.hits) CHECK(fabs(phase(w.at(t), 4)) < .003);
    // la sessione salta (si e' unito qualcuno piu' vecchio): si salta con lei
    w.base += 1.3; r.hits.clear(); run({&r}, 6); CHECK(r.hits.size() >= 2); for (double t : r.hits) CHECK(fabs(phase(w.at(t), 4)) < .003); CHECK(r.clocks[ClockStop] == 1 && r.clocks[ClockContinue] == 1);
    CHECK(w.play); r.g.stop(); run({&r}, .02); CHECK(!w.play); }
  // START e STOP in comune: due macchine
  { World w; w.t0 = wall; Fake f(w), k(w); Rig r(&f), q(&k); run({&r, &q}, .5); r.g.play(true); run({&r, &q}, 2.5); CHECK(q.g.running() && r.g.running() && r.hits.size() == q.hits.size() && fabs(r.hits[0] - q.hits[0]) < .0001); q.g.stop(); run({&r, &q}, .05); CHECK(!r.g.active() && !w.play); r.g.stop(); run({&r, &q}, .05); CHECK(!w.play);
    r.g.play(true); run({&r, &q}, .02); r.g.stop(); run({&r, &q}, .02); CHECK(!r.g.active() && !q.g.active() && !w.play);         // ripensamento prima della partenza
    q.h.share = false; r.g.play(true); run({&r, &q}, 2.5); CHECK(r.g.running() && !q.g.active()); q.g.play(true); run({&r, &q}, 4.1); CHECK(q.g.running()); q.g.stop(); run({&r, &q}, .1); CHECK(r.g.running()); r.g.stop(); run({&r, &q}, .1);
    // chi accende Link mentre altri suonano non parte da solo
    w.play = true; Fake z(w); Rig n(&z); run({&n}, 3); CHECK(!n.g.active()); }
  // da soli: si parte subito, il tempo e' il nostro, chi arriva trova la nostra battuta
  { World w; w.others = 0; w.t0 = wall; w.bpm = 99; Fake f(w); Rig r(&f); r.g.addBpm(-23); run({&r}, .1); CHECK(fabs(w.bpm - 97) < 1e-6); r.g.play(true); run({&r}, .02); CHECK(r.g.running() && r.hits.size() == 1 && fabs(phase(w.at(r.hits[0]), 4)) < .001); run({&r}, 5); w.others = 1; run({&r}, 5); for (double t : r.hits) CHECK(fabs(phase(w.at(t), 4)) < .002); CHECK(r.clocks[ClockStart] == 1 && !r.clocks[ClockContinue]);
    // spento mentre suona: si va avanti
    r.h.setSyncFrom(""); run({&r}, 1); CHECK(r.g.running() && fabs(r.st().bpm - 97) < .06); r.h.setSyncFrom("LINK"); r.hits.clear(); run({&r}, 6); for (size_t i = 1; i < r.hits.size(); i++) CHECK(fabs(phase(w.at(r.hits[i]), 4)) < .003); }
  // conteggio prima di registrare, e da meta' sequenza: sempre in fase
  { World w; w.t0 = wall; Fake f(w); Rig r(&f); r.g.toggleCountIn(); r.g.record(2); run({&r}, .1); r.g.play(true); run({&r}, 4.4); CHECK(r.g.running() && r.hits.size() >= 1 && fabs(phase(w.at(r.hits[0]), 4)) < .002); r.g.stop(); run({&r}, .1); r.hits.clear(); r.g.locate(2 * 960); r.g.play(false); run({&r}, 4); CHECK(r.hits.size() >= 1 && fabs(phase(w.at(r.hits[0]), 4)) < .002); }
  // quantum e impostazioni salvate
  { World w; w.t0 = wall; Fake f(w); Rig r(&f); r.h.quantum = 1; r.g.play(true); run({&r}, .52); CHECK(r.g.running()); r.h.share = false; CHECK(r.h.saveSetup("/tmp/link_setup.txt")); midi::Hub h; CHECK(h.loadSetup("/tmp/link_setup.txt") && h.linked() && h.quantum == 1 && !h.share); }
  // un Q-Link tenuto fermo in WRITE spiana cio' che incontra; lasciato, la curva vecchia torna
  { World w; Fake f(w); Rig r(&f); r.h.setSyncFrom(""); r.g.setAutomation(Groove::AutoWrite); r.g.drawPoints(74, 0, 0, 7600, 1, true); r.g.play(true); run({&r}, .5); r.g.grip(true); r.g.control(74, .5f, .1f); run({&r}, 2); r.g.grip(false); run({&r}, 1); r.g.stop(); static PointView p[400]; const int n = r.g.points(74, p, 400, 1000, 4400); CHECK(n < 4 && fabsf(p[n - 1].value - .5f) < 1e-4); CHECK(r.g.points(74, p, 400, 5400, 7680) > 40); }
#else
  emu::LinkPeer a, b; a.enable(true); b.enable(true); Rig r(&a), q(&b); q.g.addBpm(-30);
  auto run = [&](double sec) { const double end = midi::Hub::now() + sec; while (midi::Hub::now() < end) { const double t = midi::Hub::now(); if (t >= r.next) r.block(); if (t >= q.next) q.block(); usleep(200); } };
  r.next = q.next = midi::Hub::now(); run(4); printf("  dispositivi visti: %d e %d; bpm %.2f e %.2f\n", (int)r.h.peers, (int)q.h.peers, r.st().bpm, q.st().bpm); CHECK(r.h.peers == 1 && q.h.peers == 1 && fabs(r.st().bpm - q.st().bpm) < 1e-3);
  r.g.play(true); run(5); CHECK(q.g.running() && r.hits.size() && q.hits.size()); if (r.hits.size() && q.hits.size()) printf("  prima nota: %.2f ms di differenza\n", (r.hits[0] - q.hits[0]) * 1000); q.g.addBpm(11); run(5); double w = 0; for (double x : r.hits) { double m = 9; for (double y : q.hits) m = fmin(m, fabs(x - y)); w = fmax(w, m); } printf("  %d battute, differenza massima %.2f ms, bpm %.2f\n", (int)r.hits.size(), w * 1000, r.st().bpm); CHECK(w < .004 && fabs(r.st().bpm - q.st().bpm) < 1e-3); q.g.stop(); run(.6); CHECK(!r.g.active());
#endif
  printf("link: %d checks, %d failed\n", checks, fails); return fails != 0;
}
