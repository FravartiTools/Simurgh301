// Prove del lettore e registratore da disco, insieme al sequencer
#include <od/sampler/Reel.h>
#include <od/sampler/Data.h>
#include <math.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdlib>
#include <chrono>
using namespace seq; using smp::Reel;
static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("  FAILED %d: %s\n", __LINE__, #c); } } while (0)
struct Rig {
  Groove g; Reel r; float buf[90][128]; Groove::Buffers b; int64_t t = 0; std::vector<float> L[8], R[8], in; double pace = 0; bool mono = false;
  static double &wall() { static double w = 0; return w; }
  Rig() : g(48000), r(48000) {
    Groove::now = [] { return wall(); };
    int k = 0; for (int i = 0; i < 16; i++) b.gate[i] = buf[k++], b.vel[i] = buf[k++]; for (int i = 0; i < 8; i++) b.keyCv[i] = buf[k++], b.keyGate[i] = buf[k++], b.keyVel[i] = buf[k++]; for (int i = 0; i < 4; i++) b.knob[i] = buf[k++]; b.click = buf[k++]; for (int i = 0; i < Clocks; i++) b.clock[i] = buf[k++];
    g.toggleCountIn(); r.who = &g; r.ahead = [](void *w, AudioWant *o, int m) { return ((Groove *)w)->ahead(o, m); }; r.folder = "/tmp/reel"; r.start(); }
  static float src(int64_t t) { return .5f * sinf(t * .031f) * (1 + .3f * sinf(t * .00007f)); }
  // blocchi da 128; ogni tanto si lascia respirare il disco
  void go(double sec, int late = 0) { float l[128], q[128]; int64_t end = t + (int64_t)(sec * 48000); for (int i = 0; t < end; t += 128, i++) {
      g.process(128, b); wall() += 128 / 48000.; for (int k = 0; k < 128; k++) l[k] = src(t + k - late), q[k] = -.5f * src(t + k - late);
      int n; const AudioHit *h = g.audio(n); r.setTempo(g.heard()); r.read(h, n, g.audioMask(), 0, 0, -1, 128); r.record(g.tape(), l, q, 128);
      for (int s = 0; s < 8; s++) for (int k = 0; k < 128; k++) L[s].push_back(r.out(s, 0) ? r.out(s, 0)[k] : 0), R[s].push_back(r.out(s, 1) ? r.out(s, 1)[k] : 0);
      if (i % 8 == 0) usleep(300); } }
  void settle(int ms = 150) { usleep(ms * 1000); }
};
static std::shared_ptr<smp::Data> tone(int ch, int n, float f) { auto d = std::make_shared<smp::Data>(ch, 48000, n); for (int i = 0; i < n; i++) for (int c = 0; c < ch; c++) d->at(i)[c] = .4f * sinf(i * f) * (c ? .5f : 1); return d; }
int main() {
  system("rm -rf /tmp/reel; mkdir -p /tmp/reel/Audio /tmp/reel/P1");
  { // TEMPO LOCK di un pezzo: dura sempre i suoi quarti, l'altezza segue il tempo, anche cambiandolo mentre suona; i tagli restano attaccati
    Rig q; std::string e; smp::writeWav("/tmp/reel/lock.wav", *tone(2, 192000, 440 * 2 * M_PI / 48000)); const int id = q.r.add("/tmp/reel/lock.wav", e); q.g.setProgram(FirstAudio); q.g.addBars(6); q.g.clipAdd(id, 0, 192000, 0);
    static ClipView v[8]; q.g.clips(v, 8); CHECK(fabs(v[0].end - 7680) < 1); CHECK(q.g.clipLock(0, 120) == 0); q.settle(300);
    auto hz = [&](size_t a, size_t b) { int n = 0; double f = -1, l = 0; for (size_t i = a; i + 1 < b && i + 1 < q.L[0].size(); i++) if (q.L[0][i] <= 0 && q.L[0][i + 1] > 0) { const double x = i + q.L[0][i] / (q.L[0][i] - q.L[0][i + 1]); if (f < 0) f = x; else n++; l = x; } return n ? 48000 * n / (l - f) : 0; };
    auto len = [&](size_t a) { size_t l = a; for (size_t i = a; i < q.L[0].size(); i++) if (fabsf(q.L[0][i]) > 1e-3) l = i; return (l - a) / 48000.; };
    for (double bpm : {120., 60., 90., 173.5, 240.}) { GrooveState st; q.g.state(st); q.g.addBpm(bpm - st.bpm); q.g.clips(v, 8); CHECK(fabs(v[0].end - 7680) < 1); q.g.stop(); q.go(.05); q.settle(200); const size_t a = q.t; q.g.play(true); q.go(8 * 60 / bpm + .3); q.g.stop(); CHECK(fabs(hz(a + 4000, a + 60000) - 440 * bpm / 120) < .2); CHECK(fabs(len(a) - 8 * 60 / bpm) < .006); q.go(.05); }
    { GrooveState st; q.g.state(st); q.g.addBpm(120 - st.bpm); q.settle(200); const size_t a = q.t; q.g.play(true); q.go(2); q.g.addBpm(-60); q.go(4.3); CHECK(fabs(hz(a + 4000, a + 90000) - 440) < .2 && fabs(hz(a + 100000, a + 190000) - 220) < .2 && fabs(len(a) - 6) < .02); float j = 0; for (size_t i = a + 200; i < a + 280000; i++) j = std::max(j, fabsf(q.L[0][i] - q.L[0][i - 1])); CHECK(j < .03f); q.g.stop(); q.go(.05); }
    CHECK(q.g.clipCut(3000) == 1); q.g.clips(v, 8); CHECK(v[0].clip.beat == 120 && v[1].clip.beat == 120 && fabs(v[0].end - 3000) < .1 && fabs(v[1].end - 7680) < 1); q.settle(200);
    { const size_t a = q.t; q.g.play(true); q.go(7); q.g.stop(); float j = 0; for (size_t i = a + 200; i < a + 380000 && i < q.L[0].size(); i++) j = std::max(j, fabsf(q.L[0][i] - q.L[0][i - 1])); CHECK(j < .03f); q.go(.05); }
    q.g.save("/tmp/reel/lock.groove"); { Groove h(48000); CHECK(h.load("/tmp/reel/lock.groove")); h.setTrack(0); static ClipView w[8]; CHECK(h.clips(w, 8) == 2 && w[0].clip.beat == 120); }
    CHECK(q.g.clipLock(0, 0) == 0); q.g.clips(v, 8); CHECK(v[0].clip.beat == 0); q.g.undo(); q.g.clips(v, 8); CHECK(v[0].clip.beat == 120); CHECK(q.r.late() == 0); }
  { // si registra e si risente al giro dopo, identico; poi si salva, si sposta, si rilegge
    Rig q; q.g.setTrack(2); q.g.setProgram(FirstAudio + 1); q.r.rename(1, "Voce/1"); q.r.prepare("/tmp/reel/Audio"); q.g.offerTake(q.r.ready(), 508); q.g.record(1); q.go(.05); q.g.play(true); const int64_t t0 = q.t; q.go(12.1, 508);
    float bad = 0, top = 0; for (int64_t i = t0 + 192000 + 200; i < t0 + 384000 - 200; i++) { const float want = Rig::src(i - 192000); bad = std::max(bad, fabsf(q.L[1][i] - want)); top = std::max(top, fabsf(q.L[1][i])); }
    CHECK(top > .4f && bad < 1e-5f); CHECK(q.r.late() == 0); bad = 0; for (int64_t i = t0 + 384200; i < t0 + 500000; i++) bad = std::max(bad, fabsf(q.R[1][i] + .5f * Rig::src(i - 384000))); CHECK(bad < 1e-5f); q.settle(300);
    Reel::Take k; std::vector<int> u; q.g.usedTakes(u); CHECK(u.size() == 1 && q.r.take(u[0], k) && !k.live && !k.missing && k.channels == 2 && k.frames > 192508 && k.path == "/tmp/reel/Audio/Voce-1 001.wav"); CHECK(q.r.state() == Reel::Idle);
    float lo, hi; CHECK(q.r.shape(u[0], 0, 48000, lo, hi) && lo < -.05f && hi > .05f);
    q.g.stop(); q.go(.1); std::string err; auto d = smp::readAudio(k.path, err); CHECK(d && d->frames == k.frames && d->channels == 2);
    CHECK(q.g.save("/tmp/reel/sequencer.txt") && q.r.save("/tmp/reel/audio.txt")); q.r.strip[1].out = 7; q.r.strip[1].stereo = false; q.r.changed();
    CHECK(q.g.save("/tmp/reel/P1/sequencer.txt") && q.r.save("/tmp/reel/P1/audio.txt", "/tmp/reel/P1", "/tmp/reel/Audio", false, &u)); q.r.wait(); CHECK(access("/tmp/reel/P1/audio/Voce-1 001.wav", 0) == 0 && access(k.path.c_str(), 0) != 0);
    q.g.play(true); const int64_t t1 = q.t; q.settle(); q.go(3); bad = 0; for (int64_t i = t1 + 200; i < t1 + 140000; i++) bad = std::max(bad, fabsf(q.L[1][i] - Rig::src(i - t1 + t0 - t0))); (void)bad; top = 0; for (int64_t i = t1 + 1000; i < t1 + 140000; i++) top = std::max(top, fabsf(q.L[1][i])); CHECK(top > .3f && q.r.late() == 0);
    Rig z; CHECK(z.g.load("/tmp/reel/P1/sequencer.txt") && z.r.load("/tmp/reel/P1/audio.txt")); CHECK(z.r.strip[1].name == "Voce/1" && z.r.strip[1].out == 7 && !z.r.strip[1].stereo && z.r.take(u[0], k) && !k.missing && k.path == "/tmp/reel/P1/audio/Voce-1 001.wav"); z.settle(400); z.g.play(true); z.go(3.9); bad = 0; for (int i = 200; i < 187000; i++) bad = std::max(bad, fabsf(z.L[1][i] - q.L[1][t0 + 192000 + i])); CHECK(bad < 1e-5f && z.r.late() == 0); CHECK(z.r.shape(u[0], 0, 48000, lo, hi) && lo < -.05f);
    // collect: una copia vera
    z.g.stop(); z.g.usedTakes(u); mkdir("/tmp/reel/P2", 0755); CHECK(z.r.save("/tmp/reel/P2/audio.txt", "/tmp/reel/P2", "/tmp/reel/Audio", true, &u)); z.r.wait(); CHECK(access("/tmp/reel/P2/audio/Voce-1 001.wav", 0) == 0 && access("/tmp/reel/P1/audio/Voce-1 001.wav", 0) == 0); }
  { // otto tracce stereo lunghe: tagli vicini inudibili, dissolvenze, muto, salti
    std::string e; for (int i = 0; i < 8; i++) CHECK(smp::writeWav("/tmp/reel/t" + std::to_string(i) + ".wav", *tone(i & 1 ? 1 : 2, 48000 * 30, .01f + .003f * i)));
    Rig q; q.g.insertEmpty(2, 10); for (int i = 0; i < 8; i++) { const int id = q.r.add("/tmp/reel/t" + std::to_string(i) + ".wav", e); CHECK(id > 0); q.g.setTrack(i); q.g.setProgram(FirstAudio + i); CHECK(q.g.clipAdd(id, 0, 48000 * 24, 0) == 0); }
    q.g.setTrack(0); for (int k = 1; k < 40; k++) q.g.clipCut(k * 777); CHECK(q.g.clipCut(100) > 0); q.go(.01); q.L[0].clear(); q.settle(1500); for (auto &v : q.L) v.clear(); for (auto &v : q.R) v.clear(); q.g.play(true); q.go(23); float bad = 0; for (int s = 0; s < 8; s++) for (int i = 100; i < 48000 * 22; i++) bad = std::max(bad, fabsf(q.L[s][i] - .4f * sinf(i * (.01f + .003f * s)))); CHECK(bad < .02f); CHECK(q.r.late() == 0);
    float jump = 0; for (int i = 100; i < 48000 * 22; i++) jump = std::max(jump, fabsf(q.L[0][i] - q.L[0][i - 1])); CHECK(jump < .4f * .0101f + 1e-3f);
    q.g.stop(); const size_t at = q.L[0].size(); q.go(.1); jump = 0; for (size_t i = at; i < q.L[3].size(); i++) jump = std::max(jump, fabsf(q.L[3][i] - q.L[3][i - 1])); CHECK(jump < .02f && q.L[3].back() == 0);
    q.g.setTrack(1); q.g.clipEdit(0, Groove::ClipIn, 48000); q.g.play(true); const size_t p = q.L[0].size(); q.settle(); q.go(2); float a = 0, b = 0; for (int i = 0; i < 4800; i++) a = std::max(a, fabsf(q.L[1][p + i])), b = std::max(b, fabsf(q.L[1][p + 60000 + i])); CHECK(a < .03f && b > .39f); q.g.toggleMute(3); q.go(.1); CHECK(fabsf(q.L[3].back()) == 0); q.g.stop(); q.go(.05);
    q.g.locate(20000); q.settle(300); q.g.play(false); const size_t w = q.L[0].size(); q.go(1); bad = 0; for (int i = 100; i < 40000; i++) bad = std::max(bad, fabsf(q.L[2][w + i] - .4f * sinf((i + 500000) * .016f))); CHECK(bad < .02f && q.r.late() == 0); }
  { // file mancante: silenzio e avanti; registrazione mono; disco pieno
    Rig q; std::string e; CHECK(!q.r.add("/tmp/reel/nonesiste.wav", e) && !e.empty()); q.g.setProgram(FirstAudio); smp::writeWav("/tmp/reel/via.wav", *tone(2, 96000, .02f)); const int id = q.r.add("/tmp/reel/via.wav", e); q.g.clipAdd(id, 0, 96000, 0); remove("/tmp/reel/via.wav"); q.settle(); q.g.play(true); q.go(1); CHECK(q.L[0].back() == 0); q.g.stop(); q.go(.05); q.settle(); Reel::Take k; CHECK(q.r.take(id, k) && k.missing);
    q.r.strip[0].stereo = false; q.r.changed(); q.r.prepare("/tmp/reel/Audio"); q.g.offerTake(q.r.ready(), 0); q.g.record(1); q.g.play(true); q.go(1); q.g.stop(); q.go(.5); q.settle(400); std::vector<int> u; q.g.usedTakes(u); CHECK(q.r.take(u.back(), k) && k.channels == 1 && k.frames > 48000); auto d = smp::readAudio(k.path, e); CHECK(d && d->channels == 1 && fabsf(d->at(1000)[0]) > 0);
    q.r.prepare("/proc/niente"); q.g.offerTake(q.r.ready(), 0); q.g.record(1); q.g.play(true); q.go(1); q.g.stop(); q.go(.5); q.settle(400); CHECK(!q.r.error().empty() && q.r.state() == Reel::Idle); }
  { // import: 44.1 e 96 kHz convertiti, AIFF, usati mentre si convertono, poi salvati nel progetto
    std::string e; auto make = [](const char *p, int rate, int ch, int n) { smp::Data d(ch, rate, n); for (int i = 0; i < n; i++) for (int c = 0; c < ch; c++) d.at(i)[c] = .5 * sin((double)i / rate * 6.28318530718 * (c ? 3000 : 1000)); return smp::writeWav(p, d); };
    CHECK(make("/tmp/reel/cd.wav", 44100, 2, 44100 * 20) && make("/tmp/reel/hi.wav", 96000, 1, 96000 * 4) && make("/tmp/reel/odd.wav", 37123, 1, 37123 * 3));
    Rig q; q.g.insertEmpty(2, 10); q.r.prepare("/tmp/reel/Imp"); const char *f[] = {"/tmp/reel/cd.wav", "/tmp/reel/hi.wav", "/tmp/reel/odd.wav"}; int id[3]; Reel::Take k;
    for (int i = 0; i < 3; i++) { id[i] = q.r.add(f[i], e); CHECK(id[i] > 0 && q.r.take(id[i], k) && k.frames == 48000 * (i ? 5 - i : 20)); q.g.setTrack(i); q.g.setProgram(FirstAudio + i); CHECK(q.g.clipAdd(id[i], 0, k.frames, 0) == 0); }
    CHECK(q.r.add(f[0], e) == id[0]); CHECK(q.r.importing() >= 0); mkdir("/tmp/reel/P3", 0755); std::vector<int> u; q.g.usedTakes(u); CHECK(q.r.save("/tmp/reel/P3/audio.txt", "/tmp/reel/P3", "/tmp/reel/Imp", false, &u)); q.r.wait(); CHECK(q.r.importing() < 0);
    q.settle(300); q.go(.01); for (auto &v : q.L) v.clear(); for (auto &v : q.R) v.clear(); q.g.play(true); q.go(19.5); CHECK(q.r.late() == 0);
    for (int s = 0; s < 3; s++) { float bad = 0, bad2 = 0; for (int i = 2000; i < 48000 * (s ? 4 - s : 19); i++) bad = std::max(bad, fabsf(q.L[s][i] - .5f * (float)sin(i / 48000. * 6.28318530718 * 1000))), bad2 = std::max(bad2, fabsf(q.R[s][i] - .5f * (float)sin(i / 48000. * 6.28318530718 * (s ? 1000 : 3000)))); printf("  import %d: worst error %.6f %.6f\n", s, bad, bad2); CHECK(bad < (s == 2 ? 1e-4f : 2e-5f) && bad2 < (s == 2 ? 1e-4f : 2e-5f)); }
    float lo, hi; CHECK(q.r.shape(id[0], 48000 * 18, 48000 * 19, lo, hi) && lo < -.3f && hi > .3f); CHECK(access("/tmp/reel/P3/audio/cd.wav", 0) == 0 && access("/tmp/reel/cd.wav", 0) == 0);
    Rig z; CHECK(z.r.load("/tmp/reel/P3/audio.txt") && z.r.take(id[0], k) && !k.missing && k.frames == 960000 && k.path == "/tmp/reel/P3/audio/cd.wav");
    CHECK(make("/tmp/reel/cd2.wav", 44100, 2, 44100 * 60)); z.r.prepare("/tmp/reel/Imp"); CHECK(z.r.add("/tmp/reel/cd2.wav", e) > 0); z.r.clear(); CHECK(access("/tmp/reel/Imp/cd2.wav", 0) != 0 && access("/tmp/reel/cd2.wav", 0) == 0); CHECK(!z.r.add("/tmp/reel/audio.txt", e)); }
  { // TO SAMPLES: il sample e' uguale a cio' che la traccia suona, con taglio, livello e dissolvenze
    for (int ch = 1; ch < 3; ch++)
    {
      std::string e; auto d = std::make_shared<smp::Data>(ch, 48000, 96000); for (int i = 0; i < 96000; i++) for (int c = 0; c < ch; c++) d->at(i)[c] = Rig::src(i) * (c ? -.5f : 1);
      CHECK(smp::writeWav("/tmp/reel/lift.wav", *d)); Rig q; const int id = q.r.add("/tmp/reel/lift.wav", e); q.g.setTrack(0); q.g.setProgram(FirstAudio); CHECK(q.g.clipAdd(id, 12345, 80000, 0) == 0);
      q.g.clipEdit(0, Groove::ClipIn, 4800); q.g.clipEdit(0, Groove::ClipOut, 9600); q.g.clipEdit(0, Groove::ClipGain, 0, -6);
      static ClipView v[8]; CHECK(q.g.clips(v, 8) == 1); const Clip c = v[0].clip; Reel::Take k; CHECK(q.r.take(c.take, k));
      auto s = smp::readPart(k.path, c.from, c.to, c.in, c.out, c.gain, e); CHECK(s && s->frames == 80000 - 12345 && s->channels == ch && s->rate == 48000 && !s->peaks.empty()); if (!s) continue;
      q.g.locate(0); q.settle(300); for (auto &x : q.L) x.clear(); for (auto &x : q.R) x.clear(); q.g.play(true); q.go(1.6); float far = 1e9; int best = -1, n = 50000;
      for (int o = 0; o < 256; o++) { float w = 0; for (int i = 200; i < n; i += 7) w = std::max(w, fabsf(q.L[0][i + o] - s->at(i)[0])); if (w < far) far = w, best = o; }
      float w2 = 0; for (int i = 200; i < s->frames - 200; i++) w2 = std::max(w2, fabsf(q.R[0][i + best] - s->at(i)[ch - 1]));
      printf("lift %d ch: shift %d, difference %.6f %.6f\n", ch, best, far, w2); CHECK(far < 2e-3f && w2 < 2e-3f);
      CHECK(!smp::readPart("/tmp/reel/none.wav", 0, 10, 0, 0, 1, e) && !e.empty()); CHECK(!smp::readPart(k.path, 96000, 99000, 0, 0, 1, e)); auto z = smp::readPart(k.path, 95000, 200000, 0, 0, 1, e); CHECK(z && z->frames == 1000);
    }
  }
  printf("reel: %d checks, %d failed\n", checks, fails); return fails != 0;
}
