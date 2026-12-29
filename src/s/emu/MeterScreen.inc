// Pagina ANALYZE: quanto e' forte, quanto e' larga e dove sta l'energia. Incluso da SeqScreen.cpp
  static const struct { int lufs; const char *name; } targets[] = {{-14, "STREAMING"}, {-16, "PODCAST"}, {-23, "TV (EBU R128)"}, {-11, "LOUD"}, {-8, "CLUB"}};
  static std::string lufsText(float v) { char a[16]; if (v < -100) return "-"; snprintf(a, sizeof a, "%.1f", v); return a; }

  void SeqScreen::lookOpen(int point)
  {
    meter::Analyzer *m = od::MixerTask::analyzer();
    m->start(globalConfig.sampleRate);
    m->point = point;
    setPage(Look);
  }
  bool SeqScreen::lookAction(int k)
  {
    meter::Analyzer *m = od::MixerTask::analyzer();
    switch (k)
    {
    case LkOpen: lookOpen(mixSel); return true;
    case LkFx: mixSel = m->point, fxStrip = mixSel, fxSlot = 0, setPage(Fx); return true;
    case LkReset: m->reset(); return true;
    case LkOnPlay: m->onPlay = !m->onPlay; return true;
    case LkTilt: lookTilt = !lookTilt; return true;
    case LkHold: lookHold = !lookHold; return true;
    case LkMaster: m->point = mix::Master; return true;
    }
    return false;
  }
  bool SeqScreen::lookChange(int f, int d)
  {
    meter::Analyzer *m = od::MixerTask::analyzer();
    if (f == FLookPoint) m->point = mixSel = std::min(std::max(m->point + d, 0), mix::Strips - 1);
    else if (f == FLookTarget) lookTarget = std::min(std::max(lookTarget + (d > 0 ? 1 : -1), 0), (int)(sizeof targets / sizeof *targets) - 1);
    else return false;
    return true;
  }
  void SeqScreen::drawLook()
  {
    meter::Analyzer *m = od::MixerTask::analyzer();
    typedef meter::Reading R;
    static R r;
    m->read(r);
    char a[96];
    const int goal = targets[lookTarget].lufs;
    field(16, 62, 324, FLookPoint, "LISTENING TO  (AFTER THE FADER)", fxPoint(m->point).c_str(), 22);
    snprintf(a, sizeof a, "%d LUFS   %s", goal, targets[lookTarget].name);
    field(348, 62, 324, FLookTarget, "TARGET", a, 22);
    snprintf(a, sizeof a, "%s", clockText(r.seconds).c_str());
    label(1264, 70, 14, Dim, "MEASURED FOR", 2);
    label(1264, 90, 24, Text, a, 2);

    // ---- volume
    const int LX = 16, LW = 324, Y = 134;
    fill(LX, Y, LW, 156, Panel);
    label(LX + 14, Y + 10, 14, Dim, "INTEGRATED  LUFS");
    const float off = r.i - goal;
    label(LX + 14, Y + 34, 76, r.i < -100 ? Dim : off > 1 ? Red : off > -1 ? Green : Text, lufsText(r.i).c_str());
    if (r.i > -100) snprintf(a, sizeof a, fabsf(off) < .05f ? "ON TARGET" : "%.1f LU %s THE TARGET", fabsf(off), off > 0 ? "OVER" : "UNDER");
    else snprintf(a, sizeof a, "PLAY SOMETHING");
    label(LX + 14, Y + 128, 15, Dim, a);
    const struct { const char *name; std::string v; uint32_t c; } cells[] = {
        {"MOMENTARY  MAX", lufsText(r.maxM), Text}, {"SHORT  MAX", lufsText(r.maxS), Text},
        {"TRUE PEAK  dBTP", lufsText(r.tp), r.tp > 0 ? Red : r.tp > -1 ? Amber : Text}, {"RANGE  LU", r.maxS < -100 ? "-" : lufsText(r.range), Text},
        {"PEAK TO LOUDNESS", r.i < -100 ? "-" : lufsText(r.tp - r.i), Text}, {"SAMPLE PEAK  dB", lufsText(r.sp), Text}};
    for (int i = 0; i < 6; i++)
    {
      const int x = LX + i % 2 * 164, y = Y + 164 + i / 2 * 66;
      fill(x, y, 160, 60, Panel);
      label(x + 10, y + 7, 12, Dim, cells[i].name);
      label(x + 10, y + 27, 26, cells[i].c, cells[i].v.c_str());
    }
    // Adesso: momentaneo e breve, da -40 a 0
    const char *bars[] = {"MOMENTARY", "SHORT, 3 SEC"};
    for (int i = 0; i < 2; i++)
    {
      const float v = i ? r.s : r.m;
      const int y = Y + 366 + i * 56, w = (int)(LW * std::min(std::max((v + 40) / 40, 0.0f), 1.0f));
      label(LX, y, 13, Dim, bars[i]);
      label(LX + LW, y - 2, 16, Text, lufsText(v).c_str(), 2);
      fill(LX, y + 20, LW, 24, Well);
      fill(LX, y + 20, w, 24, v > goal + 1 ? Red : v > goal - 1 ? Green : Teal);
      fill(LX + LW * (goal + 40) / 40, y + 16, 3, 32, Amber);
    }

    // ---- spettro
    const int SX = 356, SW = 908, SH = 300;
    fill(SX, Y, SW, SH, Well);
    static const int hz[] = {30, 50, 100, 200, 500, 1000, 2000, 5000, 10000};
    auto X = [&](double f) { return SX + (int)(SW * log(f / 20) / log(1000.0)); };
    for (int h : hz)
    {
      fill(X(h), Y, 1, SH, h == 100 || h == 1000 || h == 10000 ? Beat : Fine);
      snprintf(a, sizeof a, h < 1000 ? "%d" : "%dk", h < 1000 ? h : h / 1000);
      label(X(h) + 4, Y + SH - 16, 11, Dim, a);
    }
    const float top = lookTilt ? 0 : 6, span = 84;
    auto V = [&](float d, int i) {
      if (lookTilt) d += 4.5f * (float)(log2(20 * pow(1000, (i + .5) / R::Cols) / 1000));        // la musica scende da sola: cosi' un mix pari resta piatto
      return (int)(SH * std::min(std::max((d - top + span) / span, 0.0f), 1.0f));
    };
    for (int d = 12; d < span; d += 12)
    {
      const int y = Y + (int)(SH * d / span);
      fill(SX, y, SW, 1, Fine);
      snprintf(a, sizeof a, "%d", (int)top - d);
      label(SX + SW - 4, y - 14, 11, Dim, a, 2);
    }
    for (int i = 0; i < R::Cols; i++)
    {
      const int h = V(r.spec[i], i), p = V(r.hold[i], i);
      if (h > 0) fill(SX + i * 4, Y + SH - h, 3, h, Teal);
      if (lookHold && p > 0) fill(SX + i * 4, Y + SH - p, 4, 2, Amber);
    }
    label(SX + 6, Y + 6, 12, Dim, lookTilt ? "SPECTRUM  +4.5 dB / OCT" : "SPECTRUM  dB");

    // ---- stereo
    const int VY = Y + SH + 10, VS = 238;
    fill(SX, VY, VS, VS, Well);
    fill(SX + VS / 2, VY, 1, VS, Fine), fill(SX, VY + VS / 2, VS, 1, Fine);
    for (int i = 0; i < VS; i += 8) fill(SX + i, VY + i, 1, 1, Line), fill(SX + VS - 1 - i, VY + i, 1, 1, Line);
    if (r.seconds > 0)
      for (int i = R::Dots - 1; i >= 0; i--)
        fill(SX + 2 + (int)((r.x[i] + 1) * (VS - 7) / 2), VY + 2 + (int)((1 - r.y[i]) * (VS - 7) / 2), 3, 3, i < 128 ? Text : i < 320 ? Dim : Line);
    label(SX + 5, VY + 4, 11, Dim, "L"), label(SX + VS - 5, VY + 4, 11, Dim, "R", 2);
    const int CX = SX + VS + 14, CW = 204;
    label(CX, VY, 13, Dim, "PHASE CORRELATION");
    snprintf(a, sizeof a, "%+.2f", r.corr);
    label(CX, VY + 20, 34, r.corr < -.05f ? Red : Text, a);
    fill(CX, VY + 66, CW, 18, Well);
    fill(CX + CW / 2, VY + 66, 1, 18, Line);
    {
      const int c = CX + CW / 2, x = c + (int)(r.corr * (CW / 2 - 2));
      fill(std::min(c, x), VY + 66, std::max(abs(x - c), 2), 18, r.corr < 0 ? Red : Green);
    }
    label(CX, VY + 88, 11, Dim, "-1"), label(CX + CW / 2, VY + 88, 11, Dim, "0", 1), label(CX + CW, VY + 88, 11, Dim, "+1", 2);
    label(CX, VY + 106, 12, Dim, r.seconds <= 0 ? "" : fabsf(r.balance) >= 23.9f ? "ONE SIDE ONLY" : r.corr < -.05f ? "WATCH OUT: IN MONO IT GETS LOST" : r.corr > .97f ? "ALMOST MONO" : r.corr > .4f ? "SAFE IN MONO" : "VERY WIDE", 0, CW);
    label(CX, VY + 142, 13, Dim, "BALANCE");
    snprintf(a, sizeof a, fabsf(r.balance) < .1f ? "CENTER" : r.balance >= 23.9f || r.balance <= -23.9f ? "%s ONLY" : "%s  +%.1f dB", r.balance > 0 ? "R" : "L", fabsf(r.balance));
    label(CX, VY + 160, 22, Text, a);
    fill(CX, VY + 196, CW, 14, Well);
    fill(CX + CW / 2, VY + 196, 1, 14, Line);
    fill(CX + CW / 2 + (int)(std::min(std::max(r.balance / 12, -1.0f), 1.0f) * (CW / 2 - 4)) - 3, VY + 193, 7, 20, Teal);

    // ---- nel tempo
    const int HX = CX + CW + 14, HW = SX + SW - HX;
    fill(HX, VY, HW, VS, Well);
    auto H = [&](float v) { return (int)((VS - 4) * std::min(std::max((v + 40) / 40, 0.0f), 1.0f)); };
    for (int d = -30; d < 0; d += 10) { const int y = VY + VS - H(d); fill(HX, y, HW, 1, Fine); snprintf(a, sizeof a, "%d", d); label(HX + 4, y - 14, 11, Dim, a); }
    // I punti si allargano su tutto il riquadro; quando sono di piu' si prende il piu' forte
    const int cols = HW / 3, shown = std::max(r.past, 40);
    for (int c = 0; c < cols; c++)
    {
      const int i0 = c * shown / cols, i1 = std::max((c + 1) * shown / cols, i0 + 1);
      float v = -200;
      for (int i = i0; i < i1 && i < r.past; i++) v = std::max(v, r.line[i]);
      if (i0 >= r.past) break;
      const int h = H(v);
      if (h > 0) fill(HX + c * 3, VY + VS - h, 3, h, v > goal + 1 ? Red : v > goal - 1 ? Green : Teal);
    }
    fill(HX, VY + VS - H(goal), HW, 2, Amber);
    snprintf(a, sizeof a, "LOUDNESS OVER TIME   %s", clockText(shown * r.every).c_str());
    label(HX + 6, VY + 6, 12, Dim, a);

    static const char *names[] = {"RESET", "AUTO RESET", "PEAK HOLD", "TILT", "MASTER", "EFFECTS", "MIXER", "MAIN"};
    const bool lit[8] = {false, m->onPlay, lookHold, lookTilt, m->point == mix::Master};
    static const int codes[] = {LkReset, LkOnPlay, LkHold, LkTilt, LkMaster, LkFx, FxMixer, MMain};
    keys(names, lit, codes, 8);
  }
