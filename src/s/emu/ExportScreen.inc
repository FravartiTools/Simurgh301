// Due riquadri sopra la pagina: scegliere la sequenza dove scrivere, ed esportare in .wav. Incluso da SeqScreen.cpp
  static const int tails[] = {0, 1, 2, 4, 8, 15, -1}, NTails = 7, QuietMax = 30;       // secondi; -1 = finche' suona
  static std::string dbText(float v) { char a[16]; if (v < 1e-5f) return "-INF"; snprintf(a, sizeof a, "%.1f dB", 20 * log10f(v)); return a; }

  // ---- destinazione di TO SEQUENCE e FREEZE
  void SeqScreen::pickOpen(Groove *g, int what)
  {
    if (what == PickSong)
    {
      const seq::Song q = g->song(s.song);
      int bars = 0;
      for (const SongStep &p : q.steps) bars += g->lengthOf(p.seq, 0) * p.reps;
      if (!bars) { say("THE SONG IS EMPTY"); return; }
      if (bars > MaxBars) { say("LONGER THAN %d BARS", MaxBars); return; }
    }
    else
    {
      SeqView v;
      g->seqView(s.sequence, v);
      if (!v.used) { say("NOTHING TO FREEZE"); return; }
    }
    const int free = g->freePlace();
    pickTo = free < 0 ? (s.sequence + 1) % Sequences : free;
    g->setBank(pickTo / 16);
    g->state(s);
    songPads = 0;
    picking = what;
  }
  void SeqScreen::pickDone(Groove *g)
  {
    bool mixed = false;
    const int what = picking, to = what == PickSong ? g->songToSequence(&mixed, pickTo) : g->freeze(pickTo);
    if (to == -4) { say("IT IS PLAYING: STOP FIRST"); return; }
    picking = 0;
    if (to < 0) { say("NOT DONE"); return; }
    if (what == PickFreeze) { say("FROZEN IN SEQUENCE %02d", to + 1); return; }
    songMade = to, songMixed = mixed, songMadeAt = SDL_GetTicks();
    say("WRITTEN IN SEQUENCE %02d", to + 1);
  }
  void SeqScreen::drawPick(Groove *g)
  {
    hits.clear();
    for (int p = songPads.exchange(0); p; p = 0) pickTo = p - 1;
    char a[120];
    const int X = 160, Y = 66, W = 960, H = 716;
    fill(X, Y, W, H, Bg);
    frame(X, Y, W, H, Amber);
    label(X + 20, Y + 14, 24, Text, picking == PickSong ? "WRITE THE SONG INTO A SEQUENCE" : "FREEZE THE LAST PASS INTO A SEQUENCE");
    label(X + 20, Y + 48, 15, Dim, "Touch the destination, hit a pad, or turn the jog wheel. BANK shows the others.");
    for (int i = 0; i < 16; i++)
    {
      const int k = s.bank * 16 + i, x = X + 20 + i % 4 * 214, y = Y + 80 + (3 - i / 4) * 118;
      SeqView v;
      g->seqView(k, v);
      const bool on = k == pickTo, now = s.playing && k == s.sequence;
      const uint32_t t = on ? Ink : v.used ? Text : Dim;
      fill(x, y, 206, 110, on ? Amber : v.used ? Panel2 : Panel);
      snprintf(a, sizeof a, "%02d", k + 1);
      label(x + 12, y + 10, 24, t, a);
      label(x + 194, y + 14, 14, on ? Ink : now ? Red : Dim, now ? "PLAYING" : v.used ? "IN USE" : "EMPTY", 2);
      label(x + 12, y + 46, 20, t, v.name, 0, 184);
      snprintf(a, sizeof a, v.bars == 1 ? "%d BAR" : "%d BARS", v.bars);
      label(x + 12, y + 80, 14, on ? Ink : Dim, a);
      hot(x, y, 214, 118, PickTile, k);
    }
    for (int i = 0; i < 4; i++)
    {
      const char t[2] = {(char)('A' + 3 - i), 0};
      fill(X + 878, Y + 80 + i * 118, 62, 110, s.bank == 3 - i ? Amber : Panel2);
      label(X + 909, Y + 80 + i * 118 + 40, 24, s.bank == 3 - i ? Ink : Text, t, 1);
      hot(X + 874, Y + 80 + i * 118, 70, 118, Bank, 3 - i);
    }
    SeqView v;
    g->seqView(pickTo, v);
    const bool inSong = [&] { for (const SongStep &p : g->song(s.song).steps) if (p.seq == pickTo) return true; return false; }();
    snprintf(a, sizeof a, !v.used ? "Sequence %02d is empty." : inSong ? "Sequence %02d is in use, and the song plays it too: it will be replaced. UNDO brings it back." : "Sequence %02d is in use: it will be replaced. UNDO brings it back.", pickTo + 1);
    label(X + 20, Y + 562, 17, v.used ? Red : Text, a);
    fill(X + 20, Y + 604, 456, 90, Panel2);
    label(X + 248, Y + 636, 24, Text, "CANCEL", 1);
    hot(X + 20, Y + 604, 456, 90, Key, PkCancel);
    snprintf(a, sizeof a, v.used ? "REPLACE SEQUENCE %02d" : "WRITE IN SEQUENCE %02d", pickTo + 1);
    fill(X + 484, Y + 604, 456, 90, v.used ? Red : Green);
    label(X + 712, Y + 636, 24, v.used ? OnRed : Ink, a, 1);
    hot(X + 484, Y + 604, 456, 90, Key, PkTake);
  }

  // ---- esportazione
  double SeqScreen::exportSeconds(Groove *g) const
  {
    double sec = 0, t;
    if (!exportSong) { g->lengthOf(exportSeq, &t); return t * exportReps; }
    for (const SongStep &p : g->song(s.song).steps) g->lengthOf(p.seq, &t), sec += t * p.reps;
    return sec;
  }
  void SeqScreen::exportOpen(Groove *g, bool song)
  {
    exportSong = song, exportSeq = s.sequence;
    if (exportSeconds(g) <= 0) { say("THE SONG IS EMPTY"); return; }
    std::string n = song ? g->song(s.song).name : s.seqName;
    if (n.empty()) n = "Song " + std::to_string(s.song + 1);
    const std::string p = Projects::shortName(projects.current());
    exportName = Projects::clean(p.empty() ? n : p + " - " + n);
    mkdir(exportDir.c_str(), 0755);
    struct statvfs d;
    exportFree = statvfs(exportDir.c_str(), &d) ? -1 : (double)d.f_bavail * d.f_frsize;
    focus = song ? FExportTail : FExportReps;
    exporting = ExSetup;
  }
  void SeqScreen::exportStart(Groove *g)
  {
    smp::Bounce *w = od::MixerTask::bounce();
    if (!w) return;
    if (s.playing || s.waiting || s.counting) { say("STOP FIRST"); return; }
    // Un nome gia' preso non si sovrascrive mai
    const std::string base = exportName.empty() ? std::string("Export") : exportName;
    exportFile = base + ".wav";
    for (int i = 2; !access((exportDir + "/" + exportFile).c_str(), F_OK) && i < 1000; i++) exportFile = base + " " + std::to_string(i) + ".wav";
    exportTotal = exportSeconds(g);
    const int t = tails[exportTail], rate = globalConfig.sampleRate;
    w->close();
    if (!w->open(exportDir + "/" + exportFile, rate, (t < 0 ? QuietMax : t) * rate, t < 0, od::MixerTask::current()->rack[mix::Master].latency())) { exporting = ExDone; return; }
    if (!g->bounce(exportSong, exportReps)) { w->cancel(); say("STOP FIRST"); return; }
    printf("live: export: %s, %.1f s\n", exportFile.c_str(), exportTotal), fflush(stdout);
    exportPeak[0] = exportPeak[1] = 0;
    exporting = ExRun;
  }
  void SeqScreen::exportDrop()
  {
    if (exporting != ExRun) return;
    if (Groove *g = od::GrooveTask::current()) if (g->active()) g->stop();
    if (smp::Bounce *w = od::MixerTask::bounce()) w->cancel();
    exporting = 0;
  }
  bool SeqScreen::overAction(Groove *g, int k)
  {
    smp::Bounce *w = od::MixerTask::bounce();
    switch (k)
    {
    case PkTake: pickDone(g); return true;
    case PkCancel: picking = 0; return true;
    case ExSong: exportOpen(g, true); return true;
    case ExSequence: exportOpen(g, false); return true;
    case ExName: keyboard = true, keyboardFor = 9, text = exportName; return true;
    case ExStart: exportStart(g); return true;
    case ExCancel: exportDrop(); if (exporting != ExRun) exporting = 0; return true;
    case ExKeep:
      if (w->state() == smp::Bounce::Ready) exportDrop();
      else if (w->state() == smp::Bounce::Tail) w->enough();
      else g->stop();
      return true;
    case ExClose: w->close(); exporting = 0; focus = page() == Song ? (int)FSongPick : (int)FDstSeq; return true;
    }
    return false;
  }
  bool SeqScreen::overChange(int f, int d)
  {
    if (f == FExportReps) exportReps = std::min(std::max(exportReps + d, 1), (int)MaxReps);
    else if (f == FExportTail) exportTail = std::min(std::max(exportTail + (d > 0 ? 1 : -1), 0), NTails - 1);
    else return false;
    return true;
  }
  // Vero: il riquadro e' aperto e prende lui jog e tasti
  bool SeqScreen::overService(Groove *g, int j, int push)
  {
    smp::Bounce *w = od::MixerTask::bounce();
    if (exporting == ExRun && (w->state() == smp::Bounce::Done || w->state() == smp::Bounce::Failed))
    {
      if (g->active()) g->stop();                    // da fermi STOP riporterebbe la song all'inizio
      exporting = ExDone;
      printf("live: export: %s, %.1f s, peak %s, %.1f LUFS, reason %d\n", w->state() == smp::Bounce::Done ? "done" : "FAILED", w->frames() / 48000.0, dbText(w->peak()).c_str(), w->loudness(), (int)w->why()), fflush(stdout);
    }
    if (!picking && !exporting) return false;
    if (picking)
    {
      if (j) pickTo = std::min(std::max(pickTo + j, 0), Sequences - 1), g->setBank(pickTo / 16);
      if (push) pickDone(g);
    }
    else if (exporting == ExSetup && !keyboard)
    {
      if (j) overChange(focus, j);
      if (push && !exportSong) focus = focus == FExportReps ? FExportTail : FExportReps;
    }
    return true;
  }
  void SeqScreen::drawExport(Groove *g)
  {
    hits.clear();
    char a[200];
    smp::Bounce *w = od::MixerTask::bounce();
    const int X = 220, Y = 140, W = 840, H = 500, R = X + W - 24, L = X + 24;
    fill(X, Y, W, H, Bg);
    frame(X, Y, W, H, exporting == ExRun ? Red : Amber);
    auto big = [&](int x, int ww, const char *t, int key, uint32_t c, uint32_t ink) { fill(x, Y + 390, ww, 86, c), label(x + ww / 2, Y + 420, 24, ink, t, 1, ww - 12), hot(x, Y + 390, ww, 86, Key, key); };
    const int half = (R - L - 8) / 2;
    const size_t m = exportDir.find("/media/");
    const std::string where = m == std::string::npos ? exportDir : exportDir.substr(m + 7);
    if (exporting == ExSetup)
    {
      const double sec = exportSeconds(g), all = sec + std::max(tails[exportTail], 0), size = all * globalConfig.sampleRate * 6;
      label(L, Y + 16, 26, Text, exportSong ? "EXPORT THE SONG TO A WAV FILE" : "EXPORT THIS SEQUENCE TO A WAV FILE");
      fill(L, Y + 66, R - L, 60, Panel);
      label(L + 10, Y + 72, 14, Dim, "NAME");
      label(L + 10, Y + 91, 24, Text, (exportName + ".wav").c_str(), 0, R - L - 140);
      button(R - 112, Y + 74, 104, 44, "CHANGE", ExName, Panel2);
      if (!exportSong)
      {
        snprintf(a, sizeof a, "%d", exportReps);
        field(L, Y + 134, half, FExportReps, "REPEATS", a);
      }
      else
      {
        fill(L, Y + 134, half, 60, Panel);
        label(L + 10, Y + 140, 14, Dim, "SONG");
        snprintf(a, sizeof a, "%d STEPS, FROM THE FIRST TO THE LAST", s.songSteps);
        label(L + 10, Y + 162, 18, Text, a, 0, half - 16);
      }
      const int t = tails[exportTail];
      snprintf(a, sizeof a, t < 0 ? "UNTIL IT IS SILENT" : t ? "%d SEC" : "NONE: EXACT LENGTH", t);
      field(L + half + 8, Y + 134, half, FExportTail, "KEEP RECORDING AFTER THE END", a, 22);
      snprintf(a, sizeof a, "It takes %s: the music plays while the file is written.   %.0f MB, stereo, 24 bit, %d kHz.", clockText(all).c_str(), std::max(1.0, size / 1e6), (int)globalConfig.sampleRate / 1000);
      label(L, Y + 216, 17, Text, a, 0, R - L);
      label(L, Y + 246, 17, Dim, "The file is what comes out of the MASTER, without the metronome. Channels sent to OUT 3/4", 0, R - L);
      label(L, Y + 268, 17, Dim, "and OUT 5/6 do not go through it. Pads and knobs you play meanwhile are recorded too.", 0, R - L);
      label(L, Y + 306, 14, Dim, "FOLDER");
      label(L, Y + 326, 17, Text, where.c_str(), 0, R - L);
      bool solo = false;
      if (mix::Mixer *x = od::MixerTask::current())
        for (int i = 0; i < mix::Channels; i++) solo |= x->strip[i].solo;
      if (exportFree >= 0 && size > exportFree - 2e7) label(L, Y + 356, 17, Red, "THERE IS NOT ENOUGH ROOM ON THIS DISK");
      else if (solo) label(L, Y + 356, 17, Red, "A SOLO IS ON IN THE MIXER: ONLY THOSE CHANNELS GO INTO THE FILE");
      big(L, half, "CANCEL", ExCancel, Panel2, Text);
      big(L + half + 8, half, "START", ExStart, Green, Ink);
      return;
    }
    const int st = w->state();
    if (exporting == ExRun)
    {
      const double sec = w->frames() / (double)globalConfig.sampleRate;
      label(L, Y + 16, 26, Text, st == smp::Bounce::Ready ? "WAITING FOR THE START..." : st == smp::Bounce::Rolling ? "EXPORTING..." : st == smp::Bounce::Tail ? "EXPORTING THE TAIL..." : "CLOSING THE FILE...");
      label(L, Y + 62, 19, Dim, exportFile.c_str(), 0, R - L);
      snprintf(a, sizeof a, "%s  /  %s", clockText(sec).c_str(), clockText(exportTotal).c_str());
      label((L + R) / 2, Y + 104, 44, Text, a, 1);
      fill(L, Y + 170, R - L, 26, Well);
      fill(L, Y + 170, (int)((R - L) * std::min(1.0, sec / std::max(exportTotal, 0.01))), 26, Amber);
      for (int c = 0; c < 2; c++)
      {
        exportPeak[c] = std::max(w->takeLevel(c), exportPeak[c] * 0.86f);
        const float v = std::min(1.0f, std::max(0.0f, 1 + 20 * log10f(std::max(exportPeak[c], 1e-6f)) / 60));
        fill(L, Y + 214 + c * 20, R - L, 14, Well);
        fill(L, Y + 214 + c * 20, (int)((R - L) * v), 14, exportPeak[c] > 1 ? Red : Teal);
      }
      snprintf(a, sizeof a, "HIGHEST PEAK  %s", dbText(w->peak()).c_str());
      label(L, Y + 266, 18, w->peak() > 1 ? Red : Dim, a);
      if (w->peak() > 1) label(R, Y + 266, 18, Red, "TOO LOUD: LOWER THE MASTER", 2);
      if (exportSong && s.songPlays) snprintf(a, sizeof a, "STEP %d OF %d:  %02d %s", s.songStep + 1, s.songSteps, s.sequence + 1, s.seqName), label(L, Y + 304, 18, Text, a, 0, R - L);
      label(L, Y + 344, 16, Dim, "Everything you play or turn now goes into the file. STOP ends it here and keeps it.");
      big(L, half, "CANCEL, NO FILE", ExCancel, Panel2, Text);
      big(L + half + 8, half, st == smp::Bounce::Tail ? "ENOUGH TAIL" : "STOP AND KEEP", ExKeep, Red, OnRed);
      return;
    }
    const bool ok = st == smp::Bounce::Done;
    static const char *why[] = {"", "THE FILE CANNOT BE CREATED IN THIS FOLDER.", "THE DISK IS FULL, OR IT WAS UNPLUGGED.", "THE DISK IS TOO SLOW.", "THE FILE REACHED 2 GB."};
    label(L, Y + 16, 26, ok ? Text : Red, ok ? "EXPORTED" : "NOT EXPORTED");
    label(L, Y + 66, 26, Amber, exportFile.c_str(), 0, R - L);
    label(L, Y + 106, 17, Dim, where.c_str(), 0, R - L);
    if (ok)
    {
      const float p = w->peak();
      snprintf(a, sizeof a, "LENGTH  %s        HIGHEST PEAK  %s", clockText(w->frames() / (double)globalConfig.sampleRate).c_str(), dbText(p).c_str());
      label(L, Y + 160, 22, Text, a);
      a[0] = 0;
      if (w->why()) snprintf(a, sizeof a, "%s The file stops there.", why[w->why()]);
      else if (p > 1) snprintf(a, sizeof a, "The peaks are cut. Lower the MASTER by %.1f dB and export again.", ceilf(200 * log10f(p)) / 10);
      else if (p < 1e-5f) snprintf(a, sizeof a, "The file is silent: check SOLO and MUTE in the mixer, and the outputs.");
      label(L, Y + 250, 19, Red, a, 0, R - L);
      if (w->loudness() > -100) snprintf(a, sizeof a, "LOUDNESS  %.1f LUFS        TRUE PEAK  %.1f dBTP", w->loudness(), w->truePeak()), label(L, Y + 198, 22, Text, a);
    }
    else label(L, Y + 160, 22, Text, why[w->why()], 0, R - L);
    big(L, R - L, "CLOSE", ExClose, Panel2, Text);
  }
