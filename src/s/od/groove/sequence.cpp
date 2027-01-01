#include <od/groove/sequence.h>
#include <cmath>

namespace seq {

static bool before(const Event &a, const Event &b) {
  return a.tick != b.tick ? a.tick < b.tick : a.type < b.type;
}
static bool tickLess(const Event &e, int t) { return e.tick < t; }

void Track::insert(const Event &e) {
  events.insert(std::upper_bound(events.begin(), events.end(), e, before), e);
}
size_t Track::firstAt(int t) const {
  return std::lower_bound(events.begin(), events.end(), t, tickLess) - events.begin();
}
double Clip::one = 48000 * 60.0 / PPQ;
void Track::lay(Clip c, double per) {
  const double a = c.tick, b = a + c.length() / c.per(per);
  for (size_t i = clips.size(); i-- > 0;) {
    Clip &o = clips[i];
    const double own = o.per(per), oa = o.tick, ob = oa + o.length() / own;
    if (ob <= a + 1e-6 || oa >= b - 1e-6) continue;
    Clip left = o, right = o;
    left.to = o.from + (int64_t)((a - oa) * own + .5); left.out = 0;
    right.tick = (int)std::ceil(b - 1e-6); right.from = o.from + (int64_t)((right.tick - oa) * own + .5); right.in = 0;
    const bool l = oa < a && left.length() > 32, r = ob > b && right.length() > 32;
    if (l) { o = left; if (r) clips.push_back(right); }
    else if (r) o = right;
    else clips.erase(clips.begin() + i);
  }
  clips.push_back(c);
  std::sort(clips.begin(), clips.end(), [](const Clip &x, const Clip &y) { return x.tick < y.tick; });
}
void Track::sort() { std::stable_sort(events.begin(), events.end(), before); }
bool Track::rolled(size_t i) const {
  const Event &e = events[i];
  if (e.type != Event::Note || e.parts < 2 || e.part < 0 || e.part >= e.parts || e.span < 1) return false;
  const int start = e.tick - e.span * e.part / e.parts;
  unsigned seen = 0;
  for (size_t k = firstAt(start); k < events.size() && events[k].tick < start + e.span; k++) {
    const Event &x = events[k];
    if (x.type == Event::Note && x.id == e.id && x.parts == e.parts && x.span == e.span && x.part >= 0 && x.part < e.parts && x.tick == start + e.span * x.part / e.parts) seen |= 1u << x.part;
  }
  return seen == (1u << e.parts) - 1;
}
void Track::fold(std::vector<std::vector<Event>> &rest, bool chosen) {
  std::vector<char> gone(events.size(), 0);
  for (size_t i = 0; i < events.size(); i++) {
    if (events[i].part || !rolled(i)) continue;
    std::vector<size_t> mine; bool all = events[i].selected;
    const Event f = events[i];
    for (size_t k = i + 1; k < events.size() && events[k].tick < f.tick + f.span; k++) {
      const Event &x = events[k];
      if (x.type == Event::Note && x.id == f.id && x.parts == f.parts && x.span == f.span && x.part > 0 && x.tick == f.tick + f.span * x.part / f.parts) { mine.push_back(k); all &= x.selected; }
    }
    if (chosen && !all) continue;
    rest.push_back(std::vector<Event>());
    for (size_t k : mine) { gone[k] = 1; rest.back().push_back(events[k]); }
    events[i].part = (short)-(int)rest.size();         // il segno, fino a unfold
  }
  size_t n = 0;
  for (size_t i = 0; i < events.size(); i++) if (!gone[i]) events[n++] = events[i];
  events.resize(n, Event::note(0, 0, 0, 1));
}
void Track::unfold(std::vector<std::vector<Event>> &rest, int length) {
  const size_t n = events.size();
  for (size_t i = 0; i < n; i++) {
    if (events[i].part >= 0) continue;
    const int k = -events[i].part - 1;
    events[i].part = 0;
    const Event f = events[i];
    for (Event x : rest[k]) { x.tick = f.tick + f.span * x.part / f.parts; x.free = f.free; if (x.tick < length) events.push_back(x); }
  }
  rest.clear();
  sort();
}
int Track::eraseRange(int from, int to) {
  if (to <= from) return 0;
  size_t a = firstAt(from), b = firstAt(to);
  events.erase(events.begin() + a, events.begin() + b);
  return (int)(b - a);
}

Sequence::Sequence(int bars, TimeSig ts, int nTracks)
    : bpm(120), loop(true), swing(50), swingGrid(G1_16), loopFrom(-1), loopTo(-1), tracks(std::min(std::max(nTracks, 1), Rows)),
      bars_(std::max(bars, 1), ts.valid() ? ts : TimeSig()) { rebuild(); }

void Sequence::rebuild() {
  starts_.assign(1, 0);
  for (size_t i = 0; i < bars_.size(); i++) starts_.push_back(starts_.back() + bars_[i].ticks());
}
void Sequence::shift(int from, int delta) {
  for (size_t i = 0; i < tracks.size(); i++)
    for (size_t k = tracks[i].firstAt(from); k < tracks[i].events.size(); k++)
      tracks[i].events[k].tick += delta;
  for (Track &t : tracks) for (Clip &c : t.clips) if (c.tick >= from) c.tick += delta;
}

int Sequence::barAt(int t) const {
  int b = (int)(std::upper_bound(starts_.begin(), starts_.end(), t) - starts_.begin()) - 1;
  return std::min(std::max(b, 0), barCount() - 1);
}
Position Sequence::position(int t) const {
  int b = barAt(t), in = t - starts_[b], bt = bars_[b].beatTicks();
  Position p = {b + 1, in / bt + 1, in % bt};
  return p;
}
int Sequence::tickOf(int bar, int beat, int tick) const {
  return starts_[bar - 1] + (beat - 1) * bars_[bar - 1].beatTicks() + tick;
}

static void dropClips(Track &t, int a, int b) { for (size_t i = t.clips.size(); i-- > 0;) if (t.clips[i].tick >= a && t.clips[i].tick < b) t.clips.erase(t.clips.begin() + i); }

bool Sequence::setSignature(int bar, TimeSig ts) {
  if (bar < 0 || bar >= barCount() || !ts.valid()) return false;
  int start = starts_[bar], end = starts_[bar + 1], now = ts.ticks(), delta = now - (end - start);
  if (delta < 0)
    for (size_t i = 0; i < tracks.size(); i++) { tracks[i].eraseRange(start + now, end); dropClips(tracks[i], start + now, end); }
  shift(end, delta);
  bars_[bar] = ts;
  rebuild();
  return true;
}
bool Sequence::insertBars(int at, int count, TimeSig ts) {
  if (at < 0 || at > barCount() || count < 1 || !ts.valid()) return false;
  shift(starts_[at], count * ts.ticks());
  bars_.insert(bars_.begin() + at, count, ts);
  rebuild();
  return true;
}
bool Sequence::deleteBars(int at, int count) {
  if (at < 0 || count < 1 || at + count > barCount() || count == barCount()) return false;
  int a = starts_[at], b = starts_[at + count];
  for (size_t i = 0; i < tracks.size(); i++) { tracks[i].eraseRange(a, b); dropClips(tracks[i], a, b); }
  shift(b, a - b);
  bars_.erase(bars_.begin() + at, bars_.begin() + at + count);
  rebuild();
  return true;
}

bool Sequence::onGrid(int t, int step) const {
  if (t >= length()) return true;
  return (t - starts_[barAt(t)]) % std::max(step, 1) == 0;
}
int Sequence::nextGrid(int t, int step) const {
  step = std::max(step, 1);
  int b = barAt(t), s = starts_[b];
  return std::min(s + ((t - s) / step + 1) * step, starts_[b + 1]);
}
int Sequence::prevGrid(int t, int step) const {
  step = std::max(step, 1);
  int u = (t <= 0 ? length() : t) - 1, s = starts_[barAt(u)];
  return s + ((u - s) / step) * step;
}

int Sequence::warp(int t) const { return warpBy(t, swing, swingGrid); }
int Sequence::unwarp(int t) const { return unwarpBy(t, swing, swingGrid); }
int Sequence::warpBy(int t, int swing, int g) const {
  if (swing == 50 || t >= length() || t < 0) return t;
  int b = barAt(t), in = t - starts_[b], pair = 2 * g, base = in / pair * pair;
  if (starts_[b] + base + pair > starts_[b + 1]) return t;      // coppia incompleta: diritta
  int x = in - base, m = pair * swing / 100;
  return starts_[b] + base + (x < g ? x * m / g : m + (x - g) * (pair - m) / g);
}
int Sequence::unwarpBy(int t, int swing, int g) const {
  if (swing == 50 || t >= length() || t < 0) return t;
  int b = barAt(t), in = t - starts_[b], pair = 2 * g, base = in / pair * pair;
  if (starts_[b] + base + pair > starts_[b + 1]) return t;
  int x = in - base, m = pair * swing / 100;
  return starts_[b] + base + (x < m ? x * g / m : g + (x - m) * g / (pair - m));
}
bool Sequence::loopRange(int &a, int &b) const {
  if (!loop || loopFrom < 0) return false;
  int f = std::min(loopFrom, barCount() - 1), t = std::min(std::max(loopTo, f), barCount() - 1);
  a = starts_[f]; b = starts_[t + 1];
  return true;
}
bool Sequence::audible(int t) const {
  for (size_t i = 0; i < tracks.size(); i++) if (tracks[i].solo) return tracks[t].solo;
  return !tracks[t].muted;
}

}  // namespace seq
