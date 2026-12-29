// Pagina LIST: gli eventi della traccia uno per riga, note e automazioni. Incluso da SeqScreen.cpp
  static const int StepY = 152, StepH = 41, StepRows = 14, StepW = 1200;
  static const struct { int x, w; const char *n; } stepCols[] = {{66, 190, "POSITION"}, {264, 420, "EVENT"}, {692, 236, "VALUE"}, {936, 130, "LENGTH"}, {1074, 142, "PROBABILITY"}};

  std::string SeqScreen::stepName(int id) const
  {
    char a[64];
    if (isKeys()) return isTuned ? keyName(id) : noteNames[id % 12] + std::to_string(id / 12 - 1);
    if (isDrums())
    {
      const smp::Sample *q = kit ? kit->any(drumOf(), id & 63) : 0;
      return padName(id & 63) + (q ? "  " + q->name : "");
    }
    if (isMidiDrum(s.program))
    {
      const int m = midi::Hub::current()->slot(s.program - FirstMidi).note[id & 63];
      snprintf(a, sizeof a, "%s  %s%d", padName(id & 63).c_str(), noteNames[m % 12], m / 12 - 1);
      return a;
    }
    return "PAD " + std::to_string(id + 1);
  }
  std::string SeqScreen::stepShown() const { return stepFilter == Groove::AllSteps ? "ALL EVENTS" : stepFilter == Groove::OnlyNotes ? "NOTES" : stepFilter == Groove::OnlyParams ? "ALL AUTOMATIONS" : laneName(stepFilter); }

  // Il cursore va su una riga; da fermi ci va anche il sequencer, cosi' NEW, PASTE e PLAY partono da li'
  void SeqScreen::stepGo(Groove *g, int row, bool extend)
  {
    StepInfo o;
    StepView v;
    g->steps(stepFilter, 0, &v, 0, o);
    row = std::min(std::max(row, 0), std::max(0, o.total - 1));
    if (extend) g->stepSelect(stepFilter, stepAnchor, row, 2);
    else { stepAnchor = row; if (o.selected) g->stepSelect(stepFilter, 0, 0, 0); }
    stepPick = row, stepFollow = false, stepSee = true;
    if (!s.playing && !s.rec && g->steps(stepFilter, row, &v, 1, o)) g->locate(v.tick);
  }
  void SeqScreen::stepHear(Groove *g)
  {
    StepInfo o;
    StepView v;
    if (s.playing || !g->steps(stepFilter, stepPick, &v, 1, o) || !v.note) return;
    if (midiOff) g->audition(midiOffId, 0);
    g->audition(v.id, v.value);
    midiOffId = v.id, midiOff = SDL_GetTicks() + std::min(std::max((int)(v.dur * 62.5 / std::max(s.bpm, 20.0)), 60), 600);
  }
  // Che cosa si puo' mostrare: tutto, le note, le automazioni insieme e una per una
  void SeqScreen::stepShow(Groove *g, int d)
  {
    static LaneView v[128];
    const int n = g->lanes(v, 128);
    std::vector<int> all;
    if (ghost() < 0) all = {Groove::AllSteps, Groove::OnlyNotes};
    all.push_back(Groove::OnlyParams);
    std::sort(v, v + n, [](const LaneView &p, const LaneView &q) { return p.target < q.target; });
    for (int i = 0; i < n; i++) all.push_back(v[i].target);
    int at = (int)(std::find(all.begin(), all.end(), stepFilter) - all.begin());
    if (at == (int)all.size()) at = 0, d = 0;
    at = std::min(std::max(at + d, 0), (int)all.size() - 1);
    if (stepFilter == all[at]) return;
    // Si resta nello stesso punto della sequenza
    StepInfo o;
    StepView q;
    const int tick = g->steps(stepFilter, stepPick, &q, 1, o) ? q.tick : 0;
    g->stepSelect(stepFilter, 0, 0, 0);
    stepFilter = all[at];
    stepPick = stepAnchor = g->stepAt(stepFilter, tick), stepSee = true;
  }
  void SeqScreen::stepOpen(Groove *g, int filter)
  {
    const int row = ghost() >= 0 ? s.lane : -1;
    const bool playing = s.playing;
    setPage(List);
    if (row >= 0) autoRow(g, row);
    if (filter != Groove::AllSteps) stepFilter = filter;          // da GRID e MAIN resta quello che si guardava l'ultima volta
    stepShow(g, 0);
    stepPick = 0;
    // Le note scelte in GRID restano scelte; se no si parte da dove sta il sequencer
    StepInfo o;
    static StepView v[4096];
    const int n = g->steps(stepFilter, 0, v, 4096, o);
    stepPick = std::max(0, o.now);
    for (int i = 0; i < n; i++) if (v[i].selected) { stepPick = i; break; }
    stepAnchor = stepPick, stepFirst = std::max(0, stepPick - 5), stepSee = true, stepFollow = playing;
    focus = FStepRow;
  }

  bool SeqScreen::stepChange(Groove *g, int f, int d)
  {
    if (f < FStepRow || f >= FStepEnd || !d) return false;
    if (f == FStepShow) { stepShow(g, d > 0 ? 1 : -1); return true; }
    if (f == FStepRow) { stepGo(g, stepPick + d, shift); return true; }
    StepInfo o;
    StepView v;
    if (!g->steps(stepFilter, stepPick, &v, 1, o)) return true;
    if (o.selected && !v.selected)
    {
      // Il passo del valore e' quello del primo evento scelto
      static StepView all[4096];
      const int n = g->steps(stepFilter, 0, all, 4096, o);
      for (int i = 0; i < n; i++) if (all[i].selected) { v = all[i]; break; }
    }
    const int what = f - FStepTime;
    if (what == Groove::StepNote && !v.note) { say("THE PARAMETER IS CHOSEN IN AUTO"); return true; }
    float dv = 0;
    if (!v.note)
    {
      const int n = laneSteps(v.id);
      dv = n ? (float)d / n : d * (shift ? 0.001f : 0.01f);
    }
    const int row = g->stepEdit(stepFilter, stepPick, what, d, dv, shift || (what == Groove::StepTime && s.tcOff));
    if (row < 0) { say("ONLY NOTES HAVE THIS"); return true; }
    stepPick = row, stepFollow = false, stepSee = true;
    if (what == Groove::StepNote) stepHear(g);
    if (what == Groove::StepTime && !s.playing && !s.rec && g->steps(stepFilter, stepPick, &v, 1, o)) g->locate(v.tick);
    return true;
  }
  void SeqScreen::stepBar(Groove *g, int d)
  {
    StepInfo o;
    StepView v;
    if (!g->steps(stepFilter, stepPick, &v, 1, o)) return;
    const int to = std::min(std::max(v.bar - 1 + d, 0), s.bars - 1);
    int row = g->stepAt(stepFilter, g->barStart(to));
    // Una battuta senza eventi non deve fermare il viaggio
    if (d > 0 && row <= stepPick) row = stepPick + 1;
    if (d < 0 && row >= stepPick) row = stepPick - 1;
    stepGo(g, row, false);
  }

  bool SeqScreen::stepAction(Groove *g, int k)
  {
    StepInfo o;
    StepView v;
    const bool any = g->steps(stepFilter, stepPick, &v, 1, o) > 0;
    switch (k)
    {
    case StOpen: stepOpen(g, page() == Auto ? laneTarget(g, curLane) : (int)Groove::AllSteps); return true;
    case StNew:
    {
      const bool note = ghost() < 0 && (stepFilter == Groove::OnlyNotes || (stepFilter == Groove::AllSteps && (!any || v.note)));
      const int t = note ? -1 : stepFilter >= 0 ? stepFilter : any && !v.note ? v.id : laneTarget(g, curLane);
      if (!note && isShared(t) && autoHome(g, t) != s.lane) { say("THAT IS ON %s: SEE AUTO", rowName(autoHome(g, t)).c_str()); return true; }
      const int row = g->stepNew(stepFilter, t, s.padSelected, note ? (s.full ? 1.0f : 0.8f) : laneBase(g, t));
      if (row < 0) { say("NO ROOM HERE"); return true; }
      stepPick = stepAnchor = row, stepSee = true, stepFollow = false;
      if (focus < FStepTime || focus > FStepChance) focus = FStepTime;
      stepHear(g);
      return true;
    }
    case StDelete:
      if (const int n = g->stepDelete(stepFilter, stepPick)) say("%d DELETED (UNDO BRINGS THEM BACK)", n), stepSee = true, stepFollow = false;
      return true;
    case StCopy: if (any) say("%d COPIED", g->stepCopy(stepFilter, stepPick)); return true;
    case StPaste:
    {
      const int n = g->stepPaste();
      if (!n) { say("NOTHING TO PASTE HERE"); return true; }
      if (!s.playing) autoGather(g);                 // mixer ed effetti vanno comunque nella loro traccia
      static StepView all[4096];
      const int m = g->steps(stepFilter, 0, all, 4096, o);
      for (int i = 0; i < m; i++) if (all[i].selected) { stepPick = stepAnchor = i; break; }
      stepSee = true, stepFollow = false;
      say("%d PASTED", n);
      return true;
    }
    case StAll: g->stepSelect(stepFilter, 0, 0, o.selected ? 0 : 3); return true;
    case StFollow: stepFollow = !stepFollow; return true;
    case StCurve:
      if (ghost() >= 0 || (any && !v.note))
      {
        const int t = any ? v.id : -1, lane = s.lane, tick = v.tick;
        current = last = Auto, focus = FLaneWhat;    // senza lasciare la traccia mostrata
        if (t >= 0) autoFind(g, t, lane), g->state(s);
        for (int b = 0; any && b < s.bars; b++) if (g->barStart(b) <= tick) viewBar = b / span() * span();
        follow = !any;
      }
      else
      {
        const int b0 = any ? v.bar - 1 : s.bar;
        if (any && v.note && isKeys())
          lookAt(v.id - rows() / 2), keyOf = s.sequence * 1000 + s.track, padBase = s.firstKey + 16 * s.bank, padSeen = s.padSelected;
        setPage(Grid);
        viewBar = b0 / span() * span(), follow = false;
      }
      return true;
    }
    return false;
  }
  // Un dito sull'elenco: a = riga, b = colonna (-1 = casella)
  void SeqScreen::stepTouch(Groove *g, int row, int col)
  {
    if (col < 0)
    {
      g->stepSelect(stepFilter, row, row, 1);
      stepPick = stepAnchor = row, stepFollow = false;
      return;
    }
    StepInfo o;
    StepView v;
    const bool again = row == stepPick && !shift, chosen = g->steps(stepFilter, row, &v, 1, o) && v.selected;
    if (shift) stepGo(g, row, true);
    else if (chosen) stepPick = row, stepFollow = false;           // dentro la scelta: si cambia colonna, la scelta resta
    else stepGo(g, row, false);
    focus = again && focus == FStepTime + col ? (int)FStepRow : FStepTime + col;
    stepHear(g);
  }
  void SeqScreen::stepScroll(Finger &f, int y)
  {
    StepInfo o;
    StepView v;
    Groove *g = od::GrooveTask::current();
    g->steps(stepFilter, 0, &v, 0, o);
    const int most = std::max(0, o.total - StepRows);
    if (f.kind == StepBar) stepFirst = (int)((int64_t)most * std::min(std::max(y - StepY - 20, 0), StepRows * StepH - 40) / (StepRows * StepH - 40));
    else
    {
      if (f.lastTick < 0 && abs(y - f.y0) < 24) return;
      if (f.lastTick < 0) f.lastTick = stepFirst;
      stepFirst = f.lastTick + (f.y0 - y) / StepH;
    }
    stepFirst = std::min(std::max(stepFirst, 0), most);
    stepFollow = stepSee = false;
  }

  void SeqScreen::drawList(Groove *g)
  {
    char a[96];
    const int y0 = 60;
    stepShow(g, 0);                                  // se la corsia mostrata non c'e' piu' si torna a tutto
    static StepView v[StepRows];
    StepInfo o;
    g->steps(stepFilter, 0, v, 0, o);
    stepPick = std::min(stepPick, std::max(0, o.total - 1));
    if (stepFollow && s.playing && o.now >= 0) stepPick = stepAnchor = o.now, stepSee = true;
    if (stepSee)
    {
      if (stepPick < stepFirst) stepFirst = stepPick;
      if (stepPick >= stepFirst + StepRows) stepFirst = stepPick - StepRows + 1;
      stepSee = false;
    }
    stepFirst = std::min(std::max(stepFirst, 0), std::max(0, o.total - StepRows));
    const int n = g->steps(stepFilter, stepFirst, v, StepRows, o);

    trackBox(y0);
    struct { int f; const char *name; std::string t; int x, ww; } fs[] = {{FStepShow, "SHOW", stepShown(), 354, 420}, {FTc, s.tcOff ? "T.C. OFF" : "T.C.", steps[s.stepIndex], 782, 110}};
    for (auto &q : fs)
    {
      const bool on = focus == q.f;
      fill(q.x, y0, q.ww, 48, on ? Panel2 : Panel);
      if (on) frame(q.x, y0, q.ww, 48, Amber);
      label(q.x + 8, y0 + 5, 12, on ? Amber : Dim, q.name);
      label(q.x + 8, y0 + 19, 20, Text, q.t.c_str(), 0, q.ww - (q.f == FStepShow ? 130 : 14));
      hot(q.x, y0, q.ww, 48, Field, q.f);
    }
    for (int i = 0; i < 2; i++)
    {
      fill(662 + i * 56, y0 + 5, 52, 38, Panel2);
      label(688 + i * 56, y0 + 10, 24, Text, i ? ">" : "<", 1);
      hot(660 + i * 56, y0, 56, 48, Action, i ? StNext : StPrev);
    }
    fill(900, y0, 364, 48, Panel);
    label(910, y0 + 5, 12, Dim, "EVENTS");
    snprintf(a, sizeof a, "%d / %d", o.total ? stepPick + 1 : 0, o.total);
    label(910, y0 + 19, 20, Text, a);
    label(1086, y0 + 5, 12, Dim, "SELECTED");
    snprintf(a, sizeof a, "%d", o.selected);
    label(1086, y0 + 19, 20, o.selected ? Amber : Line, a);

    for (int c = 0; c < 5; c++)
    {
      const bool on = focus == FStepTime + c;
      fill(stepCols[c].x, 116, stepCols[c].w, 32, on ? Amber : Panel);
      snprintf(a, sizeof a, "Q%d  %s", c + 1, stepCols[c].n);
      label(stepCols[c].x + 10, 124, 14, on ? Ink : Dim, c < 4 ? a : stepCols[c].n);
      hot(stepCols[c].x, 114, stepCols[c].w, 36, StepHead, c);
    }
    fill(16, 116, 42, 32, focus == FStepRow ? Amber : Panel);
    label(37, 124, 14, focus == FStepRow ? Ink : Dim, "ROW", 1);
    hot(16, 114, 46, 36, StepHead, -1);

    int bar = -1;
    for (int i = 0; i < n; i++)
    {
      const StepView &e = v[i];
      const int k = stepFirst + i, y = StepY + i * StepH;
      const bool on = k == stepPick, now = k == o.now && s.playing;
      const uint32_t base = on ? Panel2 : e.selected ? mix(Amber, Panel, 60) : e.bar & 1 ? RowA : RowB, kind = e.note ? (ghost() >= 0 ? Teal : programColor(s.program)) : Violet;
      fill(16, y, StepW, StepH - 2, base);
      if (bar >= 0 && bar != e.bar) fill(16, y - 2, StepW, 2, BarLine);
      bar = e.bar;
      // Casella per sceglierne piu' di una
      frame(26, y + 9, 22, 22, e.selected ? Amber : Line);
      if (e.selected) fill(30, y + 13, 14, 14, Amber);
      if (now) fill(16, y, 5, StepH - 2, Amber);
      hot(16, y, 48, StepH, StepRow, k, -1);
      std::string t[5];
      snprintf(a, sizeof a, "%03d . %02d . %03d", e.bar, e.beat, e.sub);
      t[0] = a;
      t[1] = e.note ? stepName(e.id) : laneName(e.id);
      if (e.note) snprintf(a, sizeof a, "%d", (int)lrintf(e.value * 127)); else snprintf(a, sizeof a, "%s", laneText(e.id, e.value).c_str());
      t[2] = a;
      if (e.note) t[3] = std::to_string(e.dur), t[4] = chanceName(e.chance);
      for (int c = 0; c < 5; c++)
      {
        const int x = stepCols[c].x, ww = stepCols[c].w;
        if (on && focus == FStepTime + c) frame(x, y + 1, ww, StepH - 4, Amber);
        if (c == 1) fill(x + 8, y + 10, 6, 19, kind);
        const bool dim = c == 4 && e.chance == 100;
        label(x + (c == 1 ? 24 : 10), y + 10, 18, dim ? Dim : c == 4 ? Blue : Text, t[c].c_str(), 0, c == 2 ? 118 : ww - (c == 1 ? 30 : 14));
        if (c == 2)
        {
          const bool mid = !e.note && laneCentred(e.id);
          const int w = ww - 142, z = mid ? w / 2 : 0, p = (int)(e.value * w);
          fill(x + 132, y + 16, w, 8, Well);
          fill(x + 132 + std::min(z, p), y + 16, std::max(abs(p - z), 2), 8, kind);
        }
        hot(x - 4, y, ww + 8, StepH, StepRow, k, c);
      }
      if (on && focus == FStepRow) frame(16, y, StepW, StepH - 2, Amber);
    }
    if (!o.total)
    {
      label(616, 380, 22, Dim, "NO EVENTS HERE", 1);
      label(616, 416, 16, Dim, "NEW adds one where the sequencer is.", 1);
    }
    const int all = StepRows * StepH - 2;
    fill(1224, StepY, 40, all, Well);
    if (o.total > StepRows)
    {
      const int h = std::max(40, all * StepRows / o.total);
      fill(1226, StepY + (int)((int64_t)(all - h) * stepFirst / (o.total - StepRows)), 36, h, Panel2);
      if (o.now >= 0) fill(1224, StepY + (int)((int64_t)(all - 3) * o.now / std::max(1, o.total - 1)), 40, 3, Amber);
      hot(1220, StepY, 60, all, StepBar);
    }
    const bool curve = ghost() >= 0 || (stepPick >= stepFirst && stepPick < stepFirst + n && !v[stepPick - stepFirst].note);
    const char *names[] = {"NEW", "DELETE", "COPY", "PASTE", o.selected ? "DESELECT" : "SEL. ALL", "FOLLOW", curve ? "CURVE" : "GRID", "MAIN"};
    const bool lit[] = {false, false, false, false, false, stepFollow, false, false};
    static const int codes[] = {StNew, StDelete, StCopy, StPaste, StAll, StFollow, StCurve, MMain};
    keys(names, lit, codes, 8);
  }
