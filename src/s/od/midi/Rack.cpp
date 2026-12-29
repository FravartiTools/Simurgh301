#include <od/midi/Rack.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <sstream>

namespace cv
{
  static const double Gap = 0.003, Least = 0.003, Pulse = 0.005, Short = 0.010;   // buco fra due note, gate piu' breve, clock, trigger
  static const Info infos[Params] = {
      {"PITCH TO", 0, 8, 1, 1}, {"GATE TO", 0, 8, 2, 1}, {"VELOCITY TO", 0, 8, 0, 1}, {"MOD TO", 0, 8, 0, 1},
      {"0 V IS THE NOTE", 0, 84, 36, 1}, {"GATE", 0, 2, 0, 1}, {"GLIDE", 0, 1, 0, .01f}, {"TUNE", -12, 12, 0, .01f}, {"MOD", 0, 1, 0, .01f}};
  const Info &info(int p) { return infos[p < 0 || p >= Params ? 0 : p]; }
  bool stepped(int p) { return p <= GateMode; }
  bool automatable(int p) { return p >= Glide && p < Params; }
  float real(int p, float u) { const Info &q = info(p); const float x = q.lo + u * (q.hi - q.lo); return stepped(p) ? roundf(x) : x; }
  float unit(int p, float x) { const Info &q = info(p); return std::min(std::max((x - q.lo) / (q.hi - q.lo), 0.0f), 1.0f); }
  double glideTime(float v) { return v <= 0 ? 0 : 0.005 + 2 * v * v * v; }
  std::string text(int p, float v)
  {
    char a[40] = "";
    static const char *notes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, *modes[] = {"EVERY NOTE", "LEGATO", "TRIGGER 10 ms"};
    const int n = (int)lroundf(v);
    if (p <= ModTo) { if (n) snprintf(a, sizeof a, "CV %d", n); else return "OFF"; }
    else if (p == Zero) snprintf(a, sizeof a, "%s%d", notes[n % 12], n / 12 - 1);
    else if (p == GateMode) return modes[std::min(std::max(n, 0), 2)];
    else if (p == Glide) { const double t = glideTime(v); if (t <= 0) return "OFF"; snprintf(a, sizeof a, t < 1 ? "%.0f ms" : "%.2f s", t < 1 ? t * 1000 : t); }
    else if (p == Tune) snprintf(a, sizeof a, "%+.2f st", v);
    else snprintf(a, sizeof a, "%.2f V", v * 5);
    return a;
  }
  const int divTicks[Divisions] = {1, 3, 6, 12, 24, 48, 96, 8};
  const char *const divNames[Divisions] = {"1/96  (24 PPQ)", "1/32", "1/16", "1/8", "1/4", "1/2", "1/1", "1/8 T"};

  Rack &Rack::get() { static Rack r; return r; }
  Rack::Rack()
  {
    for (int i = 0; i < Outs; i++) offset[i] = 0, scale[i] = 100;
    for (auto &g : over_) for (auto &x : g) x = -1;
    clear();
    dirty = false;
    wait_.reserve(Ring * 2);
  }
  void Rack::clear()
  {
    // A su CV 1 e 2, B su 3 e 4... Dal quinto si ricomincia
    for (int g = 0; g < Programs; g++)
    {
      for (int p = 0; p < Params; p++) v[g][p] = infos[p].def;
      v[g][PitchTo] = g % 4 * 2 + 1, v[g][GateTo] = g % 4 * 2 + 2;
      label[g].clear();
    }
    clockTo = 0, clockEvery = 2, resetTo = 0, clockSwing = false;
    dirty = true;
  }
  void Rack::set(int g, int p, float x)
  {
    if (g < 0 || g >= Programs || p < 0 || p >= Params || !(x == x)) return;
    x = std::min(std::max(x, infos[p].lo), infos[p].hi);
    v[g][p] = stepped(p) ? roundf(x) : x;
    dirty = true;
  }
  std::string Rack::write() const
  {
    std::string o = "CV 1\n";
    char a[64];
    for (int g = 0; g < Programs; g++)
    {
      snprintf(a, sizeof a, "cv %d", g), o += a;
      for (int p = 0; p < Params; p++) snprintf(a, sizeof a, " %.5f", (double)v[g][p]), o += a;
      o += "\n";
      if (!label[g].empty()) snprintf(a, sizeof a, "name %d ", g), o += a + label[g] + "\n";
    }
    snprintf(a, sizeof a, "clock %d %d %d %d\nend\n", (int)clockTo, (int)clockEvery, (int)clockSwing, (int)resetTo);
    return o + a;
  }
  bool Rack::read(const std::string &text)
  {
    clear();
    std::istringstream in(text);
    std::string line, w;
    if (!std::getline(in, line) || line.compare(0, 3, "CV ")) return false;
    while (std::getline(in, line))
    {
      std::istringstream s(line);
      int g = -1, a, b, c, d;
      if (!(s >> w)) continue;
      if (w == "end") return true;
      if (w == "cv" && s >> g && g >= 0 && g < Programs) { float x; for (int p = 0; p < Params && s >> x; p++) set(g, p, x); }
      else if (w == "name" && s >> g && g >= 0 && g < Programs) { s.get(); std::getline(s, label[g]); if (label[g].size() > 24) label[g].resize(24); }
      else if (w == "clock" && s >> a >> b >> c >> d) clockTo = std::min(std::max(a, 0), Outs), clockEvery = std::min(std::max(b, 0), Divisions - 1), clockSwing = c != 0, resetTo = std::min(std::max(d, 0), Outs);
    }
    return true;
  }
  static bool store(const std::string &file, const std::string &text)
  {
    const std::string tmp = file + ".tmp";
    FILE *f = fopen(tmp.c_str(), "w");
    bool ok = f && fwrite(text.data(), 1, text.size(), f) == text.size();
    if (f) ok = !fclose(f) && ok;
    return ok && !rename(tmp.c_str(), file.c_str());
  }
  static std::string fetch(const std::string &file)
  {
    std::string t;
    if (FILE *f = fopen(file.c_str(), "r")) { char b[1024]; size_t n; while ((n = fread(b, 1, sizeof b, f)) > 0 && t.size() < 65536) t.append(b, n); fclose(f); }
    return t;
  }
  bool Rack::save(const std::string &file) const { return store(file, write()); }
  bool Rack::load(const std::string &file) { return read(fetch(file)); }
  bool Rack::saveSetup(const std::string &file) const
  {
    std::string o = "CVSETUP 1\n";
    char a[64];
    for (int i = 0; i < Outs; i++) snprintf(a, sizeof a, "out %d %.2f %.4f\n", i, (double)offset[i], (double)scale[i]), o += a;
    return store(file, o + "end\n");
  }
  bool Rack::loadSetup(const std::string &file)
  {
    std::istringstream in(fetch(file));
    std::string w;
    bool any = false;
    while (in >> w)
    {
      int i; float a, b;
      if (w == "out" && in >> i >> a >> b && i >= 0 && i < Outs && fabsf(a) <= 200 && b >= 95 && b <= 105) offset[i] = a, scale[i] = b, any = true;
    }
    return any;
  }

  // ------------------------------------------------------------ thread audio

  void Rack::put(const Event &e)
  {
    const uint32_t h = head_;
    if (h - tail_ >= Ring) { lost++, flood_ = true; return; }
    ring_[h % Ring] = e;
    head_ = h + 1;
  }
  void Rack::push(double when, const seq::MidiHit &h)
  {
    if (h.kind == seq::MidiPanic) put({when, Panic, 0, 0, 0, 0});
    else if (h.kind == seq::MidiNote && h.program >= 0 && h.program < Programs) put({when, Note, h.program, h.id, h.value, h.bend});
  }
  void Rack::clock(double when, const seq::ClockHit &c)
  {
    if (!clockTo && !resetTo) return;
    static const int kinds[] = {Tick, Start, Go, Stop, Place};
    put({when, kinds[c.kind], c.which, c.value, 0, 0});
  }
  void Rack::automate(const seq::ParamHit *h, int n)
  {
    for (int i = 0; i < n; i++)
    {
      const int p = h[i].target - seq::CvParam, g = h[i].program - seq::FirstCv;
      if (g >= 0 && g < Programs && automatable(p)) over_[g][p] = h[i].value;
    }
  }

  // ------------------------------------------------------------ thread delle uscite

  double Rack::pitch(const Voice &q, double t) const
  {
    if (q.length <= 0 || t >= q.since + q.length) return q.to;
    return q.from + (q.to - q.from) * std::max(t - q.since, 0.0) / q.length;
  }
  void Rack::slide(Voice &q, double to, double t, double length)
  {
    q.from = pitch(q, t), q.to = to, q.since = t, q.length = q.turn ? length : 0;     // la prima nota non viene da nessuna parte
  }
  void Rack::note(int g, const Event &e, double t)
  {
    Voice &q = voice_[g];
    const int mode = (int)v[g][GateMode];
    int at = 0;
    while (at < q.n && q.held[at].id != e.id) at++;
    const bool top = at == q.n - 1;
    if (e.value > 0)
    {
      if (at < q.n) { for (int i = at; i + 1 < q.n; i++) q.held[i] = q.held[i + 1]; q.n--; }
      const bool tied = q.n > 0;
      if (q.n == Most) { for (int i = 0; i + 1 < q.n; i++) q.held[i] = q.held[i + 1]; q.n--; }
      q.held[q.n++] = {e.id, e.id + (double)e.bend, e.value};
      slide(q, e.id + (double)e.bend, t, mode == Legato && !tied ? 0 : glideTime(value(g, Glide)));   // in LEGATO si scivola solo da una nota tenuta all'altra
      q.vel = e.value, q.turn = ++turn_;
      if (mode == Legato && tied && (q.gate || q.rise >= 0)) { q.fall = -1; return; }
      if (q.gate) q.gate = false, q.low = t;         // un buco breve: ogni nota si vede
      q.rise = std::max(t, q.low + Gap), q.fall = mode == Trigger ? q.rise + Short : -1;
      return;
    }
    if (at == q.n) return;
    for (int i = at; i + 1 < q.n; i++) q.held[i] = q.held[i + 1];
    q.n--;
    if (q.n) { if (top) slide(q, q.held[q.n - 1].at, t, glideTime(value(g, Glide))); return; }   // sotto ce n'era un'altra ancora premuta
    if (mode == Trigger) return;
    if (q.rise >= 0) q.fall = q.rise + Least;
    else if (q.gate) q.fall = std::max(t, q.high + Least);
  }
  void Rack::handle(const Event &e, double t)
  {
    switch (e.kind)
    {
    case Note: note(e.program, e, t); break;
    case Panic: for (Voice &q : voice_) { if (q.gate) q.low = t; q.n = 0, q.gate = false, q.rise = q.fall = -1; } break;
    case Tick:
      if (going_ && (e.program & (clockSwing ? seq::Swung : seq::Straight)) && beat_++ % divTicks[clockEvery] == 0) clockEnd_ = t + Pulse, clocks++;
      break;
    case Start: if (e.program & (clockSwing ? seq::Swung : seq::Straight)) beat_ = 0, going_ = true, resetEnd_ = t + Pulse, resets++; break;
    case Place: if (e.program & (clockSwing ? seq::Swung : seq::Straight)) beat_ = e.id * 6; break;
    case Go: if (e.program & (clockSwing ? seq::Swung : seq::Straight)) going_ = true; break;
    case Stop: going_ = false; break;
    }
  }
  void Rack::run(double t, int *out)
  {
    if (flood_.exchange(false)) { tail_ = head_.load(); wait_.clear(); handle({0, Panic, 0, 0, 0, 0}, t); }
    const uint32_t h = head_;
    for (uint32_t i = tail_; i != h; i++)
    {
      const Event &e = ring_[i % Ring];
      size_t k = wait_.size();
      while (k > 0 && wait_[k - 1].when > e.when) k--;
      wait_.insert(wait_.begin() + k, e);
    }
    tail_ = h;
    size_t n = 0;
    for (; n < wait_.size() && wait_[n].when <= t; n++) handle(wait_[n], t);
    if (n) wait_.erase(wait_.begin(), wait_.begin() + n);

    last_ = t;
    uint32_t best[Outs] = {0};
    for (int i = 0; i < Outs; i++) out[i] = 0;
    // Se due program usano la stessa uscita comanda l'ultima nota; una modulazione ferma cede a tutti
    auto give = [&](int to, uint32_t turn, int code) { if (to > 0 && to <= Outs && turn >= best[to - 1]) best[to - 1] = turn, out[to - 1] = code; };
    for (int g = 0; g < Programs; g++) give((int)v[g][ModTo], 0, fromVolts(value(g, Mod) * 5));
    for (int g = 0; g < Programs; g++)
    {
      Voice &q = voice_[g];
      if (q.rise >= 0 && t >= q.rise) q.gate = true, q.high = t, q.rise = -1;
      if (q.gate && q.fall >= 0 && t >= q.fall) q.gate = false, q.low = t, q.fall = -1;
      if (!q.turn) continue;
      const int p = (int)v[g][PitchTo];
      give((int)v[g][VelTo], q.turn, fromVolts(q.vel * 5));
      if (p > 0) give(p, q.turn, pitchCode(p - 1, (pitch(q, t) - v[g][Zero] + value(g, Tune)) / 12));
      give((int)v[g][GateTo], q.turn, q.gate ? Full : 0);
    }
    if (const int c = clockTo) out[c - 1] = t < clockEnd_ ? Full : 0;
    if (const int r = resetTo) out[r - 1] = t < resetEnd_ ? Full : r == clockTo ? out[r - 1] : 0;
  }
  double Rack::next() const
  {
    double x = 1e18;
    if (!wait_.empty()) x = wait_[0].when;
    for (const double e : {clockEnd_, resetEnd_}) if (e > last_) x = std::min(x, e);
    for (const Voice &q : voice_) { if (q.rise >= 0) x = std::min(x, q.rise); if (q.gate && q.fall >= 0) x = std::min(x, q.fall); }
    return x;
  }
}
