// Pagina AUDIO: la linea del tempo di una traccia AUDIO. Sta al posto di GRID e PROGRAM quando la traccia e' audio. Incluso da SeqScreen.cpp
  static const int CY = 146, CH = 372, CI = 526;                                  // riquadro delle onde; riga dei valori

  int SeqScreen::audioAt(int ch) const
  {
    for (int i = 0; reel && i < smp::Reel::Slots; i++) if (reel->strip[i].out == ch + 1) return i;
    return -1;
  }
  bool SeqScreen::fed(int ch) const { return (kit && kit->feeds(ch)) || audioAt(ch) >= 0 || synthAt(ch) >= 0 || cloudAt(ch) >= 0; }
  std::string SeqScreen::feederName(int ch, int *more) const
  {
    int n = 0;
    const int who = kit ? kit->feeder(ch, &n) : -1, a = audioAt(ch), z = synthAt(ch), y = cloudAt(ch);
    if (more) *more = n + (who >= 0 && a >= 0) + (z >= 0 && (who >= 0 || a >= 0)) + (y >= 0 && (who >= 0 || a >= 0 || z >= 0));
    return who >= 0 ? kit->state().programs[who].name : a >= 0 ? reel->label(a) : z >= 0 ? synth->nameOf(z) : y >= 0 ? cloud->nameOf(y) : "";
  }

  void SeqScreen::openReel(const std::string &dir)
  {
    if (reel || !(reel = od::MixerTask::reel())) return;
    int want = 3;                                    // sempre multicore; la variabile serve solo alle prove
    if (const char *e = getenv("ER301_CORES")) want = atoi(e);
    crew::cores = want > 1 ? 3 : 1;
    reelDir = dir + "Audio", reelFile = dir + "audio.txt";
    reel->folder = dir.substr(0, dir.size() - 1);
    reel->who = od::GrooveTask::current();
    reel->ahead = [](void *w, seq::AudioWant *o, int m) { return ((Groove *)w)->ahead(o, m); };
    reel->start();
    reel->load(reelFile);
    projects.reel = reel, projects.reelDir = reelDir, projects.reelFile = reelFile;
  }
  void SeqScreen::saveReel() { if (reel && reel->dirty && !reel->saving() && !reel->save(reelFile)) printf("live: audio tracks: NOT SAVED\n"), fflush(stdout); }

  // A ogni giro dello schermo: un file sempre pronto per la traccia scelta, il canale nel mixer, i problemi
  void SeqScreen::audioService(Groove *g)
  {
    if (!reel) return;
    audioLanded();
    const std::string e = reel->error();
    if (!e.empty()) printf("live: audio tracks: %s\n", e.c_str()), fflush(stdout), say("%s", e.c_str());
    if (reel->late() != audioLate && SDL_GetTicks() - audioLateAt > 5000)
    {
      printf("live: audio tracks: the drive was late, %d blocks since start\n", reel->late()), fflush(stdout);
      if (reel->late() - audioLate > 20) say("THE DRIVE IS TOO SLOW");
      audioLate = reel->late(), audioLateAt = SDL_GetTicks();
    }
    const int was = audioState;
    audioState = reel->state();
    if (was == smp::Reel::Rolling && audioState != smp::Reel::Rolling) printf("live: audio tracks: recorded %.1f s\n", reel->seconds()), fflush(stdout), clipPick = -1;
    if (!isAudio(s.program)) { reel->watch = -1; if (!g->taping()) g->offerTake(0, 0); return; }
    const int slot = s.program - FirstAudio;
    smp::Reel::Strip &q = reel->strip[slot];
    if (!q.out && kit)                               // la prima volta: un canale del mixer tutto suo
    {
      q.out = kit->openChannel();
      reel->changed();
    }
    const bool in = smp::Recorder::physical(q.source);
    if (!g->taping()) reel->aim = slot;
    reel->watch = in && (q.monitor == smp::Reel::MonitorOn || (q.monitor == smp::Reel::MonitorRec && s.rec)) ? slot : -1;
    reel->prepare(projects.current().empty() ? reelDir : projects.dirOf(projects.current()) + "/audio");
    g->offerTake(reel->ready(), in ? std::max(0, LiveAudio_latency() + reel->offset) : 0);
  }

  void SeqScreen::audioPick(Groove *g, int d)
  {
    static ClipView v[1024];
    const int n = g->clips(v, 1024);
    if (!n) return;
    if (clipPick < 0)
      for (clipPick = 0; clipPick + 1 < n && v[clipPick].end <= s.tick; clipPick++) {}
    else clipPick = std::min(std::max(clipPick + d, 0), n - 1);
    if (v[clipPick].clip.tick < viewFrom || v[clipPick].clip.tick >= viewTo)
    {
      int bar = 0;
      while (bar + 1 < s.bars && g->barStart(bar + 1) <= v[clipPick].clip.tick) bar++;
      viewBar = std::min(std::max(bar, 0), std::max(0, s.bars - span())), follow = false;
    }
  }
  int SeqScreen::audioSnap(Groove *g, int t) const
  {
    if (s.tcOff || shift) return t;
    int bar = 0;
    while (bar + 1 < s.bars && g->barStart(bar + 1) <= t) bar++;
    const int a = g->barStart(bar), k = std::max(s.step, 1);
    return std::min(a + (t - a + k / 2) / k * k, g->barStart(bar + 1));
  }
  void SeqScreen::audioEdit(Groove *g, int field, int64_t samples, float db)
  {
    if (clipPick < 0) audioPick(g, 0);
    const int at = g->clipEdit(clipPick, field, samples, db);
    if (at >= 0) clipPick = at;
  }

  bool SeqScreen::audioChange(Groove *g, int f, int d)
  {
    if (f < FAudIn || f >= FAudEnd || !d || !reel || !isAudio(s.program)) return false;
    smp::Reel::Strip &q = reel->strip[s.program - FirstAudio];
    const int one = d > 0 ? 1 : -1, ms = (int)globalConfig.sampleRate / 1000, grid = (int)(std::max(s.step, 1) * g->perTick() + .5);
    typedef smp::Recorder R;
    switch (f)
    {
    case FAudIn:
      if (g->taping()) break;
      for (int n = abs(d); n > 0; n--)
      {
        int to = q.source + one;
        auto silent = [&](int k) { const int c = k - R::Channel1; return c >= 0 && c < mix::Channels && ((od::MixerTask::current()->strip[c].input == mix::NoInput && !fed(c)) || c + 1 == q.out); };
        while (to >= 0 && to < R::NSources && silent(to)) to += one;
        if (to < 0 || to >= R::NSources) break;
        q.source = to;
      }
      break;
    case FAudMode: if (!g->taping()) q.stereo = !q.stereo; break;
    case FAudGain: q.gain = std::min(std::max(q.gain + d, -24), 24); break;
    case FAudMon: q.monitor = std::min(std::max(q.monitor + one, 0), 2); break;
    case FAudOut: q.out = std::min(std::max(q.out + d, 1), (int)smp::Buses); break;
    case FAudZoom: audioZoom = std::min(std::max(audioZoom + one, 0), 10); return true;
    case FAudLate: reel->offset = std::min(std::max(reel->offset + d * (shift ? 1 : 24), -4800), 4800); break;
    case FClipStart: audioEdit(g, Groove::ClipStart, (int64_t)d * (shift || s.tcOff ? ms : grid)); return true;
    case FClipEnd: audioEdit(g, Groove::ClipEnd, (int64_t)d * (shift || s.tcOff ? ms : grid)); return true;
    case FClipIn: audioEdit(g, Groove::ClipIn, (int64_t)d * (shift ? 1 : 5) * ms); return true;
    case FClipOut: audioEdit(g, Groove::ClipOut, (int64_t)d * (shift ? 1 : 5) * ms); return true;
    case FClipGain: audioEdit(g, Groove::ClipGain, 0, d * (shift ? .1f : .5f)); return true;
    }
    reel->changed();
    return true;
  }
  bool SeqScreen::audioAction(Groove *g, int k)
  {
    if (k < AuCut || k > AuToPool || !isAudio(s.program)) return false;
    switch (k)
    {
    case AuCut:
    {
      const int at = g->clipCut(audioSnap(g, s.tick));
      if (at < 0) say("PUT THE CURSOR INSIDE A SECTION");
      else clipPick = at;
      break;
    }
    case AuDelete: if (!g->clipDelete(clipPick)) say("TOUCH A SECTION FIRST"); else clipPick = -1; break;
    case AuCopy: say(g->clipCopy(clipPick) < 0 ? "TOUCH A SECTION FIRST" : "SECTION COPIED"); break;
    case AuPaste: { const int at = g->clipPaste(audioSnap(g, s.tick)); if (at < 0) say("COPY A SECTION FIRST"); else clipPick = at; break; }
    case AuImport: showSamples = false; setPage(Files); break;
    case AuPool: audioPool(g); break;
    case AuToPool: audioLift(g); break;
    case AuFit: audioFit = !audioFit; break;
    case AuRename: keyboard = true, keyboardFor = 11, text = reel->label(s.program - FirstAudio); break;
    }
    return true;
  }
  // Un file del disco sulla traccia: al cursore, o mentre suona all'inizio della battuta
  void SeqScreen::audioImport(Groove *g, const std::string &path)
  {
    if (g->taping()) { say("STOP RECORDING FIRST"); return; }
    if (kit) kit->stopAudition();
    std::string e;
    const int id = reel->add(path, e);
    smp::Reel::Take t;
    if (!id || !reel->take(id, t)) { say("%s", e.c_str()); return; }
    const int at = s.playing ? g->barStart(s.bar) : std::min(audioSnap(g, s.tick), g->barStart(s.bars) - 1);
    const double over = at + t.frames / g->perTick() - g->barStart(s.bars);
    const int bar = g->barStart(s.bars) - g->barStart(s.bars - 1), more = over > 1 ? (int)ceil((over - 1) / bar) : 0;
    bool cut = more > 0;
    if (cut && audioFit) cut = !g->insertEmpty(s.bars, std::min(more, MaxBars - s.bars)) || more > MaxBars - s.bars;
    clipPick = g->clipAdd(id, 0, t.frames, at);
    printf("live: audio tracks: imported %s, %.1f s\n", path.c_str(), t.frames / (double)globalConfig.sampleRate), fflush(stdout);
    setPage(Grid);
    if (cut) say("LONGER THAN THE SEQUENCE");
    else say("IMPORTED AT BAR %d", s.bar + 1);
  }
  // Un sample del progetto: il suo file, o una copia se esiste solo in memoria
  void SeqScreen::audioPool(Groove *g)
  {
    const smp::Sample *q = kit ? kit->sample(picked()) : 0;
    if (!q || !q->data) { say("CHOOSE A SAMPLE"); return; }
    const float beat = q->beat;                      // un sample bloccato arriva bloccato
    auto lock = [&] { if (beat > 0 && clipPick >= 0) { const int at = g->clipLock(clipPick, beat); if (at >= 0) clipPick = at; } };
    if (!q->edited && !q->file.empty()) { clipPick = -1; audioImport(g, q->file); lock(); return; }
    const std::string dir = reel->recordDir();
    mkdir(dir.c_str(), 0755);
    std::string stem = Projects::clean(q->name), to = dir + "/" + stem + ".wav";
    for (int n = 2; !access(to.c_str(), F_OK); n++) to = dir + "/" + stem + " " + std::to_string(n) + ".wav";
    if (!smp::writeWav(to, *q->data)) { say("CANNOT WRITE THE AUDIO FILE"); return; }
    clipPick = -1;
    audioImport(g, to);
    lock();
  }
  // La strada inversa: la sezione scelta, come si sente (tagli, livello, dissolvenze), copiata tra i sample del progetto
  void SeqScreen::audioLift(Groove *g)
  {
    static ClipView v[1024];
    const int n = g->clips(v, 1024);
    if (!kit) return;
    if (lift) { say("STILL COPYING THE LAST ONE"); return; }
    if (clipPick < 0 && n == 1) clipPick = 0;
    if (clipPick < 0 || clipPick >= n) { say("TOUCH A SECTION FIRST"); return; }
    const Clip &c = v[clipPick].clip;
    smp::Reel::Take t;
    if (!reel->take(c.take, t) || t.missing) { say("FILE MISSING"); return; }
    if (t.live) { say("WAIT: THE FILE IS NOT FINISHED YET"); return; }
    if (c.length() * 4 * t.channels > (int64_t)kit->freeMemory()) { say("NOT ENOUGH MEMORY: CHOOSE A SHORTER SECTION"); return; }
    lift.reset(new Lift);
    lift->path = t.path, lift->name = reel->label(s.program - FirstAudio), lift->project = projects.current();
    lift->beat = c.beat, lift->from = c.from, lift->to = c.to, lift->in = c.in, lift->out = c.out, lift->gain = c.gain;
    auto run = [](void *p) -> void * { Lift &l = *(Lift *)p; l.data = smp::readPart(l.path, l.from, l.to, l.in, l.out, l.gain, l.error); l.done = true; return 0; };
    if (pthread_create(&lift->thread, 0, run, lift.get())) { lift.reset(); say("CANNOT COPY NOW"); return; }
    say("COPYING TO THE SAMPLES...");
  }
  void SeqScreen::audioLanded(bool wait)
  {
    if (!lift || (!lift->done && !wait)) return;
    pthread_join(lift->thread, 0);
    const std::unique_ptr<Lift> l(std::move(lift));
    if (l->project != projects.current() || !kit) return;                          // intanto si e' aperto un altro progetto
    if (!l->data) { say("%s", l->error.c_str()); return; }
    const int id = kit->record(l->name, l->data, -1, -1);
    if (l->beat > 0) kit->lockTempo(id, (float)(l->beat / 60.0 * l->data->frames / l->data->rate), 0, l->data->frames);      // bloccato resta bloccato
    poolPick = (int)kit->state().samples.size() - 1, showSamples = true;           // e' gia' scelto: SAMPLES e TRIM si aprono li'
    printf("live: audio tracks: %.1f s copied to the samples\n", l->data->frames / (double)l->data->rate), fflush(stdout);
    say("IN SAMPLES: %s", kit->sample(id)->name.c_str());
  }
  // Tasti, jog e Q-Link quando la pagina e' AUDIO. Vero = non c'e' altro da fare
  bool SeqScreen::audioKeys(Groove *g, int j, int e, int pm, int copy, const int *q)
  {
    if (!reel || !isAudio(s.program) || (page() != Grid && page() != Prog)) return false;
    if (e) focus = FNone;
    if (copy) audioAction(g, copy > 1 ? AuPaste : AuCopy);
    if (deleteKey.exchange(0)) audioAction(g, AuDelete);
    if (pm) audioPick(g, pm);
    if (j)
    {
      if (focus != FNone) change(g, focus, j);
      else if (shift || s.playing) scroll(g, viewBar + j);
      else
      {
        g->moveCursor(j);
        g->state(s);
        if (s.bar < viewBar || s.bar >= viewBar + span()) viewBar = s.bar / span() * span();
      }
    }
    static const int what[] = {FClipStart, FClipEnd, FClipIn, FClipOut};
    for (int i = 0; i < 4; i++)
      if (q[i])
      {
        acc[i] += q[i] * (i < 2 && !shift && !s.tcOff ? 0.1f : 0.4f);
        if (int n = (int)acc[i]) acc[i] -= n, audioChange(g, what[i], n);
      }
    return true;
  }

  // phase: 0 giu', 1 si muove, 2 su. f.a = pezzo, f.b = 1 sposta, 2 inizio, 3 fine, 4 niente sotto, 5 due dita
  void SeqScreen::audioTouch(Groove *g, Finger &f, int x, int y, int phase)
  {
    static ClipView v[1024];
    const int n = g->clips(v, 1024);
    if (phase == 0)
    {
      for (Finger &o : fingers)
        if (&o != &f && o.on && o.kind == ClipArea)
        {
          o.b = f.b = 5, pinch0 = std::max(60.0f, fabsf((float)o.x - x)), gridZoom = audioZoom;
          gridBar = viewBar + (std::min(std::max((o.x + x) / 2 - GX, 0), GW - 1) * span()) / GW;
          return;
        }
      const int t = tickAt(x);
      f.a = -1, f.b = 4, f.lastTick = t, focus = FNone;
      for (int i = 0; i < n; i++)
        if (t >= v[i].clip.tick && t < v[i].end) f.a = i;
      if (clipPick >= 0 && clipPick < n)             // i bordi del pezzo scelto si prendono anche da poco fuori
      {
        const int a = xOf(v[clipPick].clip.tick), b = xOf((int)v[clipPick].end);
        if (abs(x - b) < 16 && b - a > 48) { f.a = clipPick, f.b = 3; return; }
        if (abs(x - a) < 16 && b - a > 48) { f.a = clipPick, f.b = 2; return; }
      }
      if (f.a >= 0) f.b = 1, clipPick = f.a;
      else clipPick = -1;
      return;
    }
    if (f.b == 5)
    {
      if (phase == 1)
        for (Finger &o : fingers)
          if (&o != &f && o.on && o.kind == ClipArea && o.b == 5)
          {
            const int z = std::min(std::max(gridZoom - (int)lrintf(log2f(std::max(fabsf((float)o.x - x), 20.0f) / pinch0) * 1.3f), 0), 10);
            if (z != audioZoom) audioZoom = z, viewBar = std::min(gridBar / span() * span(), std::max(0, s.bars - span())), follow = false;
          }
      return;
    }
    const bool moved = abs(x - f.x0) > 10;
    if (phase == 2 && !moved && !s.playing && (f.b == 4 || f.b == 1)) g->locate(std::min(audioSnap(g, f.lastTick), g->barStart(s.bars) - 1));
    if (phase != 2 || !moved || f.a < 0 || f.a >= n) return;
    const Clip &c = v[f.a].clip;
    const double per = c.per(g->perTick());
    if (f.b == 1) { const int at = g->clipMove(f.a, audioSnap(g, std::max(0, c.tick + tickAt(x) - f.lastTick))); if (at >= 0) clipPick = at; }
    else if (f.b == 2) audioEdit(g, Groove::ClipStart, (int64_t)((audioSnap(g, tickAt(x)) - c.tick) * per), 0);
    else if (f.b == 3) audioEdit(g, Groove::ClipEnd, (int64_t)((audioSnap(g, tickAt(x)) - c.tick) * per) - c.length(), 0);
  }

  void SeqScreen::drawAudio(Groove *g)
  {
    if (!reel) return;
    char a[96];
    const int slot = s.program - FirstAudio;
    smp::Reel::Strip &q = reel->strip[slot];
    viewUpdate(g);
    trackBox(60);
    static const char *mons[] = {"OFF", "WITH REC", "ON"};
    const bool in = smp::Recorder::physical(q.source);
    snprintf(a, sizeof a, "%+d dB", q.gain);
    const std::string zoomed = span() >= s.bars ? "ALL" : std::to_string(span()) + (span() > 1 ? " BARS" : " BAR");
    struct { int f; const char *n; std::string t; int ww; } fs[] = {{FAudIn, "RECORD FROM", sourceText(q.source), 214}, {FAudMode, "TRACK", q.stereo ? "STEREO" : "MONO", 104}, {FAudGain, "INPUT GAIN", in ? a : "-", 104},
                                                                    {FAudMon, "HEAR THE INPUT", in ? mons[q.monitor] : "-", 134}, {FAudOut, "GOES TO", outText(q.out), 134}, {FAudLate, "REC OFFSET", "", 92}, {FAudZoom, "ZOOM", zoomed, 108}};
    snprintf(a, sizeof a, "%+.1f ms", reel->offset * 1000.0 / globalConfig.sampleRate);
    fs[5].t = a;
    int x = 350;
    for (auto &k : fs)
    {
      const bool on = focus == k.f;
      fill(x, 60, k.ww, 48, on ? Panel2 : Panel);
      if (on) frame(x, 60, k.ww, 48, Amber);
      label(x + 8, 65, 12, on ? Amber : Dim, k.n);
      label(x + 8, 80, 19, Text, k.t.c_str(), 0, k.ww - 12);
      hot(x, 60, k.ww, 48, Field, k.f);
      x += k.ww + 4;
    }
    drawTime(g);

    // Riquadro: battute, poi i pezzi
    fill(GX, CY, GW, CH, Well);
    for (int b = viewBar; b <= std::min(viewBar + span(), s.bars); b++)
    {
      const int bx = xOf(g->barStart(b));
      if (span() <= 64 || b % 16 == 0) fill(bx, CY, 1, CH, BarLine);
      if (span() <= 8 && b < s.bars) for (int k = 1, m = g->signature(b).num, d = g->signature(b).beatTicks(); k < m; k++) fill(xOf(g->barStart(b) + k * d), CY, 1, CH, Fine);
    }
    static ClipView v[1024];
    int n = g->clips(v, 1023);
    const bool live = g->tapeView(v[n]);
    if (live) n++;
    const double per = g->perTick();
    const Finger *held = 0;
    for (const Finger &f : fingers) if (f.on && f.kind == ClipArea && f.a >= 0 && f.b >= 1 && f.b <= 3 && abs(f.x - f.x0) > 10) held = &f;
    for (int i = 0; i < n; i++)
    {
      Clip c = v[i].clip;
      double end = v[i].end;
      const bool rec = live && i == n - 1, on = i == clipPick && !rec;
      if (held && held->a == i)                      // mentre si trascina si vede dove andrebbe
      {
        if (held->b == 1) { const int t = audioSnap(g, std::max(0, c.tick + tickAt(held->x) - held->lastTick)); end += t - c.tick, c.tick = t; }
        else if (held->b == 2) { const int t = std::min(audioSnap(g, tickAt(held->x)), (int)end - 20); const double own = c.per(per); const int64_t d = std::max((int64_t)((t - c.tick) * own), -c.from); c.from += d, c.tick += (int)(d / own); }
        else end = std::max(audioSnap(g, tickAt(held->x)), c.tick + 20);
      }
      if (end <= viewFrom || c.tick >= viewTo) continue;
      const int x0 = std::max(xOf(c.tick), GX), x1 = std::min(xOf((int)std::min(end, 2e9)), GX + GW), mid = CY + 26 + (CH - 26) / 2, tall = (CH - 50) / 2;
      const uint32_t kind = rec ? Red : on ? Amber : programColor(s.program);
      fill(x0, CY, std::max(x1 - x0 - 1, 2), CH, mix(kind, Well, on ? 60 : 36));
      fill(x0, CY, std::max(x1 - x0 - 1, 2), 24, mix(kind, Well, on ? 200 : 110));
      smp::Reel::Take t;
      const bool known = reel->take(c.take, t);
      if (x1 - x0 > 60) label(x0 + 8, CY + 4, 14, on ? Ink : Text, rec ? "RECORDING" : !known || t.missing ? "FILE MISSING" : t.path.substr(t.path.rfind('/') + 1).c_str(), 0, x1 - x0 - 14);
      const double wide = (viewTo - viewFrom) * c.per(per) / GW;                  // campioni per pixel
      for (int px = x0; px < x1; px += 2)
      {
        const double at = c.from + (px - xOf(c.tick)) * wide;
        float lo, hi;
        if (!reel->shape(c.take, (int64_t)at, (int64_t)(at + 2 * wide), lo, hi)) continue;
        float k = c.gain;
        const double p = at - c.from, left = c.length() - p;
        if (c.in && p < c.in) k *= std::max(p, 0.0) / c.in;
        if (c.out && left < c.out) k *= std::max(left, 0.0) / c.out;
        const int up = (int)(std::min(hi * k, 1.0f) * tall), dn = (int)(std::max(lo * k, -1.0f) * tall);
        fill(px, mid - up, 2, std::max(up - dn, 1), kind);
      }
      if (on)
      {
        frame(x0, CY, std::max(x1 - x0 - 1, 2), CH, Amber);
        if (x1 - x0 > 48) fill(x0, mid - 30, 7, 60, Amber), fill(x1 - 8, mid - 30, 7, 60, Amber);     // maniglie
      }
    }
    if (!n) label(GX + GW / 2, CY + CH / 2 - 14, 20, Dim, "NOTHING HERE YET:  REC, THEN PLAY,  OR IMPORT A FILE", 1);
    hot(GX, CY, GW, CH, ClipArea);
    if (s.tick >= viewFrom && s.tick < viewTo) fill(xOf(s.tick), CY - 4, 3, CH + 8, s.playing ? (s.rec ? Red : Text) : Amber);

    // A sinistra: livello dell'ingresso
    label(16, CY, 13, Dim, "INPUT");
    for (int c = 0; c < 2; c++)
    {
      audioLevel[c] = std::max(reel->level[c].exchange(0), audioLevel[c] * .85f);
      const int xx = 20 + c * 44, h = CH - 40;
      const float db = 20 * log10f(std::max(audioLevel[c], 1e-5f));
      const int up = (int)(std::min(std::max((db + 60) / 60, 0.0f), 1.0f) * h);
      fill(xx, CY + 22, 36, h, Well);
      fill(xx, CY + 22 + h - up, 36, up, db > -1 ? Red : db > -12 ? Amber : Teal);
      label(xx + 18, CY + 26 + h, 12, Dim, c ? "R" : "L", 1);
    }

    // Il pezzo scelto
    const bool some = clipPick >= 0 && clipPick < (live ? n - 1 : n);
    const Clip *c = some ? &v[clipPick].clip : 0;
    auto secs = [&](int64_t f) { return some ? timeText(f / (double)globalConfig.sampleRate) : std::string("-"); };
    if (some) { int bar = 0; while (bar + 1 < s.bars && g->barStart(bar + 1) <= c->tick) bar++; const int in2 = c->tick - g->barStart(bar); snprintf(a, sizeof a, "%d.%d.%03d", bar + 1, in2 / g->signature(bar).beatTicks() + 1, in2 % g->signature(bar).beatTicks()); }
    field(16, CI, 246, FClipStart, "START   Q1", some ? a : "-");
    field(266, CI, 246, FClipEnd, "LENGTH   Q2", secs(some ? c->length() : 0).c_str());
    field(516, CI, 246, FClipIn, "FADE IN   Q3", secs(some ? c->in : 0).c_str());
    field(766, CI, 246, FClipOut, "FADE OUT   Q4", secs(some ? c->out : 0).c_str());
    snprintf(a, sizeof a, some && c->gain > 0 ? "%+.1f dB" : some ? "SILENT" : "-", some ? 20 * log10f(std::max(c->gain, 1e-5f)) : 0);
    field(1016, CI, 248, FClipGain, "LEVEL", a);

    // Stato
    const int Y = 596;
    fill(16, Y, 1248, 130, Panel);
    if (g->taping())
    {
      snprintf(a, sizeof a, "RECORDING   %d:%04.1f", (int)(reel->seconds() / 60), fmod(reel->seconds(), 60));
      label(36, Y + 18, 34, Red, a);
      label(36, Y + 70, 17, Dim, "It stops by itself at the end of the sequence, or of the loop, and plays back at once. REC again: stop here, keep playing.");
    }
    else if (s.rec)
    {
      snprintf(a, sizeof a, "READY TO RECORD FROM %s", sourceText(q.source).c_str());
      label(36, Y + 18, 28, Red, a);
      label(36, Y + 70, 17, Dim, s.countIn ? "Press PLAY or PLAY START: one bar of count-in, then it records." : "Press PLAY or PLAY START: it records right away.");
    }
    else
    {
      label(36, Y + 14, 17, Text, "Touch a section to choose it, drag it to move it, drag its edges to trim it. Two fingers zoom. SHIFT, or T.C. OFF: off the grid.");
      label(36, Y + 44, 17, Dim, "CUT divides at the cursor. The files on the drive never change: sections only point to them, and UNDO brings everything back.");
      label(36, Y + 74, 17, Dim, "Sound keeps its own speed when the tempo changes. With TEMPO LOCK the section you chose follows it, speed and pitch together.");
    }
    if (some && c->beat > 0) snprintf(a, sizeof a, "TEMPO LOCK: %.1f BPM", c->beat), label(1248, Y + 74, 17, Amber, a, 2);
    const int made = reel->importing();
    if (made >= 0) snprintf(a, sizeof a, "CONVERTING THE FILE TO 48 kHz   %d%%", made), label(1248, Y + 100, 15, Amber, a, 2);
    else if (audioState == smp::Reel::Closing) label(1248, Y + 100, 15, Amber, "WRITING THE FILE...", 2);
    static const char *names[] = {"CUT", "DELETE", "COPY", "PASTE", "RENAME", "MIXER", "AUTO", "IMPORT", "TO SAMPLES", "TEMPO LOCK"};
    const bool lit[] = {false, false, false, false, false, false, false, false, false, some && c->beat > 0};
    static const int codes[] = {AuCut, AuDelete, AuCopy, AuPaste, AuRename, AuMixer, AOpen, AuImport, AuToPool, TlOpen};
    keys(names, lit, codes, 10);
  }
