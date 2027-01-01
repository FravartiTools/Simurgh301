  // Le pagine del campionatore: PROGRAM, TRIM / CHOP e SAMPLES. Fa parte di SeqScreen.cpp.

  static const int WX = 16, WW = 1248, WY = 112, WH = 326, MY = 444, MH = 28;      // forma d'onda e mappa
  // Riga con cursore: nome breve di un tempo
  static std::string timeText(double seconds)
  {
    char a[32];
    snprintf(a, sizeof a, seconds < 1 ? "%.1f ms" : "%.3f s", seconds < 1 ? seconds * 1000 : seconds);
    return a;
  }

  // ---------------------------------------------------------------- comune

  std::string SeqScreen::slotName(int n) const { return isZones() ? "ZONE " + std::to_string(n + 1) : padName(n); }
  bool SeqScreen::toAll(int) const
  {
    if (!isZones())
      return editAll;
    return editZones;
  }
  // La zona accanto, in ordine di tasti
  void SeqScreen::stepZone(int d)
  {
    const smp::Program &g = kit->state().programs[drumOf()];
    auto place = [&](int i) { return (int)g.pad[i].v[smp::KeyLow] * 100000 + (int)g.pad[i].v[smp::KeyRoot] * 100 + i; };
    int best = -1;
    for (int i = 0; i < smp::Pads; i++)
      if (!g.pad[i].empty() && i != curZone && (place(i) > place(curZone)) == (d > 0) && (best < 0 || (place(i) < place(best)) == (d > 0)))
        best = i;
    if (best >= 0)
      curZone = best;
  }

  void SeqScreen::openKit(const std::string &dir)
  {
    if (kit || !(engine = od::MixerTask::sampler()))
      return;
    tape = od::MixerTask::recorder();
    kit = projects.kit = new smp::Kit(*engine);
    libAt = libDir = dir + "Programs";
    mkdir(libDir.c_str(), 0755);
    kit->open(dir + "sampler.txt", dir + "Sampler");
    const char *m = getenv("ER301_MEDIA");
    mediaRoot = m ? m : "/media";
    browseFile = dir + "browse.txt";
    folder = mediaRoot;
    if (FILE *f = fopen(browseFile.c_str(), "r"))
    {
      char line[1024];
      if (fgets(line, sizeof line, f))
      {
        line[strcspn(line, "\r\n")] = 0;
        folder = line;
      }
      fclose(f);
    }
    size_t n = 0, wave = 0;
    for (auto &i : kit->state().samples)
      n++, wave += i.second.missing;
    printf("live: sampler: %d samples in the project\n", (int)n);
    fflush(stdout);
  }

  std::string SeqScreen::outText(int o) const
  {
    static const char *n[] = {"MASTER", "SUB 1", "SUB 2", "SUB 3", "SUB 4", "OUT 1/2", "OUT 3/4", "OUT 5/6"};
    return !o ? "TRACK" : o <= smp::ToMaster ? "MIX CH " + std::to_string(o) : n[o - 1 - smp::ToMaster];
  }
  std::string SeqScreen::paramText(int p, float v) const
  {
    char a[32];
    static const char *picks[] = {"BY VELOCITY", "RANDOM", "ROUND ROBIN", "ALL TOGETHER", "MORPH"}, *waves[] = {"TRIANGLE", "SINE", "SAW UP", "SAW DOWN", "SQUARE", "RANDOM"};
    static const char *syncs[] = {"OFF", "4 BARS", "2 BARS", "1 BAR", "1/2", "1/4 DOT", "1/4", "1/4 TRI", "1/8 DOT", "1/8", "1/8 TRI", "1/16", "1/16 TRI", "1/32"};
    static const char *filters[] = {"OFF", "LOW PASS", "BAND PASS", "HIGH PASS"};
    switch (p)
    {
    case smp::Level:
      if (mix::Mixer::gain(v) == 0) return "OFF";
      snprintf(a, sizeof a, fabsf(mix::Mixer::dB(v)) < 0.05f ? "0 dB" : "%+.1f dB", mix::Mixer::dB(v));
      return a;
    case smp::Pan: { int n = (int)lrintf(v * 100); snprintf(a, sizeof a, n < 0 ? "L %d" : n ? "R %d" : "CENTER", abs(n)); return a; }
    case smp::Tune: snprintf(a, sizeof a, v ? "%+d" : "0", (int)v); return a;
    case smp::Fine: snprintf(a, sizeof a, v ? "%+d ct" : "0", (int)v); return a;
    case smp::CurveA: case smp::CurveD: case smp::CurveR: case smp::FCurveA: case smp::FCurveD: case smp::FCurveR: case smp::PCurveA: case smp::PCurveD: case smp::PCurveR:
    {
      const int n = (int)lrintf(v * 50);             // 0 esponenziale, 50 dritta, 100 logaritmica
      snprintf(a, sizeof a, n == 50 ? "50  LINEAR" : n < 50 ? "%d  EXP" : "%d  LOG", n);
      return a;
    }
    case smp::PitchAmount: { const float st = v * fabsf(v) * 48; snprintf(a, sizeof a, fabsf(v) < 1e-4f ? "0" : fabsf(st) < 0.1f ? "%+.3f st" : "%+.2f st", st); return a; }
    case smp::LayerPick: return picks[(int)v % 5];
    case smp::LfoShapeP: return waves[(int)v % 6];
    case smp::LfoSync: return syncs[(int)v % smp::LfoSyncs];
    case smp::LfoStart: return v ? "FREE" : "EVERY HIT";
    case smp::LfoRate:
      if (hasProg() && kit->pad(drumOf(), slot()).v[smp::LfoSync]) return "BY SYNC";
      snprintf(a, sizeof a, "%.2f Hz", 0.05f * powf(600, v));
      return a;
    case smp::LfoPitch: snprintf(a, sizeof a, v ? "%+.2f st" : "0", v * fabsf(v) * 12); return a;
    case smp::EnvAmount: case smp::VelCutoff: case smp::VelMorph: case smp::LfoLevel: case smp::LfoFilter: case smp::LfoPan: case smp::LfoMorph:
      snprintf(a, sizeof a, (int)lrintf(v * 100) ? "%+d%%" : "0%%", (int)lrintf(v * 100));
      return a;
    case smp::Attack: case smp::Decay: case smp::Release: case smp::FAttack: case smp::FDecay: case smp::FRelease: case smp::PAttack: case smp::PDecay: case smp::PRelease: case smp::LfoFade: return v ? timeText(v * v * v * 10) : "0";
    case smp::Filter: return filters[(int)v & 3];
    case smp::Cutoff: { float hz = 20 * powf(1000, v); snprintf(a, sizeof a, hz < 1000 ? "%.0f Hz" : "%.1f kHz", hz < 1000 ? hz : hz / 1000); return a; }
    case smp::Mode: return v ? "NOTE ON" : "ONE SHOT";
    case smp::MuteGroup: return v ? std::to_string((int)v) : "OFF";
    case smp::VoiceCount: return !v ? "POLY" : v == 1 ? "MONO" : std::to_string((int)v);
    case smp::Out: return outText((int)v);
    case smp::Reverse: return v ? "ON" : "OFF";
    case smp::KeyLow: case smp::KeyHigh: case smp::KeyRoot: return noteNames[(int)v % 12] + std::to_string((int)v / 12 - 1);
    case smp::LoopOut: return v ? "PLAY ON" : "KEEP LOOPING";
    }
    snprintf(a, sizeof a, "%d%%", (int)lrintf(v * 100));
    return a;
  }

  void SeqScreen::selectPad(Groove *g, int n)
  {
    n = std::min(std::max(n, 0), DrumPads - 1);
    if (isZones()) { curZone = n; return; }
    g->setBank(n / 16);
    g->pickNote(-1, n, true);
    g->state(s);
  }

  void SeqScreen::samplePage(int p)
  {
    if (page() == Menu)
      layerLoad = false, curLayer = 0;
    if (page() == Trim && p != Trim)
    {
      lazyEnd();
      trimData = 0;
      chopPads = false;
      trimPadId = -1;
      if (engine)
        engine->stop(smp::ChopProgram);              // un loop non resta acceso
    }
    if ((page() == Rec || page() == Samp) && p != Rec && p != Samp && tape)
      tape->watching = false;
    if (page() == Samp && p != Samp && asBox)
    {
      asBox->takes.clear();                          // la memoria torna al progetto; le note si possono ancora rifare
      if (asTest) asTest = 1;
    }
    if (p == Samp && tape)
      tape->watching = true;
    if (page() == Files && p != Files && kit)
    {
      kit->stopAudition();
      Groove *g = od::GrooveTask::current();
      if (g && !openInTrim && (p == Trim || p == Prog) && hasProg() && justLoaded >= 0 && kit->pad(drumOf(), slot()).empty())
        selectPad(g, justLoaded);                    // il pad appena caricato, non quello dopo ancora vuoto
      justLoaded = -1;
    }
    if (p == Midi)
      focus = FMidiSync;
    if (p == Prog && isMidi(s.program))
      focus = isMidiDrum(s.program) ? (int)FMidiNote : (int)FMidiPort;
    else if (p == Prog && !(focus >= FPar && focus < FPar + smp::NParams))
      focus = progTab == TLayers ? FLay + 10 * curLayer + 2 : progTab == TSample ? FPar + (isZones() ? smp::KeyLow : smp::Level) : progTab == TAmp ? FPar + smp::Attack : progTab == TFilter ? FPar + smp::Cutoff : progTab == TPitch ? FPar + smp::PitchAmount : progTab == TLfo ? FPar + smp::LfoRate : FPar + smp::Out;
    else if (p == Trim)
    {
      focus = chopping ? (int)FCurSlice : (int)FStart;
      trimPool = openInTrim > 0;
      trimPadId = -1;
      if (trimPool)
        trimTo(openInTrim);
      openInTrim = 0;
    }
    else if (p == Rec)
    {
      focus = FRecSource;
      if (tape)
        tape->watching = true;
    }
    else if (p == Files)
    {
      focus = FSample;
      if (entries.empty())
        openFolder(folder);
    }
  }

  // Dal thread del pannello
  bool SeqScreen::padHit(int pad, float v)
  {
    if (picking)
    {
      songPads = 16 * bank + pad + 1;
      return true;
    }
    if (page() == Song && !exporting)
    {
      Groove *g = od::GrooveTask::current();
      if (!g || g->active()) return false;           // mentre suona i pad suonano
      songPads = 16 * bank + pad + 1;
      return true;
    }
    if (page() != Trim || !engine)
      return false;                                  // altrove i pad sono della traccia
    if (!trimData)
      return true;
    if (!chopPads)
    {
      engine->toggle(smp::ChopProgram, pad, 1);
      return true;
    }
    if (lazy)
    {
      double at = engine->heard(trimData, 384);      // 384 = campioni tra il motore e l'uscita
      int k = lazyHits;
      lazyRing[k & 31] = (int)at;
      lazyHits = k + 1;
      return true;
    }
    engine->tap(smp::ChopProgram, bank * 16 + pad, 1);
    padSlice = bank * 16 + pad + 1;
    return true;
  }

  void SeqScreen::lazyEnd()
  {
    if (!lazy)
      return;
    lazy = false;
    lazyRun = 0;
    if (lazyMarks.size() > 1 && kit->sample(trimId) && kit->sample(trimId)->data)
    {
      std::sort(lazyMarks.begin(), lazyMarks.end());
      if (snapZero)
        for (int &m : lazyMarks)
          m = kit->snap(trimId, m, 0);
      lazyMarks.erase(std::unique(lazyMarks.begin(), lazyMarks.end()), lazyMarks.end());
      kit->setMarks(trimId, lazyMarks, kit->sample(trimId)->data->frames);
      curSlice = 1;
      say("%d SLICES", (int)kit->sample(trimId)->slices.size());
    }
    lazyMarks.clear();
    engine->stopPreview();
  }

  void SeqScreen::sampleService(Groove *g)
  {
    if (!kit)
      return;
    g->state(s);
    bank = s.bank;
    if (page() == Prog && progTab == TLayers && focus >= FLay && focus < FLay + 10 * smp::Layers)
      curLayer = (focus - FLay) / 10;
    if (int u = undoKey.exchange(0))
      action(g, u > 1 ? ERedo : EUndo);
    if (stopKey.exchange(0))
    {
      if (lazy)
        lazyEnd();
      else if (!s.playing)
      {
        engine->silence();
        if (midi::Hub *h = midi::Hub::current()) h->askPanic();
      }
    }
    if (isZones())
    {
      uint32_t n = 0;
      for (uint32_t h : s.hits) n += h;
      const int pr = drumOf(), note = s.padSelected;
      if (n != keysHit && (page() == Prog || page() == Files))
      {
        const int f = focus - FPar;
        if (learn && page() == Prog && f >= smp::KeyLow && f <= smp::KeyRoot)
        {
          kit->set(pr, curZone, f, note);
          say("%s: %s", smp::params[f].name, paramText(f, note).c_str());
        }
        else if (page() == Prog && !learn)
        {
          const float *v = kit->pad(pr, curZone).v;
          const int z = kit->zoneAt(pr, note);
          if (z >= 0 && (kit->pad(pr, curZone).empty() || note < v[smp::KeyLow] || note > v[smp::KeyHigh]))
            curZone = z;
        }
      }
      keysHit = n;
    }
    // Cambiando tra drum e keygroup la riga scelta puo' non esserci piu'
    if (page() == Prog && hasProg() && progTab != TLayers && focus >= FPar && !progRow(focus))
      focus = progRow(-1)[0];
    if (const mix::Mixer *m = od::MixerTask::current())
    {
      uint64_t busy = 0;
      for (int i = 0; i < mix::Channels; i++)
        busy |= (uint64_t)(m->strip[i].input != mix::NoInput || audioAt(i) >= 0 || synthAt(i) >= 0 || cloudAt(i) >= 0) << i;
      kit->taken = busy;
    }
    kit->poll();
    if (!kit->note.empty())
    {
      say("%s", kit->note.c_str());
      kit->note.clear();
      if (page() == Lib)
        libRefresh();
    }
    recService(g);
    if (!kit->error.empty())
    {
      printf("live: sampler: %s\n", kit->error.c_str());
      fflush(stdout);
      say("%s", kit->error.c_str());
      kit->error.clear();
    }
    unsigned full = 0;
    if (isDrums())
      for (int i = 0; i < 16; i++)
        full |= !kit->pad(drumOf(), s.bank * 16 + i).empty() << i;
    padFull = full;
    if (page() != Trim)
      return;
    if (curLayer && !trimPool && hasProg() && !kit->layer(drumOf(), slot(), curLayer).sample)
      curLayer = 0;                                  // il layer non c'e' (altro pad): si torna al primo
    // La pagina segue il pad scelto
    const int here = hasProg() ? s.program * 100 + slot() + curLayer * 100000 : -2;
    if (!hasProg() && !trimPool)
      trimPool = true, trimTo(trimId);
    if (trimPool && trimPadId != -1 && here != trimPadId && hasProg())
      trimPool = false;                              // colpito o scelto un altro pad: si torna a lui
    if (trimPool)
    {
      if (trimPadId == -1)
        fromPad = isDrums() ? slot() : 0;
      trimPadId = here;
      if (!kit->sample(trimId))
      {
        const std::vector<int> v = kit->ids();
        if (!v.empty()) trimTo(v[0]);
      }
    }
    else if (here != trimPadId || (hasProg() && kit->layer(drumOf(), slot(), curLayer).sample != trimId))
    {
      lazyEnd();
      const smp::Layer *p = hasProg() ? &kit->layer(drumOf(), slot(), curLayer) : 0;
      const int id = p ? p->sample : 0;
      const smp::Sample *q = kit->sample(id);
      if (!q || q->data || q->missing)
      {
        trimPadId = here;
        if (id != trimId || viewB <= 1)
          viewA = 0, viewB = q && q->data ? q->data->frames : 1;
        trimId = id;
        curSlice = p && p->slice ? p->slice : 1;
        fromPad = isDrums() ? slot() : 0;
        chopVersion = ~0u;
      }
    }
    const smp::Sample *q = kit->sample(trimId);
    const smp::Data *d = q ? q->data.get() : 0;
    if (d && (trimData != d || viewB > d->frames))    // l'audio e' stato modificato
      viewA = 0, viewB = d->frames, cutAt = std::min(cutAt, d->frames - 1);
    trimData = d;
    chopPads = chopping && d;
    if (q)
      curSlice = std::min(std::max(curSlice, 1), std::max(1, (int)q->slices.size()));
    if (chopVersion != kit->version)
      pushPads();
    // Il pad colpito sceglie la slice: START, END e i Q-Link lavorano subito su di lei
    if (const int n = padSlice.exchange(0))
      if (chopping && q && n <= (int)q->slices.size() && n != curSlice)
        showSlice(n, false);
    unsigned lit = 0;
    int on = -1;
    if (d && chopping)
      for (int i = 0; i < 16; i++)
      {
        const int n = s.bank * 16 + i;
        if (q->slices.empty() || n < (int)q->slices.size()) lit |= 1u << i;
        if (!q->slices.empty() && n + 1 == curSlice) on = i;
      }
    else if (d)
      lit = (1u << smp::Kit::NListens) - 1, on = engine->loopingPad(smp::ChopProgram);
    trimLit = lit;
    trimOn = on;
    // Tagli al volo: il primo colpo fa partire il sample, i successivi segnano una slice
    for (int n = lazyHits; lazySeen != n; lazySeen++)
    {
      const int at = lazyRing[lazySeen & 31];
      if (!lazy || !d)
        continue;
      if (!lazyRun)
      {
        int a, b;
        trimWhole(a, b);
        smp::Play p = kit->playSample(trimId);
        p.start = a, p.end = d->frames;
        engine->preview(p, 1);
        lazyMarks.assign(1, a);
        lazyRun = 1;
      }
      else if (at > lazyMarks.back() + d->rate / 100 && lazyMarks.size() < smp::MaxSlices)
        lazyMarks.push_back(at);
    }
    if (lazy && lazyRun)
    {
      const double p = engine->position(d);
      if (p >= 0)
        lazyRun = 2;
      else if (lazyRun == 2)                         // finito di suonare
        lazyEnd();
    }
  }

  // ------------------------------------------------------- valori e comandi

  bool SeqScreen::sampleChange(Groove *g, int f, int d, float fine)
  {
    if (f < FPar || !kit)
      return false;
    if (f == FSample)
    {
      if (page() == Files)
      {
        listPick() = std::min(std::max(listPick() + d, 0), std::max(0, listSize() - 1));
        if (autoPlay)
          listPlay(false);
      }
      return true;
    }
    if (f >= FRecSource && f <= FRecPad)
    {
      const int one = d > 0 ? 1 : -1;
      static const int bars[] = {0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32};
      if (f == FRecTo || f == FRecProgram || f == FRecPad)
      {
        // La destinazione si puo' cambiare anche mentre si registra
        if (f == FRecTo) recToPad = !recToPad;
        else if (f == FRecProgram) recProgram = std::min(std::max(recProgram + one, 0), DrumPrograms - 1);
        else recPadTo = std::min(std::max(recPadTo + d, 0), DrumPads - 1);
        return true;
      }
      if (!tape || tape->state() != smp::Recorder::Idle)
      {
        say("STOP THE RECORDING FIRST");
        return true;
      }
      switch (f)
      {
      case FRecSource:
      {
        // Si saltano i canali del mixer in cui non suona niente
        typedef smp::Recorder R;
        const mix::Mixer *m = od::MixerTask::current();
        auto silent = [&](int k) { const int c = k - R::Channel1; return c >= 0 && c < mix::Channels && m->strip[c].input == mix::NoInput && !fed(c); };
        int k = tape->source;
        for (int n = abs(d); n > 0; n--)
        {
          int to = k + one;
          while (to >= 0 && to < R::NSources && silent(to)) to += one;
          if (to < 0 || to >= R::NSources) break;
          k = to;
        }
        tape->source = k;
        break;
      }
      case FRecChannels: recMono = !recMono; break;
      case FRecGain: recGain = std::min(std::max(recGain + d, -24), 36); tape->gain = powf(10, recGain / 20.0f); break;
      case FRecStart: recStart = std::min(std::max(recStart + one, 0), smp::Recorder::NStarts - 1); break;
      case FRecLevel: recLevel = std::min(std::max(recLevel + d, -60), 0); break;
      case FRecBars:
      {
        int k = 0;
        while (k < 10 && bars[k] < recBars) k++;
        recBars = bars[std::min(std::max(k + one, 0), 10)];
      }
      }
      return true;
    }
    if (f == FTrimName)
    {
      const std::vector<int> v = kit->ids();
      if (v.empty())
        return true;
      const int at = (int)(std::find(v.begin(), v.end(), trimId) - v.begin());
      trimPool = true;
      trimPadId = -1;
      trimTo(at == (int)v.size() ? v[0] : v[std::min(std::max(at + d, 0), (int)v.size() - 1)]);
      return true;
    }
    if (!hasProg() && !(page() == Trim && f >= FStart))
      return true;
    const int pr = drumOf(), pad = slot(), one = d > 0 ? 1 : -1;
    if (f >= FLay && f < FLay + 10 * smp::Layers)
    {
      const int l = (f - FLay) / 10, k = (f - FLay) % 10 - 2;
      const smp::Layer &y = kit->layer(pr, pad, l);
      if (progTab == TLayers)
        curLayer = l;
      if (k == -2)
      {
        std::vector<int> ids = kit->ids();           // tra i sample del progetto; prima di tutti, nessuno
        ids.insert(ids.begin(), 0);
        const int at = (int)(std::find(ids.begin(), ids.end(), y.sample) - ids.begin());
        kit->setSample(pr, pad, ids[std::min(std::max(at + one, 0), (int)ids.size() - 1)], l);
      }
      else if (k == -1)
        kit->setSlice(pr, pad, y.slice + one, l);
      else if (k < smp::NLayerParams)
      {
        const smp::ParamInfo &q = smp::layerParams[k];
        const float by = q.step == 1 ? (q.hi <= 2 ? one : d) : d * q.step * fine;
        if (isZones() && editZones && k <= smp::LFine) kit->nudgeLayer(pr, l, k, by);
        else kit->setLayer(pr, pad, l, k, y.v[k] + by, toAll(k));
      }
      return true;
    }
    if (f < FPar + smp::NParams)
    {
      const int p = f - FPar;
      const smp::ParamInfo &q = smp::params[p];
      const float v = kit->pad(pr, pad).v[p], step = q.step == 1 ? 1 : q.step * fine;
      const float by = (q.hi - q.lo <= 13 && q.step == 1 ? one : d) * step;
      if (smp::automatable(p) && autoMove(g, samplerTarget(toAll(p) ? (int)AllPads : pad, p), by / (q.hi - q.lo), 1))
        return true;
      // Con ALL ZONES livello, pan e intonazione si spostano della stessa quantita': le zone restano pareggiate tra loro
      if (isZones() && toAll(p) && p <= smp::Fine) kit->nudge(pr, p, by);
      else kit->set(pr, pad, p, v + by, toAll(p));
      return true;
    }
    const smp::Sample *q = kit->sample(trimId);
    const double px = std::max(1.0, (viewB - viewA) / WW) * (shift ? 0 : 1);
    const int jump = d * (shift ? 1 : std::max(1, (int)px));
    int a, b;
    switch (f)
    {
    case FPoly: kit->setPoly(pr, kit->state().programs[pr].poly + one); break;
    case FGlide: case FGlideWhen: case FGlideBy: case FGlideSteps:
    {
      const smp::Program &q = kit->state().programs[pr];
      kit->setGlide(pr, q.glide + (f == FGlide ? d * 0.01f * fine : 0), q.glideWhen + (f == FGlideWhen ? one : 0), f == FGlideBy ? one > 0 : q.glideSpeed, f == FGlideSteps ? one > 0 : q.glideSteps);
      break;
    }
    case FTrimFade: setTrimFade(trimFade() + d * 0.01f); break;
    case FProgOut: kit->setOut(pr, kit->state().programs[pr].out + d); break;
    case FStart: if (trimRegion(a, b)) setTrim(a + jump, b, d); break;
    case FEnd: if (trimRegion(a, b)) setTrim(a, b + jump, -d * 2); break;
    case FTrimLoop: { int kind, at; if (trimLoop(kind, at)) setTrimLoop(std::min(std::max(kind + one, 0), 2), at); break; }
    case FLoopAt:
    {
      int kind, at;
      if (!trimLoop(kind, at) || !trimRegion(a, b)) break;
      int to = std::min(std::max(at + jump, a), b - 1);
      if (snapZero) to = std::min(std::max(kit->snap(trimId, to, d > 0 ? 1 : -1), a), b - 1);
      setTrimLoop(std::max(kind, 1), to);
      break;
    }
    case FCurSlice: showSlice(curSlice + one, true); break;
    case FMethod: method = method ^ 1; break;
    case FParts: parts = std::min(std::max(parts + d, 2), (int)smp::MaxSlices); break;
    case FSensitivity: sense = std::min(std::max(sense + d * 5, 0), 100); break;
    case FFromPad: fromPad = std::min(std::max(fromPad + d, 0), DrumPads - 1); break;
    }
    (void)q;
    return true;
  }

  void SeqScreen::sampleKnob(Groove *g, int i, float d)
  {
    if (!kit || (!hasProg() && page() != Trim))
      return;
    const int pr = drumOf(), pad = slot();
    if (page() == Prog)
    {
      const int *row = progRow(focus), f = row ? row[i] : 0;
      if (!f)
        return;
      // Valori continui: scorrono lisci; gli altri a scatti
      const bool lay = f >= FLay, par = f >= FPar && f < FPar + smp::NParams;
      const int l = (f - FLay) / 10, k = lay ? (f - FLay) % 10 - 2 : f - FPar;
      if ((lay && k >= 0) || par)
      {
        const smp::ParamInfo &q = lay ? smp::layerParams[k] : smp::params[k];
        if (par && k != smp::Tune && q.step != 1 && autoMove(g, samplerTarget(toAll(k) ? (int)AllPads : pad, k), d / 200))
          return;
        if (q.step != 1)
        {
          const float by = d * (q.hi - q.lo) / 200;
          const bool move = isZones() && editZones && k <= (lay ? (int)smp::LFine : (int)smp::Fine);
          if (move) lay ? kit->nudgeLayer(pr, l, k, by) : kit->nudge(pr, k, by);
          else lay ? kit->setLayer(pr, pad, l, k, kit->layer(pr, pad, l).v[k] + by, toAll(k)) : kit->set(pr, pad, k, kit->pad(pr, pad).v[k] + by, toAll(k));
          return;
        }
        acc[i] += d * (q.hi > 50 ? 0.5f : 0.12f);
      }
      else if (f == FGlide)
      {
        if (autoMove(g, samplerTarget(AllPads, GlideTime), d / 200))
          return;
        const smp::Program &q = kit->state().programs[pr];
        kit->setGlide(pr, q.glide + d / 200, q.glideWhen, q.glideSpeed, q.glideSteps);
        return;
      }
      else
        acc[i] += d * 0.12f;
      if (int n = (int)acc[i])
        acc[i] -= n, sampleChange(g, f, n, 1);
      return;
    }
    // TRIM / CHOP: inizio, fine, scorrimento, zoom
    int a, b;
    if (focus == FTrimName && i == 0)
    {
      acc[0] += d * 0.12f;
      if (int n = (int)acc[0])
        acc[0] -= n, sampleChange(g, FTrimName, n, 1);
    }
    else if (i == 3)
      zoomWave(pow(1.02, -d));
    else if (i == 2)
    {
      const smp::Data *w = trimData;
      const double span = viewB - viewA, to = std::min(std::max(viewA + d * span / 150, 0.0), w ? std::max(0.0, w->frames - span) : 0.0);
      viewA = to, viewB = to + span;
    }
    else if (trimRegion(a, b))
    {
      acc[i] += d * std::max(1.0, (viewB - viewA) / 400);
      if (int n = (int)acc[i])
        acc[i] -= n, i ? setTrim(a, b + n, n > 0 ? -2 : 2) : setTrim(a + n, b, n > 0 ? 1 : -1);
    }
  }

  bool SeqScreen::sampleAction(Groove *g, int k)
  {
    if (k < SUseDrum || k > SHush || !kit)
      return false;
    const int pr = hasProg() ? drumOf() : -1, pad = slot();
    std::string why;
    auto doEdit = [&](int what, const char *done) {
      int a, b;
      if (!trimRegion(a, b)) { say("NO SAMPLE HERE"); return; }
      lazyEnd();
      int made = 0;
      if (!kit->edit(trimId, what, a, b, why, trimPool ? -1 : pr, pad, &made, curLayer)) { say("%s", why.c_str()); return; }
      if (made)
      {
        curSlice = 1;
        trimTo(made);
        say("THE CROP IS %s", kit->sample(made)->name.c_str());
      }
      else say("%s", done);
    };
    const smp::Sample *q = kit->sample(trimId);
    switch (k)
    {
    case SUseDrum: g->setProgram(FirstDrum + std::max(0, kit->freeProgram())); g->state(s); break;
    case SLib: setPage(Lib); break;
    case SLibSave: case SLibAs:
      if (pr < 0 || !kit->used(pr)) { say("THIS PROGRAM IS EMPTY"); break; }
      if (k == SLibSave)
      {
        const std::string n = Projects::clean(kit->state().programs[pr].name);
        bool there = false;
        for (const Saved &q : library) there |= q.kind == 1 && q.name == n;
        if (n.empty()) say("GIVE IT A NAME FIRST");
        else if (!canWrite(libAt)) break;
        else if (there) ask(4, "REPLACE THIS SAVED PROGRAM?", n);
        else libSave(n);
      }
      else keyboard = true, keyboardFor = 5, text = kit->state().programs[pr].name;
      break;
    case SLibCopy: libCopy = !libCopy; break;
    case SPlaceHome: goTo(page() == Lib ? libDir : projects.home()); break;
    case SPlaceDisks: goTo(mediaRoot); break;
    case SPlaceUp: { const std::string &at = page() == Lib ? libAt : projects.at; if (at != mediaRoot && at.rfind('/') > 0) goTo(at.substr(0, at.rfind('/'))); break; }
    case SLibNew: case SLibHere:
    {
      if (libPick >= (int)library.size()) { say("NO SAVED PROGRAMS YET"); break; }
      Saved &q = library[libPick];
      if (!q.kind) { goTo(q.path); break; }
      const bool keys = libCard(q).keys;
      if (!q.card.ok) { say("%s", q.card.error.empty() ? "THIS PROGRAM CANNOT BE READ" : q.card.error.c_str()); break; }
      int to = pr;
      if (k == SLibNew) to = kit->freeProgram(keys);
      else if (pr < 0 || smp::keygroup(pr) != keys) { say(keys ? "THIS TRACK DOES NOT PLAY A KEYGROUP" : "THIS TRACK DOES NOT PLAY DRUMS"); break; }
      if (to < 0) { say("ALL THE PROGRAMS ARE IN USE"); break; }
      if (!kit->loadProgram(to, q.path)) break;
      printf("live: program: %s%s%s\n", q.path.c_str(), kit->note.empty() ? "" : ": ", kit->note.c_str());
      g->setProgram(FirstDrum + to), g->state(s);
      curZone = curLayer = 0;
      say("%s IS ON TRACK %02d", q.name.c_str(), s.track + 1);
      setPage(Prog);
      break;
    }
    case SUseKeys: g->setProgram(FirstDrum + std::max((int)smp::Drums, kit->freeProgram(true))); g->state(s); curZone = 0; break;
    case SAddZone:
    {
      // Una zona vuota non si sente e non si vede: si va subito a scegliere il suono
      const int z = kit->used(pr) ? kit->addZone(pr, curZone) : 0;
      if (z < 0) { say("64 ZONES IS THE LIMIT"); break; }
      curZone = z, curLayer = 0, layerLoad = false;
      setPage(Files);
      break;
    }
    case SDropZone:
    {
      if (kit->pad(pr, curZone).empty()) break;
      const int was = curZone;
      stepZone(1);
      if (curZone == was) stepZone(-1);
      kit->clearPad(pr, was);
      say("ZONE %d REMOVED (UNDO BRINGS IT BACK)", was + 1);
      break;
    }
    case SMap: kit->setMap(pr, !kit->state().programs[pr].map); break;
    case SLearn: learn = !learn; if (learn && !(focus >= FPar + smp::KeyLow && focus <= FPar + smp::KeyRoot)) focus = FPar + smp::KeyRoot; break;
    case SRootsDown: case SRootsUp: kit->shiftRoots(pr, k == SRootsUp ? 12 : -12); break;
    case SLoad:
      layerLoad = (page() == Prog && progTab == TLayers) || (page() == Trim && !trimPool && curLayer);
      if (!layerLoad && page() == Prog) curLayer = 0;
      setPage(Files);
      break;
    case STab0: case STab1: case STab2: case STab3: case STab4: case STab5: case STab6:
    {
      const int firsts[] = {FPar + (isZones() ? smp::KeyLow : smp::Level), FPar + smp::Morph, FPar + smp::Attack, FPar + smp::Cutoff, FPar + smp::PitchAmount, FPar + smp::LfoRate, FPar + smp::Out};
      progTab = k - STab0;
      focus = firsts[progTab];
      if (progTab != TLayers) curLayer = 0;
      break;
    }
    case SClearLayer: if (pr >= 0) kit->setSample(pr, pad, 0, curLayer), say("LAYER %d IS EMPTY", curLayer + 1); break;
    case STrim:
      if (page() == Files && showSamples && picked()) editSample(g, picked());
      else if (page() == Rec && kit->sample(recLast)) editSample(g, recLast);
      else
      {
        if (page() == Prog && progTab != TLayers) curLayer = 0;
        setPage(Trim);
      }
      break;
    case SEdit:
      if (page() == Files && !showSamples)
      {
        if (filePick >= (int)entries.size() || entries[filePick].dir) { say("CHOOSE A FILE"); break; }
        editSample(g, kit->add(entries[filePick].path));
      }
      else if (picked()) editSample(g, picked());
      else say("CHOOSE A SAMPLE");
      break;
    case SBackToPad: trimPool = false; trimPadId = -1; focus = chopping ? (int)FCurSlice : (int)FStart; break;
    case SSamplePrev: sampleChange(g, FTrimName, -1, 1); break;
    case SSampleNext: sampleChange(g, FTrimName, 1, 1); break;
    case SOnPad:
      if (pr < 0) { say("CHOOSE A TRACK WITH DRUMS OR KEYS"); break; }
      if (!q) break;
      kit->setSample(pr, pad, trimId, curLayer);
      say("%s IS ON %s", q->name.c_str(), slotName(pad).c_str());
      trimPool = false;
      trimPadId = -1;
      break;
    case SRenameSample: case SPoolName: case SRecName:
    {
      const int id = k == SRenameSample ? trimId : k == SPoolName ? picked() : recLast;
      if (kit->sample(id)) keyboard = true, keyboardFor = 4, renaming = id, text = kit->sample(id)->name;
      break;
    }
    case SListDisks: case SListPool:
      kit->stopAudition();
      if (k == SListDisks && !showSamples && folder != mediaRoot)      // gia' nei dischi: si torna al loro elenco, con il cursore su quello in cui si era
      {
        const std::string in = folder.compare(0, mediaRoot.size() + 1, mediaRoot + "/") ? "" : folder.substr(mediaRoot.size() + 1);
        openFolder(mediaRoot, in.substr(0, in.find('/')));
      }
      showSamples = k == SListPool;
      break;
    case SPoolDup: if (picked()) { const int id = kit->duplicate(picked()); if (id) poolPick = listSize() - 1, say("MADE %s", kit->sample(id)->name.c_str()); } break;
    case SPoolDrop:
      if (const int id = picked())
      {
        const int n = kit->padsWith(id);
        kit->stopAudition();
        kit->removeSample(id);
        poolPick = std::min(poolPick, std::max(0, listSize() - 1));
        n ? say("REMOVED, ALSO FROM %d PADS", n) : say("REMOVED FROM THE PROJECT");
      }
      break;
    case SPoolToPad:
      if (pr < 0) { say("CHOOSE A TRACK WITH DRUMS OR KEYS"); break; }
      if (const int id = picked())
      {
        kit->setSample(pr, pad, id, layerLoad ? curLayer : 0);
        justLoaded = pad;
        say("%s IS ON %s", kit->sample(id)->name.c_str(), slotName(pad).c_str());
        if (nextPad && layerLoad) curLayer = std::min(curLayer + 1, smp::Layers - 1);
        else if (nextPad && isZones()) { const int z = kit->addZone(pr, pad); if (z >= 0) curZone = z; }
        else if (nextPad && pad < DrumPads - 1) selectPad(g, pad + 1);
      }
      break;
    case SProg: setPage(Prog); break;
    case SCopyPad: if (pr >= 0) padClip = kit->pad(pr, pad), hasClip = true, say("%s COPIED", slotName(pad).c_str()); break;
    case SPastePad: if (pr >= 0 && hasClip) kit->setPad(pr, pad, padClip), say("PASTED ON %s", slotName(pad).c_str()); else say("NOTHING COPIED YET"); break;
    case SClearPad: if (pr >= 0) kit->clearPad(pr, pad), say("%s CLEARED (UNDO BRINGS IT BACK)", slotName(pad).c_str()); break;
    case SAll: isZones() ? editZones = !editZones : editAll = !editAll; break;
    case SRename: if (pr >= 0) keyboard = true, keyboardFor = 3, text = kit->state().programs[pr].name; break;
    case SModeTrim: lazyEnd(); chopping = false; focus = FStart; engine->stop(smp::ChopProgram); chopVersion = ~0u; break;
    case SModeChop: chopping = true; focus = FCurSlice; engine->stop(smp::ChopProgram); chopVersion = ~0u; break;
    case SListen0: case SListen1: case SListen2: case SListen3: case SListen4: case SListen5: case SListen6: tryPad(k - SListen0); break;
    case SPlay:
      if (chopping)
      {
        if (lazy) { lazyRing[lazyHits & 31] = (int)engine->heard(trimData, 384); lazyHits++; }
        else if (q && !q->slices.empty()) showSlice(curSlice, true);
        else tryPad(0);
      }
      else
        tryPad(0);
      break;
    case SRec:
    {
      typedef smp::Recorder R;
      if (!tape) break;
      if (tape->state() == R::Waiting || tape->state() == R::Recording) { tape->stop(); break; }
      if (tape->state() != R::Idle) break;
      kit->stopAudition();
      engine->stopPreview();
      const bool mono = recMono || R::mono(tape->source);
      const int rate = (int)globalConfig.sampleRate, most = (int)std::min<int64_t>(1200, kit->freeMemory() / ((int64_t)rate * 4 * (mono ? 1 : 2)));
      static const char *shorts[] = {"In LR", "In L", "In R", "ER 12", "ER 34", "ER 1", "ER 2", "ER 3", "ER 4"};
      const int src = tape->source;
      recName = src <= R::Er4 ? shorts[src] : src < R::ReturnA ? "Ch " + std::to_string(src - R::Channel1 + 1) : src < R::Sub1 ? std::string("Return ") + (char)('A' + src - R::ReturnA) : src < R::Master ? "Sub " + std::to_string(src - R::Sub1 + 1) : src == R::Master ? "Master" : src == R::Out12 ? "Out 12" : src == R::Out34 ? "Out 34" : "Out 56";
      if (most < 1) say("THE SAMPLE MEMORY IS FULL");
      else if (!tape->arm(recStart, powf(10, recLevel / 20.0f), recStart == R::OnBar ? recBars : 0, recMono, rate, most, recStart == R::OnBar ? 0 : (int)(recBars * (double)s.sig.ticks() * 60 / (s.bpm * PPQ) * rate + 0.5))) say("NOT ENOUGH MEMORY");
      break;
    }
    case SRecPlay:
      if (kit->sample(recLast))
      {
        const smp::Play p = kit->playSample(recLast);
        engine->position(p.data) >= 0 ? engine->stopPreview() : engine->preview(p, 1);
      }
      break;
    case SRecEdit: if (kit->sample(recLast)) editSample(g, recLast); break;
    case SRecDrop:
      if (kit->sample(recLast))
      {
        engine->stopPreview();
        // Se nel frattempo non si e' fatto altro si annulla: sul pad torna quello che c'era
        if (kit->version == recVersion) kit->undo(); else kit->removeSample(recLast);
        recLast = 0;
        say("TAKE DISCARDED (REDO BRINGS IT BACK)");
      }
      break;
    case SMonitor:
      if (!tape) break;
      if (!smp::Recorder::physical(tape->source)) say("YOU ALREADY HEAR IT: ONLY THE INPUTS NEED IT");
      else tape->monitor = !tape->monitor;
      break;
    case SHush: kit->stopAudition(); engine->silence(); break;
    case SPadPrev: case SPadNext: if (isZones()) stepZone(k == SPadNext ? 1 : -1); else if (pr >= 0) selectPad(g, pad + (k == SPadNext ? 1 : -1)); break;
    case SZoomIn: zoomWave(0.5); break;
    case SZoomOut: zoomWave(2); break;
    case SZoomAll: if (q && q->data) viewA = 0, viewB = q->data->frames; break;
    case SSnap: snapZero = !snapZero; break;
    case SLink: linked = !linked; break;
    case SCrop: doEdit(smp::Kit::Crop, "CROPPED (A COPY)"); break;
    case SNormalize: doEdit(smp::Kit::Normalize, "NORMALIZED (A COPY)"); break;
    case SFlip: doEdit(smp::Kit::Flip, "REVERSED (A COPY)"); break;
    case SMonoSum: doEdit(smp::Kit::MonoSum, "NOW MONO (A COPY)"); break;
    case SMonoL: doEdit(smp::Kit::MonoLeft, "LEFT SIDE KEPT (A COPY)"); break;
    case SMonoR: doEdit(smp::Kit::MonoRight, "RIGHT SIDE KEPT (A COPY)"); break;
    case SDuplicate:
      if (trimPool && q && q->data)
      {
        trimTo(kit->duplicate(trimId));
        say("NOW ON %s", kit->sample(trimId)->name.c_str());
      }
      else if (pr >= 0 && q && q->data)
      {
        const smp::Pad was = kit->pad(pr, pad);
        const int id = kit->duplicate(trimId);
        smp::Pad p = was;
        p.layer[curLayer].sample = id;
        kit->setPad(pr, pad, p);
        trimId = id;
        say("THIS PAD NOW USES %s", kit->sample(id)->name.c_str());
      }
      else say("NO SAMPLE HERE");
      break;
    case SDoChop:
    {
      if (!q || !q->data) { say("NO SAMPLE HERE"); break; }
      lazyEnd();
      int a, b;
      trimWhole(a, b);                               // si taglia la parte scelta in TRIM
      const int n = method ? kit->chopHits(trimId, a, b, sense / 100.0f) : kit->chopEqual(trimId, a, b, parts);
      curSlice = 1;
      say("%d SLICES", n);
      break;
    }
    case SLazy:
      if (lazy) { lazyEnd(); break; }
      if (!q || !q->data) { say("NO SAMPLE HERE"); break; }
      lazyMarks.clear();
      lazyRun = 0;
      lazySeen = lazyHits;
      lazy = true;
      break;
    case SCut:
      if (!q || !q->data) break;
      if (int n = kit->mark(trimId, snapZero ? kit->snap(trimId, cutAt, 0) : cutAt)) curSlice = n;
      else say("TOUCH THE WAVE WHERE TO CUT");
      break;
    case SJoin: if (q && !q->slices.empty()) kit->removeSlice(trimId, curSlice), curSlice = std::max(1, curSlice - 1); break;
    case SClearSlices: if (q) kit->clearSlices(trimId); break;
    case SAssign: case SAssignNew:
    {
      if (!q || q->slices.empty()) { say("CHOP THE SAMPLE FIRST"); break; }
      int to = isDrums() ? pr : -1, at = fromPad;
      if (k == SAssignNew)
      {
        to = kit->freeProgram(), at = 0;
        if (to < 0) { say("ALL THE PROGRAMS ARE IN USE"); break; }
      }
      if (to < 0) { say("CHOOSE A TRACK WITH A DRUM PROGRAM"); break; }
      const int n = kit->assign(to, at, trimId), all = (int)q->slices.size();
      if (n < all) say("%d OF %d SLICES FIT", n, all);
      else say("%d SLICES ON %s FROM %s", n, kit->state().programs[to].name.c_str(), padName(at).c_str());
      if (k == SAssignNew && pr >= 0)                // una traccia dell'ER-301 non si tocca
        g->setProgram(FirstDrum + to), g->state(s), selectPad(g, 0);
      break;
    }
    case SLoadPad: loadPick(g); break;
    case SLoadFolder:
    {
      if (pr < 0) { say("CHOOSE A TRACK WITH DRUMS OR KEYS"); break; }
      std::vector<std::string> v;
      for (const Entry &e : entries)
        if (!e.dir) v.push_back(e.path);
      if (isZones())
      {
        const int n = kit->fillZones(pr, pad, v);
        if (n) say("%d FILES ON THE KEYS", n), justLoaded = pad, setPage(Prog); else say("NO AUDIO FILES IN THIS FOLDER");
        break;
      }
      const int n = kit->fill(pr, pad, v);
      if (n) say("%d FILES ON PADS FROM %s", n, slotName(pad).c_str()); else say("NO AUDIO FILES IN THIS FOLDER");
      break;
    }
    case SNextPad: nextPad = !nextPad; break;
    case SAutoPlay: autoPlay = !autoPlay; if (!autoPlay) kit->stopAudition(); break;
    case SUp:
      if (folder != mediaRoot)
      {
        const size_t c = folder.rfind('/');
        const std::string was = folder.substr(c + 1);
        openFolder(folder.substr(0, c), was);
      }
      break;
    case SPageUp: sampleChange(g, FSample, -11, 1); break;
    case SPageDown: sampleChange(g, FSample, 11, 1); break;
    case SUnused: { int n = kit->removeUnused(); if (n) say("%d UNUSED SAMPLES REMOVED", n); else say("EVERY SAMPLE IS ON SOME PAD"); break; }
    }
    return true;
  }

  // ---------------------------------------------------------- forma d'onda

  double SeqScreen::waveX(double f) const { return WX + (f - viewA) * WW / std::max(1.0, viewB - viewA); }
  double SeqScreen::frameAt(int x) const { return viewA + (double)(x - WX) * (viewB - viewA) / WW; }

  bool SeqScreen::trimRegion(int &a, int &b) const
  {
    const smp::Sample *q = kit && (trimPool || hasProg()) ? kit->sample(trimId) : 0;
    a = b = 0;
    if (!q || !q->data)
      return false;
    if (chopping)
    {
      if (curSlice > (int)q->slices.size())
        return false;
      a = q->slices[curSlice - 1].start, b = q->slices[curSlice - 1].end;
      return true;
    }
    return trimPool ? kit->sampleRegion(trimId, a, b) : kit->region(drumOf(), slot(), a, b, curLayer);
  }
  bool SeqScreen::trimLoop(int &kind, int &at) const
  {
    int a, b;
    kind = at = 0;
    if (chopping || !trimRegion(a, b))
      return false;
    if (trimPool) kind = kit->sample(trimId)->loop, at = kit->sample(trimId)->loopAt;
    else kind = (int)kit->layer(drumOf(), slot(), curLayer).v[smp::LLoop], at = kit->layer(drumOf(), slot(), curLayer).loopAt;
    at = std::min(std::max(at, a), b - 1);
    return true;
  }
  float SeqScreen::trimFade() const { return trimPool ? (kit->sample(trimId) ? kit->sample(trimId)->fade : 0) : hasProg() ? kit->layer(drumOf(), slot(), curLayer).v[smp::LFade] : 0; }
  void SeqScreen::setTrimFade(float v)
  {
    int kind, at;
    if (!trimLoop(kind, at))
      return;
    if (kind != smp::Forward) { say(kind ? "PING PONG NEEDS NO CROSSFADE" : "TURN THE LOOP ON FIRST"); return; }
    if (trimPool) kit->setSampleLoop(trimId, kind, at, v);
    else kit->setLayer(drumOf(), slot(), curLayer, smp::LFade, v);
  }
  void SeqScreen::setTrimLoop(int kind, int at)
  {
    if (trimPool)
      kit->setSampleLoop(trimId, kind, at, trimFade());
    else
    {
      kit->setLayer(drumOf(), slot(), curLayer, smp::LLoop, kind);
      if (kit->layer(drumOf(), slot(), curLayer).loopAt != at)
        kit->setLoopAt(drumOf(), slot(), curLayer, at);
    }
  }
  // La parte su cui si fa il chop: quella scelta in TRIM, o tutto se il pad suona gia' una slice
  void SeqScreen::trimWhole(int &a, int &b) const
  {
    const smp::Sample *q = kit->sample(trimId);
    a = 0, b = q && q->data ? q->data->frames : 1;
    if (trimPool) kit->sampleRegion(trimId, a, b);
    else if (hasProg() && !kit->layer(drumOf(), slot(), curLayer).slice) kit->region(drumOf(), slot(), a, b, curLayer);
  }
  void SeqScreen::trimTo(int id)
  {
    lazyEnd();
    engine->stopPreview();
    trimId = id;
    curSlice = 1;
    cutAt = 0;
    chopVersion = ~0u;
    engine->stop(smp::ChopProgram);
    const smp::Sample *q = kit->sample(id);
    viewA = 0, viewB = q && q->data ? q->data->frames : 1;
  }
  void SeqScreen::pushPads()
  {
    int a, b;
    chopVersion = kit->version;
    if (chopping)
    {
      trimWhole(a, b);
      kit->pushChop(trimId, a, b);
    }
    else if (trimRegion(a, b))
    {
      int kind, at;
      trimLoop(kind, at);
      kit->pushTrim(trimId, a, b, kind, at, trimFade());
    }
    else
      kit->pushTrim(0, 0, 1, 0, 0);
  }
  void SeqScreen::tryPad(int n)
  {
    if (!trimData) return;
    if (chopVersion != kit->version) pushPads();
    engine->toggle(smp::ChopProgram, n, 1);
  }
  void SeqScreen::editSample(Groove *, int id)
  {
    openInTrim = id;
    setPage(Trim);
  }
  // dir: 1/-1 si e' mosso l'inizio in quel verso, 2/-2 la fine, 0 trascinamento
  void SeqScreen::setTrim(int a, int b, int dir)
  {
    int oa, ob;
    if (!trimRegion(oa, ob))
      return;
    const int n = kit->sample(trimId)->data->frames;
    a = std::min(std::max(a, 0), n - 1), b = std::min(std::max(b, 1), n);
    if (snapZero)
    {
      const int way = dir > 0 ? (abs(dir) == 2 ? -1 : 1) : dir < 0 ? (abs(dir) == 2 ? 1 : -1) : 0;
      if (a != oa) a = kit->snap(trimId, a, way);
      if (b != ob && b < n) b = kit->snap(trimId, b, way);
    }
    if (a != oa && a >= b) a = b - 1;
    if (b != ob && b <= a) b = a + 1;
    if (chopping)
      kit->setSliceRange(trimId, curSlice, a, b, linked);
    else if (trimPool)
      kit->setSampleRegion(trimId, a, b);
    else
      kit->setRegion(drumOf(), slot(), a, b, curLayer);
  }
  void SeqScreen::zoomWave(double k)
  {
    const smp::Data *d = trimData;
    if (!d)
      return;
    // Attorno al bordo su cui si lavora se si vede, altrimenti al centro
    int a, b;
    double at = (viewA + viewB) / 2;
    if (trimRegion(a, b))
    {
      const double edge = focus == FEnd ? b : a;
      if (edge >= viewA && edge <= viewB)
        at = edge;
    }
    const double span = std::min(std::max((viewB - viewA) * k, 64.0), (double)d->frames);
    viewA = std::min(std::max(at - (at - viewA) * span / (viewB - viewA), 0.0), d->frames - span);
    viewB = viewA + span;
  }
  void SeqScreen::showSlice(int n, bool play)
  {
    const smp::Sample *q = kit->sample(trimId);
    if (!q || !q->data || q->slices.empty())
      return;
    curSlice = std::min(std::max(n, 1), (int)q->slices.size());
    const smp::Slice c = q->slices[curSlice - 1];
    const double span = viewB - viewA;
    if (c.start < viewA || c.end > viewB)
    {
      const double want = std::min(std::max(span, (double)(c.end - c.start) * 1.1), (double)q->data->frames);
      viewA = std::min(std::max((c.start + c.end) / 2.0 - want / 2, 0.0), q->data->frames - want);
      viewB = viewA + want;
    }
    if (play && curSlice <= DrumPads)
    {
      if (chopVersion != kit->version)
        pushPads();
      engine->tap(smp::ChopProgram, curSlice - 1, 1);
    }
  }

  void SeqScreen::sampleDown(Groove *g, const Hit &h, Finger &f, int x, int y)
  {
    f.add = false;
    if (h.kind == PadBox)
    {
      selectPad(g, isZones() ? h.a : s.bank * 16 + h.a);
      f.b = isZones() ? (int)kit->pad(drumOf(), curZone).v[smp::KeyRoot] : s.padSelected;
      g->audition(f.b, 0.8f);
    }
    else if (h.kind == KeyArea)
    {
      f.b = std::min(std::max((x - 16) * 128 / 1248, 0), 127);
      g->pickNote(-1, f.b, true);
      g->audition(f.b, 0.8f);
      const int z = kit->zoneAt(drumOf(), f.b);
      const float *v = kit->pad(drumOf(), curZone).v;
      if (learn && focus >= FPar + smp::KeyLow && focus <= FPar + smp::KeyRoot) kit->set(drumOf(), curZone, focus - FPar, f.b);
      else if (z >= 0 && (kit->pad(drumOf(), curZone).empty() || f.b < v[smp::KeyLow] || f.b > v[smp::KeyHigh])) curZone = z;
    }
    else if (h.kind == FileRow)
      f.lastTick = listFirst();
    else if (h.kind == WaveMap)
      sampleMove(g, f, x, y);
    else if (h.kind == Wave)
    {
      Finger *other = 0;
      for (Finger &o : fingers)
        if (&o != &f && o.on && o.kind == Wave)
          other = &o;
      if (other)                                     // due dita: zoom
      {
        other->a = f.a = 4;
        pinch0 = std::max(30.0f, (float)abs(other->x - x));
        pinchA = frameAt(std::min(other->x, x));
        pinchB = frameAt(std::max(other->x, x));
        return;
      }
      f.a = 0;
      f.v0 = (float)viewA;
      int a, b;
      if (trimRegion(a, b) && !lazy)
      {
        const double da = fabs(waveX(a) - x), db = fabs(waveX(b) - x);
        if (std::min(da, db) < 26)
        {
          // Se le due maniglie sono vicine decide il lato da cui si tocca
          const bool end = da == db || fabs(da - db) < 3 ? x > (waveX(a) + waveX(b)) / 2 : db < da;
          f.a = end ? 2 : 1;
          focus = end ? FEnd : FStart;
          f.lastTick = (int)(frameAt(x) - (end ? b : a));
        }
        int kind, at;
        const bool have = trimLoop(kind, at) && kind;
        const double off = have ? x - waveX(at) : 1e9, flag = std::min(waveX(at) + 2, WX + WW - 52.0);
        const bool onFlag = have && y > WY + 46 && y < WY + 92 && x > flag - 24 && x < flag + 66;   // tutta la targhetta
        if (onFlag || (fabs(off) < 26 && std::min(da, db) >= 26))
          f.a = 3, focus = FLoopAt, f.lastTick = (int)(frameAt(x) - at);
      }
    }
  }

  void SeqScreen::sampleMove(Groove *g, Finger &f, int x, int y)
  {
    const smp::Data *d = trimData;
    if (f.kind == FileRow)
    {
      if (abs(y - f.y0) > 14)
        f.add = true;
      if (f.add)
        listFirst() = std::min(std::max(f.lastTick + (f.y0 - y) / 52, 0), std::max(0, listSize() - 11));
      return;
    }
    if (!d || f.kind == PadBox || f.kind == KeyArea)
      return;
    if (f.kind == WaveMap)
    {
      const double span = viewB - viewA;
      viewA = std::min(std::max((double)(x - WX) * d->frames / WW - span / 2, 0.0), d->frames - span);
      viewB = viewA + span;
      return;
    }
    if (f.kind != Wave)
      return;
    if (f.a == 4)
    {
      Finger *other = 0;
      for (Finger &o : fingers)
        if (&o != &f && o.on && o.kind == Wave && o.a == 4)
          other = &o;
      if (!other)
        return;
      // I due punti toccati restano sotto le dita
      const double l = std::min(x, other->x), r = std::max((double)std::max(x, other->x), l + 30);
      double span = std::min(std::max((pinchB - pinchA) * WW / (r - l), 64.0), (double)d->frames);
      const double mid = (pinchA + pinchB) / 2, at = ((l + r) / 2 - WX) / WW;
      viewA = std::min(std::max(mid - span * at, 0.0), d->frames - span);
      viewB = viewA + span;
      return;
    }
    if (!f.add && abs(x - f.x0) < 5)
      return;
    f.add = true;
    int a, b;
    if (f.a == 1 || f.a == 2)
    {
      if (!trimRegion(a, b))
        return;
      const int to = (int)frameAt(x) - f.lastTick;
      f.a == 1 ? setTrim(std::min(to, b - 1), b, 0) : setTrim(a, std::max(to, a + 1), 0);
    }
    else if (f.a == 3)
    {
      int kind, at;
      if (!trimRegion(a, b) || !trimLoop(kind, at))
        return;
      int to = std::min(std::max((int)frameAt(x) - f.lastTick, a), b - 1);
      if (snapZero) to = std::min(std::max(kit->snap(trimId, to, 0), a), b - 1);
      setTrimLoop(kind, to);
    }
    else if (!f.a)
    {
      const double span = viewB - viewA;
      viewA = std::min(std::max(f.v0 - (x - f.x0) * span / WW, 0.0), d->frames - span);
      viewB = viewA + span;
    }
  }

  void SeqScreen::sampleUp(Groove *g, Finger &f, int x, int y)
  {
    if (f.kind == PadBox || f.kind == KeyArea)
      g->audition(f.b, 0);
    else if (f.kind == FileRow && !f.add && f.a < listSize())
    {
      focus = FSample;
      const bool again = listPick() == f.a;
      listPick() = f.a;
      if (!showSamples && entries[filePick].dir)
        openFolder(std::string(entries[filePick].path));
      else if (autoPlay || again)
        listPlay(true);
    }
    else if (f.kind == Wave && !f.add && !f.a && trimData)
    {
      // Tocco semplice: suona la slice toccata, o il sample da quel punto
      const smp::Data *d = trimData;
      cutAt = std::min(std::max((int)frameAt(x), 0), d->frames - 1);
      const smp::Sample *q = kit->sample(trimId);
      if (!q)
        return;
      if (chopping && !lazy)
      {
        for (size_t i = 0; i < q->slices.size(); i++)
          if (cutAt >= q->slices[i].start && cutAt < q->slices[i].end)
          {
            const double a = viewA, b = viewB;
            showSlice((int)i + 1, true);
            viewA = a, viewB = b;
            break;
          }
      }
      else if (!chopping)
      {
        smp::Play p = kit->playSample(trimId);
        p.start = cutAt, p.end = d->frames;
        engine->stop(smp::ChopProgram);
        engine->preview(p, 1);
      }
    }
  }

  // ------------------------------------------------------------------ file

  void SeqScreen::openFolder(const std::string &path, const std::string &pick)
  {
    std::vector<Entry> v;
    DIR *d = opendir(path.c_str());
    if (!d)
    {
      if (path != mediaRoot)
        openFolder(mediaRoot);                       // disco scollegato
      return;
    }
    while (dirent *e = readdir(d))
    {
      if (e->d_name[0] == '.')
        continue;
      const std::string p = path + "/" + e->d_name;
      bool dir = e->d_type == DT_DIR;
      if (e->d_type == DT_UNKNOWN || e->d_type == DT_LNK)
      {
        struct stat st;
        dir = !stat(p.c_str(), &st) && S_ISDIR(st.st_mode);
      }
      if (dir || smp::isAudio(e->d_name))
        v.push_back({e->d_name, p, dir});
    }
    closedir(d);
    std::sort(v.begin(), v.end(), [](const Entry &a, const Entry &b) { return a.dir != b.dir ? a.dir : strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
    entries.swap(v);
    folder = path;
    filePick = fileFirst = 0;
    for (size_t i = 0; i < entries.size(); i++)
      if (entries[i].name == pick)
        filePick = (int)i;
    if (kit)
      kit->stopAudition();
    folderMoved = true;                              // si scrive dopo, a musica ferma: ogni scrittura sul disco puo' sentirsi
  }
  void SeqScreen::saveFolder()
  {
    if (!folderMoved || browseFile.empty()) return;
    folderMoved = false;
    if (FILE *f = fopen(browseFile.c_str(), "w"))
    {
      fprintf(f, "%s\n", folder.c_str());
      fclose(f);
    }
  }
  int SeqScreen::picked() const
  {
    const std::vector<int> v = kit->ids();
    return poolPick < (int)v.size() ? v[poolPick] : 0;
  }
  void SeqScreen::listPlay(bool)
  {
    if (showSamples)
    {
      if (kit->sample(picked())) engine->preview(kit->playSample(picked()), 1);
    }
    else if (filePick < (int)entries.size())
      entries[filePick].dir ? kit->stopAudition() : kit->audition(entries[filePick].path);
  }
  void SeqScreen::filePush(Groove *g)
  {
    if (showSamples)
    {
      action(g, SEdit);
      return;
    }
    if (filePick >= (int)entries.size())
      return;
    if (entries[filePick].dir)
      openFolder(std::string(entries[filePick].path));
    else
      loadPick(g);
  }
  void SeqScreen::loadPick(Groove *g)
  {
    if (isAudio(s.program) && reel && filePick < (int)entries.size() && !entries[filePick].dir) { audioImport(g, entries[filePick].path); return; }
    if (isFogg(s.program) && filePick < (int)entries.size() && !entries[filePick].dir) { kit->stopAudition(); fogTake(kit->add(entries[filePick].path)); return; }
    if (!hasProg()) { say("CHOOSE A TRACK WITH DRUMS OR KEYS"); return; }
    if (filePick >= (int)entries.size() || entries[filePick].dir) { say("CHOOSE A FILE"); return; }
    const int pad = slot();
    kit->stopAudition();
    kit->fill(drumOf(), pad, std::vector<std::string>(1, entries[filePick].path), layerLoad ? curLayer : 0);
    justLoaded = pad;
    if (layerLoad)
    {
      say("LOADED ON %s, LAYER %d", slotName(pad).c_str(), curLayer + 1);
      if (nextPad) curLayer = std::min(curLayer + 1, smp::Layers - 1);
      return;
    }
    say("LOADED ON %s", slotName(pad).c_str());
    if (nextPad && isZones()) { const int z = kit->addZone(drumOf(), pad); if (z >= 0) curZone = z; }
    else if (nextPad && pad < DrumPads - 1)
      selectPad(g, pad + 1);
  }

  // --------------------------------------------------------------- disegno

  void SeqScreen::drawNoDrum(Groove *g)
  {
    char a[96];
    fill(240, 230, 800, 300, Panel);
    snprintf(a, sizeof a, "TRACK %02d  %s", s.track + 1, s.trackName);
    label(640, 256, 26, Text, a, 1);
    label(640, 300, 19, Dim, ("NOW IT PLAYS " + programLabel(s.program)).c_str(), 1);
    label(640, 334, 17, Dim, "Choose what this track plays: the sampler, or one of the synths, BEZIER and FOGG. For MIDI, AUDIO and CV, set TYPE in MAIN.", 1);
    button(254, 420, 116, 84, "TRACK -", KTrackMinus, Panel2);
    button(378, 420, 126, 84, "DRUM", SUseDrum, Green);
    button(512, 420, 126, 84, "KEYGROUP", SUseKeys, Green);
    button(646, 420, 126, 84, "BEZIER", BzUse, Green);
    button(780, 420, 126, 84, "FOGG", FgUse, Green);
    button(914, 420, 116, 84, "TRACK +", KTrackPlus, Panel2);
  }

  // Le voci di ogni sottopagina, a righe di quattro come i Q-Link
#define P(x) (SeqScreen::FPar + smp::x)
  const int *SeqScreen::progRow(int f) const
  {
    static const int rows[2][NTabs][5][4] = {
        {{{FLay + 1, P(Mode), P(MuteGroup), P(VoiceCount)}, {P(Level), P(Pan), P(Tune), P(Fine)}, {P(LayerPick), P(Reverse), FLay + 2 + smp::LLoop, P(Out)}},
         {{P(LayerPick), P(Morph), P(VelMorph), P(LfoMorph)}},
         {{P(Attack), P(Decay), P(Sustain), P(Release)}, {P(CurveA), P(CurveD), P(LoopOut), P(CurveR)}, {P(Level), P(Velocity), P(Mode), P(LfoLevel)}},
         {{P(Filter), P(Cutoff), P(Reso), P(EnvAmount)}, {P(FAttack), P(FDecay), P(FSustain), P(FRelease)}, {P(FCurveA), P(FCurveD), P(VelCutoff), P(FCurveR)}},
         {{P(PitchAmount), P(VelPitch), P(LfoPitch), P(Tune)}, {P(PAttack), P(PDecay), P(PSustain), P(PRelease)}, {P(PCurveA), P(PCurveD), P(Fine), P(PCurveR)}},
         {{P(LfoShapeP), P(LfoRate), P(LfoSync), P(LfoStart)}, {P(LfoLevel), P(LfoPitch), P(LfoFilter), P(LfoPan)}, {P(LfoMorph), P(LfoFade), 0, 0}},
         {{P(Out), FProgOut, P(MuteGroup), P(VoiceCount)}}},
        {{{P(KeyLow), P(KeyHigh), P(KeyRoot), FPoly}, {P(Level), P(Pan), P(Tune), P(Fine)}, {FLay + 2 + smp::LLoop, P(LoopOut), P(LayerPick), P(Reverse)}},
         {{P(LayerPick), P(Morph), P(VelMorph), P(LfoMorph)}},
         {{P(Attack), P(Decay), P(Sustain), P(Release)}, {P(CurveA), P(CurveD), P(LoopOut), P(CurveR)}, {P(Level), P(Velocity), FPoly, P(LfoLevel)}},
         {{P(Filter), P(Cutoff), P(Reso), P(EnvAmount)}, {P(FAttack), P(FDecay), P(FSustain), P(FRelease)}, {P(FCurveA), P(FCurveD), P(VelCutoff), P(FCurveR)}, {P(KeyCutoff), 0, 0, 0}},
         {{P(PitchAmount), P(VelPitch), P(LfoPitch), P(Tune)}, {P(PAttack), P(PDecay), P(PSustain), P(PRelease)}, {P(PCurveA), P(PCurveD), P(Fine), P(PCurveR)}, {FGlide, FGlideWhen, FGlideBy, FGlideSteps}},
         {{P(LfoShapeP), P(LfoRate), P(LfoSync), P(LfoStart)}, {P(LfoLevel), P(LfoPitch), P(LfoFilter), P(LfoPan)}, {P(LfoMorph), P(LfoFade), 0, 0}},
         {{P(Out), FProgOut, FPoly, 0}}}};
    const auto &tab = rows[isZones()][progTab];
    static const int layers[smp::Layers][4] = {{FLay + 2, FLay + 3, FLay + 4, FLay + 5}, {FLay + 12, FLay + 13, FLay + 14, FLay + 15}, {FLay + 22, FLay + 23, FLay + 24, FLay + 25}, {FLay + 32, FLay + 33, FLay + 34, FLay + 35}};
    if (progTab == TLayers && f >= FLay && f < FLay + 40)
      return layers[(f - FLay) / 10];
    if (f < 0)
      return tab[-1 - f];                  // -1, -2...: le righe in ordine, per il disegno
    for (const auto &r : tab)
      for (int k : r)
        if (k && k == f)
          return r;
    return f == FLay ? tab[0] : 0;
  }
#undef P

  void SeqScreen::cell(int x, int y, int w, int id, int size)
  {
    if (!id)
      return;
    const int pr = drumOf(), pad = slot();
    const smp::Pad &p = kit->pad(pr, pad);
    const int *row = progRow(focus);
    const char *name = "";
    std::string v;
    const smp::ParamInfo *q = 0;
    float at = 0;
    if (id == FProgOut)
      name = "THE PROGRAM GOES TO", v = kit->state().programs[pr].out ? outText(kit->state().programs[pr].out) : "FIRST FREE";
    else if (id == FPoly)
    {
      const int n = kit->state().programs[pr].poly;
      name = "VOICES", v = !n ? "FREE" : n == 1 ? "MONO" : std::to_string(n) + " NOTES";
    }
    else if (id >= FGlide && id <= FGlideSteps)
    {
      const smp::Program &q = kit->state().programs[pr];
      static const char *when[] = {"EVERY NOTE", "LEGATO ONLY", "SLIDE"};
      if (id == FGlide) name = "PORTAMENTO", v = !q.glide ? "OFF" : timeText(q.glide * q.glide * q.glide * 10) + (q.glideSpeed ? " / OCT" : "");
      else if (id == FGlideWhen) name = "PORTAMENTO ON", v = when[q.glideWhen % 3];
      else if (id == FGlideBy) name = "IT KEEPS", v = q.glideSpeed ? "THE SPEED" : "THE TIME";
      else name = "IT MOVES", v = q.glideSteps ? "IN SEMITONES" : "SMOOTHLY";
    }
    else if (id >= FLay)
    {
      const smp::Layer &y = p.layer[(id - FLay) / 10];
      const int k = (id - FLay) % 10 - 2;
      const smp::Sample *smpl = kit->sample(y.sample);
      if (k == -1)
        name = "SLICE", v = y.slice ? std::to_string(y.slice) + (w > 140 && smpl ? " OF " + std::to_string(smpl->slices.size()) : "") : "-";
      else
      {
        q = &smp::layerParams[k], at = y.v[k], name = q->name;
        static const char *loops[] = {"OFF", "ON", "P.PONG"};
        v = k == smp::LLoop ? loops[(int)at % 3] : k == smp::LVelFrom ? (at ? std::to_string((int)at) : "AUTO") : paramText(k, at);   // le prime quattro voci coincidono con quelle del pad
      }
    }
    else
      q = &smp::params[id - FPar], at = p.v[id - FPar], name = q->name, v = paramText(id - FPar, at);
    // Mentre un'automazione lo muove si vede il suo valore
    int moved = 0;
    if (id >= FPar && id < FPar + smp::NParams)
    {
      Groove *g = od::GrooveTask::current();
      const int k = id - FPar;
      float to;
      moved = g->held(samplerTarget(pad, k), to);
      if (!moved && k > smp::Fine) moved = g->held(samplerTarget(AllPads, k), to);
      if (moved)
        at = q->lo + to * (q->hi - q->lo), v = paramText(k, smp::stepped(k) ? roundf(at) : at);
      else if (k <= smp::Fine) moved = g->held(samplerTarget(AllPads, k), to);
    }
    if (id >= FPar + smp::LfoLevel && id <= FPar + smp::LfoMorph && progTab != TLfo)
      name = progTab == TLayers ? "LFO > MORPH" : progTab == TPitch ? "LFO > PITCH" : "LFO > LEVEL";
    if (id == FPar + smp::LoopOut && w > 180)
      name = "THE LOOP, ON RELEASE";
    field(x, y, w, id, name, v.c_str(), size);
    if (moved)
      fill(x + w - 16, y + 34, 9, 9, Red);
    if (row)
      for (int i = 0; i < 4; i++)
        if (row[i] == id)
        {
          char b[4] = {'Q', (char)('1' + i), 0};
          fill(x, y + 60, w, 3, Amber);
          label(x + w - 8, y + 6, 12, Amber, b, 2);
        }
    if (q && q->step != 1)
    {
      const float n = (at - q->lo) / (q->hi - q->lo);
      fill(x + 10, y + 54, w - 20, 3, Well);
      if (q->lo < 0) fill(x + 10 + (int)((w - 20) * std::min(n, 0.5f)), y + 54, std::max(2, (int)((w - 20) * fabsf(n - 0.5f))), 3, Teal);
      else fill(x + 10, y + 54, (int)((w - 20) * n), 3, Teal);
    }
  }

  void SeqScreen::drawEnv(int x, int y, int w, int h, int tab)
  {
    const float *v = kit->pad(drumOf(), slot()).v;
    static const int of[3][7] = {{smp::Attack, smp::Decay, smp::Sustain, smp::Release, smp::CurveA, smp::CurveD, smp::CurveR}, {smp::FAttack, smp::FDecay, smp::FSustain, smp::FRelease, smp::FCurveA, smp::FCurveD, smp::FCurveR},
                                 {smp::PAttack, smp::PDecay, smp::PSustain, smp::PRelease, smp::PCurveA, smp::PCurveD, smp::PCurveR}};
    const int *o = of[tab == TFilter ? 1 : tab == TPitch ? 2 : 0];
    const float A = v[o[0]], D = v[o[1]], S = v[o[2]], R = v[o[3]], ca = v[o[4]], cd = v[o[5]], cr = v[o[6]];
    const float amount = tab == TFilter ? v[smp::EnvAmount] : tab == TPitch ? v[smp::PitchAmount] : 1;
    fill(x, y, w, h, Well);
    // Larghezze come le manopole, non come i secondi: si vede anche un attacco di pochi millisecondi
    const float wa = 4 + A * w * 0.28f, wd = 4 + D * w * 0.28f, wr = 4 + R * w * 0.28f, ws = w * 0.14f;
    const int zero = amount < 0 ? y + 8 : y + h - 8, tall = h - 16;
    fill(x, zero, w, 1, Line);
    for (int i = 0; i < w - 1; i += 2)
    {
      float t = i, e;
      if (t < wa) e = smp::shape(ca, true, t / wa);
      else if ((t -= wa) < wd) e = 1 - (1 - S) * smp::shape(cd, false, t / wd);
      else if ((t -= wd) < ws) e = S;
      else if ((t -= ws) < wr) e = S * (1 - smp::shape(cr, false, t / wr));
      else break;
      const int k = (int)(e * tall * std::max(0.06f, fabsf(amount)));
      fill(x + i, amount < 0 ? zero : zero - k, 2, std::max(k, 1), t < 0 ? Dim : Teal);
    }
    const char *names[] = {"A", "D", "S", "R"};
    const float at[] = {0, wa, wa + wd, wa + wd + ws};
    for (int i = 0; i < 4; i++)
    {
      if (i) fill(x + (int)at[i], y, 1, h, Line);
      if (i < 3 && at[i + 1] - at[i] < 24) continue;   // troppo stretto per la lettera
      label(x + (int)at[i] + 6, amount < 0 ? y + h - 22 : y + 6, 14, Dim, names[i]);
    }
  }

  void SeqScreen::drawTab(Groove *g)
  {
    const int pr = drumOf(), sel = slot();
    const smp::Pad &p = kit->pad(pr, sel);
    char a[120];
    auto line = [&](int r, int y, int x0 = 16, int w = 308, int size = 24) { const int *row = progRow(-1 - r); for (int c = 0; c < 4; c++) cell(x0 + c * (w + 5), y, w, row[c], size); };
    if (progTab == TLayers)
    {
      line(0, 182);
      // Quanto pesa ogni layer: con MORPH segue la manopola, con ALL TOGETHER suonano tutti
      std::vector<int> full;
      for (int l = 0; l < smp::Layers; l++)
        if (p.layer[l].sample) full.push_back(l);
      const int pick = (int)p.v[smp::LayerPick];
      for (int l = 0; l < smp::Layers; l++)
      {
        const smp::Layer &y = p.layer[l];
        const smp::Sample *q = kit->sample(y.sample);
        const int Y = 262 + l * 106, slot = (int)(std::find(full.begin(), full.end(), l) - full.begin());
        float weight = q ? 1 : 0;
        if (q && pick == smp::Morphing && full.size() > 1)
        {
          const float far = fabsf(p.v[smp::Morph] * (full.size() - 1) - slot);
          weight = far < 1 ? cosf(far * 1.5707963f) : 0;
        }
        const bool on = curLayer == l;
        fill(16, Y, 1248, 98, on ? Panel2 : Panel);
        fill(16, Y + 98 - (int)(98 * weight), 8, (int)(98 * weight), Teal);
        snprintf(a, sizeof a, "LAYER %d", l + 1);
        label(34, Y + 10, 14, on ? Amber : Dim, a);
        const bool here = focus == FLay + 10 * l;
        label(34, Y + 32, 22, !q ? Dim : q->missing ? Red : Text, q ? q->name.c_str() : "EMPTY", 0, 296);
        std::string what = pick == smp::ByVelocity && q ? "" : q && pick == smp::Morphing ? std::to_string((int)lrintf(weight * 100)) + "%" : "";
        if (q && pick == smp::ByVelocity)
        {
          // Da quale velocity suona davvero
          bool set = false;
          for (int k : full) set |= p.layer[k].v[smp::LVelFrom] > 0;
          int from = set ? (int)y.v[smp::LVelFrom] : slot * 127 / (int)full.size() + (slot > 0), to = 127;
          for (int k : full)
          {
            const int f = set ? (int)p.layer[k].v[smp::LVelFrom] : 0;
            if (set && f > from) to = std::min(to, f - 1);
          }
          if (!set) to = (slot + 1) * 127 / (int)full.size();
          snprintf(a, sizeof a, "VELOCITY %d-%d", std::max(from, 1), to);
          what = a;
        }
        label(34, Y + 66, 15, Dim, what.c_str());
        if (here) frame(26, Y + 4, 312, 90, Amber);
        hot(16, Y, 330, 98, Field, FLay + 10 * l);
        static const int order[] = {2, 3, 4, 5, 1, 6, 7};
        for (int k = 0; k < 7; k++)
          cell(346 + k * 131, Y + 18, 127, FLay + 10 * l + order[k], 20);
      }
      static const char *help[] = {"The velocity chooses one layer. FROM VEL on AUTO splits the range in equal parts.", "One layer at random at every hit, never the same twice in a row with three or four.", "One layer after the other at every hit.",
                                   "All the layers sound together, each with its own level.", "The layers are in a row, 1 to 4: MORPH fades from one to the next. Velocity and LFO can move it."};
      label(16, 692, 15, Dim, (std::string(help[pick % 5]) + (isZones() ? "  Samples and slices are always for this zone only." : "")).c_str());
      return;
    }
    if (progTab == TAmp || progTab == TFilter || progTab == TPitch)
    {
      drawEnv(16, 182, 1248, 188, progTab);
      const int more = progTab == TFilter && isZones();
      if (more) cell(16, 628, 308, FPar + smp::KeyCutoff);
      const bool porta = progTab == TPitch && isZones();
      for (int r = 0; r < 3 + porta; r++) line(r, 382 + r * 82);
      if (porta)
      {
        static const char *help[] = {"PORTAMENTO  EVERY NOTE: each note slides from the one before.", "PORTAMENTO  LEGATO ONLY: it slides when you play a note while holding the one before.", "PORTAMENTO  SLIDE: the held sound moves to the new note without a new attack, like an 808. Notes must overlap; VOICES on MONO."};
        const smp::Program &q = kit->state().programs[pr];
        label(16, 704, 15, q.glideWhen == smp::GlideSlide && q.poly != 1 ? Amber : Dim, help[q.glideWhen % 3]);
        return;
      }
      static const char *help[] = {"The volume of the sound. CURVES: 0 is exponential, 50 is a straight line, 100 is logarithmic. A pad with a loop lasts as long as you hold it.",
                                   "This envelope moves CUTOFF by ENV AMOUNT: 0% nothing, +100% opens it fully, -100% closes it fully.",
                                   "This envelope bends the pitch by ENV AMOUNT, up to 4 octaves up or down, then goes back. With VEL > AMOUNT soft hits bend less."};
      label(more ? 336 : 16, 640, 15, Dim, help[progTab == TFilter ? 1 : progTab == TPitch ? 2 : 0]);
      if (progTab == TFilter && !p.v[smp::Filter])
        label(336 * more + 16 * !more, 664, 15, Amber, "The filter is OFF: choose LOW PASS, BAND PASS or HIGH PASS.");
      if (progTab == TPitch)
        label(16, 664, 15, Dim, "For a kick: amount +24 st, a short decay, sustain 0%.");
      return;
    }
    if (progTab == TLfo)
    {
      const int X = 16, Y = 182, W = 1248, H = 188, mid = Y + H / 2;
      fill(X, Y, W, H, Well);
      fill(X, mid, W, 1, Line);
      static const float steps[] = {0.3f, -0.7f, 0.9f, -0.2f};
      for (int i = 0; i < W; i += 2)
      {
        const float t = i * 4.0f / W;                // quattro cicli
        const int k = (int)(smp::lfoWave((int)p.v[smp::LfoShapeP], t - (int)t, steps[(int)t & 3]) * (H / 2 - 10));
        fill(X + i, k > 0 ? mid - k : mid, 2, std::max(2, abs(k)), Teal);
      }
      for (int r = 0; r < 3; r++) line(r, 382 + r * 82);
      label(16, 640, 15, Dim, "One LFO for the pad, five things to move. SYNC follows the tempo of the sequence; with SYNC on OFF the speed is SPEED.");
      label(16, 664, 15, Dim, "START: EVERY HIT begins the wave again with each note, FREE lets it run. FADE IN brings it in slowly.");
      return;
    }
    // OUT
    line(0, 182);
    snprintf(a, sizeof a, "%s   >   %s", slotName(sel).c_str(), p.v[smp::Out] ? outText((int)p.v[smp::Out]).c_str() : (kit->state().programs[pr].out ? outText(kit->state().programs[pr].out) + "   (WITH THE PROGRAM)" : "A FREE CHANNEL, WITH THE FIRST SOUND").c_str());
    fill(16, 270, 1248, 80, Panel);
    label(34, 296, 26, Text, a);
    label(16, 372, 16, Dim, isZones() ? "OUT on TRACK: the zone goes where the program goes. Any other choice sends only this zone there." : "OUT on TRACK: the pad goes where the program goes. Any other choice sends only this pad there.");
    label(16, 398, 16, Dim, "The mixer channels give levels, sends and submixes. MASTER, SUB and OUT skip the channels.");
    int own = 0;
    for (int i = 0; i < smp::Pads; i++)
      own += kit->pad(pr, i).v[smp::Out] != 0;
    snprintf(a, sizeof a, own ? (isZones() ? "%d ZONES OF THIS PROGRAM HAVE THEIR OWN OUTPUT" : "%d PADS OF THIS PROGRAM HAVE THEIR OWN OUTPUT") : isZones() ? "ALL THE ZONES FOLLOW THE PROGRAM" : "ALL THE PADS FOLLOW THE PROGRAM", own);
    label(16, 432, 16, own ? Amber : Dim, a);
  }

  // ------------------------------------------- program fuori dal progetto

  // Le cartelle di PROJECT e SAVE / LOAD
  void SeqScreen::placeBar(const std::string &at, const std::string &home)
  {
    button(16, 62, 150, 52, page() == Lib ? "PROGRAMS" : "PROJECTS", SPlaceHome, Panel2, at == home);
    button(172, 62, 90, 52, "DISKS", SPlaceDisks, Panel2, at == mediaRoot);
    button(268, 62, 64, 52, "UP", SPlaceUp, at == mediaRoot ? Panel : Panel2);
    fill(338, 62, 294, 52, Panel);
    std::string where = at == home ? "home/front/" + at.substr(at.rfind('/') + 1) : at == mediaRoot ? "ALL THE DISKS" : at.compare(0, mediaRoot.size() + 1, mediaRoot + "/") ? at : at.substr(mediaRoot.size() + 1);
    const bool akai = at != home && isAkai(at);
    while (where.size() > 28 && where.find('/') != std::string::npos)
      where = where.substr(where.find('/') + 1);
    label(348, akai ? 70 : 78, 17, Text, where.c_str(), 0, 276);
    if (akai) label(348, 93, 14, Amber, "AKAI INTERNAL: READ ONLY");
  }
  void SeqScreen::goTo(std::string path)
  {
    const bool lib = page() == Lib;
    std::string &at = lib ? libAt : projects.at;
    int &pick = lib ? libPick : projPick, &first = lib ? libFirst : projFirst;
    const std::string was = at;
    at = path;
    pick = first = 0, fresh = true;
    if (lib) libRefresh();
    else projects.refresh();
    // Risalendo resta scelta la cartella da cui si viene
    if (!was.compare(0, path.size() + 1, path + "/"))
    {
      const std::string from = was.substr(path.size() + 1, was.find('/', path.size() + 1) - path.size() - 1);
      for (size_t i = 0; lib ? i < library.size() : i < projects.items.size(); i++)
        if ((lib ? library[i].name : projects.items[i].name) == from) pick = (int)i;
    }
    focus = FProj;
  }
  // I dischi interni della MPC sono di Akai: da li' si legge soltanto
  // I dischi interni di Akai: si leggono e basta (boot/guard.h lo fa rispettare a tutto il programma, ER-301 compreso)
  bool SeqScreen::isAkai(const std::string &dir) const
  {
    if (dir.compare(0, mediaRoot.size() + 1, mediaRoot + "/")) return false;
    const std::string disk = dir.substr(mediaRoot.size() + 1, dir.find('/', mediaRoot.size() + 1) - mediaRoot.size() - 1);
    return !disk.compare(0, 4, "acvs") || (!disk.compare(0, 3, "az0") && disk.find("-internal") != std::string::npos);
  }
  bool SeqScreen::canWrite(const std::string &dir)
  {
    const std::string mine = libDir.substr(0, libDir.rfind('/'));   // la cartella del programma, ovunque sia
    if (dir == mine || !dir.compare(0, mine.size() + 1, mine + "/"))
      return true;
    if (dir == mediaRoot || dir.compare(0, mediaRoot.size() + 1, mediaRoot + "/")) { say("OPEN A DISK FIRST"); return false; }
    if (isAkai(dir)) { say("THE AKAI INTERNAL DISK IS READ ONLY"); return false; }
    if (access(dir.c_str(), W_OK)) { say("THIS DISK CANNOT BE WRITTEN"); return false; }
    return true;
  }

  smp::Kit::Card &SeqScreen::libCard(Saved &q)
  {
    if (!q.read)
      q.read = true, q.card = smp::Kit::peek(q.path);
    return q.card;
  }
  void SeqScreen::libRefresh()
  {
    const std::string was = libPick < (int)library.size() ? library[libPick].path : "";
    library.clear();
    DIR *d = opendir(libAt.c_str());
    if (!d && libAt != libDir)
      d = opendir((libAt = libDir).c_str());         // disco scollegato
    if (d)
    {
      while (dirent *e = readdir(d))
      {
        if (e->d_name[0] == '.')
          continue;
        const std::string p = libAt + "/" + e->d_name;
        struct stat st, in;
        if (stat(p.c_str(), &st))
          continue;
        const bool dir = S_ISDIR(st.st_mode);
        if (dir ? !stat((p + "/program.txt").c_str(), &in) : smp::isProgramFile(e->d_name))
          library.push_back({e->d_name, p, dir ? 1 : 2, smp::Kit::Card(), false});
        else if (dir)
          library.push_back({e->d_name, p, 0, smp::Kit::Card(), true});
      }
      closedir(d);
    }
    std::sort(library.begin(), library.end(), [](const Saved &a, const Saved &b) { return !a.kind != !b.kind ? !a.kind : strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
    libPick = std::min(libPick, std::max(0, (int)library.size() - 1));
    for (size_t i = 0; i < library.size(); i++)
      if (library[i].path == was) libPick = (int)i;
  }
  void SeqScreen::libSave(const std::string &n)
  {
    if (!hasProg() || !canWrite(libAt))
      return;
    if (kit->state().programs[drumOf()].name != n)
      kit->rename(drumOf(), n);
    kit->saveProgram(drumOf(), libAt + "/" + n, libCopy) ? say("SAVING %s...", n.c_str()) : say("THIS PROGRAM IS EMPTY");
  }
  void SeqScreen::drawLib(Groove *g)
  {
    const int N = 9, H = 58, n = (int)library.size();
    char a[96];
    libPick = std::min(libPick, std::max(0, n - 1));
    if (libPick < libFirst) libFirst = libPick;
    if (libPick >= libFirst + N) libFirst = libPick - N + 1;
    placeBar(libAt, libDir);
    fill(16, 124, 616, N * H + 8, focus == FProj ? Panel : Well);
    if (!n)
      label(324, 360, 20, Dim, libAt == libDir ? "NO SAVED PROGRAMS YET" : "NO PROGRAMS OR FOLDERS HERE", 1);
    bool one = true;                                 // si legge un program per immagine: scorrendo non si aspetta mai
    for (int i = 0; i < N && libFirst + i < n; i++)
    {
      const int k = libFirst + i, y = 128 + i * H;
      Saved &q = library[k];
      if (q.kind == 1 && !q.read && one)
        libCard(q), one = false;
      fill(20, y, 608, H - 4, k == libPick ? Panel2 : Panel);
      if (k == libPick)
        frame(20, y, 608, H - 4, Amber);
      label(38, y + 14, 24, q.kind ? Text : Violet, q.name.c_str(), 0, q.kind ? 390 : 520);
      if (!q.kind) snprintf(a, sizeof a, ">");
      else if (q.kind == 2 && !q.read) snprintf(a, sizeof a, "%s", !strcasecmp(q.name.c_str() + q.name.rfind('.') + 1, "akp") ? "AKAI S5000 / S6000" : !strcasecmp(q.name.c_str() + q.name.rfind('.') + 1, "pgm") ? "MPC1000 / JJOS" : "MPC");
      else if (!q.read) a[0] = 0;
      else if (!q.card.ok) snprintf(a, sizeof a, "NOT READABLE");
      else snprintf(a, sizeof a, "%s   %d SAMPLE%s", q.card.keys ? "KEYS" : "DRUM", q.card.samples, q.card.samples == 1 ? "" : "S");
      label(612, y + 19, 15, q.kind == 1 && q.card.keys ? Violet : q.kind == 1 ? Teal : Dim, a, 2);
      hot(20, y, 608, H - 4, ProjRow, k);
    }
    const bool have = hasProg(), full = have && kit->used(drumOf());
    const std::string mine = have ? kit->state().programs[drumOf()].name : "";
    snprintf(a, sizeof a, "PROGRAM ON TRACK %02d  %s", s.track + 1, s.trackName);
    fill(656, 66, 608, 92, Panel);
    label(672, 76, 14, Dim, a);
    label(672, 102, 34, full ? Text : Dim, have ? (mine + (full ? "" : "  (EMPTY)")).c_str() : "THE ER-301", 0, 580);
    button(656, 170, 196, 90, "SAVE", SLibSave, full ? Green : Panel);
    button(862, 170, 196, 90, "SAVE AS...", SLibAs, full ? Panel2 : Panel);
    button(1068, 170, 196, 90, "RENAME", SRename, have ? Panel2 : Panel);
    button(656, 268, 608, 60, libCopy ? "COPY THE SAMPLES WITH IT:  ON" : "COPY THE SAMPLES WITH IT:  OFF", SLibCopy, Panel2, libCopy);
    label(656, 352, 20, Amber, n ? library[libPick].name.c_str() : "", 0, 600);
    const bool dir = n && !library[libPick].kind;
    button(656, 384, 300, 90, dir ? "OPEN FOLDER" : "LOAD AS NEW", SLibNew, n ? Panel2 : Panel);
    const bool fits = n && !dir && have && (!library[libPick].read || library[libPick].card.keys == isZones());
    snprintf(a, sizeof a, have ? "REPLACE %s" : "REPLACE", mine.c_str());
    button(964, 384, 300, 90, a, SLibHere, fits ? Panel2 : Panel);
    label(660, 498, 16, Dim, "LOAD AS NEW uses an empty program and puts it on this track.");
    label(660, 522, 16, Dim, "REPLACE changes the program of this track, for every track that uses it.");
    label(660, 546, 16, Dim, "In both cases UNDO brings back what was there.");
    label(660, 582, 16, Dim, "With COPY ON the folder holds everything: use it on any machine.");
    label(660, 606, 16, Dim, "With COPY OFF the samples stay where they are on the disk;");
    label(660, 630, 16, Dim, "those changed here are always saved with the program.");
    label(24, 672, 16, Dim, "Jog wheel: choose.  Push: load as new, or open the folder.");
    label(24, 696, 16, Dim, libAt == libDir ? "Reads .xpm, .pgm and .akp too: open DISKS. Their samples must be in the same folder." : "SAVE puts the program in this folder. Reads .xpm, .pgm and .akp.");
    const char *names[] = {"PROGRAM", "SAMPLES", "MIXER", "PROJECT", "TRACK -", "TRACK +"};
    static const bool lit[] = {false, false, false, false, false, false};
    static const int codes[] = {SProg, 0, 0, 0, KTrackMinus, KTrackPlus};
    keys(names, lit, codes);
    static const int pages[] = {Files, Mix, Proj};
    for (int i = 0; i < 3; i++)
      hits[hits.size() - 5 + i].kind = Tab, hits[hits.size() - 5 + i].a = pages[i];
  }

  // KEYGROUP: le zone sopra la tastiera
  void SeqScreen::drawZones(Groove *g)
  {
    const int pr = drumOf(), X = 16, W = 1248, Y = 182, H = 176, KY = 362, KH = 58;
    const smp::Program &P = kit->state().programs[pr];
    static const bool black[] = {false, true, false, true, false, false, true, false, true, false, true, false};
    auto kx = [&](int n) { return X + n * W / 128; };
    fill(X, Y, W, H, Well);
    for (int n = 0; n < 128; n += 12)
      fill(kx(n), Y, 1, H, Line);
    // Le zone che si sovrappongono vanno su piani diversi
    std::vector<int> z;
    for (int i = 0; i < smp::Pads; i++)
      if (!P.pad[i].empty())
        z.push_back(i);
    std::sort(z.begin(), z.end(), [&](int a, int b) { const float x = P.pad[a].v[smp::KeyLow], y = P.pad[b].v[smp::KeyLow]; return x != y ? x < y : a < b; });
    std::vector<int> top;                            // ultimo tasto di ogni piano
    std::vector<int> floor(z.size());
    for (size_t i = 0; i < z.size(); i++)
    {
      size_t k = 0;
      while (k < top.size() && top[k] >= P.pad[z[i]].v[smp::KeyLow]) k++;
      if (k == top.size()) top.push_back(0);
      top[k] = (int)P.pad[z[i]].v[smp::KeyHigh], floor[i] = (int)k;
    }
    const int rowsN = std::max(2, (int)top.size()), rh = H / rowsN;
    for (int pass = 0; pass < 2; pass++)
      for (size_t i = 0; i < z.size(); i++)
      {
        if ((z[i] == curZone) != (pass == 1))
          continue;
        const smp::Pad &p = P.pad[z[i]];
        const smp::Sample *q = kit->any(pr, z[i]);
        const int lo = (int)p.v[smp::KeyLow], hi = (int)p.v[smp::KeyHigh], root = (int)p.v[smp::KeyRoot], x = kx(lo), w = std::max(3, kx(hi + 1) - x - 1), y = Y + H - (floor[i] + 1) * rh;
        const bool on = z[i] == curZone;
        fill(x, y + 1, w, rh - 2, on ? Amber : Panel2);
        fill(std::min(std::max(kx(root), x), x + w - 3), y + rh - 7, std::min(w, W / 128), 5, on ? Ink : Teal);
        if (w > 40 && rh > 18)
          label(x + 6, y + rh / 2 - 11, 15, on ? Ink : q && q->missing ? Red : Text, q ? q->name.c_str() : "", 0, w - 10);
        hot(x, y, w + 1, rh, PadBox, z[i]);
      }
    if (z.empty())
      label(640, Y + H / 2 - 30, 22, Dim, "NO SOUNDS YET: TOUCH LOAD, THEN CHOOSE A FILE OR A WHOLE FOLDER", 1);
    // Tastiera
    for (int n = 0; n < 128; n++)
      fill(kx(n), KY, kx(n + 1) - kx(n) - 1, black[n % 12] ? KH - 22 : KH, n == s.padSelected ? Amber : black[n % 12] ? KeyBlack : KeyWhite);
    for (int n = 0; n < 128; n += 12)
      label(kx(n) + 2, KY + KH + 2, 13, Dim, paramText(smp::KeyRoot, n).c_str());
    hot(X, KY, W, KH + 14, KeyArea);

    char a[96];
    const smp::Sample *q = kit->of(pr, curZone);
    snprintf(a, sizeof a, P.pad[curZone].count() > 1 ? "SAMPLE OF ZONE %d, LAYER 1" : "SAMPLE OF ZONE %d", curZone + 1);
    field(X, 446, 400, FLay, a, q ? q->name.c_str() : "NONE", 22);
    for (int r = 0; r < 3; r++)
    {
      const int *row = progRow(-1 - r);
      for (int c = 0; c < 4; c++)
        cell(424 + c * 211, 446 + r * 76, 207, row[c], 22);
    }
    button(X, 522, 196, 60, P.map ? "AUTO KEYS: ON" : "AUTO KEYS: OFF", SMap, Panel2, P.map);
    button(X + 204, 522, 196, 60, learn ? "PLAY A KEY..." : "LEARN KEY", SLearn, Panel2, learn);
    button(X, 598, 196, 60, "ROOTS -12", SRootsDown, Panel2);
    button(X + 204, 598, 196, 60, "ROOTS +12", SRootsUp, Panel2);
    label(X, 676, 15, Dim, "Play or touch a key: its zone is chosen.  + and - : octave of the pads.  AUTO KEYS splits the keys half way between the root notes; moving LOW or HIGH turns it off.");
    label(X, 698, 15, Dim, "LEARN: choose LOW, HIGH or ROOT and play the key.  With ALL ZONES, LEVEL, PAN, TUNE and FINE move every zone by the same amount; ONE ZONE matches them.");
  }

  void SeqScreen::drawProg(Groove *g)
  {
    if (!kit)
      return;
    if (!hasProg()) { drawNoDrum(g); return; }
    const int pr = drumOf(), sel = slot();
    const smp::Program &P = kit->state().programs[pr];
    const smp::Pad &p = P.pad[sel];
    char a[96];
    // Traccia, program, pad
    fill(16, 62, 250, 60, Panel);
    label(26, 68, 14, Dim, "TRACK");
    snprintf(a, sizeof a, "%02d %s", s.track + 1, s.trackName);
    label(26, 89, 20, Text, a, 0, 126);
    for (int i = 0; i < 2; i++)
    {
      fill(i ? 212 : 156, 68, 50, 48, Panel2);
      label(i ? 237 : 181, 78, 24, Text, i ? "+" : "-", 1);
      hot(i ? 210 : 152, 62, 58, 60, Action, i ? KTrackPlus : KTrackMinus);
    }
    snprintf(a, sizeof a, "%02d  %s", isZones() ? pr - smp::Drums + 1 : pr + 1, P.name.c_str());
    field(274, 62, 100, FType, "TYPE", typeNames[typeOf(s.program)], 20);
    field(382, 62, 242, FProgram, "PROGRAM", a, 22);
    const smp::Sample *any = kit->any(pr, sel);
    fill(632, 62, 440, 60, Panel);
    frame(632, 62, 440, 60, Line);
    snprintf(a, sizeof a, p.count() > 1 ? (isZones() ? "ZONE   %d LAYERS" : "PAD   %d LAYERS") : isZones() ? "ZONE" : "PAD", p.count());
    label(710, 68, 14, Dim, a);
    label(644, 80, 26, Amber, isZones() ? std::to_string(sel + 1).c_str() : slotName(sel).c_str());
    label(710, 88, 22, any ? Text : Dim, any ? any->name.c_str() : "EMPTY", 0, 350);
    hot(632, 62, 440, 60, PadBox, isZones() ? sel : sel % 16);
    button(1080, 62, 184, 60, "SAVE / LOAD", SLib, Panel2);
    static const char *tabs[] = {"SAMPLE", "LAYERS", "AMP", "FILTER", "PITCH", "LFO", "OUT"};
    for (int i = 0; i < NTabs; i++)
    {
      fill(16 + i * 179, 130, 174, 44, i == progTab ? Amber : Panel2);
      label(16 + i * 179 + 87, 142, 18, i == progTab ? Ink : Text, !i && isZones() ? "KEYS" : tabs[i], 1);
      hot(16 + i * 179, 126, 179, 52, Action, STab0 + i);
    }
    if (progTab != TSample)
      drawTab(g);
    else if (isZones())
      drawZones(g);
    else
    {
      for (int i = 0; i < 16; i++)
      {
        const int id = s.bank * 16 + i, x = 16 + i % 4 * 154, y = 182 + (3 - i / 4) * 112;
        const smp::Pad &k = P.pad[id];
        const smp::Sample *q = kit->any(pr, id);
        const bool on = id == sel;
        static uint32_t hit[16], at[16];
        if (s.hits[i] != hit[i])
          hit[i] = s.hits[i], at[i] = SDL_GetTicks();
        fill(x, y, 148, 106, SDL_GetTicks() - at[i] < 90 ? Amber : q ? Panel2 : Panel);
        if (on)
          frame(x, y, 148, 106, Amber);
        label(x + 10, y + 8, 17, on ? Amber : Dim, padName(id).c_str());
        if (q)
        {
          label(x + 10, y + 33, 17, q->missing ? Red : Text, q->name.c_str(), 0, 130);
          std::string t = q->missing ? "FILE MISSING" : !q->data ? "LOADING..." : k.count() > 1 ? std::to_string(k.count()) + " LAYERS" : k.layer[0].slice ? "SLICE " + std::to_string(k.layer[0].slice) : "";
          label(x + 10, y + 57, 14, q->missing ? Red : Dim, t.c_str());
          label(x + 10, y + 82, 14, Amber, k.v[smp::Out] ? outText((int)k.v[smp::Out]).c_str() : "");
          if (k.v[smp::MuteGroup])
            label(x + 138, y + 82, 14, Dim, ("M" + std::to_string((int)k.v[smp::MuteGroup])).c_str(), 2);
        }
        hot(x, y, 154, 112, PadBox, i);
      }
      for (int i = 0; i < 4; i++)
      {
        fill(16 + i * 154, 632, 148, 48, i == s.bank ? Amber : Panel2);
        snprintf(a, sizeof a, "BANK %c", 'A' + i);
        label(90 + i * 154, 645, 19, i == s.bank ? Ink : Text, a, 1);
        hot(16 + i * 154, 630, 154, 52, Bank, i);
      }
      const smp::Sample *q = kit->of(pr, sel);
      snprintf(a, sizeof a, p.count() > 1 ? "SAMPLE ON %s, LAYER 1" : "SAMPLE ON %s", slotName(sel).c_str());
      field(656, 182, 608, FLay, a, q ? q->name.c_str() : "NONE");
      if (q && q->data)
      {
        int x0, x1;
        kit->region(pr, sel, x0, x1);
        snprintf(a, sizeof a, "%s   %s%s", timeText((x1 - x0) / (double)q->data->rate).c_str(), q->data->channels > 1 ? "STEREO" : "MONO", q->edited ? "   IN THE PROJECT" : "");
        label(1254, 190, 14, Dim, a, 2);
      }
      for (int r = 0; r < 3; r++)
      {
        const int *row = progRow(-1 - r);
        for (int c = 0; c < 4; c++)
          cell(656 + c * 153, 256 + r * 84, 149, row[c], 20);
      }
      label(656, 520, 15, Dim, editAll ? "CHANGES GO TO ALL 64 PADS" : "More sounds on this pad: LAYERS.  Envelopes: AMP and FILTER.", 0);
      label(656, 544, 15, Dim, "Q-Links follow the row in use.  + and - choose the pad.");
      label(656, 568, 15, Dim, "STOP twice: silence.  UNDO here works on the sampler.");
      button(656, 632, 300, 48, "TRIM / CHOP THIS PAD", STrim, Panel2);
      button(964, 632, 300, 48, "LOAD A SAMPLE", SLoad, Green);
    }
    char load[24], trim[24];
    snprintf(load, sizeof load, "LOAD LAYER %d", curLayer + 1);
    snprintf(trim, sizeof trim, "TRIM LAYER %d", curLayer + 1);
    const bool wide = isZones() ? editZones : editAll;
    const char *all = isZones() ? (wide ? "EDIT: ALL ZONES" : "EDIT: ONE ZONE") : wide ? "EDIT: ALL PADS" : "EDIT: ONE PAD";
    if (progTab == TLayers)
    {
      const char *names[] = {load, trim, "CLEAR LAYER", all, isZones() ? "COPY ZONE" : "COPY PAD", isZones() ? "PASTE ZONE" : "PASTE PAD"};
      bool lit[] = {false, false, false, wide, false, false};
      static const int codes[] = {SLoad, STrim, SClearLayer, SAll, SCopyPad, SPastePad};
      keys(names, lit, codes);
      return;
    }
    if (isZones() && progTab == TSample)
    {
      const char *names[] = {"LOAD", "TRIM / LOOP", "ADD ZONE", "REMOVE ZONE", all, "GRID"};
      bool lit[] = {false, false, false, false, wide, false};
      static const int codes[] = {SLoad, STrim, SAddZone, SDropZone, SAll, 0};
      keys(names, lit, codes);
      hits[hits.size() - 1].kind = Tab;
      hits[hits.size() - 1].a = Grid;
      return;
    }
    const char *names[] = {isZones() ? "COPY ZONE" : "COPY PAD", isZones() ? "PASTE ZONE" : "PASTE PAD", isZones() ? "REMOVE ZONE" : "CLEAR PAD", all, "GRID", "MIXER"};
    bool lit[] = {false, false, false, wide, false, false};
    const int codes[] = {SCopyPad, SPastePad, isZones() ? SDropZone : SClearPad, SAll, 0, 0};
    keys(names, lit, codes);
    hits[hits.size() - 2].kind = hits[hits.size() - 1].kind = Tab;
    hits[hits.size() - 2].a = Grid;
    hits[hits.size() - 1].a = Mix;
  }

  void SeqScreen::drawWave()
  {
    fill(WX, WY, WW, WH, Well);
    fill(WX, MY, WW, MH, Well);
    const smp::Sample *q = kit->sample(trimId);
    const smp::Data *d = q ? q->data.get() : 0;
    if (!d)
    {
      label(640, WY + WH / 2 - 14, 22, q && q->missing ? Red : Dim, !q ? (kit->state().samples.empty() ? "NO SAMPLES YET: RECORD ONE, OR LOAD IT FROM SAMPLES" : trimPool ? "NO SAMPLE" : "THIS PAD IS EMPTY: TOUCH THE NAME ABOVE TO CHOOSE A SAMPLE") : q->missing ? "THE FILE IS MISSING: RECONNECT ITS DISK AND LOAD THE PROJECT AGAIN" : "LOADING...", 1);
      return;
    }
    // Una colonna ogni due punti; si ricalcola solo se cambia l'inquadratura
    const int N = WW / 2;
    if (waveOf != d || waveA != viewA || waveB != viewB)
    {
      waveOf = d, waveA = viewA, waveB = viewB;
      wave.resize(N * 2);
      for (int i = 0; i < N * 2; i++)
      {
        const double a = i < N ? viewA : 0, span = i < N ? viewB - viewA : d->frames;
        const int k = i % N, f0 = (int)(a + span * k / N), f1 = std::max(f0 + 1, (int)(a + span * (k + 1) / N));
        float lo, hi;
        d->range(f0, f1 + 1, lo, hi);
        const int half = i < N ? WH / 2 - 4 : MH / 2 - 1;
        wave[i] = {(short)(-std::min(hi, 1.0f) * half), (short)(-std::max(lo, -1.0f) * half)};
      }
    }
    int a = 0, b = 0;
    const bool have = trimRegion(a, b);
    const int xa = have ? (int)std::min(std::max(waveX(a), (double)WX), (double)WX + WW) : WX, xb = have ? (int)std::min(std::max(waveX(b), (double)WX), (double)WX + WW) : WX + WW;
    if (have && xb > xa)
      fill(xa, WY, xb - xa, WH, Panel2);
    fill(WX, WY + WH / 2, WW, 1, Line);
    for (int i = 0; i < N; i++)
    {
      const int x = WX + i * 2, y = WY + WH / 2;
      fill(x, y + wave[i].first, 2, std::max(1, wave[i].second - wave[i].first), !have || (x >= xa && x < xb) ? Teal : Line);
      fill(x, MY + MH / 2 + wave[N + i].first, 2, std::max(1, wave[N + i].second - wave[N + i].first), Dim);
    }
    char t[32];
    auto line = [&](double f, uint32_t c, int wdt) { const int x = (int)waveX(f); if (x >= WX && x < WX + WW) fill(x, WY, wdt, WH, c); };
    if (chopping)
    {
      if (!lazy)
        for (size_t i = 0; i < q->slices.size(); i++)
        {
          const double x = waveX(q->slices[i].start), x2 = waveX(q->slices[i].end);
          line(q->slices[i].start, BarLine, 1);
          line(q->slices[i].end, BarLine, 1);
          if (x2 > WX && x < WX + WW && x2 - x > 16)
          {
            snprintf(t, sizeof t, "%d", (int)i + 1);
            label(std::max(WX, (int)x) + 5, WY + WH - 20, 14, (int)i + 1 == curSlice ? Amber : Dim, t);
          }
          fill(WX + (int)((int64_t)q->slices[i].start * WW / d->frames), MY, 1, MH, BarLine);
        }
      else
        for (int m : lazyMarks)
        {
          line(m, Amber, 2);
          fill(WX + (int)((int64_t)m * WW / d->frames), MY, 1, MH, Amber);
        }
      if (!lazy)
        line(cutAt, Violet, 1);
    }
    if (have && !lazy)
      for (int e = 0; e < 2; e++)
      {
        const double x = waveX(e ? b : a);
        if (x < WX - 1 || x > WX + WW + 1)
          continue;
        const bool on = focus == (e ? FEnd : FStart);
        const int px = std::min((int)x, WX + WW - 2);
        fill(px, WY, 2, WH, on ? Amber : Text);
        const int hx = e ? px - 40 : px + 2;           // maniglia dalla parte del suono
        fill(std::min(std::max(hx, WX), WX + WW - 40), WY + e * 28, 40, 26, on ? Amber : Text);
        label(std::min(std::max(hx, WX), WX + WW - 40) + 20, WY + 5 + e * 28, 14, Ink, e ? "END" : "ST", 1);
      }
    int kind, at;
    if (have && trimLoop(kind, at) && kind)
    {
      const double x = waveX(at);
      if (x >= WX - 1 && x <= WX + WW)
      {
        const int px = std::min((int)x, WX + WW - 2), hx = std::min(px + 2, WX + WW - 52);
        const bool on = focus == FLoopAt;
        // Le due parti che si sovrappongono: cio' che precede il loop entra mentre la fine se ne va
        const int fade = kind == smp::Forward ? kit->fadeFor(b, at, trimFade(), 0) : 0;
        for (int e = 0; fade && e < 2; e++)
        {
          const double f1 = waveX(e ? b : at), f0 = waveX((e ? b : at) - fade);
          for (int i = std::max(WX, (int)f0); i < std::min(f1, (double)WX + WW); i += 3)
          {
            const float t = (float)((i - f0) / (f1 - f0)), h = 6 + 38 * (e ? 1 - t : t);
            fill(i, WY + WH - (int)h, 2, (int)h, e ? Amber : Violet);
          }
        }
        fill(px, WY, 2, WH, on ? Amber : Violet);
        fill(hx, WY + 56, 52, 26, on ? Amber : Violet);
        label(hx + 26, WY + 61, 14, Ink, "LOOP", 1);
      }
    }
    const double pos = engine->position(d);
    if (pos >= 0)
    {
      line(pos, Text, 2);
      fill(WX + (int)(pos * WW / d->frames), MY, 2, MH, Text);
    }
    const int va = (int)(viewA * WW / d->frames), vb = std::max(va + 4, (int)(viewB * WW / d->frames));
    frame(WX + va, MY, vb - va, MH, Amber);
    hot(WX, WY, WW, WH, Wave);
    hot(WX, MY - 4, WW, MH + 10, WaveMap);
  }

  void SeqScreen::drawTrim(Groove *g)
  {
    if (!kit)
      return;
    const smp::Sample *q = kit->sample(trimId);
    const smp::Data *d = q ? q->data.get() : 0;
    char a[120];
    // Il nome si tocca: jog, Q1, + e - scorrono tutti i sample del progetto
    const bool named = focus == FTrimName;
    const std::vector<int> all = kit->ids();
    fill(16, 60, 390, 44, named ? Panel2 : Panel);
    if (named || trimPool)
      frame(16, 60, 390, 44, named ? Amber : Line);
    snprintf(a, sizeof a, "   %d OF %d", (int)(std::find(all.begin(), all.end(), trimId) - all.begin()) + 1, (int)all.size());
    label(54, 63, 13, named ? Amber : Dim, ((trimPool || !hasProg() ? std::string("SAMPLE") + (q ? a : "") : slotName(slot()) + (curLayer ? "  LAYER " + std::to_string(curLayer + 1) : "") + "   " + kit->state().programs[drumOf()].name) + (q && q->edited ? "   IN THE PROJECT" : "")).c_str());
    label(54, 80, 19, Text, q ? q->name.c_str() : all.empty() ? "NO SAMPLES YET" : "TOUCH TO CHOOSE A SAMPLE", 0, 312);
    label(34, 70, 24, named ? Amber : Dim, "<", 1);
    label(388, 70, 24, named ? Amber : Dim, ">", 1);
    hot(16, 56, 390, 52, Field, FTrimName);
    struct { const char *t; int k, x, w; bool lit; } top[] = {{"TRIM", SModeTrim, 414, 120, !chopping}, {"CHOP", SModeChop, 538, 120, chopping}, {"ZOOM -", SZoomOut, 674, 94, false}, {"ZOOM +", SZoomIn, 772, 94, false},
                                                             {"ALL", SZoomAll, 870, 70, false}, {"ZERO SNAP", SSnap, 956, 130, snapZero}, {"LINKED", SLink, 1090, 174, linked}};
    for (auto &b : top)
    {
      if (b.k == SLink && !chopping)
        continue;
      fill(b.x, 60, b.w, 44, b.lit ? Amber : Panel2);
      label(b.x + b.w / 2, 72, 17, b.lit ? Ink : Text, b.k == SLink ? (linked ? "SLICES LINKED" : "SLICES FREE") : b.t, 1);
      hot(b.x, 56, b.w + 4, 52, Action, b.k);
    }
    drawWave();
    int x0 = 0, x1 = 0;
    const bool have = trimRegion(x0, x1);
    if (!chopping)
    {
      const bool on = q && q->beat > 0;
      fill(1090, 60, 174, 44, on ? Amber : Panel2);
      if (on)
      {
        snprintf(a, sizeof a, "%.1f BPM", q->beat);
        label(1177, 63, 13, Ink, "TEMPO LOCK", 1), label(1177, 80, 18, Ink, a, 1);
      }
      else label(1177, 72, 17, d ? Text : Dim, "TEMPO LOCK", 1);
      hot(1086, 56, 182, 52, Action, TlOpen);
    }
    const double rate = d ? d->rate : 1;
    const std::string sa = have ? timeText(x0 / rate) + "   " + std::to_string(x0) : "-", sb = have ? timeText(x1 / rate) + "   " + std::to_string(x1) : "-";
    const int Y = 486;
    if (!chopping)
    {
      int kind = 0, at = 0;
      trimLoop(kind, at);
      static const char *kinds[] = {"OFF", "ON", "PING PONG"};
      field(16, Y, 196, FStart, "START  (Q1)", sa.c_str(), 19);
      field(220, Y, 196, FEnd, "END  (Q2)", sb.c_str(), 19);
      field(424, Y, 134, FTrimLoop, "LOOP", kinds[kind], 20);
      field(566, Y, 206, FLoopAt, "LOOP FROM", kind && have ? (timeText(at / rate) + "   " + std::to_string(at)).c_str() : "-", 19);
      // Quanto dura davvero, e se prima del loop non c'e' abbastanza suono
      bool cut = false;
      const int fade = kind == smp::Forward && have ? kit->fadeFor(x1, at, trimFade(), &cut) : 0;
      snprintf(a, sizeof a, "%d%%   %s", (int)lrintf(trimFade() * 100), timeText(fade / rate).c_str());
      field(780, Y, 180, FTrimFade, cut ? "XFADE: LIMITED" : "LOOP XFADE", kind == smp::Forward ? a : "-", 19);
      fill(968, Y, 146, 60, Panel);
      label(978, Y + 6, 14, Dim, d ? (d->channels > 1 ? "LENGTH   ST" : "LENGTH   MONO") : "LENGTH");
      label(978, Y + 27, 19, Text, have ? timeText((x1 - x0) / rate).c_str() : "-");
      button(1122, Y, 142, 60, "PLAY", SPlay, Green);
      label(16, 568, 16, Amber, "EDIT THE AUDIO");
      label(170, 569, 15, Dim, "Always on a copy kept in the project: the original file never changes. Pads with the same sample follow, except for CROP.");
      struct { const char *t; int k; } ed[] = {{"CROP", SCrop}, {"NORMALIZE", SNormalize}, {"REVERSE", SFlip}, {"MONO: L+R", SMonoSum}, {"MONO: L", SMonoL}, {"MONO: R", SMonoR}, {"DUPLICATE", SDuplicate}, {"FIND SCALE", FnOpen}, {"STEMS", SmOpen}};
      for (int i = 0; i < 9; i++)
        button(16 + i * 139, 594, i < 8 ? 133 : 136, 56, ed[i].t, ed[i].k, d ? Panel2 : Panel);
      int x = 16;
      if (trimPool && hasProg())
      {
        snprintf(a, sizeof a, "PUT IT ON %s OF %s", slotName(slot()).c_str(), kit->state().programs[drumOf()].name.c_str());
        button(16, 658, 353, 44, a, SOnPad, q ? Panel2 : Panel);
        x = 374;
      }
      button(x, 658, 174, 44, "RENAME", SRenameSample, q ? Panel2 : Panel);
      // I pad da 1 a 7, anche a schermo
      static const char *how[] = {"1 PLAY", "2 LOOP", "3 BEFORE", "4 AFTER", "5 REVERSE", "6 INTO END", "7 WHOLE"};
      const int from = x + 186, w = (1264 - from) / smp::Kit::NListens, looping = engine->loopingPad(smp::ChopProgram);
      for (int i = 0; i < smp::Kit::NListens; i++)
      {
        const bool can = have && (i != smp::Kit::BeforeStart || x0 > 0) && (i != smp::Kit::AfterEnd || x1 < d->frames);
        fill(from + i * w, 658, w - 4, 44, looping == i ? Amber : can ? Panel2 : Panel);
        label(from + i * w + (w - 4) / 2, 672, 14, looping == i ? Ink : can ? Text : Dim, how[i], 1);
        hot(from + i * w, 658, w, 48, Action, SListen0 + i);
      }
      label(16, 711, 14, Dim, "The pads play this sample: 1-7 as above, the others START to END.  Pad 2 plays the LOOP as it is set.  + and -: next pad or sample.");
    }
    else
    {
      const int n = q ? (int)q->slices.size() : 0;
      snprintf(a, sizeof a, n ? "%d OF %d" : "NONE", curSlice, n);
      field(16, Y, 200, FCurSlice, "SLICE", a);
      field(224, Y, 270, FStart, "START  (Q1)", sa.c_str());
      field(502, Y, 270, FEnd, "END  (Q2)", sb.c_str());
      button(780, Y, 156, 60, "JOIN TO PREV", SJoin, n ? Panel2 : Panel);
      button(944, Y, 156, 60, "CUT HERE", SCut, d ? Panel2 : Panel);
      button(1108, Y, 156, 60, "CLEAR ALL", SClearSlices, n ? Danger : Panel);

      field(16, 558, 200, FMethod, "CHOP BY", method ? "HITS" : "EQUAL PARTS");
      snprintf(a, sizeof a, method ? "%d%%" : "%d", method ? sense : parts);
      field(224, 558, 270, method ? FSensitivity : FParts, method ? "SENSITIVITY" : "HOW MANY", a);
      button(502, 558, 270, 60, "CHOP", SDoChop, Green);
      fill(780, 558, 484, 60, lazy ? Red : Panel2);
      label(1022, 566, 22, lazy ? OnRed : Text, lazy ? "LAZY CHOP IS ON: TOUCH TO END" : "LAZY CHOP", 1);
      label(1022, 594, 14, lazy ? OnRed : Dim, lazy ? (lazyRun ? "HIT A PAD AT EVERY CUT" : "HIT A PAD TO START THE SAMPLE") : "CUT WITH THE PADS WHILE IT PLAYS", 1);
      hot(780, 558, 484, 60, Action, SLazy);

      field(16, 630, 200, FFromPad, "SLICES FROM PAD", padName(fromPad).c_str());
      snprintf(a, sizeof a, "PUT THE SLICES ON %s", isDrums() ? kit->state().programs[drumOf()].name.c_str() : "");
      button(224, 630, 548, 60, isDrums() ? a : "THIS TRACK HAS NO DRUM PROGRAM", SAssign, n && isDrums() ? Panel2 : Panel);
      button(780, 630, 484, 60, "PUT THEM ON A NEW PROGRAM", SAssignNew, n ? Panel2 : Panel);
      snprintf(a, sizeof a, "The pads play the slices (bank %c = %d-%d) and choose the one to adjust.  Touch the wave to set CUT HERE.", 'A' + s.bank, s.bank * 16 + 1, s.bank * 16 + 16);
      label(16, 702, 15, Dim, a);
    }
    const char *names[] = {"PROGRAM", "SAMPLES", trimPool ? "SAMPLE -" : isZones() ? "ZONE -" : "PAD -", trimPool ? "SAMPLE +" : isZones() ? "ZONE +" : "PAD +", "SILENCE", chopping && lazy ? "MARK" : "PLAY"};
    if (trimPool && hasProg())
    {
      snprintf(a, sizeof a, "BACK TO %s", slotName(slot()).c_str());
      names[4] = a;
    }
    static const bool lit[] = {false, false, false, false, false, false};
    const int codes[] = {SProg, SLoad, trimPool ? SSamplePrev : SPadPrev, trimPool ? SSampleNext : SPadNext, trimPool && hasProg() ? SBackToPad : SHush, SPlay};
    keys(names, lit, codes);
  }

  void SeqScreen::drawFiles(Groove *g)
  {
    if (!kit)
      return;
    const int N = 11, H = 52, n = listSize();
    int &pick = listPick(), &first = listFirst();
    pick = std::min(std::max(pick, 0), std::max(0, n - 1));
    if (pick + (showSamples ? 1000000 : 0) != listShown)   // si insegue la scelta, ma si puo' scorrere col dito
    {
      if (pick < first) first = pick;
      if (pick >= first + N) first = pick - N + 1;
      listShown = pick + (showSamples ? 1000000 : 0);
    }
    first = std::min(std::max(first, 0), std::max(0, n - N));
    char a[120];
    button(16, 62, 116, 52, "DISKS", SListDisks, Panel2, !showSamples);
    snprintf(a, sizeof a, "PROJECT  %d", (int)kit->state().samples.size());
    button(136, 62, 168, 52, a, SListPool, Panel2, showSamples);
    if (!showSamples)
      button(312, 62, 80, 52, "UP", SUp, folder == mediaRoot ? Panel : Panel2);
    const int wx = showSamples ? 312 : 400;
    fill(wx, 62, 776 - wx, 52, Panel);
    std::string where = showSamples ? "SAMPLES IN MEMORY" : folder == mediaRoot ? "ALL THE DISKS" : folder.substr(mediaRoot.size() + 1);
    while (where.size() > 36 && where.find('/') != std::string::npos)
      where = where.substr(where.find('/') + 1);
    const bool akai = !showSamples && isAkai(folder);
    label(wx + 12, akai ? 69 : 77, 18, Text, where.c_str(), 0, 352);
    if (akai) label(wx + 12, 93, 14, Amber, "AKAI INTERNAL: READ ONLY");
    fill(16, 122, 760, N * H + 4, Well);
    if (!n)
      label(396, 380, 20, Dim, showSamples ? "NO SAMPLES YET: LOAD THEM FROM THE DISKS, OR RECORD" : "NO FOLDERS OR AUDIO FILES HERE", 1);
    const std::vector<int> all = kit->ids();
    for (int i = 0; i < N && first + i < n; i++)
    {
      const int k = first + i, y = 124 + i * H;
      const bool on = k == pick;
      fill(20, y, 740, H - 4, on ? Panel2 : Panel);
      if (on)
        frame(20, y, 740, H - 4, Amber);
      if (showSamples)
      {
        const smp::Sample *q = kit->sample(all[k]);
        const smp::Data *d = q->data.get();
        fill(20, y, 6, H - 4, q->missing ? Red : q->edited ? Amber : Teal);
        label(40, y + 13, 20, q->missing ? Red : Text, q->name.c_str(), 0, 470);
        std::string t = q->missing ? "FILE MISSING" : !d ? "LOADING..." : timeText(d->frames / (double)d->rate) + (d->channels > 1 ? "   ST" : "   MONO") + (q->slices.empty() ? "" : "   " + std::to_string(q->slices.size()) + " SL");
        label(748, y + 16, 14, Dim, d && engine->position(d) >= 0 ? "PLAYING" : t.c_str(), 2);
      }
      else
      {
        const Entry &e = entries[k];
        fill(20, y, 6, H - 4, e.dir ? Violet : Teal);
        label(40, y + 13, 20, e.dir ? Violet : Text, e.name.c_str(), 0, 600);
        label(748, y + 16, 14, Dim, e.dir ? ">" : kit->auditioning() == e.path ? "PLAYING" : "", 2);
      }
      hot(20, y, 740, H, FileRow, k);
    }
    if (n > N)
      fill(766, 124 + (int)((int64_t)first * N * H / n), 8, std::max(20, N * H * N / n), Dim);

    // A destra: cosa farne. EDIT apre TRIM / CHOP sul sample, senza passare da un pad
    const bool drums = hasProg();
    const int pad = slot();
    const smp::Sample *sel = showSamples ? kit->sample(picked()) : 0;
    fill(792, 62, 472, 76, Panel);
    if (showSamples)
    {
      label(806, 70, 24, sel ? Text : Dim, sel ? sel->name.c_str() : "-", 0, 446);
      const int used = sel ? kit->padsWith(picked()) : 0;
      snprintf(a, sizeof a, used ? "ON %d PAD%s%s" : "NOT ON A PAD%.0d%s%s", used, used == 1 ? "" : used ? "S" : "", sel && sel->edited ? "   SAVED WITH THE PROJECT" : "");
      std::string on = sel ? a : "";
      if (const int n = sel ? kit->foggsWith(picked()) : 0) on = (used ? on + "   AND " : std::string()) + "IN " + (n > 1 ? std::to_string(n) + " " : "") + "FOGG";
      label(806, 106, 15, Dim, on.c_str());
    }
    else
    {
      const bool file = filePick < (int)entries.size() && !entries[filePick].dir;
      label(806, 70, 22, file ? Text : Dim, file ? entries[filePick].name.c_str() : "CHOOSE A FILE", 0, 446);
      label(806, 106, 15, Dim, drums ? (kit->state().programs[drumOf()].name + "   " + slotName(pad) + "   " + (kit->any(drumOf(), pad) ? kit->any(drumOf(), pad)->name : "EMPTY")).c_str() : ("THIS TRACK PLAYS " + programLabel(s.program)).c_str(), 0, 446);
    }
    button(792, 146, 232, 76, "EDIT", SEdit, showSamples ? Green : Panel2);
    if (drums)
    {
      if (layerLoad) snprintf(a, sizeof a, showSamples ? "PUT ON LAYER %d" : "LOAD ON LAYER %d", curLayer + 1);
      else snprintf(a, sizeof a, showSamples ? "PUT ON %s" : "LOAD ON %s", slotName(pad).c_str());
      button(1032, 146, 232, 76, a, showSamples ? SPoolToPad : SLoadPad, showSamples ? Panel2 : Green);
    }
    else if (isAudio(s.program))
      button(1032, 146, 232, 76, "PUT ON THE TRACK", showSamples ? (int)AuPool : (int)SLoadPad, Green);
    else if (isFogg(s.program))
      button(1032, 146, 232, 76, "PUT IN FOGG", showSamples ? (int)FgPool : (int)SLoadPad, Green);
    else
      button(1032, 146, 112, 76, "DRUM", SUseDrum, Panel2), button(1152, 146, 112, 76, "KEYS", SUseKeys, Panel2);
    if (showSamples)
    {
      button(792, 230, 152, 52, "RENAME", SPoolName, sel ? Panel2 : Panel);
      button(952, 230, 152, 52, "DUPLICATE", SPoolDup, sel ? Panel2 : Panel);
      button(1112, 230, 152, 52, "REMOVE", SPoolDrop, sel ? Danger : Panel);
    }
    else if (drums)
    {
      if (isZones()) snprintf(a, sizeof a, "PUT THIS FOLDER ON THE KEYS");
      else snprintf(a, sizeof a, "LOAD THIS FOLDER FROM %s", slotName(pad).c_str());
      button(792, 230, 472, 52, a, SLoadFolder, Panel2);
    }
    if (isAudio(s.program))
    {
      button(792, 290, 232, 48, audioFit ? "MAKE ROOM: ON" : "MAKE ROOM: OFF", AuFit, Panel2, audioFit);
      snprintf(a, sizeof a, "It lands at the cursor: bar %d.", s.bar + 1);
      label(792, 360, 19, Text, a);
      static const char *help[] = {"MAKE ROOM: if the file is longer than the sequence,", "empty bars are added at the end.", "", "WAV and AIFF, mono or stereo, any length.", "A 48 kHz WAV is played from where it is. Others are", "converted into a new 48 kHz file; yours never changes."};
      for (int i = 0; i < 6; i++) label(792, 400 + i * 26, 17, Dim, help[i], 0, 472);
    }
    else if (isFogg(s.program))
    {
      static const char *help[] = {"FOGG plays one sample from the project.", "It only reads it: your file never changes.", "", "The sound stays the same, only the sample changes.", "ROOT is taken from the file or its name, if it is there.", "UNDO in PROGRAM brings back the one before."};
      for (int i = 0; i < 6; i++) label(792, 360 + i * 26, 17, Dim, help[i], 0, 472);
    }
    else
      button(792, 290, 232, 48, layerLoad ? (nextPad ? "NEXT LAYER: ON" : "NEXT LAYER: OFF") : isZones() ? (nextPad ? "THEN NEW ZONE: ON" : "THEN NEW ZONE: OFF") : nextPad ? "THEN NEXT PAD: ON" : "THEN NEXT PAD: OFF", SNextPad, Panel2, nextPad);
    button(1032, 290, 232, 48, autoPlay ? "AUTO PLAY: ON" : "AUTO PLAY: OFF", SAutoPlay, Panel2, autoPlay);
    if (drums)
      for (int i = 0; i < 16; i++)                   // i pad del banco, per scegliere la destinazione
      {
        const int id = (isZones() ? curZone / 16 : s.bank) * 16 + i, x = 792 + i % 4 * 119, y = 348 + (3 - i / 4) * 78;
        const smp::Sample *k = kit->any(drumOf(), id);
        fill(x, y, 115, 74, k ? Panel2 : Panel);
        if (id == pad)
          frame(x, y, 115, 74, Amber);
        label(x + 8, y + 9, 14, id == pad ? Amber : Dim, slotName(id).c_str());
        if (k)
          label(x + 8, y + 38, 14, k->missing ? Red : Text, k->name.c_str(), 0, 102);
        hot(x, y, 119, 78, PadBox, isZones() ? id : i);
      }
    int64_t bytes = 0;
    int count = 0;
    for (auto &i : kit->state().samples)
      count++, bytes += i.second.data ? i.second.data->bytes() : 0;
    snprintf(a, sizeof a, "%d SAMPLES IN THE PROJECT   %.1f MB OF 700", count, bytes / 1048576.0);
    label(792, 672, 15, Dim, a);
    label(16, 706, 15, Dim, showSamples ? "Jog: choose.  Push: edit.  REMOVE takes it out of the project, never from the disk." : "Jog: choose.  Push: open the folder, or load the file.  EDIT puts the file in the project and opens it.");
    static const char *names[] = {"PROGRAM", "TRIM / CHOP", "PAGE UP", "PAGE DOWN", "SILENCE", "DROP UNUSED"};
    static const bool lit[] = {false, false, false, false, false, false};
    static const int codes[] = {SProg, STrim, SPageUp, SPageDown, SHush, SUnused};
    keys(names, lit, codes);
  }

  // ---------------------------------------------------------- registratore

  static std::string sourceText(int s)
  {
    typedef smp::Recorder R;
    static const char *a[] = {"INPUT L+R", "INPUT L", "INPUT R", "ER-301 OUT 1+2", "ER-301 OUT 3+4", "ER-301 OUT 1", "ER-301 OUT 2", "ER-301 OUT 3", "ER-301 OUT 4"};
    static const char *z[] = {"MASTER", "OUT 1/2", "OUT 3/4", "OUT 5/6"};
    return s <= R::Er4 ? a[s] : s < R::ReturnA ? "MIXER CH " + std::to_string(s - R::Channel1 + 1) : s < R::Sub1 ? std::string("RETURN ") + (char)('A' + s - R::ReturnA) : s < R::Master ? "SUBMIX " + std::to_string(s - R::Sub1 + 1) : z[s - R::Master];
  }

  void SeqScreen::recService(Groove *g)
  {
    if (!tape)
      return;
    tape->service();
    if (page() == Samp || (asBox && asBox->running()))
    {
      // I livelli e il direttore: finche' lavora, le riprese sono sue
      const float l = tape->peakL.exchange(0), r = tape->peakR.exchange(0), k = smp::Recorder::physical(tape->source) ? 1 : mix::Mixer::ErScale;
      recMeter[0] = std::max(l * k, recMeter[0] * 0.86f), recMeter[1] = std::max(r * k, recMeter[1] * 0.86f);
      const bool was = asBox && asBox->running();
      asService(g, std::max(l, r));
      if (was) return;
    }
    else if (asTest || asHear) asService(g, 0);
    if (recProgram < 0)
      recProgram = isDrums() ? drumOf() : 0;
    // Nella pagina RECORD un pad colpito diventa la destinazione, se si salva su un pad
    const int here = isDrums() ? s.program * 100 + slot() : -1;
    if (page() == Rec && recToPad && here != recHere && recHere != -1 && here != -1)
      recProgram = drumOf(), recPadTo = slot();
    recHere = page() == Rec ? here : -1;
    if (tape->state() != smp::Recorder::Done)
      return;
    const bool full = tape->cut();
    const std::shared_ptr<smp::Data> d = tape->take();
    if (!d) { say("NOT ENOUGH MEMORY: REMOVE SOME SAMPLES"); return; }
    printf("live: recorder: %s, %.2f s%s\n", recName.c_str(), d->frames / (double)d->rate, full ? ", stopped: out of memory" : "");
    fflush(stdout);
    // Sempre tra i sample del progetto; anche su un pad solo se richiesto
    recLast = kit->record(recName, d, recToPad ? recProgram : -1, recToPad ? recPadTo : -1);
    recVersion = kit->version;
    poolPick = (int)kit->state().samples.size() - 1;
    if (full) say("STOPPED: MEMORY OR TIME LIMIT");
    else if (recToPad) say("%s: %s, PAD %s", kit->sample(recLast)->name.c_str(), kit->state().programs[recProgram].name.c_str(), padName(recPadTo).c_str());
    else say("SAVED AS %s", kit->sample(recLast)->name.c_str());
  }

  void SeqScreen::drawRec(Groove *g)
  {
    typedef smp::Recorder R;
    if (!kit || !tape)
      return;
    const int src = tape->source, st = tape->state();
    const bool live = st == R::Recording || st == R::Waiting, in = R::physical(src);
    char a[120];
    field(16, 62, 340, FRecSource, "RECORD FROM", sourceText(src).c_str());
    field(364, 62, 170, FRecChannels, "CHANNELS", R::mono(src) || recMono ? "MONO" : "STEREO");
    snprintf(a, sizeof a, "%+d dB", recGain);
    field(542, 62, 170, FRecGain, "INPUT GAIN", in ? a : "-");
    static const char *starts[] = {"RIGHT AWAY", "ABOVE THRESHOLD", "NEXT BAR"};
    field(720, 62, 260, FRecStart, "START", starts[recStart]);
    snprintf(a, sizeof a, "%d dB", recLevel);
    field(988, 62, 130, FRecLevel, "THRESHOLD", recStart == R::OnLevel ? a : "-");
    snprintf(a, sizeof a, recBars == 1 ? "%d BAR" : "%d BARS", recBars);
    field(1126, 62, 138, FRecBars, "LENGTH", recBars ? a : "FREE");

    // Forma d'onda: della registrazione in corso o dell'ultima ripresa
    const int X = 16, Y = 132, H = 300, N = WW / 2, mid = Y + H / 2;
    fill(X, Y, WW, H, Well);
    fill(X, mid, WW, 1, Line);
    const smp::Sample *last = kit->sample(recLast);
    const smp::Data *d = last ? last->data.get() : 0;
    const double rate = d && !live ? d->rate : globalConfig.sampleRate;
    const int have = live ? tape->frames() : d ? d->frames : 0, shown = live ? std::max(have, (int)(rate * 8)) : have;
    if (have > 0)
      for (int i = 0; i < N; i++)
      {
        float lo, hi;
        if (live) tape->shape(i, N, shown, lo, hi);
        else d->range((int)((int64_t)shown * i / N), (int)((int64_t)shown * (i + 1) / N), lo, hi);
        if (lo == 0 && hi == 0)
          continue;
        const int y = mid - (int)(std::min(hi, 1.0f) * (H / 2 - 4)), z = mid - (int)(std::max(lo, -1.0f) * (H / 2 - 4));
        fill(X + i * 2, y, 2, std::max(1, z - y), live ? Red : Teal);
      }
    if (d && !live)
    {
      const double p = engine->position(d);
      if (p >= 0)
        fill(X + (int)(p * WW / d->frames), Y, 2, H, Text);
    }
    if (!have)
      label(640, mid - 40, 22, Dim, st == R::Waiting ? (recStart == R::OnBar ? (s.playing ? "WAITING FOR THE NEXT BAR" : "WAITING: PRESS PLAY ON THE MPC") : "WAITING FOR THE SOUND") : "NOTHING RECORDED YET", 1);
    snprintf(a, sizeof a, "%d:%05.2f", (int)(have / rate) / 60, fmod(have / rate, 60.0));
    label(1250, Y + 10, 26, live ? Red : Text, a, 2);
    if (live && tape->barsLeft() && st == R::Recording)
    {
      snprintf(a, sizeof a, "%d TO GO", tape->barsLeft());
      label(1250, Y + 44, 17, Dim, a, 2);
    }

    // Livelli. Dentro la macchina lo zero e' l'uscita piena; oltre non si perde niente
    float pk[2] = {tape->peakL.exchange(0), tape->peakR.exchange(0)};
    for (int c = 0; c < 2; c++)
    {
      const float v = in ? pk[c] : pk[c] * mix::Mixer::ErScale;
      if (v >= 0.999f) recClip = SDL_GetTicks() | 1;
      recMeter[c] = std::max(v, recMeter[c] * 0.86f);
      const float db = recMeter[c] > 1e-4f ? 20 * log10f(recMeter[c]) : -80;
      const int w = (int)(std::min(std::max((db + 60) / 60, 0.0f), 1.0f) * WW), y = 444 + c * 20;
      fill(X, y, WW, 16, Well);
      fill(X, y, std::min(w, WW * 9 / 10), 16, Teal);
      if (w > WW * 9 / 10) fill(X + WW * 9 / 10, y, w - WW * 9 / 10, 16, Amber);
    }
    for (int q = -48; q <= -6; q += 6)
    {
      const int x = X + (q + 60) * WW / 60;
      fill(x, 444, 1, 36, Line);
      snprintf(a, sizeof a, "%d", q);
      label(x, 482, 12, Dim, a, 1);
    }
    if (recStart == R::OnLevel && !(st == R::Recording))
      fill(X + (recLevel + 60) * WW / 60 - 1, 440, 3, 44, Red);
    if (in && recClip && SDL_GetTicks() - recClip < 1500)
      fill(1204, 484, 60, 18, Red), label(1234, 486, 13, OnRed, "CLIP", 1);

    // Comandi
    fill(16, 510, 460, 118, live ? Red : Panel2);
    if (!live)
      frame(16, 510, 460, 118, Red);
    label(246, 536, 34, live ? OnRed : Text, st == R::Waiting ? "CANCEL" : live ? "STOP" : "RECORD", 1);
    label(246, 586, 15, live ? OnRed : Dim, "or push the jog wheel", 1);
    hot(16, 510, 460, 118, Action, SRec);
    const bool ready = d && !live;
    button(492, 510, 250, 118, ready && engine->position(d) >= 0 ? "STOP" : "PLAY", SRecPlay, ready ? Panel2 : Panel);
    button(750, 510, 250, 118, "EDIT", SRecEdit, ready ? Panel2 : Panel);
    button(1008, 510, 256, 56, "RENAME", SRecName, ready ? Panel2 : Panel);
    button(1008, 572, 256, 56, "DISCARD", SRecDrop, ready ? Danger : Panel);
    if (ready)
      label(X + 10, Y + 10, 18, Text, last->name.c_str(), 0, 900);

    // Dove va, e ascolto diretto
    field(16, 636, 300, FRecTo, "SAVE TO", recToPad ? "PROJECT + A PAD" : "PROJECT SAMPLES");
    if (recToPad)
    {
      const smp::Program &P = kit->state().programs[recProgram];
      snprintf(a, sizeof a, "%02d  %s", recProgram + 1, P.name.c_str());
      field(324, 636, 280, FRecProgram, "PROGRAM", a);
      const smp::Sample *q = kit->of(recProgram, recPadTo);
      snprintf(a, sizeof a, "%s  %s", padName(recPadTo).c_str(), q ? q->name.c_str() : "EMPTY");
      field(612, 636, 288, FRecPad, q ? "PAD (WILL BE REPLACED)" : "PAD", a, 20);
    }
    else
    {
      label(334, 646, 15, Dim, "You find it in SAMPLES > PROJECT, ready to edit", 0, 560);
      label(334, 668, 15, Dim, "or to put on a pad.", 0, 560);
    }
    const bool mon = tape->monitor && in;
    bool twice = false;
    for (int i = 0; i < mix::Channels; i++)
    {
      const mix::Strip &c = od::MixerTask::current()->strip[i];
      twice |= c.input >= mix::InL && c.input <= mix::InLR && !c.mute && c.level > 0;
    }
    fill(908, 636, 356, 60, mon ? Amber : in ? Panel2 : Panel);
    label(1086, in ? 645 : 656, in ? 22 : 17, mon ? Ink : in ? Text : Dim, !in ? "YOU ALREADY HEAR THIS IN THE MIX" : mon ? "MONITOR: ON" : "MONITOR: OFF", 1);
    if (in)
      label(1086, 672, 14, mon ? Ink : Dim, twice ? "THE INPUTS ARE ALSO OPEN IN THE MIXER" : "INPUTS STRAIGHT TO THE MASTER", 1);
    hot(908, 636, 356, 60, Action, SMonitor);
    snprintf(a, sizeof a, "%d MIN LEFT IN MEMORY.   %s", (int)(kit->freeMemory() / (rate * 8 * 60)), in ? "MONITOR works on this page, and elsewhere while recording." : src >= R::Out12 ? "The outputs also carry the click. MASTER does not." : "Taken after the fader. A pad at 0 dB sounds as loud as the original.");
    label(16, 704, 15, Dim, a);
    static const char *names[] = {"AUTOSAMPLE", "PROGRAM", "TRIM / CHOP", "SAMPLES", "MIXER", "MAIN", "SILENCE"};
    static const bool lit[] = {false, false, false, false, false, false, false};
    static const int codes[] = {AsOpen, SProg, STrim, SLoad, 0, 0, SHush};
    keys(names, lit, codes, 7);
    hits[hits.size() - 3].kind = hits[hits.size() - 2].kind = Tab;
    hits[hits.size() - 3].a = Mix;
    hits[hits.size() - 2].a = Main;
  }
