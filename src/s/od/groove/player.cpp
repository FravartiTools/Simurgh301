#include <algorithm>
#include <od/groove/player.h>

namespace seq {

Player::Player(double sr)
    : project_(0), sampleRate_(sr), master_(0), toNext_(0), playing_(false), hold_(false),
      chaseNotes_(false), continue_(Phrase), current_(0), tick_(0), pending_(-1), nActive_(0),
      phrase_(0), now_(0), rng_(0x1234567u), pass_(0) { std::fill(cursor_, cursor_ + Rows, (size_t)0); std::fill(cursorFree_, cursorFree_ + Rows, (size_t)0); }

bool Player::play(int s, int from, int frame) {
  if (!project_ || s < 0 || s >= (int)project_->sequences.size() || nActive_) return false;
  if (from < 0 || from >= project_->sequences[s].length()) from = 0;
  current_ = s; tick_ = from; phrase_ = from; now_ = 0; toNext_ = (int64_t)frame << 32; pending_ = -1; pass_ = 0;
  return playing_ = enter_ = true;
}
void Player::stop(Sink &out) { releaseAll(0, out); playing_ = false; pending_ = -1; }

bool Player::queue(int s, SwitchRule r) {
  if (!project_ || s < 0 || s >= (int)project_->sequences.size()) return false;
  pending_ = s; rule_ = r;
  return true;
}

void Player::release(int i, int frame, Sink &out) {
  OutEvent e = {OutEvent::NoteOff, frame, active_[i].track, active_[i].note, 0};
  active_[i] = active_[--nActive_];
  out.on(e);
}
void Player::releaseAll(int frame, Sink &out) { while (nActive_) release(nActive_ - 1, frame, out); }

void Player::noteOn(int frame, int track, const Event &e, int duration, Sink &out) {
  int oldest = 0;
  for (int i = 0; i < nActive_; i++) {
    if (active_[i].track == track && active_[i].note == e.id) { release(i, frame, out); break; }
    if (active_[i].off < active_[oldest].off) oldest = i;
  }
  if (nActive_ == MaxActive) release(oldest, frame, out);
  Active a = {track, e.id, now_ + std::max(duration, 1)};
  active_[nActive_++] = a;
  OutEvent o = {OutEvent::NoteOn, frame, track, e.id, e.value};
  out.on(o);
}

bool Player::switchDue(const Sequence &s, bool atEnd) const {
  if (pending_ < 0) return false;
  if (rule_.when == SwitchRule::EndOfSequence) return atEnd && !hold_;
  if (atEnd) return true;
  int in = tick_ - s.barStart(s.barAt(tick_));
  switch (rule_.when) {
    case SwitchRule::Now:    return true;
    case SwitchRule::OnGrid: return s.onGrid(tick_, rule_.grid);
    case SwitchRule::Beat:   return in % s.signature(s.barAt(tick_)).beatTicks() == 0;
    default:                 return in == 0;
  }
}

void Player::change(int frame, Sink &out) {
  releaseAll(frame, out);
  current_ = pending_; pending_ = -1;
  if (rule_.from == SwitchRule::Start) { tick_ = 0; phrase_ = 0; pass_ = 0; }
  else { pass_ = (int)(phrase_ / cur().length()); tick_ = (int)((continue_ == Phrase ? phrase_ : (int64_t)tick_) % cur().length()); }
  OutEvent e = {OutEvent::SequenceChange, frame, -1, current_, 0};
  out.on(e);
  chase(frame, out);
}

void Player::jump(int d, Sink &out) {
  if (!playing_ || !d) return;
  int a, b;
  if (whole_ || !cur().loopRange(a, b) || tick_ < a || tick_ > b) { a = 0; b = cur().length(); }
  releaseAll(0, out);
  if (!cur().loop && !whole_) tick_ = std::min(std::max(tick_ + d, 0), b);      // senza LOOP non si gira attorno alla fine
  else tick_ = a + (int)((((int64_t)tick_ - a + d) % (b - a) + (b - a)) % (b - a));
  phrase_ = std::max<int64_t>(0, phrase_ + d);
  chase(0, out);
}

// Entrando a meta' sequenza i parametri assumono il valore che avrebbero se fosse gia' in loop.
void Player::chase(int frame, Sink &out) {
  const Sequence &s = cur();
  int nt = std::min((int)s.tracks.size(), Rows);
  for (int t = 0; t < nt; t++) {
    const Track &tr = s.tracks[t];
    if (tr.events.empty()) continue;
    int seen[MaxChased], nSeen = 0;
    size_t n = tr.events.size(), here = tr.firstAt(tick_ + 1);
    for (size_t k = 0; k < n; k++) {          // all'indietro, girando attorno all'inizio
      const Event &e = tr.events[(here + n - 1 - k) % n];
      if (e.type == Event::Param) {
        if (e.id < 0 || e.id >= Targets || nSeen == MaxChased || std::find(seen, seen + nSeen, e.id) != seen + nSeen) continue;
        seen[nSeen++] = e.id;
        OutEvent o = {OutEvent::Param, frame, t, e.id, e.value};
        out.on(o);
      } else if (chaseNotes_ && audible(t) && e.tick < tick_ && e.tick + e.duration > tick_) {
        noteOn(frame, t, e, e.tick + e.duration - tick_, out);
      }
    }
  }
}

bool Player::roll(const Event &e) {
  int a, b;
  if (e.chance == 100) return true;
  if (condition(e.chance, a, b)) return pass_ % b == a - 1;
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
  return (int)((rng_ >> 8) % 100) < e.chance;
}

// Con lo swing le note "free" suonano dove sono scritte e le altre spostate: due letture della
// stessa traccia, ciascuna in ordine di tempo. Senza swing ne basta una (both).
void Player::scan(int frame, int t, bool warped, bool both, size_t &c, Sink &out) {
  const Sequence &s = cur();
  const std::vector<Event> &ev = s.tracks[t].events;
  #define AT(i) (warped ? s.warp(ev[i].tick) : ev[i].tick)
  // Il cursore si corregge da solo dopo salti, loop o modifiche.
  if (c > ev.size() || (c < ev.size() && AT(c) < tick_) || (c > 0 && AT(c - 1) >= tick_)) {
    size_t a = 0, b = ev.size();
    while (a < b) { size_t m = (a + b) / 2; if (AT(m) < tick_) a = m + 1; else b = m; }
    c = a;
  }
  for (; c < ev.size() && AT(c) == tick_; c++) {
    const Event &e = ev[c];
    if (!both && e.free == warped) continue;
    if (e.type == Event::Note) {
      // Le parti di un ratchet suonano, o tacciono, insieme alla prima
      const Event *before = 0;
      if (e.parts > 1 && e.part > 0 && e.chance < 100)
        for (size_t k = c; k-- > 0 && ev[k].tick >= e.tick - e.span;)
          if (ev[k].type == Event::Note && ev[k].id == e.id && ev[k].parts == e.parts && ev[k].part == e.part - 1 && ev[k].chance == e.chance) { before = &ev[k]; break; }
      if (!(e.fired = before ? before->fired : roll(e))) continue;
    }
    if (e.type == Event::Note && !audible(t)) continue;   // il muto toglie le note: i parametri restano al passo
    if (e.type == Event::Note) noteOn(frame, t, e, both || e.free ? e.duration : s.warp(e.tick + e.duration) - tick_, out);
    else { OutEvent o = {OutEvent::Param, frame, t, e.id, e.value}; out.on(o); }
  }
  #undef AT
}

void Player::emitTick(int frame, Sink &out) {
  const Sequence &s = cur();
  int nt = std::min((int)s.tracks.size(), Rows);
  bool straight = s.swing == 50;
  for (int t = 0; t < nt; t++) {
    if (s.tracks[t].events.empty()) continue;
    scan(frame, t, !straight, straight, cursor_[t], out);
    if (!straight) scan(frame, t, false, false, cursorFree_[t], out);
  }
}

void Player::process(int frames, Sink &out) {
  const int64_t block = (int64_t)frames << 32;
  if (playing_ && enter_ && toNext_ < block) { enter_ = false; chase((int)(toNext_ >> 32), out); }
  while (playing_ && toNext_ < block) {
    int frame = (int)(toNext_ >> 32);
    for (int i = nActive_ - 1; i >= 0; i--)
      if (active_[i].off <= now_) release(i, frame, out);

    int la, lb;
    bool region = !whole_ && cur().loopRange(la, lb);
    bool atEnd = tick_ >= cur().length() || (region && tick_ == lb);
    if (switchDue(cur(), atEnd)) change(frame, out);
    else if (atEnd) {
      if ((!cur().loop && !whole_ && !(hold_ && pending_ >= 0)) || (once_ && !hold_)) { releaseAll(frame, out); playing_ = false; return; }
      tick_ = region ? la : 0;
      pass_++;
      out.onWrap();
      if (tick_) chase(frame, out);
    }
    out.onTick(frame, tick_);
    emitTick(frame, out);
    out.afterTick(frame, tick_);
    tick_++; phrase_++; now_++;
    double bpm = master_ > 0 ? master_ : cur().bpm;
    toNext_ += (int64_t)(sampleRate_ * 60.0 / (std::max(bpm, 1.0) * PPQ) * 4294967296.0 + 0.5);
  }
  if (playing_) toNext_ -= block;
}

}  // namespace seq
