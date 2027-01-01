// TEMPO LOCK: il loop e' lungo tanti quarti, quindi ha un suo BPM; cambiando il tempo cambia la velocita', e con lei l'altezza.
// Da TRIM per un sample, dalla pagina AUDIO per un pezzo di registrazione. Incluso da SeqScreen.cpp
  static const float tempoUsual[] = {1, 2, 4, 8, 16, 32, 64};
  bool SeqScreen::tempoWhat(Groove *g, std::string &name, double &sec, float &locked)
  {
    if (page() == Trim && !chopping)
    {
      int a = 0, b = 0;
      const smp::Sample *q = kit ? kit->sample(trimId) : 0;
      if (!q || !q->data || !trimRegion(a, b)) return false;
      name = q->name, sec = (b - a) / (double)q->data->rate, locked = q->beat;
      return sec > 0;
    }
    if (!isAudio(s.program) || (page() != Grid && page() != Prog) || !reel) return false;
    static ClipView v[1024];
    const int n = g->clips(v, 1024);
    if (clipPick < 0 && n == 1) clipPick = 0;
    if (clipPick < 0 || clipPick >= n) return false;
    smp::Reel::Take t;
    name = reel->take(v[clipPick].clip.take, t) ? t.path.substr(t.path.rfind('/') + 1) : reel->label(s.program - FirstAudio);
    sec = v[clipPick].clip.length() / (double)globalConfig.sampleRate, locked = v[clipPick].clip.beat;
    return sec > 0;
  }
  bool SeqScreen::tempoAction(Groove *g, int k)
  {
    if (k < TlOpen || k >= TlEnd) return false;
    std::string name;
    double sec = 0;
    float locked = 0;
    const bool trim = page() == Trim;
    if (!tempoWhat(g, name, sec, locked)) { tempoAsk = false; say(trim ? "CHOOSE A SAMPLE FIRST" : "TOUCH A SECTION FIRST"); return true; }
    const double own = 60 / sec;                     // BPM se fosse lungo un quarto
    auto put = [&](float beat) {
      if (trim)
      {
        int a = 0, b = 0;
        trimRegion(a, b);
        kit->lockTempo(trimId, beat > 0 ? tempoBeats : 0, a, b);
      }
      else { const int at = g->clipLock(clipPick, beat); if (at >= 0) clipPick = at; }
      tempoAsk = false, focus = trim ? (int)FStart : (int)FNone;
    };
    switch (k)
    {
    case TlOpen:
      tempoAsk = true, focus = FTempoBeats;
      if (locked > 0) tempoBeats = (float)(locked / own);
      else if (!trim) tempoBeats = (float)(s.bpm / own);                            // una registrazione e' gia' a tempo: resta com'e'
      else                                           // di partenza, quello che porta piu' vicino al tempo di adesso
      {
        tempoBeats = 1;
        for (float u : tempoUsual) if (fabs(log2(own * u / s.bpm)) < fabs(log2(own * tempoBeats / s.bpm))) tempoBeats = u;
      }
      if (fabsf(tempoBeats - roundf(tempoBeats)) < 0.002f) tempoBeats = std::max(roundf(tempoBeats), 1.0f);
      break;
    case TlCancel: tempoAsk = false; focus = trim ? (int)FStart : (int)FNone; break;
    case TlOff: put(0); say("TEMPO LOCK OFF"); break;
    case TlNow: tempoBeats = (float)(s.bpm / own); break;
    case TlLess: tempoChange(FTempoBeats, -1); break;
    case TlMore: tempoChange(FTempoBeats, 1); break;
    case TlHalf: tempoBeats = std::max(tempoBeats / 2, 0.25f); break;
    case TlTwice: tempoBeats = std::min(tempoBeats * 2, 4096.0f); break;
    case TlLock:
      if (own * tempoBeats < 5 || own * tempoBeats > 2000) { say("%.0f BPM CANNOT BE RIGHT", own * tempoBeats); break; }
      put((float)(own * tempoBeats));
      say("LOCKED AT %.1f BPM", own * tempoBeats);
      break;
    default: if (k >= TlPick) tempoBeats = tempoUsual[std::min(k - TlPick, 6)];
    }
    return true;
  }
  bool SeqScreen::tempoChange(int f, int d)
  {
    if (f != FTempoBeats) return false;
    tempoBeats = std::min(std::max((d > 0 ? floorf(tempoBeats) : ceilf(tempoBeats)) + d, 1.0f), 4096.0f);
    return true;
  }
  void SeqScreen::drawTempo(Groove *g)
  {
    std::string name;
    double sec = 0;
    float locked = 0;
    if (!tempoWhat(g, name, sec, locked)) { tempoAsk = false; return; }
    const bool trim = page() == Trim;
    hits.clear();
    char t[200];
    const int X = 160, W = 960;
    fill(X, 90, W, 600, Panel), frame(X, 90, W, 600, Amber);
    const double own = 60 / sec, bpm = own * tempoBeats;
    label(640, 110, 28, Text, trim ? "HOW MANY BEATS IS THIS LOOP?" : "HOW MANY BEATS IS THIS SECTION?", 1);
    snprintf(t, sizeof t, "%.100s   %s: %s", name.c_str(), trim ? "FROM START TO END" : "LENGTH", timeText(sec).c_str());
    label(640, 150, 17, Dim, t, 1, W - 60);
    for (int i = 0; i < 7; i++)
    {
      const int x = X + 30 + i * 130;
      const bool on = tempoBeats == tempoUsual[i];
      fill(x, 186, 120, 84, on ? Amber : Panel2);
      snprintf(t, sizeof t, "%g", tempoUsual[i]);
      label(x + 60, 194, 30, on ? Ink : Text, t, 1);
      snprintf(t, sizeof t, own * tempoUsual[i] < 1000 ? "%.1f BPM" : "-", own * tempoUsual[i]);
      label(x + 60, 238, 16, on ? Ink : Dim, t, 1);
      hot(x - 4, 182, 128, 92, Action, TlPick + i);
    }
    const struct { const char *n; int k, x, w; } step[] = {{"/ 2", TlHalf, 190, 110}, {"-", TlLess, 310, 110}, {"+", TlMore, 860, 110}, {"x 2", TlTwice, 980, 110}};
    for (auto &z : step) button(z.x, 290, z.w, 72, z.n, z.k, Panel2);
    fill(430, 290, 420, 72, Well);
    const double bar = s.sig.num * 4.0 / s.sig.den, bars = tempoBeats / bar;
    const bool whole = fabsf(tempoBeats * 4 - roundf(tempoBeats * 4)) < 1e-4f;
    snprintf(t, sizeof t, tempoBeats == 1 ? "1 BEAT" : whole ? "%g BEATS" : "%.2f BEATS", tempoBeats);
    label(640, 298, 30, Amber, t, 1);
    if (bars >= 1 && fabs(bars - lrint(bars)) < 1e-3) snprintf(t, sizeof t, bars < 1.5 ? "%.0f BAR OF %d/%d" : "%.0f BARS OF %d/%d", bars, s.sig.num, s.sig.den);
    else snprintf(t, sizeof t, "%s", fabs(bpm - s.bpm) < 0.01 ? "AS IT PLAYS NOW" : "");
    label(640, 336, 15, Dim, t, 1);
    hot(430, 290, 420, 72, Field, FTempoBeats);
    snprintf(t, sizeof t, trim ? "THE LOOP IS AT %.2f BPM" : "THE SECTION IS AT %.2f BPM", bpm);
    label(640, 388, 30, Text, t, 1);
    const double semis = 12 * log2(s.bpm / bpm);
    snprintf(t, sizeof t, "AT %.1f BPM, THE TEMPO NOW, IT PLAYS %+.1f SEMITONES", s.bpm, fabs(semis) < 0.05 ? 0.0 : semis);
    label(640, 430, 19, fabs(semis) > 12 ? Red : Amber, t, 1);
    label(640, 476, 16, Dim, "Speed and pitch move together, as on the old samplers: nothing is stretched. When the tempo changes, the loop follows at once.", 1);
    label(640, 500, 16, Dim, trim ? "It belongs to the sample: every pad and every slice that uses it follows. TUNE moves it away from the tempo."
                                  : "AS IT IS NOW: it sounds as it does at this tempo, and follows from here on. Right for what you recorded with the sequence.", 1);
    if (locked > 0)
    {
      snprintf(t, sizeof t, "Now it is locked at %.2f BPM.", locked);
      label(640, 536, 16, Text, t, 1);
    }
    button(190, 580, 200, 80, "CANCEL", TlCancel, Panel2);
    if (locked > 0) button(402, 580, 200, 80, "TURN OFF", TlOff, Danger);
    button(614, 580, 230, 80, "AS IT IS NOW", TlNow, Panel2);
    button(856, 580, 234, 80, "LOCK", TlLock, Green);
  }
