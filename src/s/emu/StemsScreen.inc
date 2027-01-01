// STEMS: batteria, basso, il resto e voce di un sample (da TRIM). Incluso da SeqScreen.cpp
// Il lavoro lo fa un altro programma (cartella stems): un thread qui lo avvia, lo ascolta e lo tiene a bada. La musica viene prima:
// se il blocco audio e' pieno a meta' gli resta un core solo, se si avvicina al limite si ferma del tutto finche' non passa
  static const char *const stemNames[4] = {"DRUMS", "BASS", "OTHER", "VOCALS"};
  static const char *const stemFiles[4] = {"drums", "bass", "other", "vocals"};
  static std::string stemDir() { const char *d = getenv("ER301_STEMS"); return d ? d : ""; }
  static std::string stemTool()
  {
    if (const char *t = getenv("ER301_STEMS_TOOL")) return t;      // prove
    const char *h = getenv("HOME");
    return std::string(h ? h : "/tmp") + "/simurgh-stems";
  }
  static long freeMegabytes()
  {
    long k = -1;
    char b[120];
    if (FILE *f = fopen("/proc/meminfo", "r")) { while (fgets(b, sizeof b, f)) if (sscanf(b, "MemAvailable: %ld", &k) == 1) break; fclose(f); }
    return k < 0 ? 9999 : k / 1024;
  }
  // Misurato sulla Live con tre core: 4 secondi e mezzo per ogni secondo di finestra, che non scende sotto gli undici
  static double stemTime(double sec)
  {
    const int lots = std::max(1, (int)ceil(sec / 20.5));
    return lots * std::max(11.0, sec / lots + 1.5) * 4.3;
  }
  static std::string aboutTime(double t)
  {
    char b[40];
    const int q = (int)ceil(t / 10) * 10;
    if (q < 60) snprintf(b, sizeof b, "%d SECONDS", q);
    else if (q % 60) snprintf(b, sizeof b, "%d MIN %d S", q / 60, q % 60);
    else snprintf(b, sizeof b, q == 60 ? "1 MINUTE" : "%d MINUTES", q / 60);
    return b;
  }

  void *SeqScreen::stemRun(void *p)
  {
    Stem &h = *(Stem *)p;
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);
    const char *home = getenv("HOME");
    const std::string base = std::string(home ? home : "/tmp") + "/stems-work", in = base + ".in";
    const int ch = h.data->channels, n = h.to - h.from;
    auto now = [] { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; };
    const double began = now();
    pid_t pid = 0;
    int give[2] = {-1, -1}, take[2] = {-1, -1};
    auto fail = [&](const char *t) { if (h.error.empty()) h.error = t; };
    try
    {
      if (FILE *f = fopen(in.c_str(), "wb"))
      {
        const bool ok = fwrite(h.data->at(h.from), 4, (size_t)n * ch, f) == (size_t)n * ch;
        if (fclose(f) || !ok) fail("NOT ENOUGH MEMORY");
      }
      else fail("CANNOT START");
      if (h.error.empty() && (pipe2(give, O_CLOEXEC) || pipe2(take, O_CLOEXEC))) fail("CANNOT START");
      if (h.error.empty())
      {
        const std::string tool = stemTool(), model = stemDir() + "/scnet.stem", a = std::to_string(ch), b = std::to_string(h.data->rate), c = std::to_string(n);
        const char *args[] = {tool.c_str(), in.c_str(), a.c_str(), b.c_str(), c.c_str(), model.c_str(), base.c_str(), 0};
        posix_spawn_file_actions_t act;
        posix_spawn_file_actions_init(&act);
        posix_spawn_file_actions_adddup2(&act, give[0], 0), posix_spawn_file_actions_adddup2(&act, take[1], 1);
        if (posix_spawn(&pid, tool.c_str(), &act, 0, (char *const *)args, environ)) pid = 0, fail("CANNOT START");
        posix_spawn_file_actions_destroy(&act);
      }
      if (give[0] >= 0) close(give[0]), give[0] = -1;
      if (take[1] >= 0) close(take[1]), take[1] = -1;
      std::string line;
      // Lavorando, gli stem rallentano anche la musica, che legge la stessa memoria: quindi si torna su piano, e ogni volta che non va
      // si aspetta il doppio prima di riprovare
      double since = began, last = began, patience = 2;
      const unsigned late0 = Audio_lateNow(), gaps0 = LiveAudio_gaps();
      unsigned gaps = gaps0;
      float pair = 0;
      Audio_pairTake();
      bool over = !pid, ready = false;
      while (!over)
      {
        if (h.stop) { fail("STOPPED"); break; }
        // Quanto si puo' chiedere adesso
        const double t = now();
        const int mean = Audio_loadNow(), two = Audio_pairTake();
        const unsigned broken = LiveAudio_gaps();
        pair = std::max((float)two, pair * 0.8f), h.worst = std::max(h.worst, two);
        // Un gradino alla volta. Fermo del tutto solo se la musica riempie gia' il suo core, o se si e' interrotta anche andando pianissimo:
        // i picchi vengono da certi passaggi della rete, e aspettare non li fa passare
        int want = h.pace;
        const bool late = two >= 98 || broken != gaps;
        if (mean >= 90 || (broken != gaps && h.pace == Gentle)) want = Held;
        else if (broken != gaps && h.pace < Gentle) want = Gentle;
        else if (h.pace == Full && (two >= 85 || mean >= 65)) want = Light;
        else if (h.pace == Light && late) want = Gentle;
        else if (h.pace == Held && t - since > 2 && mean < 85) want = Gentle;
        else if (h.pace == Gentle && t - since > patience && pair < 85) want = Light;
        else if (h.pace == Light && t - since > patience && pair < 72 && mean < 55) want = Full;
        gaps = broken;
        if (want == Held && h.pace == Held && mean >= 85) since = t;      // due secondi buoni, poi si riprova
        if (want == h.pace && t - since > 20) patience = 2;
        if (want != h.pace)
        {
          if (want > h.pace) patience = std::min(patience * 1.5, 8.0), h.waits += want == Held;
          since = t;
          h.held = want == Held ? t : 0.0;
          if (want == Held) kill(pid, SIGSTOP);
          else
          {
            const char c = want == Full ? 'f' : want == Light ? 'l' : 'g';
            if (write(give[1], &c, 1) != 1) {}
            if (h.pace == Held) kill(pid, SIGCONT);
          }
          h.pace = want;
        }
        h.spent[h.pace] += t - last, last = t;
        pollfd q = {take[0], POLLIN, 0};
        if (poll(&q, 1, 200) <= 0) continue;
        char b[200];
        const ssize_t k = read(take[0], b, sizeof b);
        if (k <= 0) break;
        for (ssize_t i = 0; i < k; i++)
        {
          if (b[i] != '\n') { line += b[i]; continue; }
          if (line[0] == 'P') h.done = std::min(std::max((float)atof(line.c_str() + 1), 0.0f), 1.0f);
          else if (line[0] == 'E') { fail(line.size() > 2 ? line.c_str() + 2 : "IT DID NOT WORK"); over = true; }
          else if (line[0] == 'D') ready = over = true;
          line.clear();
        }
      }
      if (pid)
      {
        if (!ready) kill(pid, SIGKILL);
        int st = 0;
        waitpid(pid, &st, 0);
        if (!ready) fail(WIFSIGNALED(st) ? "IT STOPPED: NOT ENOUGH MEMORY?" : "IT DID NOT WORK");
      }
      h.late = Audio_lateNow() - late0, h.gaps = LiveAudio_gaps() - gaps0;
      for (int i = 0; ready && i < 4 && h.error.empty(); i++)
      {
        std::shared_ptr<smp::Data> d(new smp::Data(ch, h.data->rate, n));
        FILE *f = fopen((base + "." + std::to_string(i)).c_str(), "rb");
        if (!f || fread(d->at(0), 4, (size_t)n * ch, f) != (size_t)n * ch) fail("IT DID NOT WORK");
        if (f) fclose(f);
        d->measure();
        h.out[i] = d;
      }
    }
    catch (const std::bad_alloc &) { fail("NOT ENOUGH MEMORY"); }
    for (int x : {give[0], give[1], take[0], take[1]}) if (x >= 0) close(x);
    unlink(in.c_str());
    for (int i = 0; i < 4; i++) unlink((base + "." + std::to_string(i)).c_str());
    h.seconds = now() - began;
    h.over = true;
    return 0;
  }
  void SeqScreen::stemStop()
  {
    if (!stem) return;
    stem->stop = true;
    pthread_join(stem->thread, 0);
    stem.reset();
  }
  void SeqScreen::stemOpen()
  {
    int a = 0, b = 0;
    setPage(Stems), stemNews = false;
    if (stem) return;
    const smp::Sample *q = kit ? kit->sample(trimId) : 0;
    if (!q || !q->data || !trimRegion(a, b)) return;
    if (q->data == stemIn && a == stemFrom && b == stemTo) return;      // gia' fatto: si ritrova
    stemWish.data = q->data, stemWish.id = trimId, stemWish.from = a, stemWish.to = b, stemWish.name = q->name;
    stemWish.beat = q->beat, stemWish.kind = 0, stemWish.at = 0;
    int kind = 0, at = 0;
    if (trimLoop(kind, at)) stemWish.kind = kind, stemWish.at = at - a;
    stemAsk = true;
  }
  void SeqScreen::stemStart()
  {
    if (stem || !stemWish.data) return;
    const double sec = (stemWish.to - stemWish.from) / (double)stemWish.data->rate;
    if (access(stemTool().c_str(), X_OK) || access((stemDir() + "/scnet.stem").c_str(), R_OK)) { say("THE STEMS FOLDER IS MISSING: COPY ALL OF SIMURGH301 AGAIN"); return; }
    if (sec < 0.5) { say("TOO SHORT: IT NEEDS A LOOP OR A PHRASE"); return; }
    if (sec > 60) { say("ONE MINUTE AT MOST: MOVE START AND END"); return; }
    const size_t bytes = (size_t)(stemWish.to - stemWish.from) * stemWish.data->channels * 4;
    if (freeMegabytes() < 550 + (long)(bytes * 10 >> 20) || kit->freeMemory() < bytes * 4) { say("NOT ENOUGH FREE MEMORY: REMOVE SOME SAMPLES"); return; }
    if (asBox && asBox->running()) { say("AUTOSAMPLE IS RUNNING: STOP IT FIRST"); return; }
    stem.reset(new Stem);
    stem->data = stemWish.data, stem->from = stemWish.from, stem->to = stemWish.to;
    stemAt = SDL_GetTicks();
    if (pthread_create(&stem->thread, 0, stemRun, stem.get())) { stem.reset(); say("CANNOT DO IT NOW"); return; }
    stemAsk = false, stemError.clear();
  }
  void SeqScreen::stemService()
  {
    if (!stem || !stem->over) return;
    pthread_join(stem->thread, 0);
    const double sec = (stem->to - stem->from) / (double)stem->data->rate;
    printf("live: stems: %.1f s of sound in %.1f s (full speed %.1f, one core %.1f, half a core %.1f, waiting %.1f in %d times), worst pair of blocks %d%%, late blocks %u, dropouts %u%s%s\n", sec, stem->seconds, stem->spent[0], stem->spent[1], stem->spent[2], stem->spent[3], stem->waits, stem->worst, stem->late, stem->gaps,
           stem->error.empty() ? "" : ": ", stem->error.c_str()), fflush(stdout);
    if (stem->error.empty())
    {
      engine->stopPreview(), stemHearing = 0;
      stemOld[0] = stemMix;                          // le ultime voci si stanno ancora spegnendo
      for (int i = 0; i < 4; i++) stemOld[i + 1] = stemOut[i], stemOut[i] = stem->out[i];
      stemHas = stemWish, stemIn = stem->data, stemFrom = stem->from, stemTo = stem->to;
      for (int i = 0; i < 4; i++)
      {
        double e = 0;
        for (float v : stemOut[i]->raw) e += (double)v * v;
        stemLevel[i] = (float)(10 * log10(e / std::max((size_t)1, stemOut[i]->raw.size()) + 1e-12));
        stemKeep[i] = stemLevel[i] > -60;
        stemWave[i].clear();
      }
      stemNews = page() != Stems;
      say("THE STEMS ARE READY");
    }
    else
    {
      stemError = stem->error, stemAsk = true;
      if (page() != Stems && stemError != "STOPPED") say("STEMS: %s", stemError.c_str());
    }
    stem.reset();
  }
  // La rete avanza a scatti di qualche secondo: in mezzo si va avanti a tempo, senza mai superare il prossimo
  double SeqScreen::stemShown() const
  {
    if (!stem) return 0;
    const double spent = (SDL_GetTicks() - stemAt) * 1e-3, all = stemTime((stem->to - stem->from) / (double)stem->data->rate), done = stem->done;
    return std::min(std::max(done, std::min(spent / all, done + 0.04)), 0.99);
  }
  bool SeqScreen::stemHeldLong() const
  {
    const double h = stem ? (double)stem->held : 0;
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return h > 0 && t.tv_sec + t.tv_nsec * 1e-9 - h > 3;
  }
  std::shared_ptr<smp::Data> SeqScreen::stemSum(int mask) const
  {
    std::shared_ptr<smp::Data> d(new smp::Data(stemOut[0]->channels, stemOut[0]->rate, stemOut[0]->frames));
    for (int i = 0; i < 4; i++) if (mask >> i & 1) for (size_t k = 0; k < d->raw.size(); k++) d->raw[k] += stemOut[i]->raw[k];
    d->measure();
    return d;
  }
  // In giro, finche' non si tocca di nuovo
  void SeqScreen::stemHear(int mask)
  {
    if (!mask || mask == stemHearing) { engine->stopPreview(), stemHearing = 0; return; }
    smp::DataRef d;
    if (mask & (mask - 1)) engine->stopPreview(), stemOld[0] = stemMix, stemMix = d = stemSum(mask);
    else for (int i = 0; i < 4; i++) if (mask == 1 << i) d = stemOut[i];
    smp::Play p;
    memset(&p, 0, sizeof p);
    p.data = d.get(), p.end = d->frames, p.loop = smp::Forward, p.beat = stemHas.beat;
    p.level = 1, p.sustain = 1, p.decay = 1, p.release = 0.01f, p.bus = smp::ToMaster;
    engine->preview(p, 1);
    stemHearing = mask;
  }
  bool SeqScreen::stemAction(Groove *g, int k)
  {
    if (k < SmOpen || k >= SmEnd) return false;
    if (k == SmOpen) { stemOpen(); return true; }
    if (k == SmTrim) { setPage(Trim); return true; }
    if (k == SmStop) { if (stem) stem->stop = true; return true; }
    if (k == SmStart) { stemStart(); return true; }
    if (k == SmBack) { stemAsk = !stemOut[0]; return true; }
    if (stem || stemAsk || !stemOut[0]) return true;
    int mask = 0;
    for (int i = 0; i < 4; i++) mask |= stemKeep[i] << i;
    if (k >= SmKeep && k < SmKeep + 4) { stemKeep[k - SmKeep] = !stemKeep[k - SmKeep]; if (stemHearing & (stemHearing - 1)) stemHear(0); return true; }
    if (k >= SmHear && k < SmHear + 4) { stemHear(1 << (k - SmHear)); return true; }
    if (k == SmAgain) { stemHear(0), stemWish = stemHas, stemAsk = true; return true; }
    if (!mask) { say("CHOOSE AT LEAST ONE PART"); return true; }
    if (k == SmAll) { stemHear(mask); return true; }
    if (k == SmTogether) { stemOne = !stemOne; return true; }
    if (k != SmSamples && k != SmProgram) return true;
    std::vector<std::pair<std::string, smp::DataRef>> v;
    if (stemOne)
    {
      std::string n;
      for (int i = 0; i < 4; i++) if (stemKeep[i]) n += (n.empty() ? "" : "+") + std::string(stemFiles[i]);
      v.push_back({stemHas.name + " " + n, mask & (mask - 1) ? smp::DataRef(stemSum(mask)) : stemOut[mask == 1 ? 0 : mask == 2 ? 1 : mask == 4 ? 2 : 3]});
    }
    else for (int i = 0; i < 4; i++) if (stemKeep[i]) v.push_back({stemHas.name + " " + stemFiles[i], stemOut[i]});
    size_t bytes = 0;
    for (auto &q : v) bytes += q.second->bytes();
    if (kit->freeMemory() < bytes) { say("NOT ENOUGH FREE MEMORY: REMOVE SOME SAMPLES"); return true; }
    int to = -1;
    if (k == SmProgram && (to = kit->freeProgram()) < 0) { say("ALL THE PROGRAMS ARE IN USE"); return true; }
    stemHear(0);
    kit->parts(v, stemHas.kind, stemHas.at, stemHas.beat, to);
    if (to < 0) { say(v.size() == 1 ? "1 NEW SAMPLE IN THE PROJECT" : "%d NEW SAMPLES IN THE PROJECT", (int)v.size()); return true; }
    if (isSampler(s.program)) g->setProgram(FirstDrum + to), g->state(s), selectPad(g, 0);
    say("ON PADS 1-%d OF %s", (int)v.size(), kit->state().programs[to].name.c_str());
    return true;
  }

  void SeqScreen::drawStems(Groove *)
  {
    char a[200];
    const StemWish &h = stem || stemAsk ? stemWish : stemHas;
    const double sec = h.data ? (h.to - h.from) / (double)h.data->rate : 0;
    fill(16, 60, 1248, 44, Panel);
    label(28, 63, 13, Dim, "STEMS");
    label(28, 79, 19, Text, h.data ? h.name.c_str() : "-", 0, 900);
    label(1252, 74, 18, Dim, h.data ? timeText(sec).c_str() : "", 2);
    static const bool lit[6] = {false};
    const bool some = !stem && !stemAsk && stemOut[0];
    if (!some)
    {
      fill(16, 112, 1248, 616, Well);
      if (stem)
      {
        const double spent = (SDL_GetTicks() - stemAt) * 1e-3, all = stemTime(sec), done = stem->done, shown = stemShown();
        const bool hold = stemHeldLong();
        snprintf(a, sizeof a, "%d%%", (int)(shown * 100));
        label(640, 250, 60, Text, a, 1);
        fill(340, 340, 600, 12, Panel2), fill(340, 340, (int)(600 * shown), 12, Amber);
        const double rate = done > 0.1 ? spent / done : all, left = std::max(rate * (1 - shown), 5.0);
        snprintf(a, sizeof a, "ABOUT %s TO GO", aboutTime(left).c_str());
        label(640, 372, 20, Dim, hold ? "WAITING: THE MUSIC NEEDS THE PROCESSOR" : a, 1);
        if (hold) label(640, 402, 17, Amber, "It goes on by itself when there is room. Under a heavy ER-301 patch it may never come: make the patch lighter, or split later.", 1);
        else if (stem->pace != Full) label(640, 402, 17, Amber, "SLOWER, TO LEAVE ROOM FOR THE MUSIC", 1);
        label(640, 440, 17, Dim, "You can keep playing, and go to other pages.", 1);
        button(540, 490, 200, 64, "STOP", SmStop, Danger);
      }
      else
      {
        label(640, 170, 30, Text, "SPLIT THIS SOUND INTO ITS PARTS", 1);
        label(640, 216, 20, Dim, "DRUMS,  BASS,  VOCALS,  and OTHER: everything else.", 1);
        const bool fits = sec >= 0.5 && sec <= 60;
        if (!h.data) snprintf(a, sizeof a, "CHOOSE A SAMPLE IN TRIM FIRST");
        else if (fits) snprintf(a, sizeof a, "IT WILL TAKE ABOUT %s", aboutTime(stemTime(sec)).c_str());
        else snprintf(a, sizeof a, sec < 1 ? "TOO SHORT: IT NEEDS A LOOP OR A PHRASE" : "ONE MINUTE AT MOST: MOVE START AND END IN TRIM");
        label(640, 272, 26, fits ? Amber : Red, a, 1);
        if (!stemError.empty()) label(640, 320, 20, Red, stemError.c_str(), 1);
        if (fits) button(520, 360, 240, 84, "START", SmStart, Green);
        int y = 486;
        for (const char *t : {"It works from START to END, as a loop: the end and the beginning are heard as one continuous sound.",
                              "You can keep playing meanwhile. If the music needs the processor, this slows down or waits.",
                              "The parts are not perfect: how clean they are depends a lot on the recording. Added together, they give back the original.",
                              "Your sample does not change: the parts are new samples."})
          label(640, y, 17, Dim, t, 1), y += 28;
        if (stemOut[0]) button(520, 640, 240, 52, "LAST RESULT", SmBack, Panel2);
      }
      const char *kn[6] = {0, 0, 0, 0, 0, "TRIM"};
      static const int codes[] = {0, 0, 0, 0, 0, SmTrim};
      keys(kn, lit, codes, 6);
      return;
    }
    const double at = stemHearing ? engine->position(stemHearing & (stemHearing - 1) ? stemMix.get() : stemOut[stemHearing == 1 ? 0 : stemHearing == 2 ? 1 : stemHearing == 4 ? 2 : 3].get()) : -1;
    float top = 0.05f;
    for (int i = 0; i < 4; i++) { float lo, hi; stemOut[i]->range(0, stemOut[i]->frames, lo, hi); top = std::max(top, std::max(hi, -lo)); }
    for (int i = 0; i < 4; i++)
    {
      const int y = 116 + i * 124, H = 114, X = 250, W = 840;
      const bool on = stemKeep[i], loud = stemHearing >> i & 1;
      fill(16, y, 1248, H, Panel);
      fill(24, y + 10, 210, H - 20, on ? Amber : Panel2);
      label(129, y + 26, 26, on ? Ink : Dim, stemNames[i], 1);
      if (stemLevel[i] < -60) snprintf(a, sizeof a, "SILENT");
      else snprintf(a, sizeof a, "%.0f dB", stemLevel[i]);
      label(129, y + 64, 16, on ? Ink : Dim, (std::string(on ? "KEEP   " : "LEAVE OUT   ") + a).c_str(), 1);
      hot(16, y, 226, H, Action, SmKeep + i);
      fill(X, y + 8, W, H - 16, Well);
      const int N = W / 2, half = (H - 20) / 2, mid = y + H / 2;
      std::vector<SDL_Point> &w = stemWave[i];
      if (w.empty())
        for (int k = 0; k < N; k++)
        {
          const int f = stemOut[i]->frames, f0 = (int)((int64_t)f * k / N), f1 = std::max(f0 + 1, (int)((int64_t)f * (k + 1) / N));
          float lo, hi;
          stemOut[i]->range(f0, std::min(f1 + 1, f), lo, hi);
          w.push_back({(int)(-hi / top * half), (int)(-lo / top * half)});
        }
      for (int k = 0; k < N; k++) fill(X + k * 2, mid + w[k].x, 2, std::max(1, w[k].y - w[k].x), on ? Teal : Dim);
      if (loud && at >= 0) fill(X + (int)(at / stemOut[i]->frames * W), y + 8, 2, H - 16, Amber);
      hot(X, y, W, H, Action, SmHear + i);
      button(1104, y + 18, 148, H - 36, stemHearing == 1 << i ? "STOP" : "HEAR", SmHear + i, Panel2, stemHearing == 1 << i);
    }
    button(16, 620, 360, 56, stemOne ? "MAKE ONE SAMPLE: ON" : "MAKE ONE SAMPLE: OFF", SmTogether, Panel2, stemOne);
    label(392, 628, 16, Dim, stemOne ? "The parts you keep become one sample, mixed as they were: for example, all but the vocals." : "Each part you keep becomes a sample of its own. Play them together, and you hear the original.");
    label(392, 652, 16, Dim, "Touch a name to keep it or leave it out. Loop and TEMPO LOCK come from the original.");
    const char *kn[6] = {stemHearing & (stemHearing - 1) ? "SILENCE" : "HEAR THEM", "TO SAMPLES", "NEW PROGRAM", 0, "DO IT AGAIN", "TRIM"};
    static const int codes[] = {SmAll, SmSamples, SmProgram, 0, SmAgain, SmTrim};
    const bool sound[6] = {(stemHearing & (stemHearing - 1)) != 0};
    keys(kn, sound, codes, 6);
  }
