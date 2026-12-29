#include <od/groove/step_recorder.h>

namespace seq {

bool StepRecorder::begin(Sequence *s, int track, Mode m, int from) {
  if (!s || track < 0 || track >= (int)s->tracks.size() || from < 0 || from >= s->length()) return false;
  seq_ = s; track_ = track; mode_ = m; pos_ = from; fresh_ = true; held_.reset();
  return true;
}
void StepRecorder::touch() {
  if (fresh_ && mode_ == Rec) seq_->tracks[track_].eraseRange(pos_, seq_->nextGrid(pos_, step_));
  fresh_ = false;
}
void StepRecorder::moveTo(int t) { pos_ = t >= seq_->length() ? 0 : t; fresh_ = true; }

void StepRecorder::padDown(int note, float vel) {
  if (!seq_ || note < 0 || note > 127) return;
  touch();
  held_[note] = true;
  std::vector<Event> &ev = seq_->tracks[track_].events;
  int dur = std::max(1, (int)((seq_->nextGrid(pos_, step_) - pos_) * gate_ + 0.5));
  for (size_t i = seq_->tracks[track_].firstAt(pos_); i < ev.size() && ev[i].tick == pos_; i++)
    if (ev[i].type == Event::Note && ev[i].id == note) { ev[i].value = vel; ev[i].duration = dur; return; }
  seq_->tracks[track_].insert(Event::note(pos_, note, vel, dur));
}
void StepRecorder::padUp(int note) {
  if (!seq_ || note < 0 || note > 127 || !held_[note]) return;
  held_[note] = false;
  if (held_.none()) moveTo(seq_->nextGrid(pos_, step_));
}
void StepRecorder::param(int id, float value) {
  if (!seq_ || id < 0 || id >= Targets) return;
  touch();
  std::vector<Event> &ev = seq_->tracks[track_].events;
  for (size_t i = seq_->tracks[track_].firstAt(pos_); i < ev.size() && ev[i].tick == pos_; i++)
    if (ev[i].type == Event::Param && ev[i].id == id) { ev[i].value = value; return; }
  seq_->tracks[track_].insert(Event::param(pos_, id, value));
}
void StepRecorder::rest() { if (seq_ && held_.none()) { touch(); moveTo(seq_->nextGrid(pos_, step_)); } }
void StepRecorder::back() { if (seq_ && held_.none()) { pos_ = seq_->prevGrid(pos_, step_); fresh_ = true; } }

}  // namespace seq
