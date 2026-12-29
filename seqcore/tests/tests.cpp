#include "player.h"
#include "step_recorder.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
using namespace seq;

static int checks = 0, failures = 0;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("  FAILED %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Rec : Sink {
  int64_t base; std::vector<OutEvent> ev; std::vector<int64_t> at;
  Rec() : base(0) {}
  void on(const OutEvent &e) { ev.push_back(e); at.push_back(base + e.frame); }
};
// 48000 Hz e 60 bpm: 50 campioni per tick esatti
static const double SR = 48000; static const int FPT = 50;
static void run(Player &p, Rec &r, int64_t frames, int block = 128) {
  while (frames > 0) { int n = (int)std::min<int64_t>(frames, block); p.process(n, r); r.base += n; frames -= n; }
}
static Sequence make(int bars, TimeSig ts = TimeSig(), int tracks = 1) { Sequence s(bars, ts, tracks); s.bpm = 60; return s; }
// Avvia A, accoda B quando si arriva a `at`, restituisce sequenza e posizione subito dopo il cambio.
struct Jump { int64_t frame; Position pos; int seq; };
static Jump jump(Project &pr, int64_t at, SwitchRule rule, ContinueMode m = Phrase) {
  Player p(SR); p.setProject(&pr); p.setContinueMode(m); Rec r;
  p.play(0); run(p, r, at * FPT, 50); p.queue(1, rule);
  Jump j = {-1, {0, 0, 0}, 0};
  for (int k = 0; k < 40000 && p.sequence() == 0; k++) { j.frame = r.base; run(p, r, FPT, FPT); }
  j.seq = p.sequence(); j.pos = pr.sequences[j.seq].position(p.tick() - 1); j.frame /= FPT;
  return j;
}
static bool is(Position p, int b, int q, int t) { return p.bar == b && p.beat == q && p.tick == t; }

static void nextSeq() {
  Project pr; pr.sequences.push_back(make(4)); pr.sequences.push_back(make(2));
  int at = pr.sequences[0].tickOf(3, 2, 100);          // A di 4 battute, siamo a 3.2 e qualcosa
  typedef SwitchRule S;
  Jump j = jump(pr, at, S(S::OnGrid, S::Continue, G1_16));
  CHECK(j.frame == pr.sequences[0].tickOf(3, 2, 240)); CHECK(is(j.pos, 1, 2, 240));   // il caso discusso
  j = jump(pr, at, S(S::Now, S::Continue));            CHECK(j.frame == at); CHECK(is(j.pos, 1, 2, 100));
  j = jump(pr, at, S(S::Now, S::Start));               CHECK(j.frame == at); CHECK(is(j.pos, 1, 1, 0));
  j = jump(pr, at, S(S::Beat, S::Continue));           CHECK(is(j.pos, 1, 3, 0));
  j = jump(pr, at, S(S::Bar, S::Continue));            CHECK(is(j.pos, 2, 1, 0));
  j = jump(pr, at, S(S::Bar, S::Start));               CHECK(j.frame == 3 * 3840); CHECK(is(j.pos, 1, 1, 0));
  j = jump(pr, at, S(S::EndOfSequence, S::Start));     CHECK(j.frame == 4 * 3840); CHECK(is(j.pos, 1, 1, 0));
  j = jump(pr, at, S(S::OnGrid, S::Start, G1_16T));    CHECK(j.frame == pr.sequences[0].tickOf(3, 2, 160));

  // Manuale JJOS, END OF BAR PLAY: scelta durante la battuta 5 -> la nuova parte dalla 6
  Project p8; p8.sequences.push_back(make(8)); p8.sequences.push_back(make(8));
  j = jump(p8, p8.sequences[0].tickOf(5, 3), S(S::Bar, S::Continue)); CHECK(is(j.pos, 6, 1, 0));

  // Da corta a lunga, al secondo giro: Phrase conta i giri, Local no
  Project sl; sl.sequences.push_back(make(2)); sl.sequences.push_back(make(4));
  j = jump(sl, 2 * 3840 + 960, S(S::Now, S::Continue), Phrase); CHECK(is(j.pos, 3, 2, 0));
  j = jump(sl, 2 * 3840 + 960, S(S::Now, S::Continue), Local);  CHECK(is(j.pos, 1, 2, 0));
}
static void roundTrip() {   // A(4) -> B(2) -> A: la frase di 4 battute non si perde
  Project pr; pr.sequences.push_back(make(4)); pr.sequences.push_back(make(2));
  Player p(SR); p.setProject(&pr); Rec r; p.play(0);
  SwitchRule c(SwitchRule::OnGrid, SwitchRule::Continue);
  run(p, r, (int64_t)(2 * 3840 + 10) * FPT); p.queue(1, c); run(p, r, 960 * FPT); CHECK(p.sequence() == 1);
  p.queue(0, c); run(p, r, 960 * FPT); CHECK(p.sequence() == 0);
  CHECK(pr.sequences[0].position(p.tick()).bar == 3); CHECK(p.tick() == 2 * 3840 + 10 + 1920);
}
static void holdCancel() {
  Project pr; pr.sequences.push_back(make(1)); pr.sequences.push_back(make(1));
  Player p(SR); p.setProject(&pr); Rec r; p.play(0);
  p.queue(1, SwitchRule()); p.setHold(true); run(p, r, 3 * 3840 * FPT); CHECK(p.sequence() == 0);
  p.setHold(false); run(p, r, 3841 * FPT); CHECK(p.sequence() == 1);
  p.queue(0, SwitchRule()); p.cancel(); run(p, r, 3 * 3840 * FPT); CHECK(p.sequence() == 1);
  p.queue(0, SwitchRule()); p.sudden(); run(p, r, FPT); CHECK(p.sequence() == 0);
  CHECK(!p.queue(7, SwitchRule()));
}
static void openNotes() {
  Project pr; pr.sequences.push_back(make(1)); pr.sequences.push_back(make(1));
  pr.sequences[0].tracks[0].insert(Event::note(0, 60, 1, 3000));
  pr.sequences[1].tracks[0].insert(Event::note(0, 40, 1, 2000));
  pr.sequences[1].tracks[0].insert(Event::note(960, 60, 1, 100));
  for (int ch = 0; ch < 2; ch++) {
    Player p(SR); p.setProject(&pr); p.setChaseNotes(ch); Rec r; p.play(0); run(p, r, 500 * FPT);
    p.queue(1, SwitchRule(SwitchRule::Beat, SwitchRule::Continue)); run(p, r, 1000 * FPT);
    // stesso campione: prima il NoteOff di A, poi il NoteOn di B
    CHECK(r.ev[1].type == OutEvent::NoteOff && r.ev[1].id == 60 && r.at[1] == 960 * FPT);
    CHECK(r.ev[2].type == OutEvent::SequenceChange);
    if (ch) CHECK(r.ev[3].type == OutEvent::NoteOn && r.ev[3].id == 40);
    CHECK(r.ev[3 + ch].type == OutEvent::NoteOn && r.ev[3 + ch].id == 60 && r.at[3 + ch] == 960 * FPT);
    p.stop(r); CHECK(p.soundingNotes() == 0);
  }
}
static void paramChase() {
  Project pr; pr.sequences.push_back(make(2)); pr.sequences.push_back(make(2));
  Track &t = pr.sequences[1].tracks[0];
  t.insert(Event::param(0, 5, .1f)); t.insert(Event::param(960, 5, .2f)); t.insert(Event::param(5000, 5, .3f));
  t.insert(Event::param(6000, 9, .9f));     // solo piu' avanti: vale quello del giro precedente
  Player p(SR); p.setProject(&pr); Rec r; p.play(0); run(p, r, 2000 * FPT);
  p.queue(1, SwitchRule(SwitchRule::Now, SwitchRule::Continue)); run(p, r, FPT);
  std::map<int, float> v; for (size_t i = 0; i < r.ev.size(); i++) if (r.ev[i].type == OutEvent::Param) v[r.ev[i].id] = r.ev[i].value;
  CHECK(v.size() == 2 && v[5] == .2f && v[9] == .9f);
}
static void signatures() {
  Sequence s = make(4);
  CHECK(s.setSignature(1, TimeSig(7, 8))); CHECK(s.setSignature(2, TimeSig(5, 16)));
  CHECK(s.length() == 3840 + 3360 + 1200 + 3840);
  CHECK(is(s.position(3840 + 3360 - 1), 2, 7, 479)); CHECK(is(s.position(3840 + 3360), 3, 1, 0));
  for (int t = 0; t < s.length(); t += 7) { Position p = s.position(t); CHECK(s.tickOf(p.bar, p.beat, p.tick) == t); }
  CHECK(s.nextGrid(3840 + 2880, 960) == 3840 + 3360);   // un 1/4 in 7/8 si ferma alla stanghetta
  CHECK(s.prevGrid(0, 240) == s.length() - 240);
  CHECK(!s.setSignature(0, TimeSig(4, 3))); CHECK(!s.setSignature(9, TimeSig()));

  Sequence q = make(3);
  q.tracks[0].insert(Event::note(3840 + 3500, 1, 1, 10)); q.tracks[0].insert(Event::note(7680, 2, 1, 10));
  q.setSignature(1, TimeSig(7, 8));                       // la battuta 3 resta attaccata al suo inizio
  CHECK(q.tracks[0].events.size() == 1 && q.tracks[0].events[0].tick == q.barStart(2));
  q.insertBars(0, 2, TimeSig(3, 4)); CHECK(q.barCount() == 5 && q.tracks[0].events[0].tick == q.barStart(4));
  q.deleteBars(0, 3); CHECK(q.barCount() == 2 && q.tracks[0].events[0].tick == q.barStart(1));
  CHECK(!q.deleteBars(0, 2));

  // Cambio quantizzato dentro una battuta in 7/8
  Project pr; pr.sequences.push_back(make(2, TimeSig(7, 8))); pr.sequences.push_back(make(2, TimeSig(7, 8)));
  Jump j = jump(pr, 1000, SwitchRule(SwitchRule::Beat, SwitchRule::Continue)); CHECK(is(j.pos, 1, 4, 0));
  j = jump(pr, 3000, SwitchRule(SwitchRule::Bar, SwitchRule::Continue)); CHECK(is(j.pos, 2, 1, 0));
}
static void stepRec() {
  Sequence s = make(1); StepRecorder r; CHECK(r.begin(&s, 0, StepRecorder::Overdub));
  std::vector<Event> &e = s.tracks[0].events;
  r.padDown(36, 1); CHECK(r.position() == 0); r.padUp(36); CHECK(r.position() == 240);
  r.rest(); r.padDown(38, .5f); r.padDown(42, .7f); r.padUp(38); CHECK(r.position() == 480);   // accordo
  r.padUp(42); CHECK(r.position() == 720);
  CHECK(e.size() == 3 && e[1].tick == 480 && e[2].tick == 480 && e[0].duration == 240);
  r.back(); CHECK(r.position() == 480); r.padDown(38, 1); r.padUp(38);
  CHECK(e.size() == 3 && e[1].value == 1.f);              // stessa nota: aggiornata, non doppia
  r.setStep(G1_16T); r.setGate(.5); r.padDown(50, 1); r.padUp(50); CHECK(e.back().tick == 720 && e.back().duration == 40);
  CHECK(r.position() == 800);                             // rientra sulla griglia terzinata
  r.setStep(G1_4); r.rest(); r.rest(); r.rest(); r.rest(); CHECK(r.position() == 0);           // giro
  r.param(3, .25f); CHECK(r.position() == 0 && e[0].type == Event::Param);

  StepRecorder w; w.begin(&s, 0, StepRecorder::Rec, 480); w.padDown(60, 1); w.padDown(61, 1); w.padUp(60); w.padUp(61);
  int n = 0; for (size_t i = 0; i < e.size(); i++) if (e[i].tick >= 480 && e[i].tick < 720) { n++; CHECK(e[i].id >= 60); }
  CHECK(n == 2);                                          // Rec sostituisce lo step
  Sequence o = make(1, TimeSig(7, 8)); StepRecorder k; k.begin(&o, 0, StepRecorder::Overdub); k.setStep(G1_4);
  for (int i = 0; i < 4; i++) { k.padDown(1, 1); k.padUp(1); }
  CHECK(k.position() == 0 && o.tracks[0].events[3].duration == 480);
}
static Project randomProject(std::mt19937 &g) {
  Project p; const int dens[] = {4, 8, 16};
  for (int i = 0; i < 4; i++) {
    Sequence s(1 + g() % 4, TimeSig(4, 4), 3); s.bpm = 70 + g() % 130;
    for (int b = 0; b < s.barCount(); b++) s.setSignature(b, TimeSig(2 + g() % 7, dens[g() % 3]));
    for (int k = 0; k < 60; k++) {
      int t = g() % s.length();
      s.tracks[g() % 3].insert(g() % 5 ? Event::note(t, g() % 12, .5f, 1 + g() % 3000) : Event::param(t, g() % 4, .1f * (g() % 10)));
    }
    p.sequences.push_back(s);
  }
  return p;
}
static void fuzz() {   // stesso risultato con ogni dimensione di blocco, nessuna nota appesa
  for (unsigned seed = 0; seed < 60; seed++) {
    std::mt19937 g(seed); Project pr = randomProject(g);
    std::vector<OutEvent> ref; std::vector<int64_t> refAt;
    const int blocks[] = {512, 1, 32, 64, 128};
    for (int b = 0; b < 5; b++) {
      std::mt19937 c(seed + 999); Player p(44100); p.setProject(&pr); p.setChaseNotes(seed & 1); Rec r; p.play(0);
      for (int k = 0; k < 40; k++) {
        p.queue(c() % 4, SwitchRule((SwitchRule::When)(c() % 5), (SwitchRule::From)(c() % 2), G1_16));
        run(p, r, 512 * (1 + c() % 40), blocks[b]);
      }
      p.stop(r);
      std::map<std::pair<int, int>, int> on; bool ok = true;
      for (size_t i = 0; i < r.ev.size(); i++) {
        if (i && r.at[i] < r.at[i - 1]) ok = false;
        int &n = on[std::make_pair(r.ev[i].track, r.ev[i].id)];
        if (r.ev[i].type == OutEvent::NoteOn && ++n != 1) ok = false;
        if (r.ev[i].type == OutEvent::NoteOff && --n != 0) ok = false;
      }
      for (auto &x : on) if (x.second) ok = false;
      CHECK(ok);
      if (!b) { ref = r.ev; refAt = r.at; CHECK(ref.size() > 100); }
      else {
        bool same = ref.size() == r.ev.size() && refAt == r.at;
        for (size_t i = 0; same && i < ref.size(); i++) same = ref[i].type == r.ev[i].type && ref[i].id == r.ev[i].id && ref[i].track == r.ev[i].track && ref[i].value == r.ev[i].value;
        CHECK(same);
      }
    }
  }
}
static void drift() {   // un'ora a 44,1 kHz e 93,7 bpm: ogni colpo entro un campione dal valore teorico
  Project pr; Sequence s(1); s.bpm = 93.7; for (int i = 0; i < 16; i++) s.tracks[0].insert(Event::note(i * 240, 36, 1, 10));
  pr.sequences.push_back(s); Player p(44100); p.setProject(&pr); Rec r; p.play(0); run(p, r, 3600LL * 44100);
  double worst = 0; int64_t n = 0;
  for (size_t i = 0; i < r.ev.size(); i++) if (r.ev[i].type == OutEvent::NoteOn) worst = std::max(worst, std::fabs(r.at[i] - (n++) * 240 * 44100.0 * 60 / (93.7 * PPQ)));
  CHECK(n > 22000); CHECK(worst <= 1.001); printf("  un'ora: %lld colpi, errore massimo %.3f campioni\n", (long long)n, worst);
}
int main() {
  struct { const char *n; void (*f)(); } t[] = {{"NEXT SEQ, tutte le modalita'", nextSeq}, {"andata e ritorno A-B-A", roundTrip},
    {"HOLD, SUDDEN, CLEAR", holdCancel}, {"note aperte al cambio", openNotes}, {"parametri al cambio", paramChase},
    {"segnature per battuta", signatures}, {"step recording", stepRec}, {"casuale, 5 dimensioni di blocco", fuzz}, {"precisione su un'ora", drift}};
  for (auto &x : t) { int f = failures; x.f(); printf("%s  %s\n", failures == f ? "ok " : "NO ", x.n); }
  printf("%d checks, %d failed\n", checks, failures);
  return failures != 0;
}
