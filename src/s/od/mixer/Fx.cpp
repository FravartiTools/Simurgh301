#include <od/mixer/Fx.h>
#include <od/mixer/Probe.h>
#include <algorithm>
#include <complex>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace fx
{
  double Rack::rate = 48000;
  std::atomic<float> Rack::bpm(120);
  std::atomic<double> Rack::beat(-1);
  typedef double Real;
  static const Real Tiny = 1e-20;                    // tiene i filtri lontani dai numeri denormali

  // ------------------------------------------------------------------ tabelle

  static const char *lowTypes[] = {"SHELF", "HIGH PASS 12", "HIGH PASS 24", "OFF"}, *bellTypes[] = {"BELL", "OFF"}, *highTypes[] = {"SHELF", "LOW PASS 12", "LOW PASS 24", "OFF"};
  static const char *ratios[] = {"1.5 : 1", "2 : 1", "3 : 1", "4 : 1", "5 : 1", "10 : 1"}, *attacks[] = {"0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms"}, *releases[] = {"0.1 s", "0.3 s", "0.6 s", "1.2 s", "AUTO"};
  static const char *offOn[] = {"OFF", "ON"}, *styles[] = {"SOFT", "HARD", "TANH"}, *overs[] = {"OFF", "2X", "4X"};
  static const float ratioOf[] = {1.5f, 2, 3, 4, 5, 10};
  static const double attackOf[] = {1e-4, 3e-4, 1e-3, 3e-3, 1e-2, 3e-2}, releaseOf[] = {.1, .3, .6, 1.2, 0};
  double attackTime(int s) { return attackOf[std::min(std::max(s, 0), 5)]; }
  double releaseTime(int s) { return releaseOf[std::min(std::max(s, 0), 4)]; }

#define BAND(names, top, def, hz, f) {f " TYPE", 0, top, def, Step, Names, names}, {f " FREQ", 20, 20000, hz, Log, Hz, 0}, {f " GAIN", -18, 18, 0, Lin, Db, 0}, {f " Q", .3f, 12, .707f, Log, Plain, 0}
  static const Param eq[] = {BAND(lowTypes, 3, 0, 80, "LOW"), BAND(bellTypes, 1, 0, 250, "MID 1"), BAND(bellTypes, 1, 0, 1000, "MID 2"), BAND(bellTypes, 1, 0, 4000, "MID 3"), BAND(highTypes, 3, 0, 10000, "HIGH"), {"OUTPUT", -18, 18, 0, Lin, Db, 0}};
  static const Param comp[] = {{"THRESHOLD", -50, 0, -14, Lin, Db, 0}, {"RATIO", 0, 5, 3, Step, Names, ratios}, {"ATTACK", 0, 5, 4, Step, Names, attacks}, {"RELEASE", 0, 4, 4, Step, Names, releases},
                               {"MAKEUP", 0, 24, 0, Lin, Db, 0}, {"MIX", 0, 100, 100, Lin, Percent, 0}, {"SIDECHAIN HIGH PASS", 20, 500, 20, Log, Hz, 0}, {"SIDECHAIN FROM", 0, Points, 0, Step, Plain, 0},
                               {"LISTEN TO SIDECHAIN", 0, 1, 0, Step, Names, offOn}, {"KNEE", 0, 18, 6, Lin, Db, 0}};
  static const Param clip[] = {{"INPUT", -12, 24, 0, Lin, Db, 0}, {"THRESHOLD", -24, 0, -1, Lin, Db, 0}, {"STYLE", 0, 2, 0, Step, Names, styles}, {"OUTPUT", -24, 12, 0, Lin, Db, 0}, {"MIX", 0, 100, 100, Lin, Percent, 0}, {"OVERSAMPLING", 0, 2, 1, Step, Names, overs}};
  static const char *drives[] = {"OVERDRIVE", "DISTORTION", "FUZZ"}, *filters[] = {"OFF", "BEFORE", "AFTER", "BOTH"}, *codings[] = {"LINEAR", "COMPANDED"};
  static const char *modes[] = {"CHORUS", "VIBRATO", "FLANGER"}, *syncs[] = {"OFF", "8 BARS", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/8 T", "1/16"}, *stages[] = {"4", "6", "8", "12"};
  static const Param limit[] = {{"INPUT", 0, 24, 0, Lin, Db, 0}, {"CEILING", -12, 0, -1, Lin, Db, 0}, {"RELEASE", 10, 1000, 120, Log, Ms, 0}, {"AUTO RELEASE", 0, 1, 1, Step, Names, offOn}, {"TRUE PEAK", 0, 1, 1, Step, Names, offOn}};
  static const Param drive[] = {{"STYLE", 0, 2, 0, Step, Names, drives}, {"DRIVE", 0, 48, 12, Lin, Db, 0}, {"TONE", 500, 20000, 9000, Log, Hz, 0}, {"BIAS", 0, 100, 15, Lin, Percent, 0},
                                {"LOW CUT", 20, 500, 20, Log, Hz, 0}, {"MIX", 0, 100, 100, Lin, Percent, 0}, {"OUTPUT", -24, 12, 0, Lin, Db, 0}, {"OVERSAMPLING", 0, 2, 1, Step, Names, overs}};
  static const Param crush[] = {{"BIT DEPTH", 1, 16, 12, Lin, Plain, 0}, {"SAMPLE RATE", 400, 48000, 24000, Log, Hz, 0}, {"FILTER", 0, 3, 3, Step, Names, filters}, {"CODING", 0, 1, 0, Step, Names, codings},
                                {"INPUT", -12, 24, 0, Lin, Db, 0}, {"JITTER", 0, 100, 0, Lin, Percent, 0}, {"MIX", 0, 100, 100, Lin, Percent, 0}, {"OUTPUT", -24, 12, 0, Lin, Db, 0}};
  static const Param chorus[] = {{"MODE", 0, 2, 0, Step, Names, modes}, {"RATE", .02f, 12, .6f, Log, Hz, 0}, {"DEPTH", 0, 100, 50, Lin, Percent, 0}, {"DELAY", .3f, 30, 12, Log, Ms, 0},
                                 {"FEEDBACK", -95, 95, 0, Lin, Percent, 0}, {"WIDTH", 0, 100, 100, Lin, Percent, 0}, {"MIX", 0, 100, 50, Lin, Percent, 0}, {"SYNC", 0, 9, 0, Step, Names, syncs}};
  static const Param phaser[] = {{"RATE", .02f, 12, .4f, Log, Hz, 0}, {"DEPTH", 0, 100, 70, Lin, Percent, 0}, {"CENTER", 100, 5000, 800, Log, Hz, 0}, {"FEEDBACK", -95, 95, 30, Lin, Percent, 0},
                                 {"STAGES", 0, 3, 1, Step, Names, stages}, {"WIDTH", 0, 100, 50, Lin, Percent, 0}, {"MIX", 0, 100, 50, Lin, Percent, 0}, {"SYNC", 0, 9, 0, Step, Names, syncs}};
  static const char *echoSyncs[] = {"OFF", "1/32", "1/16 T", "1/16", "1/8 T", "1/16 .", "1/8", "1/4 T", "1/8 .", "1/4", "1/2 T", "1/4 .", "1/2", "1 BAR"}, *pings[] = {"STEREO", "PING PONG"}, *heads[] = {"1", "2", "3"};
  static const char *rooms[] = {"ROOM", "PLATE", "HALL"}, *pitches[] = {"+12", "+7", "+19", "+24", "-12", "+5"};
  static const Param tape[] = {{"TIME", 20, 2000, 375, Log, Ms, 0}, {"SYNC", 0, 13, 0, Step, Names, echoSyncs}, {"FEEDBACK", 0, 110, 40, Lin, Percent, 0}, {"MIX", 0, 100, 25, Lin, Percent, 0},
                               {"TAPE DRIVE", 0, 100, 30, Lin, Percent, 0}, {"LOW CUT", 20, 1000, 120, Log, Hz, 0}, {"HIGH CUT", 800, 18000, 5000, Log, Hz, 0}, {"WOW + FLUTTER", 0, 100, 20, Lin, Percent, 0},
                               {"MODE", 0, 1, 0, Step, Names, pings}, {"HEADS", 0, 2, 0, Step, Names, heads}, {"DUCKING", 0, 100, 0, Lin, Percent, 0}, {"HOLD", 0, 1, 0, Step, Names, offOn}};
  static const Param reverb[] = {{"TYPE", 0, 2, 1, Step, Names, rooms}, {"DECAY", .2f, 30, 2, Log, Seconds, 0}, {"SIZE", 0, 100, 60, Lin, Percent, 0}, {"PRE DELAY", 0, 250, 10, Lin, Ms, 0},
                                 {"HIGH DAMP", 800, 18000, 6500, Log, Hz, 0}, {"LOW CUT", 20, 1000, 150, Log, Hz, 0}, {"MODULATION", 0, 100, 35, Lin, Percent, 0}, {"MIX", 0, 100, 20, Lin, Percent, 0},
                                 {"SHIMMER", 0, 100, 0, Lin, Percent, 0}, {"SHIMMER PITCH", 0, 5, 0, Step, Names, pitches}, {"WIDTH", 0, 100, 100, Lin, Percent, 0}, {"FREEZE", 0, 1, 0, Step, Names, offOn}};
  static const char *scatters[] = {"OFF", "DETUNE", "OCTAVES", "FIFTHS", "MINOR", "MAJOR", "ANYTHING"}, *grainSyncs[] = {"OFF", "1 BAR", "1/2", "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/64"};
  static const char *wanders[] = {"8 SEC", "4 SEC", "2 SEC", "1 SEC", "1/2 SEC", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16"};
  static const Param grain[] = {{"POSITION", 0, 3000, 60, Lin, Ms, 0}, {"SIZE", 15, 1000, 160, Log, Ms, 0}, {"PITCH", -24, 24, 0, Lin, Semis, 0}, {"DENSITY", 1, 100, 18, Log, Plain, 0},
                                {"SPRAY", 0, 100, 10, Lin, Percent, 0}, {"TEXTURE", 0, 100, 55, Lin, Percent, 0}, {"SPREAD", 0, 100, 60, Lin, Percent, 0}, {"MIX", 0, 100, 50, Lin, Percent, 0},
                                {"FEEDBACK", 0, 100, 0, Lin, Percent, 0}, {"PITCH SCATTER", 0, 6, 0, Step, Names, scatters}, {"REVERSE", 0, 100, 0, Lin, Percent, 0}, {"FREEZE", 0, 1, 0, Step, Names, offOn},
                                {"LOOSE TIMING", 0, 100, 50, Lin, Percent, 0}, {"SYNC", 0, 9, 0, Step, Names, grainSyncs}, {"WANDER", 0, 100, 0, Lin, Percent, 0}, {"WANDER EVERY", 0, 11, 1, Step, Names, wanders}};
  static const char *scopeSyncs[] = {"OFF", "1/16", "1/8", "1/4", "1/2", "1 BAR"}, *triggers[] = {"OFF", "RISING", "FALLING"};
  static const Param scope[] = {{"TIME", .5f, 2000, 20, Log, Ms, 0}, {"SYNC", 0, 5, 0, Step, Names, scopeSyncs}, {"AMPLITUDE", -12, 48, 0, Lin, Db, 0}, {"TRIGGER", 0, 2, 1, Step, Names, triggers},
                                {"TRIGGER LEVEL", -90, 90, 0, Lin, Percent, 0}, {"FREEZE", 0, 1, 0, Step, Names, offOn}};
  float scopeBeats(int s) { static const float b[] = {0, .25f, .5f, 1, 2, 4}; return b[std::min(std::max(s, 0), 5)]; }
  static const Info infos[] = {{"-", "-", "", 0, 0}, {"EQ", "EQ5", "Five bands: shelf or cut at the ends, three bells", 21, eq}, {"BUS COMP", "BUSCOMP", "Glue compressor, with sidechain from any point", 10, comp}, {"CLIPPER", "CLIP", "Soft, hard or tanh, cuts the peaks", 6, clip},
                               {"LIMITER", "LIMIT", "Looks ahead, never goes over. Only on the MASTER", 5, limit}, {"DISTORTION", "DRIVE", "Overdrive, distortion or fuzz", 8, drive},
                               {"DEGRADER", "CRUSH", "Fewer bits, lower sample rate", 8, crush}, {"CHORUS", "CHORUS", "Chorus, vibrato or flanger", 8, chorus}, {"PHASER", "PHASER", "From 4 to 12 stages", 8, phaser},
                               {"TAPE ECHO", "TAPE", "Tape delay, in time, with wow and drive", 12, tape}, {"REVERB", "REVERB", "Room, plate or hall, with shimmer", 12, reverb}, {"GRAINS", "GRAINS", "Clouds of little pieces, with freeze", 16, grain},
                               {"SCOPE", "SCOPE", "Oscilloscope, left and right. The sound is not touched", 6, scope}};
  static_assert(sizeof infos / sizeof *infos == NTypes, "tabella degli effetti");

  const Info &info(int t) { return infos[t > 0 && t < NTypes ? t : 0]; }
  int typeOf(const char *id) { for (int i = 1; i < NTypes; i++) if (!strcmp(infos[i].id, id)) return i; return None; }
  // Con -ffast-math i confronti non fermano i NaN: si guardano i bit
  static bool number(float v) { uint32_t i; memcpy(&i, &v, 4); return (i & 0x7F800000) != 0x7F800000; }
  static float in01(float v) { return number(v) && v > 0 ? (v < 1 ? v : 1) : 0; }
  float real(int t, int p, float u)
  {
    const Param &q = info(t).param[p];
    u = in01(u);
    if (q.curve == Log) return q.lo * powf(q.hi / q.lo, u);
    const float x = q.lo + u * (q.hi - q.lo);
    return q.curve == Step ? floorf(x + 0.5f) : x;
  }
  float unit(int t, int p, float x)
  {
    const Param &q = info(t).param[p];
    if (!number(x) || x < q.lo) x = q.lo;
    if (x > q.hi) x = q.hi;
    return in01(q.curve == Log ? logf(x / q.lo) / logf(q.hi / q.lo) : (x - q.lo) / (q.hi - q.lo));
  }
  std::string pointName(int i)
  {
    char a[16];
    if (i < 64) snprintf(a, sizeof a, "CH %d", i + 1);
    else if (i < 68) snprintf(a, sizeof a, "RETURN %c", 'A' + i - 64);
    else if (i < 72) snprintf(a, sizeof a, "SUB %d", i - 67);
    else return "MASTER";
    return a;
  }
  std::string text(int t, int p, float u)
  {
    const Param &q = info(t).param[p];
    const float x = real(t, p, u);
    char a[32];
    if (t == Comp && p == KeySource) return x < 1 ? "ITSELF" : pointName((int)x - 1);
    if (((t == Comp && p == KeyFilter) || (t == Drive && p == DrLow)) && x < 20.5f) return "OFF";
    if (t == Grain && p == GrDensity) { snprintf(a, sizeof a, "%.1f / SEC", x); return a; }
    if (t == Crush && p == CrBits) { snprintf(a, sizeof a, "%.1f BIT", x); return a; }
    switch (q.unit)
    {
    case Names: return q.names[(int)(x - q.lo)];
    case Hz: snprintf(a, sizeof a, x < 10 ? "%.2f Hz" : x < 100 ? "%.1f Hz" : x < 1000 ? "%.0f Hz" : x < 10000 ? "%.2f kHz" : "%.1f kHz", x < 1000 ? x : x / 1000); break;
    case Db: snprintf(a, sizeof a, q.lo < 0 && q.hi > 0 && fabsf(x) >= .05f ? "%+.1f dB" : "%.1f dB", fabsf(x) < .05f ? 0.0f : x); break;
    case Percent: snprintf(a, sizeof a, "%.0f %%", fabsf(x) < .5f ? 0.0f : x); break;
    case Semis: snprintf(a, sizeof a, fabsf(x) < .005f ? "0" : "%+.2f ST", x); break;
    case Seconds: snprintf(a, sizeof a, x < 10 ? "%.2f s" : "%.1f s", x); break;
    case Ms: snprintf(a, sizeof a, x < 100 ? "%.1f ms" : "%.0f ms", x); break;
    default: snprintf(a, sizeof a, "%.2f", x);
    }
    return a;
  }

  // ------------------------------------------------------------------ conti svelti

  static inline float log2f_(float x)                // errore: meno di un centesimo di dB
  {
    union { float f; uint32_t i; } u = {x}, m;
    m.i = (u.i & 0x007FFFFF) | 0x3F800000;
    const float y = m.f, e = (float)((int)(u.i >> 23) - 127);
    return e + ((((0.0442437f * y + -0.4124812f) * y + 1.6210425f) * y + -3.5390498f) * y + 5.0855141f) * y + -2.7992693f;
  }
  static inline float exp2f_(float x)
  {
    x = std::min(std::max(x, -60.0f), 60.0f);
    const float f = floorf(x), r = x - f;
    union { uint32_t i; float f; } u;
    u.i = (uint32_t)((int)f + 127) << 23;
    return u.f * (1 + r * (0.6931472f + r * (0.2402265f + r * (0.0555041f + r * (0.0096181f + r * 0.0013333f)))));
  }
  static inline float lin(float dB) { return exp2f_(dB * 0.16609640f); }

  // ------------------------------------------------------------------ equalizzatore

  struct Bi { Real b0, b1, b2, a1, a2; bool flat() const { return b0 == 1 && b1 == 0 && b2 == 0 && a1 == 0 && a2 == 0; } };
  static const Bi Through = {1, 0, 0, 0, 0};
  enum Shape { Flat, Bell, LowShelf, HighShelf, HighPass, LowPass };

  // Bell e passa alto/basso: progetto "matched" (Vicanek), la curva resta quella analogica fino in cima
  static Bi design(int shape, double hz, double dB, double q, double rate)
  {
    if (shape == Flat || (shape <= HighShelf && fabs(dB) < 1e-3)) return Through;
    const double w = 2 * M_PI * std::min(hz, rate * 0.48) / rate;
    Bi o;
    if (shape == LowShelf || shape == HighShelf)
    {
      const double A = pow(10, dB / 40), c = cos(w), s = sin(w) / (2 * q), k = 2 * sqrt(A) * s, h = shape == LowShelf ? 1 : -1;
      const double a0 = (A + 1) + h * (A - 1) * c + k;
      o.b0 = A * ((A + 1) - h * (A - 1) * c + k) / a0;
      o.b1 = h * 2 * A * ((A - 1) - h * (A + 1) * c) / a0;
      o.b2 = A * ((A + 1) - h * (A - 1) * c - k) / a0;
      o.a1 = -h * 2 * ((A - 1) + h * (A + 1) * c) / a0;
      o.a2 = ((A + 1) + h * (A - 1) * c - k) / a0;
      return o;
    }
    const double G = pow(10, dB / 20), z = 1 / (2 * q * (shape == Bell ? sqrt(G) : 1.0));
    const double e = exp(-z * w);
    o.a1 = z <= 1 ? -2 * e * cos(sqrt(1 - z * z) * w) : -2 * e * cosh(sqrt(z * z - 1) * w);
    o.a2 = e * e;
    const double p1 = sin(w / 2) * sin(w / 2), p0 = 1 - p1, p2 = 4 * p0 * p1;
    const double A0 = (1 + o.a1 + o.a2) * (1 + o.a1 + o.a2), A1 = (1 - o.a1 + o.a2) * (1 - o.a1 + o.a2), A2 = -4 * o.a2;
    const double S = A0 * p0 + A1 * p1 + A2 * p2;
    if (shape == HighPass)
    {
      o.b0 = q * sqrt(S) / (4 * p1);
      o.b1 = -2 * o.b0, o.b2 = o.b0;
    }
    else if (shape == LowPass)
    {
      const double B1 = std::max((S * q * q - A0 * p0) / p1, 0.0);
      o.b0 = (sqrt(A0) + sqrt(B1)) / 2, o.b1 = sqrt(A0) - o.b0, o.b2 = 0;
    }
    else
    {
      const double R1 = S * G * G, R2 = (-A0 + A1 + 4 * (p0 - p1) * A2) * G * G;
      const double B0 = A0, B2 = (R1 - R2 * p1 - B0) / (4 * p1 * p1), B1 = std::max(R2 + B0 + 4 * (p1 - p0) * B2, 0.0);
      const double W = (sqrt(B0) + sqrt(B1)) / 2;
      o.b0 = (W + sqrt(std::max(W * W + B2, 0.0))) / 2;
      o.b1 = (sqrt(B0) - sqrt(B1)) / 2, o.b2 = -B2 / (4 * o.b0);
    }
    return o;
  }
  static void designEq(const float *v, double rate, Bi *o)   // 7: cinque bande e il secondo stadio dei 24 dB
  {
    o[5] = o[6] = Through;
    for (int b = 0; b < 5; b++)
    {
      const float *p = v + b * 4;
      const int at = b * 4, t = (int)real(Eq, at, p[0]);
      const double hz = real(Eq, at + 1, p[1]), dB = real(Eq, at + 2, p[2]), q = real(Eq, at + 3, p[3]);
      if (b > 0 && b < 4) o[b] = design(t ? Flat : Bell, hz, dB, q, rate);
      else if (t == 1) o[b] = design(b ? LowPass : HighPass, hz, 0, q, rate);
      else if (t == 2) o[b] = design(b ? LowPass : HighPass, hz, 0, .5412, rate), o[b ? 6 : 5] = design(b ? LowPass : HighPass, hz, 0, q * 1.3066 / .70710678, rate);
      else o[b] = design(t ? Flat : b ? HighShelf : LowShelf, hz, dB, q, rate);
    }
  }
  float eqDb(const float *v, double hz, double rate, int band)
  {
    Bi o[7];
    designEq(v, rate, o);
    const double p = sin(M_PI * hz / rate) * sin(M_PI * hz / rate);
    double g = 1;
    for (int i = 0; i < 7; i++)
    {
      if (band >= 0 && i != band && !(band == 0 && i == 5) && !(band == 4 && i == 6)) continue;
      const Bi &c = o[i];
      auto m = [p](double x, double y, double z) { return (x + y + z) * (x + y + z) * (1 - p) + (x - y + z) * (x - y + z) * p - 4 * x * z * 4 * p * (1 - p); };
      g *= std::max(m(c.b0, c.b1, c.b2), 1e-20) / std::max(m(1, c.a1, c.a2), 1e-20);
    }
    return (float)(10 * log10(g)) + (band < 0 ? real(Eq, EqOut, v[EqOut]) : 0);
  }

  // I parametri scivolano verso il valore nuovo; quelli a scatti ci saltano
  struct Glide
  {
    float at[MaxParams] = {0}, to[MaxParams] = {0};
    bool moving = false;
    void set(int type, const float *v, bool now)
    {
      const Info &q = info(type);
      for (int i = 0; i < q.params; i++) { to[i] = v[i]; if (now || q.param[i].curve == Step) at[i] = v[i]; }
      moving = true;
    }
    void step(int type, int n, double rate)          // una volta per blocco, solo se moving
    {
      const float k = 1 - expf(-n / (0.012f * (float)rate));
      moving = false;
      for (int i = 0, m = info(type).params; i < m; i++)
        if (at[i] != to[i]) { at[i] += (to[i] - at[i]) * k; if (fabsf(at[i] - to[i]) < 1e-5f) at[i] = to[i]; else moving = true; }
    }
  };

  class EqUnit : public Unit
  {
  public:
    explicit EqUnit(double r) : Unit(Eq), rate_(r) { reset(); for (Bi &b : c_) b = Through; }
    void reset() { memset(z_, 0, sizeof z_); }
    void set(const float *v, bool now) { g_.set(Eq, v, now); if (now) { designEq(g_.at, rate_, c_), gain_ = lin(real(Eq, EqOut, g_.at[EqOut])); g_.moving = false; } }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      Bi to[7];
      float gain = gain_;
      const bool move = g_.moving;
      if (move) g_.step(Eq, n, rate_), designEq(g_.at, rate_, to), gain = lin(real(Eq, EqOut, g_.at[EqOut]));
      float *x[2] = {l, r};
      for (int i = 0; i < 7; i++)
      {
        if (c_[i].flat() && (!move || to[i].flat())) continue;
        Bi c = c_[i], d = {0, 0, 0, 0, 0};
        if (move)
        {
          const Real k = 1.0 / n;
          d.b0 = (to[i].b0 - c.b0) * k, d.b1 = (to[i].b1 - c.b1) * k, d.b2 = (to[i].b2 - c.b2) * k, d.a1 = (to[i].a1 - c.a1) * k, d.a2 = (to[i].a2 - c.a2) * k;
        }
        for (int s = 0; s < 2; s++)
        {
          Real a = z_[i][s][0], b = z_[i][s][1];
          float *p = x[s];
          Bi q = c;
          if (!move)
            for (int k = 0; k < n; k++)
            {
              const Real in = p[k] + Tiny, y = q.b0 * in + a;
              a = q.b1 * in - q.a1 * y + b, b = q.b2 * in - q.a2 * y;
              p[k] = (float)y;
            }
          else
            for (int k = 0; k < n; k++)
            {
              q.b0 += d.b0, q.b1 += d.b1, q.b2 += d.b2, q.a1 += d.a1, q.a2 += d.a2;
              const Real in = p[k] + Tiny, y = q.b0 * in + a;
              a = q.b1 * in - q.a1 * y + b, b = q.b2 * in - q.a2 * y;
              p[k] = (float)y;
            }
          z_[i][s][0] = a, z_[i][s][1] = b;
        }
      }
      if (move) memcpy(c_, to, sizeof c_);
      if (gain != 1 || gain_ != 1)
        for (int s = 0; s < 2; s++)
          for (int k = 0; k < n; k++) x[s][k] *= gain_ + (gain - gain_) * (k + 1) / n;
      gain_ = gain;
    }
  private:
    double rate_;
    Glide g_;
    Bi c_[7];
    Real z_[7][2][2];
    float gain_ = 1;
  };

  // ------------------------------------------------------------------ compressore

  static inline float over(float level, float at, float slope, float knee)     // dB da togliere
  {
    const float x = level - at;
    if (x <= -knee / 2) return 0;
    if (x >= knee / 2) return x * slope;
    return slope * (x + knee / 2) * (x + knee / 2) / (2 * knee);
  }
  float compDb(const float *v, float in)
  {
    return in - over(in, real(Comp, Threshold, v[Threshold]), 1 - 1 / ratioOf[(int)real(Comp, CRatio, v[CRatio])], real(Comp, Knee, v[Knee]));
  }

  class CompUnit : public Unit
  {
  public:
    explicit CompUnit(double r) : Unit(Comp), rate_(r) { reset(); }
    void reset() { env_ = slow_ = 0, gain_ = -1; memset(z_, 0, sizeof z_); }
    int key() const { return key_; }
    void set(const float *v, bool now)
    {
      g_.set(Comp, v, now);
      key_ = (int)real(Comp, KeySource, v[KeySource]) - 1;
    }
    void process(float *l, float *r, const float *kl, const float *kr, int n)
    {
      if (g_.moving)
      {
        g_.step(Comp, n, rate_);
        auto p = [&](int i) { return real(Comp, i, g_.at[i]); };
        at_ = p(Threshold), slope_ = 1 - 1 / ratioOf[(int)p(CRatio)], knee_ = p(Knee), make_ = p(Makeup), mix_ = p(CMix) / 100, listen_ = p(KeyListen) > .5f;
        const double t = 4 / rate_, rel = releaseTime((int)p(Release));
        attack_ = (float)(1 - exp(-t / attackTime((int)p(Attack)))), auto_ = rel == 0, release_ = (float)(1 - exp(-t / (rel ? rel : .09)));
        slowUp_ = (float)(1 - exp(-t / .3)), slowDown_ = (float)(1 - exp(-t / 2.0));
        const float hz = p(KeyFilter);
        hp_ = hz > 20.5f;
        if (hp_) c_ = design(HighPass, hz, 0, .7071, rate_);
      }
      const float *k[2] = {kl ? kl : l, kr ? kr : r};
      float f[2][Frames];
      if (hp_)
        for (int s = 0; s < 2; s++)
        {
          Real a = z_[s][0], b = z_[s][1];
          for (int i = 0; i < n; i++)
          {
            const Real in = k[s][i] + Tiny, y = c_.b0 * in + a;
            a = c_.b1 * in - c_.a1 * y + b, b = c_.b2 * in - c_.a2 * y;
            f[s][i] = (float)y;
          }
          z_[s][0] = a, z_[s][1] = b;
          k[s] = f[s];
        }
      float top = 0;
      for (int i = 0; i < n; i += 4)
      {
        const int m = std::min(4, n - i);
        float x = 1e-6f;
        for (int j = i; j < i + m; j++) x = std::max(x, std::max(fabsf(k[0][j]), fabsf(k[1][j])));
        const float want = over(6.0205999f * log2f_(x), at_, slope_, knee_);
        if (auto_)                                   // un colpo si recupera subito, una compressione lunga piano
        {
          slow_ += (want - slow_) * (want > slow_ ? slowUp_ : slowDown_);
          const float floor = std::max(want, std::min(slow_, env_));
          env_ += want > env_ ? (want - env_) * attack_ : (floor - env_) * release_;
        }
        else env_ += (want - env_) * (want > env_ ? attack_ : release_);
        top = std::max(top, env_);
        const float g = 1 - mix_ + mix_ * lin(make_ - env_);
        if (gain_ < 0) gain_ = g;
        const float d = (g - gain_) / m;
        if (listen_)
          for (int j = i; j < i + m; j++) l[j] = k[0][j], r[j] = k[1][j];
        else
          for (int j = i; j < i + m; j++) gain_ += d, l[j] *= gain_, r[j] *= gain_;
        gain_ = g;
      }
      lost(top);
    }
  private:
    double rate_;
    Glide g_;
    int key_ = -1;
    float at_ = 0, slope_ = 0, knee_ = 0, make_ = 0, mix_ = 1, attack_ = 0, release_ = 0, slowUp_ = 0, slowDown_ = 0, env_, slow_, gain_;
    bool listen_ = false, auto_ = false, hp_ = false;
    Bi c_ = Through;
    Real z_[2][2];
  };

  // ------------------------------------------------------------------ clipper

  // Mezza banda a fase minima fatta di passatutto: niente ritardo da compensare tra un canale e l'altro
  // I due rami, a sinistra e a destra, sono quattro conti uguali: si fanno insieme
  typedef float V __attribute__((vector_size(16), aligned(8)));   // a 32 bit la memoria e' allineata a 8
  template <int N> struct Half
  {
    enum { M = N / 2 };
    V c[M], xu[M], yu[M], xd[M], yd[M];
    explicit Half(double transition)
    {
      double k = tan((1 - transition * 2) * M_PI / 4);
      k *= k;
      const double s = pow(1 - k * k, .25), e = .5 * (1 - s) / (1 + s), e4 = e * e * e * e, q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
      const int order = N * 2 + 1;
      for (int i = 0; i < N; i++)
      {
        double num = 0, den = .5;
        for (int j = 0, g = 1; j < 12; j++, g = -g) num += g * pow(q, j * (j + 1)) * sin((j * 2 + 1) * (i + 1) * M_PI / order);
        for (int j = 1, g = -1; j < 12; j++, g = -g) den += g * pow(q, j * j) * cos(j * 2 * (i + 1) * M_PI / order);
        const double w = num * pow(q, .25) / den, w2 = w * w, x = sqrt((1 - w2 * k) * (1 - w2 / k)) / (1 + w2);
        c[i / 2][i & 1] = c[i / 2][2 + (i & 1)] = (float)((1 - x) / (1 + x));
      }
      reset();
    }
    void reset() { memset(xu, 0, sizeof xu), memset(yu, 0, sizeof yu), memset(xd, 0, sizeof xd), memset(yd, 0, sizeof yd); }
    static inline V all(V v, const V *c, V *x, V *y)
    {
      for (int i = 0; i < M; i++) { const V o = (v - y[i]) * c[i] + x[i]; x[i] = v, y[i] = o, v = o; }
      return v;
    }
    void up(const float *l, const float *r, float *ol, float *or_, int n)
    {
      for (int k = 0; k < n; k++)
      {
        const float a = l[k] + 1e-18f, b = r[k] + 1e-18f;
        const V v = all(V{a, a, b, b}, c, xu, yu);
        ol[k * 2] = v[0], ol[k * 2 + 1] = v[1], or_[k * 2] = v[2], or_[k * 2 + 1] = v[3];
      }
    }
    void down(const float *l, const float *r, float *ol, float *or_, int n)
    {
      for (int k = 0; k < n; k++)
      {
        const V v = all(V{l[k * 2 + 1] + 1e-18f, l[k * 2] + 1e-18f, r[k * 2 + 1] + 1e-18f, r[k * 2] + 1e-18f}, c, xd, yd);
        ol[k] = .5f * (v[0] + v[1]), or_[k] = .5f * (v[2] + v[3]);
      }
    }
  };

  static inline float soft(float x) { const float a = std::min(fabsf(x), 1.5f), k = std::max(a - .5f, 0.0f), y = a - .5f * k * k; return x < 0 ? -y : y; }
  static inline float hard(float x) { return std::min(std::max(x, -1.0f), 1.0f); }
  static inline float tanh_(float x) { x = std::min(std::max(x, -3.0f), 3.0f); const float q = x * x; return x * (27 + q) / (27 + 9 * q); }
  float clipShape(int style, float x) { return style == 0 ? soft(x) : style == 1 ? hard(x) : tanh_(x); }

  class ClipUnit : public Unit
  {
  public:
    explicit ClipUnit(double r) : Unit(Clip), rate_(r), a_(2 * (.25 - 20000 / (r * 2))), b_(2 * (.25 - 20000 / (r * 4))) {}
    void reset() { a_.reset(), b_.reset(); }
    void set(const float *v, bool now) { g_.set(Clip, v, now), jump_ = jump_ || now; }
    void process(float *l, float *r, const float *, const float *, int n)
    {
      if (g_.moving)
      {
        g_.step(Clip, n, rate_);
        auto p = [&](int i) { return real(Clip, i, g_.at[i]); };
        at_ = lin(p(ClipAt)), style_ = (int)p(ClipStyle), over_ = (int)p(ClipOver);
        to_[0] = lin(p(ClipIn)) / at_, to_[1] = p(ClipMix) / 100, to_[2] = lin(p(ClipOut));
        if (jump_) memcpy(now_, to_, sizeof now_), wasAt_ = at_, jump_ = false;
      }
      float in = 0, out = 0;
      for (int k = 0; k < n; k++) in = std::max(in, std::max(fabsf(l[k]), fabsf(r[k])));
      if (!over_) shape(l, n), shape(r, n);
      else
      {
        a_.up(l, r, u_[0], u_[1], n);
        if (over_ > 1)
        {
          b_.up(u_[0], u_[1], w_[0], w_[1], n * 2);
          shape(w_[0], n * 4), shape(w_[1], n * 4);
          b_.down(w_[0], w_[1], u_[0], u_[1], n * 2);
        }
        else shape(u_[0], n * 2), shape(u_[1], n * 2);
        a_.down(u_[0], u_[1], l, r, n);
      }
      const float g = now_[2], d = (to_[2] - g) / n;
      for (int k = 0; k < n; k++) out = std::max(out, std::max(fabsf(l[k]), fabsf(r[k]))), l[k] *= g + d * (k + 1), r[k] *= g + d * (k + 1);
      in *= to_[0] * at_;
      if (in > at_ * .5f && out > 1e-6f && in > out) lost(6.0206f * (log2f_(in) - log2f_(out)));
      memcpy(now_, to_, sizeof now_), wasAt_ = at_;
    }
  private:
    template <class F> void shaped(float *p, int n, F f)
    {
      const float g = now_[0], dg = (to_[0] - g) / n, m = now_[1], dm = (to_[1] - m) / n, a = wasAt_, da = (at_ - a) / n;
      for (int k = 0; k < n; k++)
      {
        const float x = p[k], t = m + dm * (k + 1);
        p[k] = x * (1 - t) + f(x * (g + dg * (k + 1))) * (a + da * (k + 1)) * t;
      }
    }
    void shape(float *p, int n)
    {
      if (style_ == 0) shaped(p, n, [](float x) { return soft(x); });
      else if (style_ == 1) shaped(p, n, [](float x) { return hard(x); });
      else shaped(p, n, [](float x) { return tanh_(x); });
    }
    double rate_;
    Glide g_;
    Half<8> a_;
    Half<4> b_;
    bool jump_ = true;
    int style_ = 0, over_ = 2;
    float at_ = 1, wasAt_ = 1, to_[3] = {1, 1, 1}, now_[3] = {1, 1, 1};     // ingresso / soglia, mix, uscita
    float u_[2][Frames * 2], w_[2][Frames * 4];
  };

#include <od/mixer/FxColor.inc>
#include <od/mixer/FxSpace.inc>
#include <od/mixer/FxGrain.inc>

  // Lo SCOPE non fa niente al suono: guarda la sonda
  struct ScopeUnit : Unit
  {
    ScopeUnit() : Unit(Scope) {}
    void set(const float *, bool) {}
    void process(float *, float *, const float *, const float *, int) {}
    void reset() {}
  };

  Unit *create(int t, double rate)
  {
    if (t == Scope) return new ScopeUnit();
    if (t == Grain) return new GrainUnit(rate);
    if (t == Tape) return new TapeUnit(rate);
    if (t == Reverb) return new ReverbUnit(rate);
    if (t == Limit) return new LimitUnit(rate);
    if (t == Drive) return new DriveUnit(rate);
    if (t == Crush) return new CrushUnit(rate);
    if (t == Chorus) return new ChorusUnit(rate);
    if (t == Phaser) return new PhaserUnit(rate);
    return t == Eq ? (Unit *)new EqUnit(rate) : t == Comp ? (Unit *)new CompUnit(rate) : t == Clip ? (Unit *)new ClipUnit(rate) : 0;
  }

  // ------------------------------------------------------------------ slot

  // "Qui non c'e' piu' niente": viaggia come un effetto, non lavora mai
  struct Nothing : Unit
  {
    Nothing() : Unit(None) {}
    void set(const float *, bool) {}
    void process(float *, float *, const float *, const float *, int) {}
    void reset() {}
  };
  static Nothing nothing;
  static void drop(Unit *u) { if (u && u != &nothing) delete u; }

  Rack::Rack()
  {
    for (Slot &s : slot)
      for (int i = 0; i < MaxParams; i++) s.v[i] = 0, s.over[i] = -1, s.last[i] = -1;
  }
  Rack::~Rack() { for (Slot &s : slot) drop(s.live), drop(s.next), drop(s.trash); }

  void Rack::put(int k, int t)
  {
    sweep();
    Slot &s = slot[k];
    if (t <= None || t >= NTypes) t = None;
    if (t == None && s.type == None && !s.live && !s.next) return;
    s.type = t;                                      // da qui il vecchio effetto non ascolta piu' i valori
    s.on = true;
    for (int i = 0; i < MaxParams; i++) s.v[i] = i < info(t).params ? unit(t, i, info(t).param[i].def) : 0, s.over[i] = -1;
    drop(s.next.exchange(t ? create(t, rate) : &nothing));
  }
  void Rack::swap(int a, int b)
  {
    const std::string x = write(a), y = write(b);
    put(a, None), put(b, None);
    read(a, y.c_str()), read(b, x.c_str());
  }
  void Rack::sweep() { for (Slot &s : slot) drop(s.trash.exchange(0)); }
  std::string Rack::write(int k) const
  {
    const Slot &s = slot[k];
    const int t = s.type;
    if (t == None) return "";
    char a[32];
    std::string o = std::string(info(t).id) + (s.on ? " 1" : " 0");
    for (int i = 0; i < info(t).params; i++) snprintf(a, sizeof a, " %.5g", real(t, i, s.v[i])), o += a;
    return o;
  }
  bool Rack::read(int k, const char *line)
  {
    char id[16];
    int on = 1, used = 0;
    if (!line || sscanf(line, " %15s %d%n", id, &on, &used) < 2) { put(k, None); return !line || !*line; }
    const int t = typeOf(id);
    if (t != slot[k].type || t == None) put(k, t);
    if (t == None) return false;                     // effetto di una versione piu' nuova: slot vuoto
    Slot &s = slot[k];
    const char *p = line + used;
    for (int i = 0; i < info(t).params; i++)
    {
      char *e;
      const float x = strtof(p, &e);
      s.v[i] = unit(t, i, e == p ? info(t).param[i].def : x);
      p = e;
    }
    s.on = on != 0;
    return true;
  }

  bool Rack::process(float *l, float *r, const float (*keys)[2][Frames], int n)
  {
    float in = 0, out = 0;
    int tail = (int)(rate / 4);
    bool news = false;
    for (int k = 0; k < n; k++) in = std::max(in, std::max(fabsf(l[k]), fabsf(r[k])));
    for (Slot &s : slot)
    {
      news |= s.next.load(std::memory_order_relaxed) != 0;
      if (Unit *u = s.live.load(std::memory_order_relaxed)) tail = std::max(tail, u->tail() + (int)(rate / 4));
    }
    if (in > 1e-7f || news) quiet_ = 0;
    else if (quiet_ > tail)                          // silenzio da un po': si dorme
    {
      for (Slot &s : slot)
      {
        s.slept = true;
        if (&s == Probe::get().slot.load(std::memory_order_relaxed)) Probe::get().push(l, r, l, r, n, beat, bpm);
      }
      return false;
    }
    float was[2][Frames];
    for (Slot &s : slot)
    {
      Unit *old = s.live.load(std::memory_order_relaxed), *u = old;
      bool swapped = false;
      if (s.next.load(std::memory_order_acquire) && !s.trash.load(std::memory_order_acquire))
      {
        u = s.next.exchange(0, std::memory_order_acq_rel);
        if (u == &nothing) u = 0;
        swapped = true, s.ready = false;
        s.live.store(u, std::memory_order_release);
        s.fresh = true;
      }
      if (!u && !old) continue;
      const bool seen = &s == Probe::get().slot.load(std::memory_order_relaxed);
      float before[2][Frames];
      if (seen) memcpy(before[0], l, sizeof(float) * n), memcpy(before[1], r, sizeof(float) * n);
      const float wet = s.wet;                       // 1 = alla fine del blocco prima si sentiva l'effetto
      const bool on = s.on && u, fade = swapped || (on ? 1.0f : 0.0f) != wet;
      auto run = [&](Unit *x, float *a, float *b) {
        const int from = x->key();
        const bool key = from >= 0 && from < Points && keys;
        x->process(a, b, key ? keys[from][0] : 0, key ? keys[from][1] : 0, n);
      };
      if (fade)                                      // cambiato, acceso o spento: il blocco passa dal suono di prima a quello nuovo
      {
        memcpy(was[0], l, sizeof(float) * n), memcpy(was[1], r, sizeof(float) * n);
        if (old && wet > 0) run(old, was[0], was[1]);
      }
      if (on)
      {
        if (u->type == s.type.load(std::memory_order_acquire))
        {
          const bool now = s.fresh || s.slept;
          bool moved = now;
          float v[MaxParams];
          for (int i = 0, m = info(u->type).params; i < m; i++) { v[i] = s.now(i); if (v[i] != s.last[i]) moved = true, s.last[i] = v[i]; }
          if (moved) u->set(v, now);
          if (s.fresh || wet == 0 || (s.slept && u->light())) u->reset();
          s.fresh = s.slept = false, s.ready = true;
        }
        if (s.ready) run(u, l, r);                   // senza valori (sta gia' per cambiare ancora) si resta puliti
      }
      if (fade)
        for (int k = 0; k < n; k++)
        {
          const float g = (k + 1) / (float)n;
          l[k] = was[0][k] + (l[k] - was[0][k]) * g, r[k] = was[1][k] + (r[k] - was[1][k]) * g;
        }
      s.wet = on && s.ready ? 1 : 0;
      if (seen) Probe::get().push(before[0], before[1], l, r, n, beat, bpm);
      if (swapped && old) s.trash.store(old, std::memory_order_release);
    }
    for (int k = 0; k < n; k++) out = std::max(out, std::max(fabsf(l[k]), fabsf(r[k])));
    // Rete di sicurezza: un numero impossibile non esce mai, e gli effetti ripartono da zero
    int bad = 0;
    for (float *x : {l, r})
      for (int k = 0; k < n; k++) { uint32_t i; memcpy(&i, x + k, 4); bad |= (i & 0x7F800000) == 0x7F800000; }
    if (bad)
    {
      memset(l, 0, sizeof(float) * n), memset(r, 0, sizeof(float) * n);
      for (Slot &s : slot) s.fresh = true;
    }
    quiet_ = in > 1e-7f || out > 1e-6f ? 0 : quiet_ + n;
    return true;
  }
}
