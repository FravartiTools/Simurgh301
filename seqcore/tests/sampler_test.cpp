#include <od/sampler/Engine.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
using namespace smp;
static int total, failed;
#define CHECK(x) do { total++; if (!(x)) { failed++; printf("riga %d: %s\n", __LINE__, #x); } } while (0)
static Play base(const Data *d) { Play p; memset(&p, 0, sizeof p); p.data = d; p.end = d->frames; p.level = 1; p.sustain = 1; p.decay = 1; p.release = .05f; p.cutoff = 1; p.velocity = 1; p.oneShot = true; p.voices = 1; p.bus = 5; return p; }
static Engine e; static std::vector<float> L, R;
static void run(int blocks, std::vector<seq::DrumHit> h = {}, int b = 5) { for (int i = 0; i < blocks; i++) { e.process(h.data(), i ? 0 : (int)h.size(), 128); for (int k = 0; k < 128; k++) { L.push_back(e.bus(b, 0) ? e.bus(b, 0)[k] : 0); R.push_back(e.bus(b, 1) ? e.bus(b, 1)[k] : 0); } } }
static float jump() { float m = 0; for (size_t i = 1; i < L.size(); i++) m = fmaxf(m, fabsf(L[i] - L[i - 1])); return m; }
int main() {
  Data d(1, 48000, 4800), st(2, 44100, 44100), dc(1, 48000, 48000);
  for (int i = 0; i < 4800; i++) *d.at(i) = i == 0 ? .5f : .25f * sinf(i * .05f);
  for (int i = 0; i < 44100; i++) st.at(i)[0] = sinf(i * 2 * M_PI * 441 / 44100) * .5f, st.at(i)[1] = -.25f;
  for (int i = 0; i < 48000; i++) *dc.at(i) = .5f;
  Play pads[64]; memset(pads, 0, sizeof pads); pads[0] = base(&d); pads[1] = base(&st); pads[1].pan = 0; pads[2] = base(&dc); pads[3] = base(&dc); pads[3].oneShot = false; pads[4] = base(&dc); pads[4].mute = 2; pads[5] = base(&dc); pads[5].mute = 2; pads[5].level = 0; pads[63] = base(&d); pads[63].reverse = true;
  e.setProgram(3, pads);
  // attacco preciso al campione, senza ammorbidire il transiente; durata giusta
  run(40, {{37, 3, 0, 1}}); CHECK(L[36] == 0 && fabsf(L[37] - .5f) < 1e-6 && L[37] == R[37]); CHECK(fabsf(L[37 + 1000] - *d.at(1000)) < 1e-6); CHECK(L[37 + 4800] == 0 && e.sounding() == 0);
  // velocity
  L.clear(); R.clear(); run(2, {{0, 3, 0, .5f}}); CHECK(fabsf(L[0] - .25f) < 1e-6); e.silence(); run(4); CHECK(e.sounding() == 0);
  // 44.1 -> 48: intonazione e durata
  L.clear(); R.clear(); run(400, {{0, 3, 1, 1}}); double err = 0; for (int i = 100; i < 40000; i++) err = fmax(err, fabs(L[i] - .5 * sin(i * 2 * M_PI * 441 / 48000))); CHECK(err < .002); int n = 0; for (float x : R) n += x != 0; CHECK(abs(n - 48000) < 60); CHECK(fabsf(R[5000] + .25f) < 1e-4);
  // un pad MONO colpito due volte: la prima voce si chiude senza scatti forti
  L.clear(); run(20, {{0, 3, 2, 1}}); size_t at = L.size(); run(20, {{0, 3, 2, 1}}); CHECK(e.sounding() == 1); CHECK(fabsf(L.back() - .5f) < 1e-4); { float m = 0; for (size_t i = at + 1; i < L.size(); i++) m = fmaxf(m, L[i - 1] - L[i]); CHECK(m < .03f); } e.silence(); run(10); L.clear();
  // NOTE ON: il rilascio la chiude; ONE SHOT no
  run(20, {{0, 3, 3, 1}}); run(40, {{0, 3, 3, 0}}); CHECK(e.sounding() == 0); CHECK(jump() < .51f); run(5, {{0, 3, 2, 1}}); run(40, {{0, 3, 2, 0}}); CHECK(e.sounding() == 1); e.silence(); run(10);
  // colpo e rilascio nello stesso blocco
  run(1, {{10, 3, 3, 1}, {90, 3, 3, 0}}); run(40); CHECK(e.sounding() == 0);
  // gruppo di muto
  run(5, {{0, 3, 4, 1}}); L.clear(); run(10, {{0, 3, 5, 1}}); CHECK(e.sounding() == 1 && fabsf(L.back()) < 1e-3); e.silence(); run(10);
  // al contrario
  L.clear(); run(40, {{0, 3, 63, 1}}); CHECK(fabsf(L[100] - *d.at(4699)) < 1e-5 && fabsf(L[4000] - *d.at(799)) < 1e-5);
  // slice: solo la sua parte, sfumata in fondo
  pads[6] = base(&dc); pads[6].start = 1000; pads[6].end = 2000; e.setProgram(3, pads); L.clear(); run(12, {{0, 3, 6, 1}}); CHECK(fabsf(L[500] - .5f) < 1e-5 && L[1000] == 0 && L[999] < .02f && L[0] < .05f && jump() < .04f);
  // intonazione +12: meta' durata
  pads[6].tune = 12; e.setProgram(3, pads); L.clear(); run(8, {{0, 3, 6, 1}}); n = 0; for (float x : L) n += x != 0; CHECK(abs(n - 500) < 3);
  // inviluppo: decadimento a zero ferma la voce
  pads[7] = base(&dc); pads[7].decay = .1f; pads[7].sustain = 0; e.setProgram(3, pads); run(200, {{0, 3, 7, 1}}); CHECK(e.sounding() == 0);
  // filtro: il passa alto toglie la continua, il passa basso la lascia
  pads[8] = base(&dc); pads[8].filter = HighPass; pads[8].cutoff = .465991f; pads[9] = base(&dc); pads[9].filter = LowPass; pads[9].cutoff = .465991f; pads[9].reso = 1; e.setProgram(3, pads); L.clear(); run(80, {{0, 3, 8, 1}}); CHECK(fabsf(L.back()) < 1e-3); e.silence(); run(10); L.clear(); run(300, {{0, 3, 9, 1}}); CHECK(fabsf(L.back() - .5f) < .01f); e.silence(); run(10);
  // POLY, e molte piu' note delle voci
  pads[10] = base(&dc); pads[10].voices = 0; pads[10].level = .01f; e.setProgram(3, pads); for (int i = 0; i < 200; i++) run(1, {{i % 128, 3, 10, 1}}); CHECK(e.sounding() >= Engine::MaxVoices - 2 * Layers && e.sounding() <= Engine::MaxVoices); e.drop(&dc); CHECK(!e.busy(&dc)); 
  // tutto zitto, uscite
  run(2, {{0, 3, 10, 1}, {5, -1, 0, 0}}); run(10); CHECK(e.sounding() == 0); pads[0].bus = Out56; e.setProgram(3, pads); e.process(0, 0, 128); CHECK(!e.bus(5, 0)); L.clear(); run(1, {{0, 3, 0, 1}}, Out56); CHECK(fabsf(L[0] - .5f) < 1e-6);
  // ascolto e posizione
  Play p = base(&st); p.bus = ToMaster; e.silence(); run(10); e.preview(p, 1); run(10, {}, ToMaster); CHECK(fabs(e.position(&st) - 1280 * 44100. / 48000) < 2); e.stopPreview(); run(10); CHECK(e.position(&st) < 0);
  // loop: gira senza buchi, segue start e end mentre suona, secondo colpo = stop
  { static Data w(1, 48000, 48000); for (int i = 0; i < 48000; i++) *w.at(i) = i / 48000.f; Play q[64]; memset(q, 0, sizeof q); q[1] = base(&w); q[1].start = 1000; q[1].end = 3000; q[1].loop = Forward; q[1].loopAt = 1000; q[1].bus = 5; e.setProgram(ChopProgram, q); L.clear(); CHECK(e.toggle(ChopProgram, 1, 1)); run(100); CHECK(e.loopingPad(ChopProgram) == 1); bool ok = true; for (int i = 20; i < 12000; i++) ok &= fabsf(L[i] - (1000 + i % 2000) / 48000.f) < 1e-4; CHECK(ok);
    q[1].start = 20000; q[1].loopAt = 0; q[1].end = 20100; e.setProgram(ChopProgram, q); e.follow(ChopProgram); L.clear(); run(20); ok = true; for (float x : L) ok &= x >= .4166f && x < .4188f; CHECK(ok); q[1].end = 20001; e.setProgram(ChopProgram, q); e.follow(ChopProgram); run(20); CHECK(e.loopingPad(ChopProgram) == 1); CHECK(!e.toggle(ChopProgram, 1, 1)); run(10); CHECK(e.sounding() == 0); q[1].tune = 36; e.setProgram(ChopProgram, q); e.toggle(ChopProgram, 1, 1); run(5); e.stop(ChopProgram); run(10); CHECK(!e.busy(&w)); }
  // ---- v12
  { static Data w[4] = {{1, 48000, 48000}, {1, 48000, 48000}, {1, 48000, 48000}, {1, 48000, 48000}}; for (int k = 0; k < 4; k++) for (int i = 0; i < 48000; i++) *w[k].at(i) = (k + 1) * .1f;
    Play q[64]; memset(q, 0, sizeof q); q[0] = base(&w[0]); for (int k = 1; k < 4; k++) { q[0].more[k - 1] = q[0]; q[0].more[k - 1].data = &w[k]; } q[0].velocity = 0; q[0].curveA = Linear; q[0].decay = 0;
    auto once = [&](float vel) { e.silence(); run(4); e.setProgram(4, q); L.clear(); R.clear(); run(3, {{0, 4, 0, vel}}); return (int)lrintf(L[300] * 10); };
    CHECK(once(.1f) == 1 && once(.3f) == 2 && once(.6f) == 3 && once(1) == 4);
    q[0].velFrom = .2f; q[0].more[0].velFrom = .9f; q[0].more[1].velFrom = .5f; q[0].more[2].velFrom = .3f; CHECK(once(.1f) == 0 && once(.25f) == 1 && once(.35f) == 4 && once(.6f) == 3 && once(1) == 2);
    q[0].layerMode = RoundRobin; int a = once(1), b = once(1), c = once(1), d2 = once(1); CHECK(once(1) == a && (1 << a | 1 << b | 1 << c | 1 << d2) == 30 && b == a % 4 + 1);
    q[0].layerMode = Random; int seen = 0, last = 0, twice = 0; for (int i = 0; i < 200; i++) { int x = once(1); seen |= 1 << x; twice += x == last; last = x; } CHECK(seen == 30 && !twice);
    q[0].layerMode = Together; CHECK(once(1) == 10 && e.sounding() == 4); run(1, {{0, 4, 0, 1}}); run(4); CHECK(e.sounding() == 4);   // MONO: un colpo, quattro layer
    q[0].layerMode = Morphing; for (float m : {0.f, 1 / 3.f, 2 / 3.f, 1.f}) { q[0].morph = m; CHECK(once(1) == 1 + lrintf(m * 3)); } q[0].morph = .5f; once(1); CHECK(fabsf(L[300] - (.2f + .3f) * .70710678f) < 1e-4);
    q[0].morph = 0; once(1); q[0].morph = 1; e.setProgram(4, q); run(2); CHECK(fabsf(L.back() - .4f) < 1e-3);                     // si muove mentre suona
    q[0].morph = 0; q[0].velMorph = 1; CHECK(once(1) == 4); q[0].velMorph = 0; q[0].morph = .5f; q[0].lfoMorph = 1; q[0].lfoShape = Square; q[0].lfoRate = 10; once(1); CHECK(fabsf(L[300] - .4f) < 1e-3); run(20); CHECK(fabsf(L[2600] - .1f) < 1e-3); }
  // curve dell'inviluppo: durata esatta, forma giusta
  for (int cu = 0; cu < 3; cu++) { Play q[64]; memset(q, 0, sizeof q); q[0] = base(&dc); q[0].attack = .1f; q[0].curveA = cu; q[0].decay = .1f; q[0].curveD = cu; q[0].sustain = .5f; q[0].oneShot = false; q[0].release = .1f; q[0].curveR = cu; e.silence(); run(10); e.setProgram(4, q); L.clear(); run(100, {{0, 4, 0, 1}}); CHECK(fabsf(L[2400] / .5f - shape(cu, true, .5f)) < .003f); CHECK(fabsf(L[4800] - .5f) < 1e-3); CHECK(fabsf(L[7200] / .5f - (1 - .5f * shape(cu, false, .5f))) < .003f); CHECK(fabsf(L[9700] - .25f) < 1e-4); L.clear(); run(40, {{0, 4, 0, 0}}); CHECK(fabsf(L[2400] - .25f * (1 - shape(cu, false, .5f))) < .002f && L[4810] == 0 && e.sounding() == 0); CHECK(jump() < .02f); }
  CHECK(shape(Expo, true, .5f) < .1f && shape(Logar, true, .5f) > .9f && shape(Expo, false, .5f) > .9f && fabsf(shape(Expo, true, 1) - 1) < 1e-6);
  // inviluppo del filtro: chiuso, si apre con quantita' positiva; negativa chiude
  { static Data hi(1, 48000, 96000); for (int i = 0; i < 96000; i++) *hi.at(i) = .5f * sinf(i * 2 * M_PI * 3000 / 48000); auto loud = [&](int a, int b) { float m = 0; for (int i = a; i < b; i++) m = fmaxf(m, fabsf(L[i])); return m; };
    Play q[64]; memset(q, 0, sizeof q); q[0] = base(&hi); q[0].filter = LowPass; q[0].cutoff = .3f; q[0].fDecay = .2f; e.silence(); run(10); auto go = [&](float am) { q[0].envAmount = am; e.setProgram(4, q); e.silence(); run(10); L.clear(); run(200, {{0, 4, 0, 1}}); };
    go(0); CHECK(loud(500, 2000) < .02f); go(1); CHECK(loud(500, 1500) > .4f && loud(20000, 25000) < .02f); q[0].cutoff = 1; go(-1); CHECK(loud(200, 1200) < .05f && loud(20000, 25000) > .45f); q[0].cutoff = .3f; q[0].velCutoff = 1; go(0); CHECK(loud(500, 1500) > .4f); q[0].velCutoff = 0; q[0].lfoFilter = 1; q[0].cutoff = .5f; q[0].lfoRate = 2; q[0].lfoShape = Square; go(0); CHECK(loud(1000, 11000) > .45f && loud(14000, 22000) < .05f); }
  // LFO: intonazione, pan, livello, ritardo, tempo
  { Play q[64]; memset(q, 0, sizeof q); q[0] = base(&dc); q[0].lfoPan = 1; q[0].lfoShape = Square; q[0].lfoSync = 6; e.setTempo(120); e.silence(); run(10); e.setProgram(4, q); L.clear(); R.clear(); run(200, {{0, 4, 0, 1}}); CHECK(L[6000] < 1e-3 && R[6000] > .49f && L[18000] > .49f && R[18000] < 1e-3); CHECK(jump() < .04f);
    q[0].lfoPan = 0; q[0].lfoLevel = 1; q[0].lfoShape = SawUp; q[0].lfoFade = 0; e.setProgram(4, q); e.silence(); run(10); L.clear(); run(180, {{0, 4, 0, 1}}); CHECK(L[100] < .02f && fabsf(L[12000] - .25f) < .01f && L[22900] > .47f); q[0].lfoLevel = 0; static Data ramp(1, 48000, 90000); for (int i = 0; i < 90000; i++) *ramp.at(i) = i / 90000.f; q[0].data = &ramp; q[0].end = 90000; q[0].lfoPitch = 1; q[0].lfoShape = Square; e.setProgram(4, q); e.silence(); run(10); L.clear(); run(60, {{0, 4, 0, 1}}); CHECK(fabsf((L[6000] - L[1000]) * 90000 - 10000) < 40); e.drop(&ramp); }
  // loop con attacco: parte da start, poi gira tra loopAt e fine; avanti e indietro senza ripetere i bordi; al contrario
  { static Data w(1, 48000, 4000); for (int i = 0; i < 4000; i++) *w.at(i) = i / 4000.f; Play q[64]; memset(q, 0, sizeof q); q[0] = base(&w); q[0].end = 3000; q[0].loop = Forward; q[0].loopAt = 2000; q[0].oneShot = false; q[0].velocity = 0; e.silence(); run(10); auto go = [&]() { e.setProgram(4, q); e.silence(); run(10); L.clear(); run(100, {{0, 4, 0, 1}}); }; go(); bool ok = true; for (int i = 0; i < 12000; i++) ok &= fabsf(L[i] * 4000 - (i < 3000 ? i : 2000 + (i - 3000) % 1000)) < .1f; CHECK(ok);
    q[0].loop = PingPong; go(); ok = true; for (int i = 0; i < 12000; i++) { int x = i < 3000 ? i : (i - 2000) % 1998, y = i < 3000 ? i : 2000 + (x < 999 ? x : 1998 - x); ok &= fabsf(L[i] * 4000 - y) < .1f; } CHECK(ok); q[0].tune = 7; go(); for (float x : L) ok &= x < .7502f && x >= -.001f; CHECK(ok && e.sounding() == 1); q[0].tune = 0; q[0].reverse = true; q[0].loop = Forward; go(); CHECK(fabsf(L[500] * 4000 - 2499) < .1f && fabsf(L[1500] * 4000 - 2499) < .1f); q[0].end = q[0].loopAt + 1; go(); CHECK(e.sounding() == 1); run(30, {{0, 4, 0, 0}}); CHECK(e.sounding() == 0); }
  // ---- v13: keygroup
  { static Data sn(1, 48000, 96000); for (int i = 0; i < 96000; i++) *sn.at(i) = .2f * sinf(i * 2 * M_PI * 480 / 48000); const int K = Drums + 2; Play q[64]; memset(q, 0, sizeof q); q[0] = base(&sn); q[0].low = 0, q[0].high = 59, q[0].root = 48, q[0].oneShot = false, q[0].voices = 0; q[1] = q[0]; q[1].low = 60, q[1].high = 127, q[1].root = 72; q[0].velocity = q[1].velocity = 0; e.silence(); run(20); e.setProgram(K, q);
    auto freq = [&](int a, int b) { int n = 0, f = -1, l = 0; for (int i = a + 1; i < b; i++) if (L[i - 1] < 0 && L[i] >= 0) { if (f < 0) f = i; else n++; l = i; } return n ? n * 48000. / (l - f) : 0; };
    auto one = [&](int note) { e.silence(); run(20); L.clear(); run(40, {{0, K, note, 1}}); return freq(200, 5000); };
    CHECK(fabs(one(72) - 480) < 2 && fabs(one(60) - 240) < 2 && fabs(one(59) - 480 * pow(2, 11 / 12.)) < 4 && fabs(one(84) - 960) < 4);
    // polifonia vera: ogni nota si rilascia da sola
    e.silence(); run(20); run(4, {{0, K, 60, 1}, {0, K, 64, 1}, {5, K, 67, 1}}); CHECK(e.sounding() == 3); run(40, {{0, K, 64, 0}}); CHECK(e.sounding() == 2); run(40, {{0, K, 60, 0}, {0, K, 67, 0}}); CHECK(e.sounding() == 0); run(3, {{0, K, 60, 1}, {9, K, 60, 1}}); run(40, {{0, K, 60, 0}}); CHECK(e.sounding() == 1); run(40, {{0, K, 60, 0}}); CHECK(e.sounding() == 0);
    // zone sovrapposte: una nota sola per la polifonia; monofonico e a tre voci
    q[0].high = 127; q[0].voices = q[1].voices = 1; e.setProgram(K, q); run(4, {{0, K, 70, 1}}); CHECK(e.sounding() == 2); run(4, {{0, K, 71, 1}}); CHECK(e.sounding() == 2); run(40, {{0, K, 71, 0}}); CHECK(e.sounding() == 0); q[0].voices = q[1].voices = 3; q[0].release = q[1].release = 1; e.setProgram(K, q); for (int n = 60; n < 63; n++) run(1, {{0, K, n, 1}}); run(1, {{0, K, 61, 0}}); run(4, {{0, K, 63, 1}}); CHECK(e.sounding() == 6); L.clear(); run(400, {{0, K, 60, 0}, {0, K, 62, 0}}); CHECK(e.sounding() == 1); e.silence(); run(10); CHECK(e.peak() >= 6 && e.peak() == 0);
    // tetto delle voci senza scatti
    q[0].high = 59; q[0].voices = q[1].voices = 0; q[1].level = .1f; e.setProgram(K, q); L.clear(); for (int i = 0; i < 300; i++) run(1, {{0, K, 60 + i % 40, 1}}); CHECK(e.sounding() <= Engine::MaxVoices && e.sounding() >= 72); e.silence(); run(10);
    // il filtro segue i tasti
    q[1].level = 1; q[1].filter = LowPass; q[1].cutoff = .3f; q[1].low = 0; q[0].data = 0; e.setProgram(K, q); one(96); float a0 = 0; for (int i = 2000; i < 5000; i++) a0 = fmaxf(a0, L[i]); q[1].keyCutoff = 1; e.setProgram(K, q); one(96); float a1 = 0; for (int i = 2000; i < 5000; i++) a1 = fmaxf(a1, L[i]); CHECK(a1 > a0 * 4); e.silence(); run(10); e.drop(&sn); }
  // portamento
  { static Data rp(1, 48000, 400000); for (int i = 0; i < 400000; i++) *rp.at(i) = i / 400000.f; const int K = Drums + 3; Play q[64]; memset(q, 0, sizeof q); q[0] = base(&rp); q[0].low = 0, q[0].high = 127, q[0].root = 60, q[0].oneShot = false, q[0].voices = 1, q[0].velocity = 0, q[0].release = .001f; q[0].glide = .1f;
    auto semis = [&](int a) { return 12 * log2((L[a + 40] - L[a]) * 400000 / 40.); };      // la pendenza della rampa e' l'altezza
    auto two = [&](bool tied, int a, int b) { e.silence(); run(10); e.setProgram(K, q); run(20, {{0, K, a, 1}}); if (!tied) run(10, {{0, K, a, 0}}); L.clear(); run(80, {{0, K, b, 1}}); };
    e.silence(); run(10); e.setProgram(K, q); L.clear(); run(40, {{0, K, 72, 1}}); CHECK(fabs(semis(600) - 12) < .1);                       // la prima nota non scivola
    two(false, 60, 72); CHECK(fabs(semis(1200) - 3) < .3 && fabs(semis(2400) - 6) < .3 && fabs(semis(3600) - 9) < .3 && fabs(semis(4900) - 12) < .05 && fabs(semis(9000) - 12) < .05);
    two(true, 72, 60); CHECK(fabs(semis(2400) - 6) < .3 && fabs(semis(5000)) < .05); CHECK(e.sounding() == 1);
    q[0].glideSteps = true; two(false, 60, 64); CHECK(fabs(semis(2400) - 2) < .05 && fabs(semis(1300) - 1) < .05); q[0].glideSteps = false;
    q[0].glideSpeed = true; two(false, 60, 66); CHECK(fabs(semis(1200) - 3) < .3 && fabs(semis(2600) - 6) < .05); q[0].glideSpeed = false;
    q[0].glideWhen = GlideLegato; two(false, 60, 72); CHECK(fabs(semis(500) - 12) < .1); two(true, 60, 72); CHECK(fabs(semis(2400) - 6) < .3 && L[200] < .01f);   // riparte da capo
    q[0].glideWhen = GlideSlide; two(true, 60, 72); CHECK(fabs(semis(2400) - 6) < .3 && fabs(semis(5000) - 12) < .1 && L[0] > .005f && e.sounding() == 1); run(5, {{0, K, 60, 0}}); CHECK(e.sounding() == 1); run(5, {{0, K, 72, 0}}); CHECK(e.sounding() == 0);
    e.silence(); run(10); run(20, {{0, K, 60, 1}}); run(19, {{0, K, 72, 1}}); L.clear(); run(60, {{0, K, 60, 1}}); CHECK(fabs(semis(100) - 5.9) < .5 && fabs(semis(5000)) < .1);   // invertita a meta' strada
    q[0].voices = 3; two(true, 60, 72); CHECK(e.sounding() == 2); two(false, 60, 72); CHECK(fabs(semis(500) - 12) < .1);
    q[0].glideWhen = GlideAlways; q[0].glide = 0; two(false, 60, 72); CHECK(fabs(semis(100) - 12) < .1); e.silence(); run(10); e.drop(&rp); }
  // curve in continuo: a meta' strada tra due curve si sta in mezzo, e la forma e' quella disegnata, anche in 10 secondi
  { for (float t = .1f; t < 1; t += .2f) { float last = -1; for (float c = 0; c <= 2.001f; c += .1f) { const float x = shape(c, true, t); CHECK(x > last); last = x; } } CHECK(shape(1, true, .3f) == .3f && fabsf(shape(.97f, true, .5f) - .5f) < .03f);
    for (float cu : {.02f, .5f, .96f, 1.04f, 1.5f}) for (float T : {.002f, .1f, 10.f}) { Env v; memset(&v, 0, sizeof v); v.go(1, T, cu, true, 48000); const int n = v.left; bool ok = true; for (int i = 1; i <= n; i++) { v.tick(); ok &= fabsf(v.v - shape(cu, true, i / (float)n)) < (T < .01f ? .01f : .004f); } CHECK(ok && v.v == 1 && !v.left); } }
  // inviluppo dell'intonazione
  { static Data rp(1, 48000, 400000); for (int i = 0; i < 400000; i++) *rp.at(i) = i / 400000.f; Play q[64]; memset(q, 0, sizeof q); q[0] = base(&rp); q[0].velocity = 0; q[0].pitchEnv = 24; q[0].pDecay = .1f; q[0].pCurveD = Linear; q[0].pCurveA = Linear;
    auto semis = [&](int a) { return 12 * log2((L[a + 40] - L[a]) * 400000 / 40.); }; auto go = [&](float vel) { e.silence(); run(10); e.setProgram(4, q); L.clear(); run(80, {{0, 4, 0, vel}}); };
    go(1); CHECK(fabs(semis(20) - 24) < .5 && fabs(semis(2400) - 12) < .4 && fabs(semis(5000)) < .05 && fabs(semis(9000)) < .05);
    q[0].pitchEnv = -12; q[0].pAttack = .05f; q[0].pSustain = .5f; go(1); CHECK(fabs(semis(20)) < .2 && fabs(semis(1200) + 6) < .3 && fabs(semis(8000) + 6) < .1);
    q[0].velPitch = 1; go(.5f); CHECK(fabs(semis(8000) + 3) < .1); q[0].velPitch = 0; q[0].oneShot = false; q[0].release = 1; q[0].pRelease = .05f; q[0].pCurveR = Linear; go(1); L.clear(); run(40, {{0, 4, 0, 0}}); CHECK(fabs(e.position(&rp)) > 0 && e.sounding() == 1); e.silence(); run(10); e.drop(&rp); }
  // dissolvenza del loop: un giro sbagliato scatta, con XFADE no; il volume resta quello anche su suoni diversi
  { static Data s1(1, 48000, 48000), ns(1, 48000, 48000); unsigned r = 5; for (int i = 0; i < 48000; i++) *s1.at(i) = .4f * sinf(i * .02f), *ns.at(i) = (rand_r(&r) % 2001 - 1000) / 2000.f; Play q[64]; memset(q, 0, sizeof q); q[0] = base(&s1); q[0].oneShot = false; q[0].loop = Forward; q[0].loopAt = 10000; q[0].end = 15105; auto go = [&]() { e.setProgram(4, q); e.silence(); run(10); L.clear(); run(400, {{0, 4, 0, 1}}); };
    go(); float bad = jump(); q[0].fade = 2000; q[0].alike = 0; go(); CHECK(bad > .1f && jump() < .012f); q[0].tune = 5; go(); CHECK(jump() < .016f); q[0].tune = 0; q[0].reverse = true; go(); L.erase(L.begin(), L.begin() + 20); CHECK(jump() < .012f); q[0].reverse = false;
    q[0].data = &ns; go(); double in = 0, out = 0; int ni = 0, no = 0; for (int i = 15105; i < 51000; i++) { int x = (i - 10000) % 5105; if (x > 3605 && x < 4605) in += L[i] * L[i], ni++; else if (x < 3000) out += L[i] * L[i], no++; } CHECK(fabs(sqrt(in / ni) / sqrt(out / no) - 1) < .06);
    // al rilascio: si resta nel giro, oppure si prosegue nel sample senza scatti
    q[0].data = &s1; q[0].release = 2; q[0].curveR = Linear; go(); run(100, {{0, 4, 0, 0}}); CHECK(e.position(&s1) < 15105); go(); q[0].loopOut = true; go(); L.clear(); run(100, {{0, 4, 0, 0}}); CHECK(e.position(&s1) > 15200 && jump() < .012f); run(300); CHECK(e.sounding() == 0); for (int k = 0; k < 30; k++) { e.silence(); run(10); L.clear(); run(150 + k, {{0, 4, 0, 1}}); run(120, {{0, 4, 0, 0}}); CHECK(e.position(&s1) > 15105 && jump() < .012f); } q[0].loop = PingPong; q[0].fade = 0; go(); run(100, {{0, 4, 0, 0}}); CHECK(e.position(&s1) > 15105); e.silence(); run(10); }
  // file
  st.measure(); CHECK(writeWav("/tmp/st.wav", st)); std::string err2; auto q = readAudio("/tmp/st.wav", err2); CHECK(q && q->channels == 2 && q->rate == 44100 && q->frames == 44100); float w = 0; if (q) for (size_t i = 0; i < q->raw.size(); i++) w = fmaxf(w, fabsf(q->raw[i] - st.raw[i])); CHECK(w < 2e-7f); CHECK(!readAudio("/tmp/nonesiste.wav", err2)); { FILE *f = fopen("/tmp/rotto.wav", "wb"); fwrite("RIFF....WAVEfmt ", 1, 16, f); fclose(f); } CHECK(!readAudio("/tmp/rotto.wav", err2)); float lo, hi; st.range(0, 44100, lo, hi); CHECK(hi > .499f && lo < -.499f); CHECK(isAudio("a.WAV") && isAudio("b.aiff") && !isAudio("._a.wav") && !isAudio("wav"));
  printf("sampler: %d checks, %d failed\n", total, failed); return failed != 0;
}
