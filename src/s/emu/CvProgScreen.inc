// Pagina del program CV: dove vanno pitch, gate, velocity e modulazione, il clock per il modulare e la taratura delle uscite. Incluso da SeqScreen.cpp
  const int SeqScreen::cvRows[4][4] = {{FCvProg + cv::PitchTo, FCvProg + cv::GateTo, FCvProg + cv::VelTo, FCvProg + cv::ModTo},
                                   {FCvProg + cv::Zero, FCvProg + cv::GateMode, FCvProg + cv::Glide, FCvProg + cv::Tune},
                                   {FCvProg + cv::Mod, FCvOffset, FCvScale, -1}, {FCvClock, FCvEvery, FCvFeel, FCvReset}};

  // "CV 5  (JACK 1)": sulla X ogni uscita ha la sua presa, sulle altre 1 e 5 stanno insieme
  static std::string cvOut(int n)
  {
    if (n < 1) return "OFF";
    char a[40];
    if (Model::here().id == 0x3A) snprintf(a, sizeof a, "CV %d", n);
    else snprintf(a, sizeof a, "CV %d  (JACK %d)", n, (n - 1) % 4 + 1);
    return a;
  }
  void SeqScreen::openCv(const std::string &dir)
  {
    if (volts) return;
    volts = &cv::Rack::get();
    cvFile = dir + "cv.txt", cvSetup = dir + "cv-setup.txt";
    volts->load(cvFile), volts->loadSetup(cvSetup);
    volts->dirty = false;
    projects.volts = volts;
  }
  void SeqScreen::saveCv()
  {
    if (!volts) return;
    if (volts->dirty) volts->dirty = !volts->save(cvFile);
    if (volts->dirtySetup) volts->dirtySetup = !volts->saveSetup(cvSetup);
  }
  void SeqScreen::cvKeep(int what)
  {
    const uint32_t t = SDL_GetTicks();
    if (what < 0 || what != cvLast || t - cvWhen > 900 || cvUndo.empty())
    {
      if (cvUndo.size() > 60) cvUndo.erase(cvUndo.begin());
      cvUndo.push_back(volts->write());
      cvRedo.clear();
    }
    cvLast = what, cvWhen = t;
  }
  bool SeqScreen::cvBack(bool undo)
  {
    std::vector<std::string> &a = undo ? cvUndo : cvRedo, &b = undo ? cvRedo : cvUndo;
    if (!volts || a.empty()) return false;
    b.push_back(volts->write());
    volts->read(a.back());
    a.pop_back();
    cvLast = -1;
    return true;
  }
  float SeqScreen::cvGet(Groove *g, int p) const
  {
    float now;
    return cv::automatable(p) && g->held(CvParam + p, now) ? cv::real(p, now) : (float)volts->v[cvNow()][p];
  }
  void SeqScreen::cvSet(Groove *g, int p, float x)
  {
    const int t = CvParam + p, i = cvNow();
    if (cv::automatable(p))
    {
      float now;
      const int moving = g->held(t, now);
      if (s.erase || (s.automation == Groove::AutoWrite && s.playing))
      {
        if (!moving) now = cv::unit(p, volts->v[i][p]);
        g->control(t, cv::unit(p, x), now);
        return;
      }
      if (moving && SDL_GetTicks() - messageAt > 3000) say("AUTOMATED: CHANGE IT WITH WRITE");
    }
    // Pitch e gate sulla stessa uscita si cancellerebbero a vicenda: si passa oltre
    if (p <= cv::ModTo)
    {
      const int way = x > volts->v[i][p] ? 1 : -1;
      auto taken = [&](int o) { for (int k = 0; o > 0 && k <= cv::ModTo; k++) if (k != p && (int)volts->v[i][k] == o) return true; return false; };
      int o = (int)lroundf(x);
      while (o >= 0 && o <= cv::Outs && taken(o)) o += way;
      if (o < 0 || o > cv::Outs) return;
      x = (float)o;
    }
    cvKeep(i * 100 + p);
    volts->set(i, p, x);
  }
  bool SeqScreen::cvpChange(Groove *g, int f, int d)
  {
    if (f < FCvProg || f >= FCvpEnd || !d) return false;
    if (!volts || !isCv(s.program)) return true;
    const int o = (int)volts->v[cvNow()][cv::PitchTo] - 1;
    if (f < FCvProg + cv::Params)
    {
      const int p = f - FCvProg;
      float x = cvGet(g, p);
      if (p == cv::Tune && !shift) x = roundf(x) + d;                                  // semitoni; con SHIFT centesimi
      else x += d * cv::info(p).step * (shift && p != cv::Tune && !cv::stepped(p) ? 0.1f : 1);
      cvSet(g, p, x);
    }
    else if (f == FCvOffset || f == FCvScale)
    {
      if (o < 0) { say("CHOOSE THE PITCH OUTPUT FIRST"); return true; }
      if (f == FCvOffset) volts->offset[o] = std::min(std::max(roundf((volts->offset[o] + d * (shift ? 0.1f : 1.0f)) * 10) / 10, -200.0f), 200.0f);
      else volts->scale[o] = std::min(std::max(roundf((volts->scale[o] + d * (shift ? 0.01f : 0.1f)) * 100) / 100, 95.0f), 105.0f);
      volts->dirtySetup = true;
    }
    else
    {
      cvKeep(f);
      const int one = d > 0 ? 1 : -1;
      if (f == FCvClock || f == FCvReset)
      {
        std::atomic<int> &me = f == FCvClock ? volts->clockTo : volts->resetTo, &other = f == FCvClock ? volts->resetTo : volts->clockTo;
        // Si passa solo dalle uscite che nessuna traccia di questa sequenza usa
        bool taken[cv::Outs + 1] = {false};
        for (int i = 0; i < MaxTracks; i++) { TrackView v; g->trackView(i, v); if (isCv(v.program)) for (int p = 0; p <= cv::ModTo; p++) taken[(int)volts->v[v.program - FirstCv][p]] = true; }
        taken[other] = true, taken[0] = false;
        int n = me + one;
        while (n > 0 && n <= cv::Outs && taken[n]) n += one;
        if (n >= 0 && n <= cv::Outs) me = n;
      }
      else if (f == FCvEvery)
      {
        static const int order[] = {0, 1, 2, 7, 3, 4, 5, 6};                           // dalla piu' fitta
        const int at = (int)(std::find(order, order + 8, (int)volts->clockEvery) - order);
        volts->clockEvery = order[std::min(std::max(at + one, 0), 7)];
      }
      else volts->clockSwing = one > 0;
      volts->dirty = true;
    }
    return true;
  }
  const int *SeqScreen::cvRow() const
  {
    for (auto &r : cvRows) for (int f : r) if (f == focus) return r;
    return cvRows[0];
  }
  bool SeqScreen::cvpKeys(Groove *g, int j, int e, int pm, const int *q)
  {
    if (!volts || !isCv(s.program) || page() != Prog) return false;
    const int *r = cvRow();
    int at = 0, col = 0;
    for (int y = 0; y < 4; y++) if (cvRows[y] == r) at = y;
    for (int i = 0; i < 4; i++) if (r[i] == focus) col = i;
    if (r[col] != focus) focus = r[0];
    if (j) cvpChange(g, focus, j);
    if (e) focus = col < 3 && r[col + 1] >= 0 ? r[col + 1] : r[0];
    if (pm) r = cvRows[(at + (pm > 0 ? 1 : 3)) % 4], focus = r[0];
    for (int i = 0; i < 4; i++)
    {
      if (!q[i] || r[i] < 0) continue;
      focus = r[i];
      const int p = r[i] - FCvProg;
      if (p >= 0 && p < cv::Params && !cv::stepped(p)) cvSet(g, p, cv::real(p, std::min(std::max(cv::unit(p, cvGet(g, p)) + q[i] / (shift ? 2000.0f : 200.0f), 0.0f), 1.0f)));
      else
      {
        acc[i] += q[i] * (r[i] == FCvOffset || r[i] == FCvScale ? 0.4f : 0.12f);
        if (const int n = (int)acc[i]) acc[i] -= n, cvpChange(g, r[i], n);
      }
    }
    return true;
  }
  bool SeqScreen::cvpAction(int k)
  {
    if (k == CvName && isCv(s.program)) { keyboard = true, keyboardFor = 15, text = volts->label[cvNow()]; return true; }
    return false;
  }

  void SeqScreen::drawCvProg(Groove *g)
  {
    if (!volts) return;
    char a[200];
    const int me = cvNow(), out = (int)volts->v[me][cv::PitchTo] - 1;
    const uint32_t kind = programColor(s.program);
    trackBox(60);
    fill(354, 60, 470, 48, Panel);
    label(364, 66, 13, Dim, "CV PROGRAM: TOUCH TO RENAME");
    label(364, 82, 20, Text, volts->nameOf(me).c_str(), 0, 440);
    hot(354, 58, 470, 54, Action, CvName);
    if (Model::here().cv) button(832, 60, 216, 48, "TEST THE OUTPUTS", CvOpen, Panel2);
    else label(1264, 76, 18, Red, "THIS MPC HAS NO CV OUTPUTS", 2);
    if (!(focus >= FCvProg && focus < FCvpEnd)) focus = cvRows[0][0];

    // Chi usa ogni uscita, fra i program che suonano in questa sequenza
    std::string user[cv::Outs];
    int users[cv::Outs] = {0};
    bool here[cv::Programs] = {false};
    here[me] = true;
    for (int i = 0; i < MaxTracks; i++) { TrackView v; g->trackView(i, v); if (isCv(v.program)) here[v.program - FirstCv] = true; }
    static const char *what[] = {"PITCH", "GATE", "VEL", "MOD"};
    auto uses = [&](int o, const std::string &w) { if (o < 1) return; if (users[o - 1]++) user[o - 1] += " + "; user[o - 1] += w; };
    for (int i = 0; i < cv::Programs; i++) for (int p = 0; here[i] && p <= cv::ModTo; p++) uses((int)volts->v[i][p], std::string(1, (char)('A' + i)) + " " + what[p]);
    uses(volts->clockTo, "CLOCK"), uses(volts->resetTo, "RESET");

    const int *row = cvRow();
    auto one = [&](int x, int y, int f, const std::string &name, const std::string &text, float u, bool centred, bool idle, bool moving)
    {
      std::string n = name;
      for (int i = 0; i < 4; i++) if (row[i] == f) n += "   Q" + std::to_string(i + 1);
      field(x, y, 306, f, n.c_str(), text.c_str(), 24);
      if (idle) label(x + 294, y + 34, 13, Dim, "NOT USED", 2);
      if (moving) fill(x + 288, y + 8, 10, 10, Red);
      if (u < 0) return;
      const float mid = centred ? .5f : 0;
      const int l = x + (int)(306 * std::min(u, mid)), h = x + (int)(306 * std::max(u, mid));
      fill(l, y + 57, std::max(h - l, 2), 3, focus == f ? Amber : Teal);
    };
    auto par = [&](int x, int y, int p)
    {
      float now;
      const float v = cvGet(g, p);
      one(x, y, FCvProg + p, cv::info(p).name, p <= cv::ModTo ? cvOut((int)v) : cv::text(p, v), cv::stepped(p) ? -1 : cv::unit(p, v), p == cv::Tune, p == cv::Mod && !(int)volts->v[me][cv::ModTo], cv::automatable(p) && g->held(CvParam + p, now));
    };
    label(16, 122, 14, Dim, "WHERE IT GOES");
    for (int i = 0; i < 4; i++) par(16 + i * 314, 142, i);
    label(16, 216, 14, Dim, "HOW IT PLAYS: ONE NOTE AT A TIME, THE LAST ONE");
    for (int i = 0; i < 4; i++) par(16 + i * 314, 236, cv::Zero + i);
    par(16, 308, cv::Mod);
    if (out >= 0) snprintf(a, sizeof a, "%+.1f mV", (double)volts->offset[out]);
    one(330, 308, FCvOffset, out < 0 ? "OFFSET" : "CV " + std::to_string(out + 1) + " OFFSET", out < 0 ? "-" : a, out < 0 ? -1 : (volts->offset[out] + 200) / 400, true, false, false);
    if (out >= 0) snprintf(a, sizeof a, "%.2f %%", (double)volts->scale[out]);
    one(644, 308, FCvScale, out < 0 ? "OCTAVES" : "CV " + std::to_string(out + 1) + " OCTAVES", out < 0 ? "-" : a, out < 0 ? -1 : (volts->scale[out] - 95) / 10, true, false, false);
    label(960, 314, 15, Dim, "OFFSET and OCTAVES tune this output", 0, 304);
    label(960, 334, 15, Dim, "to your synth. They stay on this MPC,", 0, 304);
    label(960, 354, 15, Dim, "for all the projects.", 0, 304);
    label(16, 386, 14, Dim, "CLOCK FOR THE MODULAR: THE SAME FOR ALL THE CV PROGRAMS");
    one(16, 406, FCvClock, "CLOCK TO", cvOut(volts->clockTo), -1, false, false, false);
    one(330, 406, FCvEvery, "ONE EVERY", cv::divNames[volts->clockEvery], -1, false, !volts->clockTo, false);
    one(644, 406, FCvFeel, "FEEL", volts->clockSwing ? "WITH SWING" : "STRAIGHT", -1, false, !volts->clockTo, false);
    one(958, 406, FCvReset, "RESET TO (AT START)", cvOut(volts->resetTo), -1, false, false, false);

    // Le otto uscite, adesso
    cv::Box &b = cv::Box::get();
    label(16, 484, 14, Dim, "THE OUTPUTS NOW");
    const uint32_t ticks = SDL_GetTicks(), beats[2] = {volts->clocks, volts->resets};
    for (int i = 0; i < 2; i++) if (beats[i] != cvBeats[i]) cvBeats[i] = beats[i], cvFlash[i] = ticks;
    for (int i = 0; i < cv::Outs; i++)
    {
      const int x = 16 + i * 157, k = volts->clockTo == i + 1 ? 0 : volts->resetTo == i + 1 ? 1 : -1, c = k >= 0 ? (cvFlash[k] && ticks - cvFlash[k] < 60 ? cv::Full : 0) : (int)b.now[i];
      bool mine = false;
      for (int p = 0; p <= cv::ModTo; p++) mine |= (int)volts->v[me][p] == i + 1;
      fill(x, 504, 149, 104, mine ? Panel2 : Panel);
      snprintf(a, sizeof a, "CV %d", i + 1);
      label(x + 10, 512, 18, mine ? kind : Dim, a);
      snprintf(a, sizeof a, "%.2f V", cv::toVolts(c));
      label(x + 139, 512, 18, Text, a, 2);
      fill(x + 10, 540, 129, 12, Well);
      fill(x + 10, 540, 129 * c / cv::Full, 12, mine ? Amber : Teal);
      label(x + 10, 566, 15, users[i] > 1 ? Red : users[i] ? Text : Line, users[i] ? user[i].c_str() : "FREE", 0, 132);
    }
    label(16, 622, 16, Dim, "The outputs go from 0 to 5 V, one volt per octave: five octaves from the note in 0 V IS THE NOTE. Notes outside stop at the ends.");
    label(16, 646, 16, Dim, "GATE  EVERY NOTE: a short gap before each note.  LEGATO: overlapping notes keep the gate up, and only they glide.");
    label(16, 670, 16, Dim, "GLIDE, TUNE and MOD can be automated and mapped. TUNE moves by semitones, with SHIFT by cents. An output in red has two users: the last note wins, the clock always.");
    if (Model::here().id != 0x3A) label(16, 694, 16, Dim, "Each jack carries two outputs: 1 and 5, 2 and 6, 3 and 7, 4 and 8. A mono cable gives the first one.");
    const char *names[] = {0, 0, 0, "AUTO", "MIDI", "MAIN"};
    const bool lit[6] = {false};
    static const int codes[] = {0, 0, 0, 0, MSetup, MMain};
    keys(names, lit, codes);
    hits[hits.size() - 3].kind = Tab, hits[hits.size() - 3].a = Auto;
  }
