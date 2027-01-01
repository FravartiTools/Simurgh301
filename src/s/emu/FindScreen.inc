// FIND SCALE: da una melodia registrata alla sua scala (da TRIM). Incluso da SeqScreen.cpp
// L'analisi dura secondi e sta in un thread suo, meno importante di tutti gli altri; il risultato resta finche' non se ne fa un'altra
  void *SeqScreen::huntRun(void *p)
  {
    Hunt &h = *(Hunt *)p;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
    timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    try
    {
      std::vector<float> mono(h.to - h.from);
      for (int i = h.from; i < h.to; i++) mono[i - h.from] = h.data->sum(i);
      h.out = tune::findScale(mono, h.data->rate, [&](double x) { h.percent = (int)(x * 100); return !h.stop; });
    }
    catch (const std::bad_alloc &) { h.out.error = "NOT ENOUGH MEMORY"; }
    clock_gettime(CLOCK_MONOTONIC, &b);
    h.seconds = b.tv_sec - a.tv_sec + (b.tv_nsec - a.tv_nsec) * 1e-9;
    h.done = true;
    return 0;
  }
  void SeqScreen::huntStop()                         // si esce: si aspetta che finisca
  {
    if (!hunt) return;
    hunt->stop = true;
    pthread_join(hunt->thread, 0);
    hunt.reset();
  }
  void SeqScreen::huntStart(bool again)
  {
    int a = 0, b = 0;
    if (hunt) { setPage(Find); return; }
    const smp::Sample *q = kit ? kit->sample(trimId) : 0;
    if (!q || !q->data || !trimRegion(a, b)) { say("CHOOSE A SAMPLE FIRST"); return; }
    if (!again && q->data == foundIn && a == foundFrom && b == foundTo && !found.degrees.empty()) { setPage(Find); return; }     // gia' fatto
    const double sec = (b - a) / (double)q->data->rate;
    if (sec < 2) { say("TOO SHORT: IT NEEDS A MELODY, NOT ONE NOTE"); return; }
    if (sec > 300) { say("5 MINUTES AT MOST: MOVE START AND END"); return; }
    hunt.reset(new Hunt);
    hunt->data = q->data, hunt->from = a, hunt->to = b;
    foundIn = q->data, foundFrom = a, foundTo = b, foundName = q->name, foundLength = sec, found = tune::Found(), alike.clear(), foundPick = 0;
    if (pthread_create(&hunt->thread, 0, huntRun, hunt.get())) { hunt.reset(); say("CANNOT DO IT NOW"); return; }
    setPage(Find);
  }
  void SeqScreen::huntService()
  {
    if (!hunt || !hunt->done) return;
    pthread_join(hunt->thread, 0);
    found = hunt->out;
    const double sec = hunt->seconds;
    hunt.reset();
    alike = tune::similar(found);
    printf("live: find scale: %.1f s of sound in %.1f s: %s", foundLength, sec, found.error.empty() ? "" : found.error.c_str());
    if (found.error.empty())
    {
      printf("%.3f Hz, steady %.0f%%, cents", found.tonic, found.steady * 100);
      for (auto &d : found.degrees) printf(" %.1f", d.cents);
      if (!alike.empty()) printf(", like %s (%d missing, %.0f ct)", tune::builtin()[alike[0].scale].name.c_str(), alike[0].missing, alike[0].worst);
      if (page() != Find) say("THE SCALE IS READY: TRIM > FIND SCALE");
    }
    puts(""), fflush(stdout);
  }

  // Una nota dopo l'altra, con qualche armonica: solo per l'orecchio, sulle uscite principali
  void SeqScreen::foundHear(const std::vector<double> &hz)
  {
    const int rate = (int)globalConfig.sampleRate, one = rate * (hz.size() > 2 ? 9 : 14) / 20, n = one * (int)hz.size();
    std::shared_ptr<smp::Data> d(new smp::Data(1, rate, n));
    for (int k = 0; k < (int)hz.size(); k++)
      for (int i = 0; i < one; i++)
      {
        const double t = i / (double)rate, x = 2 * M_PI * hz[k] * t;
        const double e = std::min(1.0, std::min(i / (rate * 0.008), (one - i) / (rate * 0.03))) * exp(-t * 2.2);
        d->at(k * one + i)[0] = (float)(0.4 * e * (sin(x) + 0.35 * sin(2 * x) + 0.18 * sin(3 * x) + 0.08 * sin(4 * x)));
      }
    foundTone[foundNext = (foundNext + 1) & 3] = d;  // il precedente si sta ancora spegnendo: si tengono gli ultimi
    smp::Play p;
    memset(&p, 0, sizeof p);
    p.start = 0, p.end = n, p.data = d.get();
    p.level = 1, p.sustain = 1, p.decay = 1, p.oneShot = true, p.bus = smp::ToMaster;
    engine->preview(p, 1);
  }
  std::string SeqScreen::tonicName() const
  {
    const int k = found.key(), c = (int)lrint(found.fine());
    std::string o = noteNames[k % 12] + std::to_string(k / 12 - 1);
    if (c) o += (c > 0 ? " +" : " ") + std::to_string(c) + " ct";
    return o;
  }
  // La scala suona subito, e si apre SCALE: li' AS BEFORE la toglie
  void SeqScreen::foundUse(Groove *g, const tune::Scale &q)
  {
    setPage(Scale);
    tune::Tuning t = scales.of(s.program);
    if (t.keys == tune::Tuning::ByMap) t.keys = tune::Tuning::OneByOne;
    t.take(q);
    t.root = found.key(), t.fine = (float)(lrint(found.fine() * 10) / 10.0);
    scales.set(s.program, t);
    scaleSend(g);
    scaleShow();
    say("%s, FROM %s", q.name.c_str(), tonicName().c_str());
  }
  void SeqScreen::foundSave()
  {
    std::string n;
    for (char c : foundName) n += isalnum((unsigned char)c) || strchr(" -_.()", c) ? c : '_';
    if (n.empty() || n[0] == '.') n = "Scale";
    std::string name = n;
    for (int i = 2; !access((scalaDir + "/" + name + ".scl").c_str(), F_OK) || !access((scalaDir + "/" + name + ".kbm").c_str(), F_OK); i++) name = n + " " + std::to_string(i);
    auto put = [&](const char *ext, const std::string &t) {
      FILE *f = fopen((scalaDir + "/" + name + ext).c_str(), "wb");
      if (!f) return false;
      const bool ok = fwrite(t.data(), 1, t.size(), f) == t.size();
      return !fclose(f) && ok;
    };
    if (put(".scl", found.scl(name)) && put(".kbm", found.kbm(name))) say("SAVED IN SCALA: %s", name.c_str());
    else say("CANNOT WRITE IN THE SCALA FOLDER");
  }

  bool SeqScreen::findAction(Groove *g, int k)
  {
    if (k < FnOpen || k >= FnEnd) return false;
    if (k == FnOpen) { huntStart(); return true; }
    if (k == FnTrim) { setPage(Trim); return true; }
    if (k == FnStop) { if (hunt) hunt->stop = true; return true; }
    if (k == FnAgain) { if (hunt) return true; setPage(Trim); huntStart(true); return true; }
    if (hunt || found.degrees.empty()) return true;
    const int n = (int)found.degrees.size();
    foundPick = std::min(foundPick, n - 1);
    auto hz = [&](int i) { return found.tonic * pow(2, (i < n ? found.degrees[i].cents : 1200) / 1200); };
    if (k >= FnRow && k < FnRow + 64)
    {
      if (k - FnRow < n) foundPick = k - FnRow, foundHear({hz(foundPick)});
      return true;
    }
    if (k >= FnLike)
    {
      if (k - FnLike < (int)alike.size()) foundUse(g, tune::builtin()[alike[k - FnLike].scale]);
      return true;
    }
    switch (k)
    {
    case FnHear:
      {
        std::vector<double> v;
        for (int i = 0; i <= n; i++) if (i == n || found.degrees[i].on) v.push_back(hz(i));
        foundHear(v);
      }
      break;
    case FnTonic:
      if (!foundPick) { say("TOUCH THE NOTE IT SHOULD START FROM"); break; }
      found.setTonic(foundPick), foundPick = 0, alike = tune::similar(found);
      break;
    case FnOut:
      if (!foundPick) { say("THE FIRST NOTE STAYS"); break; }
      found.degrees[foundPick].on = !found.degrees[foundPick].on, found.ratios(), alike = tune::similar(found);
      break;
    case FnUse: foundUse(g, found.scale(foundName)); break;
    case FnSave: foundSave(); break;
    }
    return true;
  }
  bool SeqScreen::findChange(int f, int d)
  {
    if (f != FFindList) return false;
    if (!hunt && !found.degrees.empty()) foundPick = std::min(std::max(foundPick + d, 0), (int)found.degrees.size() - 1);
    return true;
  }

  void SeqScreen::drawFind(Groove *)
  {
    char a[160];
    fill(16, 60, 744, 44, Panel);
    label(28, 63, 13, Dim, "FIND SCALE");
    label(28, 79, 19, Text, foundName.empty() ? "-" : foundName.c_str(), 0, 520);
    snprintf(a, sizeof a, "%s", timeText(foundLength).c_str());
    label(748, 74, 18, Dim, a, 2);
    const int X = 776, W = 488, n = (int)found.degrees.size();
    static const char *names[] = {"HEAR THE SCALE", "START HERE", "LEAVE OUT", "SAVE .SCL", "DO IT AGAIN", "TRIM"};
    static const int codes[] = {FnHear, FnTonic, FnOut, FnSave, FnAgain, FnTrim};
    const char *kn[6];
    for (int i = 0; i < 6; i++) kn[i] = names[i];
    const bool lit[6] = {false};
    if (hunt || !n)
    {
      fill(16, 112, 1248, 616, Well);
      if (hunt)
      {
        snprintf(a, sizeof a, "LISTENING...  %d%%", (int)hunt->percent);
        label(640, 330, 30, Text, a, 1);
        fill(340, 390, 600, 10, Panel2), fill(340, 390, 6 * hunt->percent, 10, Amber);
        label(640, 424, 17, Dim, "You can keep playing, and go to other pages.", 1);
        button(560, 470, 160, 56, "STOP", FnStop, Panel2);
      }
      else
      {
        label(640, 330, 26, Text, found.error.empty() ? "NOTHING YET" : found.error.c_str(), 1);
        label(640, 384, 18, Dim, "It needs a melody with one note at a time: a voice, an oud, a flute, a bass.", 1);
        label(640, 412, 18, Dim, "Chords, drones and whole mixes do not work. In TRIM, START and END choose the part to listen to.", 1);
      }
      kn[0] = kn[1] = kn[2] = kn[3] = 0;
      if (hunt) kn[4] = 0;
      keys(kn, lit, codes, 6);
      return;
    }
    foundPick = std::min(foundPick, n - 1);

    // Quanto si e' suonato ogni punto dell'ottava, dalla tonica; dietro, i dodici semitoni
    const int bx = 24, bw = 728, by = 112, bh = 140;
    fill(16, by, 744, bh, Well);
    for (int i = 0; i <= 12; i++) fill(bx + i * bw / 12, by, 1, bh, i % 12 ? Fine : Beat);
    const double from = found.key() * 100.0 + found.fine();
    if (found.density.size() == 1200)
      for (int x = 0; x < bw; x++)
      {
        float v = 0;
        for (int c = x * 1200 / bw; c <= (x + 1) * 1200 / bw; c++) v = std::max(v, found.density[((int)lrint(from + c) % 1200 + 1200) % 1200]);
        const int h = (int)(sqrtf(v) * (bh - 30));
        if (h) fill(bx + x, by + bh - h, 1, h, Line);
      }
    for (int i = 0; i < n; i++)
    {
      const tune::Found::Degree &d = found.degrees[i];
      const int x = bx + (int)(d.cents * bw / 1200);
      fill(x - 1, by + 20, 3, bh - 20, i == foundPick ? Amber : !d.on ? Panel2 : i ? Teal : Text);
      label(x, by + 2, 13, i == foundPick ? Amber : Dim, std::to_string(i + 1).c_str(), 1);
    }

    // Le note
    const int H = std::min(38, 440 / std::max(n, 1)), Y = 284, up = (H - 22) / 2;
    label(28, 260, 13, Dim, "NOTE"), label(196, 260, 13, Dim, "CENTS", 2), label(330, 260, 13, Dim, "RATIO", 2), label(364, 260, 13, Dim, "CLOSE TO"), label(520, 260, 13, Dim, "HEARD"), label(640, 260, 13, Dim, "HOW SURE");
    for (int i = 0; i < n; i++)
    {
      const tune::Found::Degree &d = found.degrees[i];
      const int y = Y + i * H;
      const bool on = i == foundPick;
      const uint32_t ink = !d.on ? Dim : on ? Amber : Text;
      fill(16, y, 744, H - 3, on ? Panel2 : i & 1 ? RowA : RowB);
      if (on) frame(16, y, 744, H - 3, Amber);
      label(40, y + up, 18, ink, std::to_string(i + 1).c_str(), 1);
      snprintf(a, sizeof a, "%.1f", d.cents);
      label(196, y + up, 18, ink, a, 2);
      label(330, y + up, 18, ink, d.on ? d.ratio.empty() ? "-" : d.ratio.c_str() : "OUT", 2);
      label(364, y + up, 17, Dim, semiName((float)((from + d.cents) / 100)).c_str(), 0, 150);
      snprintf(a, sizeof a, "%dx  %.1f s", d.count, d.seconds);
      label(520, y + up, 16, Dim, a, 0, 116);
      static const char *sure[] = {"LITTLE", "FAIRLY", "VERY"};
      label(640, y + up, 16, d.sure() == 2 ? Teal : d.sure() ? Text : Amber, sure[d.sure()]);
      hot(16, y, 744, H, Action, FnRow + i);
    }

    // La scala trovata
    int used = 0;
    for (auto &d : found.degrees) used += d.on;
    fill(X, 60, W, 118, Panel);
    label(X + 14, 68, 13, Dim, "THE SCALE IN THE RECORDING");
    snprintf(a, sizeof a, "%d NOTES FROM %s", used, tonicName().c_str());
    label(X + 14, 88, 24, Text, a, 0, 310);
    snprintf(a, sizeof a, "%.2f Hz", found.tonic);
    label(X + 14, 122, 17, Dim, a);
    label(X + 14, 148, 14, Dim, "Exactly as it was played.");
    button(X + 338, 72, 136, 94, "USE IT", FnUse, Green);

    // Quelle di fabbrica
    const bool same = !alike.empty() && !alike[0].missing;
    int y = 194;
    label(X, y, 16, Amber, same ? "VERY CLOSE TO THIS ONE, READY MADE" : alike.empty() ? "NO READY-MADE SCALE IS CLOSE" : "THE MELODY FITS IN THESE, AMONG OTHERS"), y += 26;
    if (alike.empty())
      for (const char *t : {used < 4 ? "There are too few notes to say." : "This tuning is its own: use the one in the recording,", used < 4 ? "" : "or save it as a Scala file."}) label(X, y, 16, Dim, t), y += 22;
    int shown = 0;
    for (size_t i = 0; i < alike.size() && shown < 4; i++)
    {
      if (same && alike[i].missing) break;
      const tune::Scale &q = tune::builtin()[alike[i].scale];
      fill(X, y, W, 70, Panel);
      label(X + 14, y + 9, 21, Text, (q.name + "  IN  " + noteNames[found.key() % 12]).c_str(), 0, 330);
      if (alike[i].missing) snprintf(a, sizeof a, "%d of its notes %s not in the melody", alike[i].missing, alike[i].missing == 1 ? "is" : "are");
      else snprintf(a, sizeof a, "At most %.0f cents away%s", alike[i].worst, alike[i].worst < 12 ? ": hard to hear" : "");
      label(X + 14, y + 40, 15, Dim, a, 0, 330);
      button(X + 354, y + 8, 120, 54, "USE", FnLike + (int)i, Panel2);
      y += 76, shown++;
    }
    y = 560;
    if (found.steady < 0.2) label(X, y, 16, Amber, "FEW STEADY NOTES: IS THERE ONE NOTE AT A TIME?"), y += 26;
    for (const char *t : {"Touch a note to hear it. START HERE makes it the first note of the", "scale, when the first one is not the right one. LEAVE OUT removes", "a note that was played by mistake.",
                          "USE opens SCALE, where AS BEFORE undoes it. It is for the project,", "or only for this program if you chose ONLY THIS."})
      label(X, y, 15, Dim, t, 0, W), y += 24;
    if (!found.degrees[foundPick].on) kn[2] = "PUT BACK";
    keys(kn, lit, codes, 6);
  }
