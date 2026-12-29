#include <od/midi/Rack.h>
#include <od/midi/Midi.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <thread>
using namespace cv;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
int main()
{
  CHECK(fromVolts(0) == 0 && fromVolts(5) == 16383 && fromVolts(9) == 16383 && fromVolts(-1) == 0);
  CHECK(abs(fromVolts(1) - 3276) <= 1 && fromVolts(2) == 6553);          // i valori letti sulla Live II
  for (int s = 0; s <= 60; s++) CHECK(fabs(toVolts(fromVolts(s / 12.0)) * 12 - s) * 100 < .2);
  uint8_t b[MaxBytes]; CHECK(message(0, 6553, b) == 6 && b[0] == 0xBF && b[1] == 0 && b[2] == 51 && b[3] == 0xBF && b[4] == 1 && b[5] == 25);
  CHECK(message(1, Full, b) && b[1] == 2 && b[2] == 127 && b[4] == 3 && b[5] == 127); CHECK(message(7, 1, b) && b[1] == 14 && b[4] == 15);
  Box x; CHECK(x.idle() && x.step(0, 0, b) == 0);
  x.open = true; CHECK(x.step(1, 0, b) == 48 && x.step(1.1, 0, b) == 0); x.hold[2] = 100; CHECK(x.step(1.2, 0, b) == 6 && b[1] == 4);
  x.hold[2] = 200; CHECK(x.step(1.3, 1000, b) == 0 && x.skipped == 1 && x.waitingMost == 1000); CHECK(x.step(1.4, 0, b) == 6 && b[2] == 1 && b[5] == 72);   // in ritardo: poi parte il piu' nuovo
  x.zero(); x.start(Box::Octaves); x.step(10, 0, b); CHECK(x.now[0] == 0 && x.now[1] == Full); x.step(12.1, 0, b); CHECK(x.now[0] == 6553 && x.now[1] == Full); x.step(12.8, 0, b); CHECK(x.now[1] == 0); x.step(15.1, 0, b); CHECK(x.now[0] == Full);
  x.pitch = 4, x.gate = 4; x.start(Box::Semis); x.step(20, 0, b); x.step(20.45, 0, b); CHECK(x.now[4] == fromVolts(1 / 12.0) && x.now[0] == 0);
  x.start(Box::Find); x.step(30, 0, b); int up[Outs] = {0}, prev[Outs] = {0}, both = 0; for (double t = 30; t < 30 + 13.6 - .001; t += .001) { x.step(t, 0, b); int c = 0; for (int i = 0; i < Outs; i++) up[i] += x.now[i] && !prev[i], prev[i] = x.now[i], c += x.now[i] > 0; both += c > 1; } CHECK(!both); for (int i = 0; i < Outs; i++) CHECK(up[i] == i + 1);
  x.start(Box::Glide); x.step(50, 0, b); int o = 0; bool fine = true; for (double t = 50; t < 59.9; t += .001) { x.step(t, 0, b); fine &= x.now[4] >= o && x.now[4] - o <= 3; o = x.now[4]; } CHECK(fine && o > 16200);
  x.start(Box::LfoAll); CHECK(x.step(70, 0, b) > 0); x.step(70.5, 0, b); CHECK(x.now[0] == Full);
  x.open = false; x.step(71, 500, b); CHECK(!x.idle()); CHECK(x.step(71.1, 0, b) >= 36 && b[2] == 0 && b[5] == 0); x.step(71.2, 0, b); CHECK(x.idle());     // chiusa: tutto a zero, poi silenzio
  { static Box y; y.open = true; std::thread t([] { uint8_t q[MaxBytes]; for (int i = 0; i < 50000; i++) y.step(i * .001, i % 300, q); }); for (int i = 0; i < 20000; i++) y.start(i % Box::Tests), y.hold[i % 8] = i % Full, y.pitch = i % 8; t.join(); CHECK(y.ticks > 0); }
  { // i program CV
    static Rack r; int o[Outs]; auto note = [&](double t, int g, int id, float vel, float bend = 0) { r.push(t, {0, g, seq::MidiNote, id, vel, bend}); };
    auto at = [&](double t) { r.run(t, o); }; auto V = [&](int i) { return toVolts(o[i]); }; auto near = [](double a, double b) { return fabs(a - b) < .001; };
    at(0); for (int i = 0; i < Outs; i++) CHECK(!o[i]); CHECK(r.next() > 1e17);
    note(1, 0, 48, .5f); at(.9); CHECK(!o[1] && near(r.next(), 1)); at(1); CHECK(near(V(0), 1) && o[1] == Full);      // 36 = 0 V
    note(1.5, 0, 48, 0), note(1.5, 0, 60, 1); at(1.5); CHECK(near(V(0), 2) && !o[1] && near(r.next(), 1.503)); at(1.5031); CHECK(o[1] == Full);   // buco fra due note
    note(1.6, 0, 64, 1); at(1.6); at(1.604); CHECK(near(V(0), 28 / 12.) && o[1]); note(1.7, 0, 64, 0); at(1.7); CHECK(near(V(0), 2) && o[1]); note(1.8, 0, 60, 0); at(1.8); at(1.81); CHECK(near(V(0), 2) && !o[1]);   // si torna alla nota ancora premuta; l'altezza resta
    r.set(0, GateMode, Legato), r.set(0, Glide, .5f); const double len = glideTime(.5f); note(2, 0, 48, 1); at(2); CHECK(near(V(0), 1)); at(2.01); note(2.1, 0, 60, 1); at(2.1); CHECK(o[1] && near(V(0), 1)); at(2.1 + len / 2); CHECK(near(V(0), 1.5) && o[1]); at(2.1 + len); CHECK(near(V(0), 2)); note(3, 0, 48, 0), note(3, 0, 60, 0); at(3); at(3.01); CHECK(!o[1]);
    r.set(0, GateMode, Trigger), r.set(0, Glide, 0); note(4, 0, 48, 1); at(4); CHECK(o[1]); at(4.009); CHECK(o[1]); at(4.0101); CHECK(!o[1]); note(4.5, 0, 48, 0); at(4.5);
    r.set(0, GateMode, Again); r.set(0, VelTo, 5), r.set(0, ModTo, 6), r.set(0, Mod, .5f), r.set(0, Tune, 1); note(5, 0, 36, .8f, .5f); at(5); CHECK(near(V(4), 4) && near(V(5), 2.5) && near(V(0), 1.5 / 12)); note(5.1, 0, 36, 0); at(5.1);
    seq::ParamHit h = {seq::FirstCv, seq::CvParam + Mod, 1}; r.automate(&h, 1); at(5.2); CHECK(o[5] == Full); h.value = -1; r.automate(&h, 1); at(5.3); CHECK(near(V(5), 2.5)); h.program = seq::FirstCv - 1; h.value = 0; r.automate(&h, 1); at(5.4); CHECK(near(V(5), 2.5));
    r.offset[0] = 50, r.scale[0] = 101; r.set(0, Tune, 0); note(6, 0, 48, 1); at(6); CHECK(near(V(0), 1.06)); r.offset[0] = 0, r.scale[0] = 100;
    r.set(1, PitchTo, 1), r.set(1, GateTo, 2); note(6.1, 1, 72, 1); at(6.1); CHECK(near(V(0), 3)); r.push(0, {-1, 0, seq::MidiPanic, 0, 0, 0}); at(6.2); CHECK(!o[1]);         // comanda l'ultima nota; panico
    r.clockTo = 8, r.resetTo = 7, r.clockEvery = 2; auto ck = [&](double t, int k, int v = 0) { r.clock(t, {0, k, v, seq::Straight}); };
    ck(7, seq::ClockTick); at(7); CHECK(!o[7]); ck(8, seq::ClockStart); int ups = 0, was = 0; for (int i = 0; i < 24; i++) { ck(8 + i * .02, seq::ClockTick); at(8 + i * .02); if (!i) CHECK(o[6] == Full && o[7] == Full); ups += o[7] && !was; was = o[7]; at(8.006 + i * .02); CHECK(!o[7] && !o[6]); was = 0; } CHECK(ups == 4);
    ck(9, seq::ClockStop); ck(9.1, seq::ClockTick); at(9.2); CHECK(!o[7]);
    r.label[2] = "My bass"; std::string w = r.write(); static Rack q; CHECK(q.read(w) && q.write() == w && q.label[2] == "My bass" && q.clockTo == 8); CHECK(!q.read("") && q.clockTo == 0 && q.v[1][PitchTo] == 3); CHECK(q.read("CV 1\ncv 0 99 -5\ncv 77 1\nclock 9 99 1 -1\nend\n") && q.v[0][PitchTo] == 8 && q.v[0][GateTo] == 0 && q.clockEvery == Divisions - 1);
    r.scale[3] = 101.5f, r.offset[3] = -12; CHECK(r.saveSetup("/tmp/cvs.txt") && q.loadSetup("/tmp/cvs.txt") && q.scale[3] == 101.5f && q.offset[3] == -12);
    for (int i = 0; i < 3000; i++) note(100, 0, 40, 1); CHECK(r.lost > 0); at(10); at(101); CHECK(!o[1]); }
  { // dal sequencer: le note di un program CV arrivano qui, all'istante giusto, e non alle porte MIDI
    using namespace seq; midi::Hub &hub = *new midi::Hub; hub.setPorts({"X"}); Groove &g = *new Groove(48000); hub.groove = &g; Rack &r = Rack::get(); int o[Outs]; static float z[128]; 
    CHECK(isCv(FirstCv) && !isFogg(FirstCv) && isMelodic(FirstCv) && Groove::fits(CvParam + Mod, FirstCv) && !Groove::fits(CvParam + Mod, FirstFogg) && !Groove::fits(FoggParam, FirstCv));
    g.setProgram(FirstCv); g.strike(FirstCv, 48, 1); MidiHit h = {10, FirstCv - FirstMidi, MidiNote, 48, 1, 0}; ExtSync x = {false, 0, 0}; hub.before(100, 128, 48000, x); hub.after(&h, 1, 0, 0); r.run(100, o); CHECK(!o[1]); r.run(100.02, o); CHECK(o[1] == Full && abs(o[0] - 3277) <= 1); std::vector<midi::Bytes> out; hub.run(101, out); CHECK(out.empty()); (void)z; }
  { static Rack r; std::atomic<bool> go{true}; std::thread t([&] { int o[Outs]; double x = 0; while (go) r.run(x += .001, o), r.next(); });
    r.clockTo = 8; for (int i = 0; i < 20000; i++) { r.push(i * .001, {0, i % 8, seq::MidiNote, 40 + i % 9, (float)(i % 2), 0}); r.clock(i * .001, {0, seq::ClockTick, 0, seq::Straight}); seq::ParamHit h = {seq::FirstCv + i % 8, seq::CvParam + Mod, .5f}; r.automate(&h, 1); r.set(i % 8, i % Params, i % 7); } go = false; t.join(); CHECK(true); }
  printf("cv: %d checks, %d failed\n", checks, fails); return fails != 0;
}
