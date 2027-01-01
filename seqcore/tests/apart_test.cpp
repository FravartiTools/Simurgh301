// Un gesto su una traccia non tocca le altre: cambiare tipo, copiare, annullare, mentre si suona
#include <od/groove/Groove.h>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace seq;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
static double wall = 100;
struct Rig {
  Groove g; float buf[90][128]; Groove::Buffers b;
  int on = 0, off = 0, drumOff = 0, stops = 0, starts = 0;     // note della traccia CV; fine di quelle DRUM; tracce AUDIO fermate e partite
  Rig() : g(48000) {
    int k = 0; for (int i = 0; i < 16; i++) { b.gate[i] = buf[k++]; b.vel[i] = buf[k++]; } for (int i = 0; i < 8; i++) { b.keyCv[i] = buf[k++]; b.keyGate[i] = buf[k++]; b.keyVel[i] = buf[k++]; } for (int i = 0; i < 4; i++) b.knob[i] = buf[k++]; b.click = buf[k++]; for (int i = 0; i < Clocks; i++) b.clock[i] = buf[k++]; for (int i = 0; i < Autos; i++) b.aux[i] = 0;
    Groove::now = [] { return wall; }; g.toggleCountIn();
  }
  void clear() { on = off = drumOff = stops = starts = 0; }
  void run(double sec) { for (int i = 0; i < sec * 375; i++) { g.process(128, b); int n;
    const MidiHit *m = g.midi(n); for (int k = 0; k < n; k++) if (m[k].kind == MidiNote && m[k].program == FirstCv - FirstMidi) (m[k].value > 0 ? on : off)++;
    const DrumHit *d = g.drums(n); for (int k = 0; k < n; k++) if (d[k].vel <= 0) drumOff++;
    const AudioHit *a = g.audio(n); for (int k = 0; k < n; k++) (a[k].clip.take ? starts : stops)++;
    wall += 128 / 48000.; } }
  GrooveState st() { GrooveState s; g.state(s); return s; }
};
static void song(Rig &r, bool arp) {
  r.g.setTrack(0); r.g.setProgram(FirstCv); r.g.tapNote(0, 60); r.g.tapNote(0, 64); r.g.tapNote(0, 67); r.g.selectAll(); r.g.nudge(Groove::Duration, 6000);
  if (arp) { ArpSet a; a.on = true; r.g.setArp(a); }
  r.g.setTrack(2); r.g.setProgram(FirstAudio); r.g.clipAdd(1, 0, 48000 * 4, 0);
  r.g.setTrack(1); r.g.setProgram(1);
}
int main() {
  for (int arp = 0; arp < 2; arp++) {
    Rig r; song(r, arp); r.g.play(true); r.run(.55); r.clear();
    for (int k = 0; k < 6; k++) { r.g.setProgram(k % 2 ? 1 : FirstDrum); r.run(.1); }
    if (arp) CHECK(r.on >= 4); else CHECK(r.off == 0);          // l'arpeggio va avanti, la nota lunga resta
    CHECK(r.stops == 0 && r.starts == 0);
    r.clear(); r.g.setTrack(1); r.g.copyTrack(5); r.run(.1); if (!arp) CHECK(r.off == 0); CHECK(r.stops == 0 && r.starts == 0);
    r.clear(); r.g.tapNote(480, 3); r.g.undo(); r.run(.1); r.g.redo(); r.run(.1); if (!arp) CHECK(r.off == 0); CHECK(r.stops == 0 && r.starts == 0);
    // Invece la traccia che cambia si spegne davvero
    r.clear(); r.g.setTrack(0); r.g.setProgram(FirstDrum); r.run(.1); if (!arp) CHECK(r.off >= 1); r.clear(); r.run(.2); CHECK(r.on == 0);
    r.g.undo(); r.run(3.6); CHECK(r.on > 0);
    r.clear(); r.g.setTrack(2); r.g.setProgram(1); r.run(.1); CHECK(r.stops >= 1); r.clear(); r.g.undo(); r.run(.1); CHECK(r.starts >= 1);
    r.clear(); r.g.clearTrack(); r.run(.1); CHECK(r.stops >= 1); r.clear(); r.g.undo(); r.run(.1); CHECK(r.starts >= 1);
    r.g.stop(); r.run(.1); }
  // Un pad tenuto sulla traccia che cambia non resta appeso
  { Rig r; r.g.setTrack(3); r.g.setProgram(FirstDrum); r.g.pad(2, .8f); r.run(.05); r.g.setProgram(1); r.run(.05); CHECK(r.drumOff == 1); r.g.pad(2, 0); r.run(.05); }
  printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
