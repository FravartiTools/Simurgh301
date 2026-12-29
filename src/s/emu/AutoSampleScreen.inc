// Pagina AUTOSAMPLE: uno strumento, dentro o fuori la MPC, registrato nota per nota in un keygroup. Si apre da RECORD. Incluso da SeqScreen.cpp
  static const float asTimes[] = {0.05f, 0.1f, 0.2f, 0.3f, 0.5f, 0.75f, 1, 1.5f, 2, 2.5f, 3, 4, 5, 6, 8, 10, 12, 15, 20, 25, 30};


  static std::string asKey(int n) { return fog::text(fog::Root, (float)n); }
  static std::string asTime(float s) { char a[16]; snprintf(a, sizeof a, s < 1 ? "%.0f ms" : "%g s", s < 1 ? s * 1000 : s); return a; }

  std::vector<int> SeqScreen::asPrograms(Groove *g) const
  {
    // Cio' che suona a tastiera nella sequenza, poi le otto voci KEY dell'ER-301
    std::vector<int> v;
    for (int i = 0; i < MaxTracks; i++)
    {
      TrackView t;
      g->trackView(i, t);
      const int p = t.program;
      if (isMelodic(p) && !isMidi(p) && !isKey(p) && !isCv(p) && (t.notes || i == s.track) && std::find(v.begin(), v.end(), p) == v.end()) v.push_back(p);
    }
    for (int i = 1; i <= Voices; i++) v.push_back(i);
    return v;
  }
  // Un program che suona dentro si registra dal suo canale del mixer, effetti compresi
  void SeqScreen::asFollow()
  {
    typedef smp::Recorder R;
    if (!tape || asWhat != 1) return;
    const int p = asProgram, out = isSynth(p) && synth ? (int)synth->v[p - FirstSynth][bez::Out] : isFogg(p) && cloud ? (int)cloud->v[p - FirstFogg][fog::Out] : isKeygroup(p) && kit ? kit->state().programs[p - FirstDrum].out : 0;
    tape->source = isKey(p) ? (int)R::Er12 : out >= 1 && out <= mix::Channels ? R::Channel1 + out - 1 : (int)R::Master;
  }
  void SeqScreen::asOpen(Groove *g)
  {
    if (!tape || !kit) return;
    if (!asBox)
    {
      asBox.reset(new smp::AutoSampler(*tape));
      asBox->play = [this](int n, int v) { asPlay(n, v); };
      asBox->room = [this] { return (double)kit->freeMemory(); };
    }
    // Si parte da cio' che la traccia sta suonando
    if (!asBox->running() && asBox->state() != smp::AutoSampler::Done)
    {
      midi::Hub *h = midi::Hub::current();
      if (isMidi(s.program)) { const midi::Slot q = h->slot(s.program - FirstMidi); asWhat = 0, asPort = q.port, asChannel = q.channel; if (!smp::Recorder::physical(tape->source)) tape->source = smp::Recorder::InLR; }
      else if (isMelodic(s.program)) asWhat = 1, asProgram = s.program, asFollow();
      if (asPort.empty()) { const std::vector<std::string> p = h->known(); asPort = p.empty() ? "DIN A" : p[0]; }
    }
    setPage(Samp);
    focus = FAsWhat;
    (void)g;
  }
  void SeqScreen::asPlay(int note, int v)
  {
    Groove *g = od::GrooveTask::current();
    if (asWhat == 0) midi::Hub::current()->direct(asPort, asChannel, note, v);
    else if (asWhat == 1 && g) g->strike(asProgram, note, v / 127.0f);
  }
  std::string SeqScreen::asTitle() const
  {
    const std::string base = !asName.empty() ? asName : asWhat == 1 ? (isKey(asProgram) ? "ER-301 " + std::to_string(asProgram) : programLabel(asProgram)) : asWhat == 2 ? "By Hand" : "Auto " + asPort.substr(0, 10);
    // Un nome gia' usato, da un keygroup o dai suoi sample, prende un numero: due giri non si confondono mai
    std::string n = base;
    for (int k = 2; kit && kit->named(n); k++) n = base + " " + std::to_string(k);
    return n;
  }
  smp::AutoPlan SeqScreen::asPlan() const
  {
    smp::AutoPlan p = asSet;
    p.mono = recMono || smp::Recorder::mono(tape->source), p.inputs = smp::Recorder::physical(tape->source), p.manual = asWhat == 2;
    if (p.manual) p.velocities = 1;
    return p;
  }
  void SeqScreen::asService(Groove *g, float peak)
  {
    if (!asBox) return;
    smp::AutoSampler &a = *asBox;
    if (asTest && SDL_GetTicks() > asTest) { asTest = 0; asPlay(asTestNote, 0); g->strikeEnd(); }
    if (asHear && SDL_GetTicks() > asHear) asHear = 0, engine->stopPreview();
    if (!a.running()) return;
    if (s.playing) { a.error = "STOPPED: THE SEQUENCER STARTED", a.stop(); }
    const bool one = a.changed;
    a.tick(SDL_GetTicks() / 1000.0, peak);
    if (a.running()) return;
    g->strikeEnd();
    const smp::AutoPlan &p = a.plan();
    std::string why = a.error;
    bool mute = false;
    for (auto &q : a.steps()) mute |= q.state == smp::AutoTake::Silent;
    if (a.takes.empty()) say("%s", !why.empty() ? why.c_str() : mute ? "NOTHING WAS HEARD" : "STOPPED");
    else if (a.changed && !one)
    {
      a.changed = false;
      const int note = a.steps()[a.at()].note, layer = a.steps()[a.at()].layer;
      std::vector<smp::AutoTake> t = a.takes;
      smp::level(t, p.match);
      bool ok = false;
      for (const smp::AutoTake &q : t) if (q.note == note && q.layer == layer && a.steps()[a.at()].state != smp::AutoTake::Silent) ok = kit->replace(asMade, asMadeName, p, q);
      say(ok ? "%s DONE AGAIN" : "%s: NOTHING HEARD, THE OLD ONE STAYS", asKey(note).c_str());
      asWaveOf = -1;
    }
    else
    {
      smp::level(a.takes, p.match);
      asMade = kit->build(asMadeName, p, a.takes);
      int bad = 0;
      for (auto &q : a.steps()) bad += q.state == smp::AutoTake::Silent || q.state == smp::AutoTake::Clipped;
      if (asMade < 0) say("%s", kit->error.c_str()), kit->error.clear();
      else if (!why.empty()) say("%s", why.c_str());
      else if (bad) say("READY, BUT CHECK %d OF THEM", bad);
      else say("READY  %s", asMadeName.c_str());
      printf("live: autosample: %d samples, floor %.4f, %s\n", (int)a.takes.size(), a.floor(), why.empty() ? "complete" : why.c_str()), fflush(stdout);
      asPick = 0;
      for (size_t i = a.steps().size(); i-- > 0;) if (a.steps()[i].state > 0 && a.steps()[i].state != 9) asPick = (int)i;
      asWaveOf = -1;
    }
  }
  bool SeqScreen::asChange(Groove *g, int f, int d)
  {
    if (f < FAsWhat || f >= FAsEnd || !d) return false;
    if (!asBox || asBox->running()) { say("STOP FIRST"); return true; }
    const int one = d > 0 ? 1 : -1;
    smp::AutoPlan &p = asSet;
    auto time = [&](float &t) { int k = 0; const int n = sizeof asTimes / sizeof *asTimes; while (k < n - 1 && asTimes[k] < t - 1e-4f) k++; t = asTimes[std::min(std::max(k + one, 0), n - 1)]; };
    // Altre note, o un altro strumento: il giro di prima e' chiuso, il suo keygroup resta
    if (f != FAsHold && f != FAsTail && f != FAsTopVel && f != FAsLoop) asBox->clear(), asMade = -1, asPick = 0;
    switch (f)
    {
    case FAsWhat:
      asWhat = std::min(std::max(asWhat + one, 0), 2);
      if (asWhat == 1) { const std::vector<int> v = asPrograms(g); if (std::find(v.begin(), v.end(), asProgram) == v.end()) asProgram = v[0]; asFollow(); }
      else if (!smp::Recorder::physical(tape->source)) tape->source = smp::Recorder::InLR;
      break;
    case FAsWho:
      if (asWhat == 1)
      {
        const std::vector<int> v = asPrograms(g);
        const int k = (int)(std::find(v.begin(), v.end(), asProgram) - v.begin());
        asProgram = v[std::min(std::max((k < (int)v.size() ? k : 0) + d, 0), (int)v.size() - 1)], asFollow();
      }
      else if (!asWhat)
      {
        const std::vector<std::string> v = midi::Hub::current()->known();
        const int k = (int)(std::find(v.begin(), v.end(), asPort) - v.begin());
        if (!v.empty()) asPort = v[std::min(std::max((k < (int)v.size() ? k : 0) + one, 0), (int)v.size() - 1)];
      }
      break;
    case FAsChannel: asChannel = std::min(std::max(asChannel + d, 0), 15); break;
    case FAsFrom: p.from = std::min(std::max(p.from + d, 0), 127), p.to = std::max(p.to, p.from); break;
    case FAsTo: p.to = std::min(std::max(p.to + d, 0), 127), p.from = std::min(p.from, p.to); break;
    case FAsEvery: p.every = std::min(std::max(p.every + d, 1), 24); break;
    case FAsHold: time(p.hold); break;
    case FAsTail: time(p.tail); break;
    case FAsVels: p.velocities = std::min(std::max(p.velocities + one, 1), (int)smp::Layers); break;
    case FAsTopVel: p.loudest = std::min(std::max(p.loudest + d, 1), 127); break;
    case FAsLoop: p.loop = !p.loop; break;
    case FAsMatch: p.match = !p.match; break;
    }
    return true;
  }
  const int *SeqScreen::asRow(int &n) const
  {
    static const int asTop[6] = {FAsWhat, FAsWho, FAsChannel, FRecSource, FRecChannels, FRecGain}, asMid[8] = {FAsFrom, FAsTo, FAsEvery, FAsHold, FAsTail, FAsVels, FAsTopVel, FAsLoop};
    for (int x : asTop) if (x == focus) { n = 6; return asTop; }
    n = 8;
    return asMid;
  }
  bool SeqScreen::asKeys(Groove *g, int j, int e, int pm, const int *q)
  {
    if (page() != Samp || !asBox) return false;
    if (e) asAction(g, AsGo);
    if (pm) { if (asBox->state() == smp::AutoSampler::Done) asPick = std::min(std::max(asPick + (pm > 0 ? 1 : -1), 0), std::max((int)asBox->steps().size() - 1, 0)); else change(g, FAsWho, pm); }
    if (j && focus != FNone) change(g, focus, j);
    int n;
    const int *r = asRow(n);
    int at = 0;
    for (int i = 0; i < n; i++) if (r[i] == focus) at = i;
    for (int i = 0; i < 4; i++)
    {
      const int k = at / 4 * 4 + i;
      if (!q[i] || k >= n) continue;
      acc[i] += q[i] * 0.12f;
      if (const int c = (int)acc[i]) acc[i] -= c, focus = r[k], change(g, r[k], c);
    }
    return true;
  }
  bool SeqScreen::asAction(Groove *g, int k)
  {
    if (k < AsOpen || k >= AsEnd) return false;
    if (k == AsOpen) { asOpen(g); return true; }
    if (!asBox || !kit || !tape) return true;
    smp::AutoSampler &a = *asBox;
    typedef smp::AutoSampler A;
    const auto hush = [&] { if (asTest) asTest = 0, asPlay(asTestNote, 0), g->strikeEnd(); asHear = 0; kit->stopAudition(); engine->stopPreview(); };
    // Tutto cio' che serve prima di far suonare qualcosa
    const auto ready = [&] {
      if (s.playing) { say("STOP THE SEQUENCER FIRST"); return false; }
      if (asWhat == 0) { const std::vector<std::string> v = midi::Hub::current()->ports(); if (std::find(v.begin(), v.end(), asPort) == v.end()) { say("%s IS NOT CONNECTED", asPort.c_str()); return false; } }
      return true;
    };
    if (k >= AsCell) { if (a.state() == A::Done) asPick = std::min(k - AsCell, (int)a.steps().size() - 1); return true; }
    switch (k)
    {
    case AsGo:
      if (a.running()) { a.stop(); say("STOPPED: WHAT IS DONE IS KEPT"); break; }
      {
        const smp::AutoPlan p = asPlan();
        const int n = (int)p.notes().size();
        if (!ready()) break;
        if (n > smp::Pads) { say("%d NOTES: A KEYGROUP HOLDS %d", n, (int)smp::Pads); break; }
        if (kit->freeProgram(true) < 0) { say("ALL THE KEYGROUPS ARE IN USE"); break; }
        // Quello che non ci sta si sa prima di cominciare
        if (!p.manual && p.bytes((int)globalConfig.sampleRate) > kit->freeMemory()) { say("NOT ENOUGH MEMORY: FEWER OR SHORTER NOTES"); break; }
        hush();
        asMade = -1, asWaveOf = -1, asMadeName = asTitle();
        if (!a.start(p, (int)globalConfig.sampleRate)) say("STOP THE RECORDING FIRST");
      }
      break;
    case AsTest:
      if (a.running() || !ready()) break;
      if (asWhat == 2) { say("PLAY YOUR INSTRUMENT AND WATCH THE LEVEL"); break; }
      if (asTest) { hush(); break; }
      hush();
      asTestNote = (asSet.from + asSet.to) / 2;
      asPlay(asTestNote, asSet.loudest);
      asTest = SDL_GetTicks() + (uint32_t)(asSet.hold * 1000) + 1;
      break;
    case AsAgain:
      if (a.running()) { a.again(); break; }
      if (a.state() != A::Done || asMade < 0 || !ready()) break;
      if (kit->state().programs[asMade].name != asMadeName || !kit->used(asMade)) { say("THAT KEYGROUP IS NOT THERE ANY MORE"); break; }
      hush();
      { const smp::AutoPlan p = asPlan(); if (a.redo(asPick, &p)) break; }
      say("STOP THE RECORDING FIRST");
      break;
    case AsSkip: a.skip(); break;
    case AsHear:
      if (a.running() || asMade < 0 || asPick >= (int)a.steps().size()) break;
      for (int z = 0; z < smp::Pads; z++)
        if (!kit->pad(asMade, z).empty() && (int)kit->pad(asMade, z).v[smp::KeyRoot] == a.steps()[asPick].note)
        {
          hush();
          smp::Play p = kit->play(asMade, z);
          p.bus = smp::ToMaster;
          engine->preview(p, asSet.velocities > 1 ? a.plan().velocity(a.steps()[asPick].layer) / 127.0f : 1);
          asHear = SDL_GetTicks() + (a.plan().loop ? 6000 : 30000);
        }
      break;
    case AsTrack:
      if (a.running() || asMade < 0) break;
      g->setProgram(FirstDrum + asMade);
      say("TRACK %02d PLAYS %s", s.track + 1, asMadeName.c_str());
      break;
    case AsMatch: if (!a.running()) asSet.match = !asSet.match; break;
    case AsName: if (a.running()) break; keyboard = true, keyboardFor = 14, text = asTitle().substr(0, 16); break;
    }
    return true;
  }

  void SeqScreen::drawAutoSample(Groove *g)
  {
    if (!asBox || !kit || !tape) return;
    typedef smp::Recorder R;
    typedef smp::AutoSampler A;
    A &m = *asBox;
    char a[200];
    const bool live = m.running(), done = m.state() == A::Done, in = R::physical(tape->source);
    const smp::AutoPlan p = live || done ? m.plan() : asPlan(), next = asPlan();
    static const char *what[] = {"MIDI OUT", "INSIDE", "BY HAND"};
    field(16, 62, 210, FAsWhat, "WHAT PLAYS", what[asWhat], 22);
    field(234, 62, 250, FAsWho, asWhat ? "PROGRAM" : "PORT", asWhat == 2 ? "YOU" : asWhat ? programLabel(asProgram).c_str() : asPort.c_str(), 22);
    field(492, 62, 112, FAsChannel, "CHANNEL", asWhat ? "-" : std::to_string(asChannel + 1).c_str(), 24);
    field(612, 62, 270, FRecSource, "RECORD FROM", sourceText(tape->source).c_str(), 22);
    field(890, 62, 150, FRecChannels, "CHANNELS", next.mono ? "MONO" : "STEREO", 22);
    snprintf(a, sizeof a, "%+d dB", recGain);
    field(1048, 62, 216, FRecGain, "INPUT GAIN", in ? a : "-", 24);
    const std::string v[] = {asKey(asSet.from), asKey(asSet.to), std::to_string(asSet.every) + (asSet.every > 1 ? " KEYS" : " KEY"), asTime(asSet.hold), asTime(asSet.tail), asWhat == 2 ? "1" : std::to_string(asSet.velocities), asWhat == 2 ? "-" : std::to_string(asSet.loudest), asSet.loop ? "ON" : "OFF"};
    static const char *n8[] = {"FROM", "TO", "EVERY", "HOLD", "TAIL, AT MOST", "VELOCITIES", "LOUDEST", "LOOP"};
    for (int i = 0; i < 8; i++) field(16 + i * 157, 130, 149, FAsFrom + i, n8[i], v[i].c_str(), 24);

    // Il programma dei lavori
    const int notes = (int)next.notes().size(), all = notes * next.velocities;
    const double sec = next.seconds(), mb = next.bytes((int)globalConfig.sampleRate) / 1048576, room = kit->freeMemory() / 1048576.0;
    fill(16, 198, 306, 48, Panel);
    label(26, 203, 13, Dim, "NAME: TOUCH TO CHANGE IT");
    label(26, 219, 20, Text, live ? asMadeName.c_str() : asTitle().c_str(), 0, 286);
    hot(16, 198, 306, 50, Action, AsName);
    button(330, 198, 262, 48, asSet.match ? "VOLUME: ALL THE SAME" : "VOLUME: AS PLAYED", AsMatch, Panel2, asSet.match);
    if (live)
    {
      int left = 0;
      for (auto &q : m.steps()) left += q.state == -1 || q.state == -2;
      const int t = (int)(left * (p.hold + p.tail + 0.35));
      snprintf(a, sizeof a, "%d OF %d TO GO%s", left, (int)m.steps().size(), "");
      label(608, 202, 20, Text, a);
      snprintf(a, sizeof a, p.manual ? "AT YOUR OWN PACE" : "%d:%02d AT MOST", t / 60, t % 60);
      label(608, 226, 15, Dim, a);
    }
    else
    {
      snprintf(a, sizeof a, next.velocities > 1 ? "%d NOTES X %d = %d SAMPLES" : "%d NOTES", notes, next.velocities, all);
      label(608, 202, 20, notes > smp::Pads ? Red : Text, a);
      snprintf(a, sizeof a, "%d:%02d AND %.0f MB AT MOST, OF %.0f MB FREE", (int)sec / 60, (int)sec % 60, mb, room);
      label(608, 226, 15, mb > room ? Red : Dim, a);
    }
    const bool mon = tape->monitor && in;
    button(1048, 198, 216, 48, !in ? "HEARD IN THE MIX" : mon ? "MONITOR: ON" : "MONITOR: OFF", SMonitor, in ? Panel2 : Panel, mon);

    // Le note: una colonna ciascuna, una riga per velocity
    std::vector<A::Step> plan = m.steps();
    if (!live && !done) { plan.clear(); for (int n : next.notes()) for (int l = 0; l < next.velocities; l++) plan.push_back({n, l, -1}); }
    const int rows = std::max(p.velocities, 1), cols = std::max((int)plan.size() / rows, 1);
    if (cols <= smp::Pads)
    {
      const float w = std::min(1248.0f / cols, 156.0f);
      const int h = rows > 1 ? 104 / rows : 84;
      for (size_t i = 0; i < plan.size(); i++)
      {
        const A::Step &q = plan[i];
        const int c = (int)i / rows, x = 16 + (int)(c * w), ww = std::max((int)((c + 1) * w) - (int)(c * w) - 3, 2), y = 256 + (rows - 1 - q.layer) * h;
        const bool on = done && (int)i == asPick;
        const uint32_t k = q.state == -2 ? Red : q.state == -3 ? mix(Teal, Panel2, 90) : q.state == smp::AutoTake::Good ? Teal : q.state == smp::AutoTake::Clipped ? Amber : q.state == smp::AutoTake::Silent ? mix(Red, Panel2, 130) : Panel2;
        fill(x, y, ww, h - 3, k);
        if (on) frame(x - 1, y - 1, ww + 2, h - 1, Text), frame(x, y, ww, h - 3, Ink);
        if (ww >= 34 && (rows == 1 || h > 40 || !q.layer)) label(x + ww / 2, y + (h - 3) / 2 - 9, ww > 54 ? 18 : 13, q.state == smp::AutoTake::Good || q.state == smp::AutoTake::Clipped ? Ink : q.state == -2 ? OnRed : Text, asKey(q.note).c_str(), 1);
        if (done) hot(x, y, (int)w + 1, h, Action, AsCell + (int)i);
      }
    }
    // Quella scelta, o l'ultima finita: si vedono attacco, coda e loop
    int show = done ? asPick : -1;
    if (live) for (size_t i = 0; i < m.takes.size(); i++) for (size_t k = 0; k < plan.size(); k++) if (plan[k].note == m.takes[i].note && plan[k].layer == m.takes[i].layer) show = std::max(show, (int)k);
    const int X = 16, Y = 368, H = 104, mid = Y + H / 2;
    fill(X, Y, 1248, H, Well);
    const smp::AutoTake *t = 0;
    if (show >= 0 && show < (int)plan.size()) for (auto &q : m.takes) if (q.note == plan[show].note && q.layer == plan[show].layer) t = &q;
    if (t && t->data)
    {
      const smp::Data &d = *t->data;
      if (asWaveOf != show || (int)asWave.size() != 624)
      {
        asWaveOf = show, asWave.resize(624);
        for (int i = 0; i < 624; i++) { float lo, hi; d.range((int)((int64_t)d.frames * i / 624), (int)((int64_t)d.frames * (i + 1) / 624) + 1, lo, hi); asWave[i] = {(short)(std::min(hi, 1.0f) * 48), (short)(std::max(lo, -1.0f) * 48)}; }
      }
      auto at = [&](int f) { return X + (int)((int64_t)f * 1248 / d.frames); };
      if (t->loopAt >= 0) fill(at(t->loopAt), Y, std::max(at(t->loopEnd) - at(t->loopAt), 2), H, Panel2);
      for (int i = 0; i < 624; i++) fill(X + i * 2, mid - asWave[i].first, 2, std::max(asWave[i].first - asWave[i].second, 1), Teal);
      if (t->loopAt >= 0) fill(at(t->loopAt), Y, 2, H, Amber), fill(at(t->loopEnd), Y, 2, H, Amber), label(at(t->loopAt) + 8, Y + 6, 13, Amber, "LOOP");
      const char *how = t->loopAt < 0 ? (p.loop ? "NO GOOD LOOP FOUND" : "") : t->likeness > 0.97f ? "LOOP: SMOOTH" : t->likeness > 0.85f ? "LOOP: GOOD" : "LOOP: LISTEN TO IT";
      snprintf(a, sizeof a, "%s%s   %s   %.1f dB   %s", asKey(t->note).c_str(), rows > 1 ? (" v" + std::to_string(t->layer + 1)).c_str() : "", timeText(d.frames / (double)d.rate).c_str(), 20 * log10f(std::max(t->peak * (in ? 1 : mix::Mixer::ErScale), 1e-5f)), how);
      label(1254, Y + 6, 15, Text, a, 2);
    }
    else if (done && show >= 0 && show < (int)plan.size())
      label(640, mid - 12, 20, Dim, plan[show].state == smp::AutoTake::Silent ? "NOTHING WAS HEARD ON THIS NOTE: DO IT AGAIN" : plan[show].state == 9 ? "SKIPPED" : "TOUCH A NOTE TO SEE IT", 1);
    else
      label(640, mid - 12, 18, Dim, live ? "" : asWhat == 2 ? "THE SCREEN TELLS YOU WHICH NOTE TO PLAY, AND WAITS UNTIL IT HEARS IT" : asWhat ? "THE CHANNEL IS RECORDED AFTER ITS EFFECTS AND FADER" : "TEST PLAYS ONE NOTE: SET THE LEVEL SO THAT IT STAYS OUT OF THE RED", 1);

    for (int c = 0; c < 2; c++)
    {
      const float x = recMeter[c], db = x > 1e-4f ? 20 * log10f(x) : -80;
      const int w = (int)(std::min(std::max((db + 60) / 60, 0.0f), 1.0f) * 1248), y = 480 + c * 11;
      fill(X, y, 1248, 9, Well);
      fill(X, y, std::min(w, 1123), 9, Teal);
      if (w > 1123) fill(X + 1123, y, w - 1123, 9, in ? Red : Amber);
    }

    // Comandi
    const int st = m.state(), now = m.at() >= 0 && m.at() < (int)plan.size() ? m.at() : 0;
    std::string big = "START", small = "or push the jog wheel";
    if (live)
    {
      const std::string k = plan.empty() ? "" : asKey(plan[now].note) + (rows > 1 ? " v" + std::to_string(plan[now].layer + 1) : "");
      small = "TOUCH TO STOP. What is done is kept";
      big = st == A::Listening ? "LISTENING TO THE SILENCE" : st == A::Finishing ? "FINISHING" : p.manual ? (st == A::Holding || st == A::Tail || st == A::Closing ? "I HEAR " + k : st == A::Arming ? "PLAY " + k : "WAIT...") : st == A::Tail ? k + "   TAIL" : st == A::Settling ? k + "   WAITING FOR SILENCE" : k;
    }
    fill(16, 510, 540, 112, live ? Red : Panel2);
    if (!live) frame(16, 510, 540, 112, Red);
    label(286, 534, big.size() > 16 ? 26 : 36, live ? OnRed : Text, big.c_str(), 1, 520);
    label(286, 586, 15, live ? OnRed : Dim, small.c_str(), 1);
    hot(16, 510, 540, 112, Action, AsGo);
    if (live && p.manual) button(572, 510, 228, 112, "PREVIOUS AGAIN", AsAgain, Panel2), button(808, 510, 228, 112, "SKIP THIS NOTE", AsSkip, Panel2);
    else if (!live)
    {
      const bool made = done && asMade >= 0;
      button(572, 510, 228, 112, asTest ? "STOP THE NOTE" : "TEST", AsTest, Panel2, asTest != 0);
      button(808, 510, 228, 52, "PLAY THIS NOTE", AsHear, made ? Panel2 : Panel);
      button(808, 570, 228, 52, "RECORD IT AGAIN", AsAgain, made ? Panel2 : Panel);
      snprintf(a, sizeof a, "PUT ON TRACK %02d", s.track + 1);
      button(1044, 510, 220, 112, a, AsTrack, made ? Green : Panel);
    }
    label(16, 636, 15, Dim, "HOLD: how long each key stays down. TAIL: how long to wait after it; when the sound is over, it goes on by itself.");
    label(16, 660, 15, Dim, asSet.loop ? "LOOP ON: long notes go on for as long as you hold them. For plucked or percussive sounds, turn it OFF." : "LOOP OFF: every note plays once, as recorded. Right for plucked and percussive sounds.");
    label(16, 684, 15, Dim, asWhat == 1 ? "The program plays without its scale: the scale of the track is applied later, when you play the keygroup." : asWhat == 2 ? "The sound can be shorter than HOLD. Play one note at a time, and let it fade." : "The notes go out on this port and channel only. The scale is not sent: it is applied later, when you play the keygroup.");
    static const char *names[] = {"RECORD", "PROGRAM", "SAMPLES", "MIXER", "MAIN", "SILENCE"};
    static const bool lit[] = {false, false, false, false, false, false};
    static const int codes[] = {0, SProg, SLoad, 0, 0, SHush};
    keys(names, lit, codes);
    hits[hits.size() - 6].kind = hits[hits.size() - 3].kind = hits[hits.size() - 2].kind = Tab;
    hits[hits.size() - 6].a = Rec, hits[hits.size() - 3].a = Mix, hits[hits.size() - 2].a = Main;
    (void)g;
  }
