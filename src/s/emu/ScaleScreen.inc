// Pagina SCALE: la scala del program della traccia, scelta tra quelle di fabbrica o tra i file Scala. Incluso da SeqScreen.cpp
  static bool endsWith(const std::string &s, const char *t) { const size_t n = strlen(t); return s.size() > n && !strcasecmp(s.c_str() + s.size() - n, t); }
  static std::string semiName(float p, bool cents = true)
  {
    if (p == tune::Mute) return "-";
    const int n = (int)lrintf(p), c = (int)lrintf((p - n) * 100);
    std::string o = noteNames[(n % 12 + 12) % 12] + std::to_string((n + 120) / 12 - 11);
    if (cents && c) o += (c > 0 ? " +" : " ") + std::to_string(c);
    return o;
  }

  void SeqScreen::openScales(const std::string &dir)
  {
    scaleFile = dir + "scales.txt";
    scalaDir = scaleAt = dir + "SCALA";
    if (!mkdir(scalaDir.c_str(), 0755))
      if (FILE *f = fopen((scalaDir + "/READ ME.txt").c_str(), "w"))
      {
        fputs("Put your Scala files here: scales (.scl) and keyboard maps (.kbm).\r\n"
              "Folders inside folders are fine, and so are thousands of files.\r\n"
              "On the MPC: MAIN, touch SCALE, then SCALA FOLDER.\r\n", f);
        fclose(f);
      }
    projects.scales = &scales;
    scales.load(scaleFile.c_str());
    if (Groove *g = od::GrooveTask::current()) scales.apply(g, Programs, isMelodic);
  }
  void SeqScreen::saveScales()
  {
    if (scales.dirty && !scaleFile.empty() && !scales.save(scaleFile.c_str()))
      printf("live: scale: NOT SAVED\n"), fflush(stdout);
  }

  // Si leggono solo i nomi: un file si apre quando lo si sceglie, quindi anche migliaia vanno bene
  void SeqScreen::scaleOpen(const std::string &path, const std::string &pick)
  {
    scaleRows.clear();
    scaleBuiltin = path.empty();
    if (scaleBuiltin)
      for (const tune::Scale &q : tune::builtin()) scaleRows.push_back({q.name, 1});
    else
    {
      scaleAt = path;
      DIR *d = opendir(path.c_str());
      if (!d) { say("THIS FOLDER CANNOT BE READ"); if (path != scalaDir) scaleOpen(scalaDir, ""); return; }
      while (dirent *e = readdir(d))
      {
        if (e->d_name[0] == '.') continue;
        bool dir = e->d_type == DT_DIR;
        const std::string n = e->d_name;
        const int kind = endsWith(n, ".scl") ? 1 : endsWith(n, ".kbm") ? 2 : 0;
        struct stat st;
        if (e->d_type != DT_DIR && e->d_type != DT_REG) dir = !stat((path + "/" + n).c_str(), &st) && S_ISDIR(st.st_mode);
        if (dir || kind) scaleRows.push_back({n, dir ? 0 : kind});
      }
      closedir(d);
      std::sort(scaleRows.begin(), scaleRows.end(), [](const ScaleRow &a, const ScaleRow &b) { return !a.kind != !b.kind ? !a.kind : strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
    }
    scaleFind(scaleBuiltin ? "" : scaleText);
    for (size_t i = 0; i < scaleShown.size(); i++)
      if (scaleRows[scaleShown[i]].name == pick) scalePick = (int)i;
  }
  void SeqScreen::scaleFind(const std::string &t)
  {
    scaleText = t;
    scaleShown.clear();
    for (size_t i = 0; i < scaleRows.size(); i++)
      if (t.empty() || strcasestr(scaleRows[i].name.c_str(), t.c_str())) scaleShown.push_back((int)i);
    scalePick = scaleFirst = 0;
    scaleDue = 0;
  }
  void SeqScreen::scaleMove(int d)
  {
    if (scaleShown.empty()) return;
    const int n = (int)scaleShown.size();
    int to = scalePick + d;
    if (shift)
    {
      // SHIFT: da un'iniziale all'altra
      auto first = [&](int i) { const ScaleRow &q = scaleRows[scaleShown[i]]; return q.kind ? toupper((unsigned char)q.name[0]) : 0; };
      to = scalePick;
      for (int k = abs(d), one = d > 0 ? 1 : -1; k > 0; k--)
      {
        const int was = first(to);
        while (to + one >= 0 && to + one < n && first(to) == was) to += one;
      }
    }
    scalePick = std::min(std::max(to, 0), n - 1);
    scaleDue = SDL_GetTicks() + 120;                 // girando in fretta non si apre tutto cio' che passa
  }
  // L'elenco si apre sulla scala in uso, se c'e'
  void SeqScreen::scaleShow()
  {
    const std::string &n = scales.of(s.program).scale.name;
    for (size_t i = 0; i < scaleShown.size(); i++)
    {
      const ScaleRow &q = scaleRows[scaleShown[i]];
      if (q.kind == 1 && (q.name == n || (q.name.size() == n.size() + 4 && !q.name.compare(0, n.size(), n)))) { scalePick = (int)i; return; }
    }
  }
  void SeqScreen::scaleSend(Groove *g)
  {
    if (scales.own(s.program)) scales.send(g, s.program);
    else scales.apply(g, Programs, isMelodic);
    keyOf = -1;
  }
  // La scala scelta suona subito
  void SeqScreen::scaleTake(Groove *g)
  {
    scaleDue = 0;
    if (scalePick >= (int)scaleShown.size()) return;
    const ScaleRow &q = scaleRows[scaleShown[scalePick]];
    tune::Tuning t = scales.of(s.program);
    std::string why;
    if (scaleBuiltin) t.take(tune::builtin()[scaleShown[scalePick]]);
    else if (q.kind == 1)
    {
      tune::Scale k;
      if (!k.read(scaleAt + "/" + q.name, &why)) { say("%s", why.c_str()); return; }
      t.take(k);
    }
    else if (q.kind == 2)
    {
      tune::Map m;
      if (!m.read(scaleAt + "/" + q.name, &why)) { say("%s", why.c_str()); return; }
      t.map = m, t.keys = tune::Tuning::ByMap;
    }
    else return;
    scales.set(s.program, t);
    if (q.kind == 2 && !scaleBuiltin && !scales.own(s.program)) scales.mapAll();
    scaleSend(g);
  }
  void SeqScreen::scaleEnter(Groove *g)
  {
    if (scalePick >= (int)scaleShown.size()) return;
    const ScaleRow q = scaleRows[scaleShown[scalePick]];
    if (q.kind) scaleTake(g);
    else { const std::string to = scaleAt + "/" + q.name; scaleText.clear(); scaleOpen(to, ""); }
  }

  bool SeqScreen::scaleChange(Groove *g, int f, int d)
  {
    if (f < FScaleList || f >= FScaleEnd) return false;
    if (f == FScaleList) { scaleMove(d); return true; }
    const int one = d > 0 ? 1 : -1;
    if (f == FScaleBend || f == FScaleRange)
    {
      if (!isKeys() || !isMidi(s.program) || !midi::Hub::current()) return true;
      midi::Slot q = midi::Hub::current()->slot(s.program - FirstMidi);
      if (f == FScaleBend) q.mpe = one > 0;
      else q.range = std::min(std::max(q.range + d, 1), 96);
      midi::Hub::current()->set(s.program - FirstMidi, q);
      return true;
    }
    tune::Tuning t = scales.of(s.program);
    switch (f)
    {
    case FScaleRoot: t.root = std::min(std::max(t.root + d, 0), 127); break;
    case FScaleFine: t.fine = std::min(std::max(t.fine + d * (shift ? 0.1f : 1.0f), -100.0f), 100.0f); if (fabsf(t.fine) < 0.05f) t.fine = 0; break;
    case FScaleKeys: if (!isKeys()) return true; t.keys = std::min(std::max(t.keys + one, 0), t.map.name.empty() ? (int)tune::Tuning::Nearest : (int)tune::Tuning::ByMap); break;
    case FScaleOrder: t.sorted = one > 0; break;
    case FScaleRepeat: t.octave = one > 0; break;
    }
    scales.set(s.program, t);
    scaleSend(g);
    return true;
  }
  bool SeqScreen::scaleAction(Groove *g, int k)
  {
    switch (k)
    {
    case ScOpen: setPage(Scale); return true;
    case ScBuiltin: scaleOpen("", scales.of(s.program).scale.name); return true;
    case ScFolder: scaleText.clear(); scaleOpen(scalaDir, ""); return true;
    case ScDisks: scaleText.clear(); scaleOpen(mediaRoot, ""); return true;
    case ScUp:
      if (!scaleBuiltin && scaleAt != mediaRoot && scaleAt.size() > 1)
      {
        const size_t n = scaleAt.rfind('/');
        const std::string was = scaleAt.substr(n + 1), to = n ? scaleAt.substr(0, n) : "/";
        scaleText.clear();
        scaleOpen(to, was);
      }
      return true;
    case ScSearch:
      if (scaleBuiltin) scaleOpen(scaleAt, "");
      if (!scaleText.empty()) { scaleFind(""); return true; }   // premuto ancora: tutti
      keyboard = true, keyboardFor = 7, text.clear();
      return true;
    case ScReset:
      { tune::Tuning t; if (scales.of(s.program).keys != tune::Tuning::ByMap) t.keys = scales.of(s.program).keys; scales.set(s.program, t); scaleSend(g); }
      return true;
    case ScBefore: scales = scaleWas, scales.dirty = true; scales.apply(g, Programs, isMelodic); keyOf = -1; say("AS WHEN YOU OPENED THIS PAGE"); return true;
    case ScAll:
      scales.follow();
      scaleSend(g);
      say("ALL PROGRAMS FOLLOW THE PROJECT");
      return true;
    case ScProject: case ScOwn:
      if (!isKeys()) { if (k == ScOwn) say("DRUMS AND PADS HAVE NO SCALE"); return true; }
      scales.setOwn(s.program, k == ScOwn);
      scaleSend(g);
      scaleShow();
      return true;
    }
    return false;
  }

  // Nome di un tasto come suona davvero, con la scala del program
  std::string SeqScreen::keyName(int id) const
  {
    const tune::Tuning &t = scales.of(s.program);
    char a[40];
    const float p = tuned[id & 127];
    if (t.keys == tune::Tuning::OneByOne)
      snprintf(a, sizeof a, "%d   %s", t.degree(id) + 1, semiName(p).c_str());
    else if (p == tune::Mute) snprintf(a, sizeof a, "%s%d  -", noteNames[id % 12], id / 12 - 1);
    else if (fabsf(p - id) < 0.005f) snprintf(a, sizeof a, "%s%d", noteNames[id % 12], id / 12 - 1);
    else snprintf(a, sizeof a, "%s%d > %s", noteNames[id % 12], id / 12 - 1, semiName(p).c_str());
    return a;
  }
  // Tasto "nero": con una scala propria sono tutti bianchi scuri, tranne quello da cui comincia
  bool SeqScreen::keyDark(int id) const
  {
    static const bool black[] = {false, true, false, true, false, false, true, false, true, false, true, false};
    const tune::Tuning &t = scales.of(s.program);
    return isTuned && t.keys == tune::Tuning::OneByOne ? t.degree(id) != 0 : black[id % 12];
  }
  void SeqScreen::scaleRefresh()
  {
    // Una volta per immagine: costa meno di una riga di testo
    isTuned = isKeys() && !scales.of(s.program).plain();
    if (isTuned) scales.of(s.program).table(tuned);
    int m = 0;
    for (int i = 0; i < 16 && isKeys(); i++) m |= keyDark(std::min(s.firstKey + 16 * s.bank + i, 127)) << i;
    padDark = m;
  }

  void SeqScreen::drawScale(Groove *g)
  {
    if (scaleDue && SDL_GetTicks() >= scaleDue) scaleTake(g), g->state(s), scaleRefresh();
    char a[160];
    trackBox(60);
    const tune::Tuning &t = scales.of(s.program);
    const bool own = isKeys() && scales.own(s.program);
    button(350, 60, 106, 48, "PROJECT", ScProject, Panel2, !own);
    button(460, 60, 126, 48, "ONLY THIS", ScOwn, isKeys() ? Panel2 : Panel, own);
    fill(590, 60, 674, 48, Panel);
    label(600, 65, 12, Dim, own ? ("THE SCALE OF " + programLabel(s.program) + " ONLY").c_str() : "THE SCALE OF THE PROJECT", 0, 400);
    label(600, 79, 20, Amber, t.scale.name.c_str(), 0, 380);
    label(1254, 84, 14, Dim, t.scale.about.c_str(), 2, 264);

    // Elenco
    button(16, 116, 120, 44, "BUILT-IN", ScBuiltin, Panel2, scaleBuiltin);
    button(142, 116, 190, 44, "SCALA FOLDER", ScFolder, Panel2, !scaleBuiltin && scaleAt == scalaDir);
    button(338, 116, 90, 44, "DISKS", ScDisks, Panel2, !scaleBuiltin && scaleAt == mediaRoot);
    button(434, 116, 64, 44, "UP", ScUp, scaleBuiltin || scaleAt == mediaRoot ? Panel : Panel2);
    std::string where = scaleBuiltin ? "" : scaleAt == mediaRoot ? "ALL THE DISKS" : scaleAt.substr(scaleAt.rfind('/') + 1);
    if (!scaleText.empty()) where = "\"" + scaleText + "\"";
    label(508, 119, 14, scaleText.empty() ? Text : Amber, where.c_str(), 0, 170);
    snprintf(a, sizeof a, "%d of %d", scaleShown.empty() ? 0 : scalePick + 1, (int)scaleShown.size());
    label(508, 139, 14, Dim, a, 0, 170);
    const int N = 13, H = 43, Y = 166, n = (int)scaleShown.size();
    scaleFirst = std::min(std::max(scaleFirst, scalePick - N + 1), scalePick);
    scaleFirst = std::min(std::max(scaleFirst, 0), std::max(0, n - N));
    for (int i = 0; i < N && scaleFirst + i < n; i++)
    {
      const int k = scaleFirst + i, y = Y + i * H;
      const ScaleRow &q = scaleRows[scaleShown[k]];
      const bool on = k == scalePick;
      fill(16, y, 664, H - 3, on ? Panel2 : i & 1 ? RowA : RowB);
      if (on) frame(16, y, 664, H - 3, focus == FScaleList ? Amber : Line);
      if (!q.kind) label(30, y + 11, 16, Amber, "FOLDER");
      if (q.kind == 2) label(30, y + 11, 16, Teal, "KEY MAP");
      label(q.kind == 1 ? 30 : 118, y + 9, 19, on ? Text : q.kind ? Dim : Text, q.name.c_str(), 0, q.kind == 1 ? 630 : 540);
      hot(16, y, 664, H, ScaleRowHit, k);
    }
    if (n > N)
    {
      const int h = std::max(20, N * H * N / n);
      fill(684, Y, 6, N * H - 3, Well);
      fill(684, Y + (int)((int64_t)(N * H - 3 - h) * scaleFirst / std::max(1, n - N)), 6, h, Line);
    }
    if (!n)
    {
      label(348, 340, 20, Dim, scaleText.empty() ? "NO SCALA FILES HERE" : "NOTHING WITH THIS NAME", 1);
      if (scaleText.empty()) label(348, 376, 15, Dim, "Copy your .scl and .kbm files into Launchers/Simurgh301/home/front/SCALA", 1);
    }

    // La scala
    const int X = 700, W = 564;
    {
      static const char *keysNames[] = {"EVERY NOTE", "NEAREST NOTE", "KEY MAP"};
      auto cellf = [&](int i, int r, int f, const char *name, const std::string &v) { field(X + i * 190, 116 + r * 66, 184, f, name, v.c_str(), 20); };
      cellf(0, 0, FScaleRoot, t.keys == tune::Tuning::ByMap ? "ROOT (IN THE MAP)" : "ROOT", t.keys == tune::Tuning::ByMap ? "-" : std::string(noteNames[t.root % 12]) + std::to_string(t.root / 12 - 1));
      snprintf(a, sizeof a, t.fine == (int)t.fine ? "%+.0f ct" : "%+.1f ct", t.fine);
      cellf(1, 0, FScaleFine, "FINE", t.fine ? a : "0");
      cellf(2, 0, FScaleKeys, isKeys() ? "HERE THE KEYS PLAY" : "THE KEYS PLAY", isKeys() ? keysNames[t.keys] : "-");
      cellf(0, 1, FScaleOrder, "ORDER", t.sorted ? "LOW TO HIGH" : "AS WRITTEN");
      cellf(1, 1, FScaleRepeat, "REPEATS AT", t.octave ? "THE OCTAVE" : "LAST NOTE");
      if (isKeys() && isMidi(s.program) && midi::Hub::current())
      {
        const midi::Slot q = midi::Hub::current()->slot(s.program - FirstMidi);
        fill(X + 380, 182, 184, 60, Panel);
        for (int i = 0; i < 2; i++)
        {
          const int f = i ? FScaleRange : FScaleBend, x = X + 380 + i * 104, w = i ? 80 : 102;
          fill(x, 182, w, 60, focus == f ? Panel2 : Panel);
          if (focus == f) frame(x, 182, w, 60, Amber);
          label(x + 8, 188, 12, focus == f ? Amber : Dim, i ? "RANGE" : "BENDS WITH");
          label(x + 8, 208, 19, i && q.mpe ? Dim : Text, i ? (q.mpe ? "48" : std::to_string(q.range).c_str()) : q.mpe ? "MPE" : "1 CHAN", 0, w - 12);
          hot(x, 182, w, 60, Field, f);
        }
      }
      std::vector<double> d;
      double period;
      t.degrees(d, period);
      snprintf(a, sizeof a, "%d NOTE%s, THEN AGAIN %.1f CENTS HIGHER", (int)d.size(), d.size() == 1 ? "" : "S", period);
      label(X, 256, 16, Text, a);
      // Un giro della scala, con i dodici semitoni sullo sfondo
      const int bx = X + 8, bw = W - 16, by = 284, bh = 118;
      fill(X, by, W, bh, Well);
      for (int i = 0; i * 100 <= period + 0.5; i++)
        if (period < 6000 || i % 12 == 0) fill(bx + (int)(i * 100 * bw / period), by, 1, bh, i % 12 ? Fine : Beat);
      const int now = isKeys() && t.keys == tune::Tuning::OneByOne ? t.degree(s.padSelected) : -1;
      double lo = 0;
      for (double c : d) lo = std::min(lo, c);
      for (size_t i = 0; i <= d.size(); i++)
      {
        const double c = i < d.size() ? d[i] : period;
        const int x = bx + (int)(std::min(std::max(c, 0.0), period) * bw / period);
        const bool on = (int)i == now, root = !i || i == d.size();
        fill(x - 1, by + (root ? 14 : 34), 3, bh - (root ? 14 : 34), on ? Amber : root ? Text : Teal);
        if (d.size() <= 24 && i < d.size()) label(x, by + (i & 1 ? 18 : 2), 12, on ? Amber : Dim, std::to_string(i + 1).c_str(), 1);
      }
      const int rows = 9, cols = 4, most = rows * cols;
      for (int i = 0; i < (int)d.size() && i < most; i++)
      {
        const int x = X + i / rows * 142, y = 414 + i % rows * 27;
        const bool on = i == now;
        if (on) fill(x, y - 2, 138, 25, Panel2);
        snprintf(a, sizeof a, "%d", i + 1);
        label(x + 26, y + 2, 14, on ? Amber : Dim, a, 2);
        snprintf(a, sizeof a, "%.2f", d[i]);
        label(x + 128, y, 16, on ? Amber : Text, i == most - 1 && (int)d.size() > most ? "..." : a, 2);
      }
      static const char *help[] = {"Every key and pad is the next note of the scale: all the notes you play are in tune with it.", "The keys keep their place and play the closest note of the scale: good for melodies you already have.",
                                   "The keyboard map says which key plays which note, and the reference pitch."};
      label(X, 666, 14, Dim, help[t.keys], 0, W);
      label(X, 688, 14, Dim, !isKeys() ? "All the KEY, KEYS and MIDI tracks follow it. Drums and pads do not: there a note is a sound." : !isMidi(s.program) ? (own ? "The other programs keep the scale of the project." : "All the KEY, KEYS and MIDI tracks follow it, unless they have their own.") : midi::Hub::current()->slot(s.program - FirstMidi).mpe ? "MPE: chords in tune, on synths that know MPE (channels 1-16 of the port)." : "One note at a time: set the pitch bend range of the synth to the same number.", 0, W);
    }
    label(16, 702 + 24, 12, Dim, "");
    static const char *names[] = {"SEARCH", "12 EQUAL", "AS BEFORE", "ALL FOLLOW", "GRID", "MAIN"};
    const char *kn[6];
    for (int i = 0; i < 6; i++) kn[i] = names[i];
    if (!scaleText.empty()) kn[0] = "SHOW ALL";
    const bool lit[6] = {!scaleText.empty()};
    static const int codes[] = {ScSearch, ScReset, ScBefore, ScAll, MGrid, MMain};
    keys(kn, lit, codes);
  }
