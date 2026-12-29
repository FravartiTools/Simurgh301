#include <od/sampler/AutoSampler.h>
#include <algorithm>
#include <math.h>
#include <string.h>

namespace smp
{
  std::vector<int> AutoPlan::notes() const
  {
    std::vector<int> v;
    for (int n = from; n <= to; n += std::max(every, 1)) v.push_back(n);
    if (!v.empty() && v.back() != to) v.push_back(to);
    return v;
  }
  int AutoPlan::velocity(int l) const { return std::max(1, (int)lrintf(loudest * (l + 1) / (float)velocities)); }
  double AutoPlan::seconds() const { return notes().size() * velocities * (hold + tail + 0.35); }
  double AutoPlan::bytes(int rate) const { return notes().size() * velocities * (hold + tail) * rate * 4.0 * (mono ? 1 : 2); }

  // ------------------------------------------------------------------ una nota

  static float top(const Data &d, int i) { const float *p = d.at(i); return d.channels > 1 ? std::max(fabsf(p[0]), fabsf(p[1])) : fabsf(p[0]); }

  // Il loop: due punti in cui l'onda va allo stesso modo, il piu' lontani possibile. Prima si cerca su una copia piu' rada, poi si rifinisce
  static bool findLoop(const Data &d, int a, int b, int &from, int &to, int &fade, float &like)
  {
    const int rate = d.rate, shortest = rate / 5;
    if (b - a < rate * 2 / 5) return false;
    const int thin = std::max(1, rate / 8000), n = (b - a) / thin, w = std::max(16, (int)(rate * 0.045) / thin);
    std::vector<float> x(n);
    for (int i = 0; i < n; i++) { float s = 0; for (int k = 0; k < thin; k++) s += d.sum(a + i * thin + k); x[i] = s / thin; }
    std::vector<double> e(n + 1, 0);
    for (int i = 0; i < n; i++) e[i + 1] = e[i] + x[i] * x[i];
    // La finestra sta prima dei due punti: e' il tratto che la dissolvenza sovrappone
    const int first = std::max(w, n / 6);
    int bs = -1, be = -1;
    float best = -1;
    for (int c = 0; c < 6; c++)                      // sei fini possibili, nell'ultimo quarto
    {
      const int end = n - 1 - c * (n / 24), least = std::max(shortest / thin, (end - first) / 8);
      const double ee = e[end] - e[end - w];
      if (end - w < first || ee < 1e-9) continue;
      for (int s = first; s <= end - least; s++)
      {
        const double es = e[s] - e[s - w];
        if (es < ee * 0.25 || es > ee * 4) continue;
        double xy = 0;
        const float *p = &x[s - w], *q = &x[end - w];
        for (int i = 0; i < w; i++) xy += p[i] * q[i];
        const float same = (float)(xy / sqrt(es * ee)), balance = (float)(2 * sqrt(es * ee) / (es + ee));
        const float score = same * balance + 0.03f * (end - s) / n;       // a parita', il giro piu' lungo
        if (score > best) best = score, bs = s, be = end;
      }
    }
    if (bs < 0) return false;
    to = a + be * thin;
    const int W = (int)(rate * 0.03), mid = a + bs * thin;
    like = -2, from = mid;
    for (int s = std::max(mid - 2 * thin, a + W); s <= mid + 2 * thin && s < to - shortest / 2; s++)
    {
      double xy = 0, xx = 1e-9, yy = 1e-9;
      for (int i = 0; i < W; i++) { const float u = d.sum(s - W + i), v = d.sum(to - W + i); xy += u * v, xx += u * u, yy += v * v; }
      const float k = (float)(xy / sqrt(xx * yy));
      if (k > like) like = k, from = s;
    }
    // Piu' i due punti sono diversi, piu' lunga la dissolvenza
    const float want = like > 0.995f ? 0.02f : like > 0.95f ? 0.08f : 0.3f;
    fade = std::min((int)(want * rate), std::min(from - a, (int)((to - from) * 0.9f)));
    return true;
  }

  AutoTake analyse(const DataRef &raw, int on, int off, float floor, bool loop, bool inputs)
  {
    AutoTake t;
    const Data &d = *raw;
    const int n = d.frames, rate = d.rate;
    on = std::min(std::max(on, 0), n);
    float peak = 0;
    int clipped = 0;
    for (int i = on; i < n; i++) { const float v = top(d, i); peak = std::max(peak, v); clipped += v >= 0.999f; }
    t.peak = peak;
    if (peak < std::max(floor * 3, 0.0015f)) { t.state = AutoTake::Silent; return t; }
    if (inputs && clipped > 2) t.state = AutoTake::Clipped;
    // L'attacco: il primo campione che non e' piu' fondo. Due millesimi prima, con una salita breve
    const float gate = std::max(floor * 1.6f, std::min(peak * 0.003f, 0.002f));
    int a = on;
    while (a < n && top(d, a) < gate) a++;
    const int late = a - on, pre = std::min(a, rate / 500);
    const int start = a - pre;
    // La fine: dove torna il fondo
    int b = n;
    while (b > a + rate / 50 && top(d, b - 1) < gate) b--;
    b = std::min(n, b + rate / 100);
    // Fin dove la nota e' tenuta. Se nessuno lo dice: finche' resta almeno a meta' del suo livello
    int held = off >= 0 ? std::min(off + late, b) : b;
    if (off < 0)
    {
      const int step = rate / 50, m = std::max(1, (b - a) / step);
      std::vector<float> r(m);
      for (int i = 0; i < m; i++) { double s = 0; for (int k = 0; k < step && a + i * step + k < n; k++) { const float v = d.sum(a + i * step + k); s += v * v; } r[i] = (float)sqrt(s / step); }
      std::vector<float> o(r.begin(), r.begin() + std::max(1, m * 2 / 3));
      std::nth_element(o.begin(), o.begin() + o.size() / 2, o.end());
      int k = m;
      while (k > 1 && r[k - 1] < o[o.size() / 2] * 0.5f) k--;
      held = std::min(b, a + k * step);
    }
    // Quanto ci mette a spegnersi: fino a -40 dB da quando la si lascia
    {
      const int step = rate / 100;
      auto loud = [&](int at) { float v = 0; for (int i = at; i < std::min(at + step, n); i++) v = std::max(v, top(d, i)); return v; };
      const float was = loud(std::max(a, held - step));
      int at = held;
      while (at < b && loud(at) > std::max(was * 0.01f, gate)) at += step;
      t.release = std::min(std::max((at - held) / (float)rate, 0.03f), 10.0f);
    }
    std::shared_ptr<Data> o(new Data(d.channels, rate, b - start));
    memcpy(o->at(0), d.at(start), sizeof(float) * d.channels * (b - start));
    for (int i = 0; i < pre; i++) for (int c = 0; c < d.channels; c++) o->at(i)[c] *= i / (float)pre;
    const int out = std::min(rate / 100, o->frames / 4);
    for (int i = 0; i < out; i++) for (int c = 0; c < d.channels; c++) o->at(o->frames - 1 - i)[c] *= i / (float)out;
    if (loop)
    {
      int x, y, f;
      const int from = pre, to = held - start - rate / 100;
      if (findLoop(*o, from, std::min(to, o->frames - 1), x, y, f, t.likeness)) t.loopAt = x, t.loopEnd = y, t.fade = f;
    }
    o->measure();
    t.data = o;
    return t;
  }

  void level(std::vector<AutoTake> &v, bool match)
  {
    float all = 0;
    std::vector<float> want(8, 0);
    for (const AutoTake &t : v) if (t.data) all = std::max(all, t.peak), want[t.layer & 7] = std::max(want[t.layer & 7], t.peak);
    const float safe = all > 0.98f ? 0.98f / all : 1;
    for (AutoTake &t : v)
    {
      if (!t.data || t.peak <= 0) continue;
      const float g = safe * (match ? want[t.layer & 7] / t.peak : 1);
      if (fabsf(g - 1) < 1e-4f) continue;
      std::shared_ptr<Data> o(new Data(*t.data));
      for (float &x : o->raw) x *= g;
      o->peaks.clear(), o->measure();
      t.data = o, t.peak *= g;
    }
  }

  // ------------------------------------------------------------------ la ripresa

  void AutoSampler::clear() { if (running()) return; collect(true); steps_.clear(), takes.clear(), work_.clear(), workOf_.clear(); state_ = Idle, error.clear(); }
  bool AutoSampler::start(const AutoPlan &p, int rate)
  {
    if (running() || tape_.state() != Recorder::Idle || p.notes().empty()) return false;
    clear();
    plan_ = p, rate_ = rate, single_ = stopping_ = false;
    // Dalla piu' bassa alla piu' alta; per ogni nota, dalla piu' piano alla piu' forte
    for (int n : p.notes()) for (int l = 0; l < p.velocities; l++) steps_.push_back({n, l, -1});
    at_ = -1, floor_ = heard_ = 0;
    state_ = Listening, since_ = -1;
    return true;
  }
  bool AutoSampler::redo(int i, const AutoPlan *p)
  {
    if (state_ != Done || i < 0 || i >= (int)steps_.size() || tape_.state() != Recorder::Idle) return false;
    if (p) plan_.hold = p->hold, plan_.tail = p->tail, plan_.loop = p->loop, plan_.loudest = p->loudest, plan_.mono = p->mono, plan_.inputs = p->inputs;
    single_ = true, stopping_ = false, at_ = i, steps_[i].state = -1, error.clear();
    state_ = Settling, since_ = quiet_ = -1;
    return true;
  }
  void AutoSampler::let() { if (sounding_ && !plan_.manual && play) play(steps_[at_].note, 0); sounding_ = false; }
  void AutoSampler::stop()
  {
    if (!running() || state_ == Finishing) return;
    let();
    stopping_ = true;
    if (at_ >= 0 && at_ < (int)steps_.size() && steps_[at_].state == -2) steps_[at_].state = -1;
    if (tape_.state() == Recorder::Waiting || tape_.state() == Recorder::Recording) tape_.stop();
    state_ = Finishing;
  }
  void AutoSampler::skip()
  {
    if (!plan_.manual || (state_ != Settling && state_ != Arming)) return;
    steps_[at_].state = 9;
    if (tape_.state() == Recorder::Waiting) tape_.stop();
    next(since_);
  }
  void AutoSampler::again()
  {
    if (!plan_.manual || single_ || (state_ != Settling && state_ != Arming)) return;
    int k = at_ - 1;
    while (k >= 0 && steps_[k].state == 9) k--;
    if (k < 0) return;
    if (tape_.state() == Recorder::Waiting) tape_.stop();
    steps_[at_].state = -1, steps_[k].state = -1, at_ = k;
    state_ = Settling, quiet_ = -1;
  }
  void AutoSampler::next(double now)
  {
    if (!single_) while (++at_ < (int)steps_.size() && steps_[at_].state != -1) ;
    if (single_ || at_ >= (int)steps_.size()) { enter(Finishing, now); return; }
    quiet_ = -1;
    enter(Settling, now);
  }
  void AutoSampler::collect(bool wait)
  {
    for (size_t i = 0; i < work_.size();)
    {
      if (!wait && work_[i].wait_for(std::chrono::seconds(0)) != std::future_status::ready) { i++; continue; }
      AutoTake t = work_[i].get();
      const int k = workOf_[i];
      work_.erase(work_.begin() + i), workOf_.erase(workOf_.begin() + i);
      if (k >= (int)steps_.size()) continue;
      t.note = steps_[k].note, t.layer = steps_[k].layer;
      if (steps_[k].state == -3) steps_[k].state = t.state;
      const bool here = t.data != nullptr;
      if (here || !single_)                          // una nota rifatta e muta non cancella quella di prima
        for (size_t j = takes.size(); j-- > 0;) if (takes[j].note == t.note && takes[j].layer == t.layer) takes.erase(takes.begin() + j);
      if (here) takes.push_back(t);
    }
  }
  void AutoSampler::tick(double now, float peak)
  {
    if (state_ == Idle || state_ == Done) return;
    collect(false);
    const int st = tape_.state();
    if (since_ < 0) since_ = now, begun_ = now;
    if (peak > quiet()) quiet_ = now; else if (quiet_ < 0) quiet_ = now;
    switch (state_)
    {
    case Listening:                                  // il fondo, prima di suonare. I primi istanti non contano: puo' esserci ancora un tasto premuto
      if (now - since_ > 0.25) heard_ = std::max(heard_, peak);
      if (now - since_ > 0.8) floor_ = std::min(heard_, 0.05f), next(now);
      break;
    case Settling:                                   // si aspetta il silenzio, ma non per sempre
      if (st != Recorder::Idle) { if (st == Recorder::Done) tape_.take(); break; }
      if ((now - quiet_ < 0.12 || now - since_ < 0.05) && now - since_ < plan_.tail + 4) break;
      {
        double used = 0;
        for (const AutoTake &t : takes) used += t.data ? t.data->bytes() : 0;
        const double each = (plan_.hold + plan_.tail + 1) * rate_ * 4.0 * (plan_.mono ? 1 : 2);
        if (room && room() - used < each * (2 + work_.size())) { error = "THE SAMPLE MEMORY IS FULL"; stop(); break; }
        const int most = (int)ceil(plan_.hold + plan_.tail + (plan_.manual ? 30 : 3));
        if (!tape_.arm(plan_.manual ? Recorder::OnLevel : Recorder::Now, std::max(floor_ * 4, 0.004f), 0, plan_.mono, rate_, most)) { error = "NOT ENOUGH MEMORY"; stop(); break; }
      }
      steps_[at_].state = -2, on_ = off_ = -1, heard_ = 0;
      enter(Arming, now);
      break;
    case Arming:
      if (st == Recorder::Recording)
      {
        // La nota parte adesso: cio' che e' gia' registrato e' silenzio
        on_ = plan_.manual ? 0 : tape_.frames();
        if (!plan_.manual) { sounding_ = true; if (play) play(steps_[at_].note, plan_.velocity(steps_[at_].layer)); }
        enter(Holding, now);
      }
      else if (st == Recorder::Done || (st == Recorder::Idle && now - since_ > 1)) error = "THE RECORDING STOPPED", stop();
      break;
    case Holding:
      heard_ = std::max(heard_, peak);
      if (st == Recorder::Done) { enter(Closing, now); let(); break; }
      if (tape_.frames() - on_ < plan_.hold * rate_) { if (!plan_.manual || now - quiet_ < 0.4) break; }        // a mano la nota puo' finire prima
      off_ = plan_.manual ? -1 : tape_.frames();
      let();
      enter(Tail, now);
      break;
    case Tail:
      if (st == Recorder::Done) { enter(Closing, now); break; }
      if (tape_.frames() - (off_ >= 0 ? off_ : on_ + plan_.hold * rate_) < plan_.tail * rate_ && (now - quiet_ < 0.25 || now - since_ < 0.15)) break;
      tape_.stop();
      enter(Closing, now);
      break;
    case Closing:
      if (st == Recorder::Idle) { error = "THE RECORDING STOPPED", stop(); break; }
      if (st != Recorder::Done) break;
      {
        DataRef d = tape_.take();
        if (!d) { error = "NOT ENOUGH MEMORY"; stop(); break; }
        steps_[at_].state = -3;
        const int on = on_, off = off_; const float f = floor_; const bool loop = plan_.loop, in = plan_.inputs;
        work_.push_back(std::async(std::launch::async, [=] { return analyse(d, on, off, f, loop, in); })), workOf_.push_back(at_);
        next(now);
      }
      break;
    case Finishing:
      if (st == Recorder::Done) tape_.take();
      if (!work_.empty() || (st != Recorder::Idle && st != Recorder::Done)) break;
      std::sort(takes.begin(), takes.end(), [](const AutoTake &a, const AutoTake &b) { return a.note != b.note ? a.note < b.note : a.layer < b.layer; });
      if (single_) changed = true;
      state_ = Done;
      break;
    default: break;
    }
  }
}
