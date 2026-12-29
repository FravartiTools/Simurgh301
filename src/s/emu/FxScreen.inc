// Pagina EFFECTS: i quattro slot di un punto del mixer. Si apre dal MIXER. Incluso da SeqScreen.cpp
  static const struct { int type; const char *name, *line; } presets[] = {
      {fx::Eq, "FLAT", "EQ5 1"},
      {fx::Scope, "WAVEFORM", "SCOPE 1 20 0 0 1 0 0"},
      {fx::Scope, "BASS", "SCOPE 1 60 0 0 1 0 0"},
      {fx::Scope, "FINE DETAIL", "SCOPE 1 2 0 6 1 0 0"},
      {fx::Scope, "ONE HIT", "SCOPE 1 250 0 0 1 40 0"},
      {fx::Scope, "ONE BEAT", "SCOPE 1 20 3 0 0 0 0"},
      {fx::Scope, "ONE BAR", "SCOPE 1 20 5 0 0 0 0"},
      {fx::Eq, "RUMBLE CUT", "EQ5 1 2 30 0 .7"},
      {fx::Eq, "KICK", "EQ5 1 2 28 0 1 0 62 3 1.2 0 350 -4 1.1 0 3500 3 .9 3 12000 0 .7 0"},
      {fx::Eq, "SNARE", "EQ5 1 1 90 0 .7 0 200 2.5 1.2 0 550 -2.5 1.4 0 4500 3 .8 0 9500 2 .7 0"},
      {fx::Eq, "BASS", "EQ5 1 2 30 0 .7 0 85 2 .9 0 280 -3 1 0 900 2 .9 1 9000 0 .7 0"},
      {fx::Eq, "VOICE", "EQ5 1 2 85 0 .7 0 280 -2.5 1 0 1200 0 .7 0 3800 2.5 .9 0 11000 2.5 .7 0"},
      {fx::Eq, "OPEN UP", "EQ5 1 3 80 0 .7 0 300 -2 .7 0 1000 0 .7 0 5000 1.5 .7 0 10000 4 .7 0"},
      {fx::Eq, "WARM", "EQ5 1 0 110 2.5 .7 0 400 0 .7 0 2500 -1 .7 0 6000 -1 .7 0 9000 -2.5 .7 0"},
      {fx::Eq, "TELEPHONE", "EQ5 1 2 420 0 .9 0 900 3 1 0 1700 6 1.2 1 4000 0 .7 2 3200 0 .9 0"},
      {fx::Eq, "MASTER POLISH", "EQ5 1 2 25 0 .7 0 220 -1 .7 0 1000 0 .7 0 3500 .7 .7 0 12000 1.5 .7 0"},
      {fx::Comp, "BUS GLUE", "BUSCOMP 1 -14 3 4 4 2 100 60 0 0 6"},
      {fx::Comp, "GENTLE GLUE", "BUSCOMP 1 -12 1 5 4 1 100 90 0 0 9"},
      {fx::Comp, "DRUM BUS", "BUSCOMP 1 -18 3 3 0 4 100 80 0 0 4"},
      {fx::Comp, "PUNCH", "BUSCOMP 1 -20 3 5 0 5 100 20 0 0 2"},
      {fx::Comp, "BASS LEVEL", "BUSCOMP 1 -20 3 4 1 4 100 20 0 0 6"},
      {fx::Comp, "SMASH IN PARALLEL", "BUSCOMP 1 -36 5 0 0 16 35 60 0 0 6"},
      {fx::Comp, "SIDECHAIN PUMP", "BUSCOMP 1 -34 5 1 1 0 100 20 0 0 6"},
      {fx::Comp, "SIDECHAIN DUCK", "BUSCOMP 1 -28 2 3 0 0 100 20 0 0 9"},
      {fx::Comp, "MASTER", "BUSCOMP 1 -10 1 5 4 1 100 100 0 0 9"},
      {fx::Clip, "SOFT CLIP", "CLIP 1 0 -1 0 0 100 1"},
      {fx::Clip, "HARD CEILING", "CLIP 1 0 -.3 1 0 100 2"},
      {fx::Clip, "LOUDER DRUMS", "CLIP 1 6 -3 0 0 100 1"},
      {fx::Clip, "WARM TANH", "CLIP 1 4 -3 2 -1 100 1"},
      {fx::Clip, "PUSH", "CLIP 1 12 -6 2 0 100 1"},
      {fx::Clip, "DIRTY IN PARALLEL", "CLIP 1 22 -9 1 0 35 0"},
      {fx::Limit, "SAFETY", "LIMIT 1 0 -1 120 1 1"},
      {fx::Limit, "GENTLE", "LIMIT 1 3 -1 200 1 1"},
      {fx::Limit, "LOUD", "LIMIT 1 6 -1 100 1 1"},
      {fx::Limit, "VERY LOUD", "LIMIT 1 10 -.8 60 1 1"},
      {fx::Limit, "PUMPING", "LIMIT 1 12 -1 350 0 1"},
      {fx::Drive, "WARM TUBE", "DRIVE 1 0 8 9000 20 20 100 -4 1"},
      {fx::Drive, "BASS GRIT", "DRIVE 1 0 20 4000 30 120 45 -3 1"},
      {fx::Drive, "OVERDRIVE", "DRIVE 1 0 24 5000 25 90 100 -8 1"},
      {fx::Drive, "DRUM CRUNCH", "DRIVE 1 1 14 9000 0 40 55 -4 1"},
      {fx::Drive, "DISTORTION", "DRIVE 1 1 32 4500 10 110 100 -9 2"},
      {fx::Drive, "FUZZ", "DRIVE 1 2 34 3500 20 60 100 -7 2"},
      {fx::Drive, "BROKEN FUZZ", "DRIVE 1 2 44 6000 95 180 100 3 2"},
      {fx::Drive, "TOP SIZZLE", "DRIVE 1 1 26 14000 0 500 20 0 2"},
      {fx::Crush, "12 BIT 26 K", "CRUSH 1 12 26040 0 0 0 0 100 0"},
      {fx::Crush, "12 BIT 40 K", "CRUSH 1 12 40000 1 1 0 0 100 0"},
      {fx::Crush, "OLD SAMPLER", "CRUSH 1 8 22050 1 0 4 0 100 -4"},
      {fx::Crush, "8 BIT PHONE", "CRUSH 1 8 8000 3 1 0 0 100 0"},
      {fx::Crush, "GAME CONSOLE", "CRUSH 1 4 16000 0 0 8 0 100 -8"},
      {fx::Crush, "RUST", "CRUSH 1 6 9000 0 1 6 40 100 -6"},
      {fx::Crush, "ROBOT", "CRUSH 1 10 1800 0 0 0 0 100 0"},
      {fx::Crush, "DUST ON TOP", "CRUSH 1 5 6000 0 0 6 60 25 0"},
      {fx::Chorus, "SOFT CHORUS", "CHORUS 1 0 .5 40 14 0 100 40 0"},
      {fx::Chorus, "WIDE CHORUS", "CHORUS 1 0 .8 70 18 0 100 50 0"},
      {fx::Chorus, "FAST CHORUS", "CHORUS 1 0 4.5 35 9 0 80 45 0"},
      {fx::Chorus, "VIBRATO", "CHORUS 1 1 5 35 6 0 0 100 0"},
      {fx::Chorus, "TAPE WOBBLE", "CHORUS 1 1 .7 30 12 0 20 100 0"},
      {fx::Chorus, "FLANGER", "CHORUS 1 2 .15 90 5 55 50 50 0"},
      {fx::Chorus, "JET", "CHORUS 1 2 .08 100 9 85 40 50 0"},
      {fx::Chorus, "METAL", "CHORUS 1 2 .3 40 1.5 -90 60 50 0"},
      {fx::Chorus, "FLANGER 4 BARS", "CHORUS 1 2 .15 95 6 65 50 50 2"},
      {fx::Phaser, "SLOW", "PHASER 1 .15 70 800 30 1 50 50 0"},
      {fx::Phaser, "CLASSIC 4", "PHASER 1 .5 60 700 0 0 0 50 0"},
      {fx::Phaser, "DEEP 8", "PHASER 1 .25 85 900 55 2 60 50 0"},
      {fx::Phaser, "WIDE 12", "PHASER 1 .2 80 1200 40 3 100 50 0"},
      {fx::Phaser, "KEYS", "PHASER 1 1.2 45 1000 20 0 100 45 0"},
      {fx::Phaser, "BUBBLES", "PHASER 1 5 60 1500 75 1 70 50 0"},
      {fx::Phaser, "2 BARS", "PHASER 1 .4 85 800 50 1 50 50 3"},
      {fx::Phaser, "1/8 WAH", "PHASER 1 .4 75 900 80 0 0 60 7"},
      {fx::Tape, "SLAP", "TAPE 1 95 0 8 25 35 150 5500 15 0 0 0 0"},
      {fx::Tape, "TAPE 1/8 DOT", "TAPE 1 375 8 45 25 35 150 4500 20 0 0 0 0"},
      {fx::Tape, "TAPE 1/4", "TAPE 1 500 9 40 22 30 150 4500 20 0 0 0 0"},
      {fx::Tape, "PING PONG 1/8", "TAPE 1 250 6 55 25 25 200 6000 10 1 0 0 0"},
      {fx::Tape, "DUB", "TAPE 1 375 8 82 30 70 260 2600 35 0 0 0 0"},
      {fx::Tape, "THREE HEADS", "TAPE 1 500 9 45 28 45 140 4200 35 0 2 0 0"},
      {fx::Tape, "CLEAN + DUCKING", "TAPE 1 375 8 45 35 0 120 14000 0 1 0 75 0"},
      {fx::Tape, "WORN TAPE", "TAPE 1 420 0 55 35 85 300 1800 90 0 0 0 0"},
      {fx::Tape, "SELF OSCILLATION", "TAPE 1 300 0 106 25 60 220 3000 30 0 0 0 0"},
      {fx::Reverb, "SMALL ROOM", "REVERB 1 0 .5 25 0 7000 150 10 20 0 0 100 0"},
      {fx::Reverb, "DRUM ROOM", "REVERB 1 0 .9 60 0 9000 120 15 18 0 0 100 0"},
      {fx::Reverb, "PLATE", "REVERB 1 1 1.8 60 10 8000 180 30 20 0 0 100 0"},
      {fx::Reverb, "BRIGHT PLATE", "REVERB 1 1 2.6 75 20 15000 250 40 20 0 0 100 0"},
      {fx::Reverb, "HALL", "REVERB 1 2 3 65 25 5500 150 40 20 0 0 100 0"},
      {fx::Reverb, "DARK HALL", "REVERB 1 2 5 90 30 2200 90 50 25 0 0 100 0"},
      {fx::Reverb, "SHIMMER", "REVERB 1 2 6 80 30 7500 220 50 28 70 0 100 0"},
      {fx::Reverb, "SHIMMER FIFTH", "REVERB 1 2 6 80 30 6500 220 50 28 65 1 100 0"},
      {fx::Reverb, "ENDLESS", "REVERB 1 2 22 100 40 5000 200 70 35 35 0 100 0"},
      {fx::Grain, "CLOUD", "GRAINS 1 80 220 0 28 18 75 80 50 0 0 0 0 70 0"},
      {fx::Grain, "OCTAVE CLOUD", "GRAINS 1 120 300 0 26 25 85 90 45 25 2 0 0 70 0"},
      {fx::Grain, "MINOR CHOIR", "GRAINS 1 150 450 0 24 20 95 80 45 20 4 0 0 60 0"},
      {fx::Grain, "SMEAR", "GRAINS 1 200 800 0 22 40 100 70 60 45 1 0 0 80 0"},
      {fx::Grain, "GLITCH 1/16", "GRAINS 1 125 70 0 18 45 8 70 50 0 0 25 0 0 6"},
      {fx::Grain, "REVERSE 1/8", "GRAINS 1 250 240 0 10 0 40 40 50 0 0 100 0 0 4"},
      {fx::Grain, "RAIN", "GRAINS 1 400 35 12 14 80 45 100 45 40 2 0 0 100 0"},
      {fx::Grain, "OCTAVE DOWN", "GRAINS 1 60 180 -12 24 6 60 40 50 0 0 0 0 40 0"},
      {fx::Grain, "SHARDS", "GRAINS 1 700 90 0 9 100 25 100 50 55 6 50 0 100 0"},
      {fx::Grain, "FROZEN PAD", "GRAINS 1 600 600 0 24 30 100 90 60 0 1 0 1 90 0"},
      {fx::Grain, "WANDERING CLOUD", "GRAINS 1 700 350 0 26 12 85 85 50 10 1 0 0 70 0 60 1"},
      {fx::Grain, "BEAT SHUFFLE", "GRAINS 1 0 115 0 18 0 6 20 60 0 0 10 0 0 6 50 9"},
      {fx::Grain, "BAR SURPRISE", "GRAINS 1 0 230 0 18 0 10 30 60 0 0 0 0 0 4 100 8"}};
  static const int FxT = 134, FxGX = 16, FxGW = 1248, FxGH = 290, FxQY = 498;     // grafico dell'EQ, riga dei valori

  fx::Rack &SeqScreen::rack() const { return od::MixerTask::current()->rack[fxStrip]; }
  int SeqScreen::fxType() const { return rack().slot[fxSlot].type; }
  std::string SeqScreen::fxPoint(int i) const
  {
    std::string n = fx::pointName(i);
    return i < mix::Channels && fed(i) ? n + "  " + feederName(i) : n;
  }
  std::string SeqScreen::fxText(int type, int p, float v) const
  {
    const int from = type == fx::Comp && p == fx::KeySource ? (int)fx::real(type, p, v) : 0;
    return from ? fxPoint(from - 1) : fx::text(type, p, v);
  }

  // ---- modifiche, tutte annullabili
  SeqScreen::FxChain SeqScreen::fxChain() const
  {
    FxChain c;
    c.strip = fxStrip;
    for (int k = 0; k < fx::Slots; k++) c.line[k] = rack().write(k);
    return c;
  }
  void SeqScreen::fxPut(const FxChain &c)
  {
    fx::Rack &to = od::MixerTask::current()->rack[c.strip];
    for (int k = 0; k < fx::Slots; k++)
    {
      char id[16] = "";
      const bool ok = sscanf(c.line[k].c_str(), "%15s", id) != 1 || fx::allowed(fx::typeOf(id), c.strip);
      to.read(k, ok ? c.line[k].c_str() : "");
      if (!ok) say("THE LIMITER STAYS ON THE MASTER");
    }
    od::MixerTask::current()->dirty = true;
  }
  void SeqScreen::fxKeep(int key)
  {
    // Una manopola che gira si annulla in un colpo solo
    const uint32_t now = SDL_GetTicks();
    if (key < 0 || key != fxKey || now - fxAt > 1200)
    {
      fxUndo.push_back(fxChain());
      if (fxUndo.size() > 60) fxUndo.erase(fxUndo.begin());
    }
    fxKey = key, fxAt = now;
    fxRedo.clear();
    od::MixerTask::current()->dirty = true;
  }
  bool SeqScreen::fxBack(bool undo)
  {
    std::vector<FxChain> &from = undo ? fxUndo : fxRedo, &to = undo ? fxRedo : fxUndo;
    if (from.empty()) return false;
    const FxChain c = from.back();
    from.pop_back();
    fxStrip = c.strip;
    to.push_back(fxChain());
    fxPut(c);
    fxKey = -1;
    return true;
  }
  // Un valore 0..1: scritto nella traccia se le automazioni sono in WRITE, altrimenti nell'effetto
  void SeqScreen::fxSet(int p, float v)
  {
    Groove *g = od::GrooveTask::current();
    fx::Slot &q = rack().slot[fxSlot];
    v = std::min(std::max(v, 0.0f), 1.0f);
    if (g && (s.erase || (s.automation == Groove::AutoWrite && s.playing)) && autoWrite(g, fxTarget(fxStrip, fxSlot, p), v, q.now(p))) return;
    if (q.over[p] >= 0 && SDL_GetTicks() - messageAt > 3000) say("AUTOMATED: CHANGE IT WITH WRITE");
    if (v == q.v[p]) return;
    fxKeep(fxStrip * 1000 + fxSlot * 100 + p);
    q.v[p] = v;
  }
  void SeqScreen::fxTurn(int p, float d, int knob)
  {
    const int t = fxType();
    if (p < 0 || p >= fx::info(t).params) return;
    const float now = rack().slot[fxSlot].now(p);
    if (const int n = fx::steps(t, p))
    {
      if (knob >= 0)
      {
        acc[knob] += d * 24;
        const int by = (int)acc[knob];
        if (!by) return;
        acc[knob] -= by, d = by;
      }
      fxSet(p, (roundf(now * n) + d) / n);
      return;
    }
    // Una tacca sul valore di partenza: 0 dB si ritrova facilmente
    const fx::Param &q = fx::info(t).param[p];
    const float back = fx::unit(t, p, q.def);
    float v = now + d;
    if (q.lo < 0 && q.hi > 0 && (now - back) * (v - back) < 0) v = back;
    fxSet(p, v);
  }
  bool SeqScreen::fxChange(int f, int d)
  {
    if (f == FFxStrip)
    {
      fxStrip = std::min(std::max(fxStrip + d, 0), mix::Strips - 1);
      fxChoose = false, fxKey = -1;
      mixSel = fxStrip;
      if (fxStrip != mix::Master) mixView = fxStrip / 8;
      return true;
    }
    if (f < FFx || f >= FFx + fx::MaxParams) return false;
    const int p = f - FFx, t = fxType();
    if (p < fx::info(t).params) fxTurn(p, fx::steps(t, p) ? (d > 0 ? 1 : -1) * std::min(abs(d), 3) : d * (shift ? 0.002f : 0.01f));
    return true;
  }
  void SeqScreen::fxPick(int k)
  {
    if (k == fxSlot && !fxType()) fxChoose = true;
    if (k != fxSlot) fxChoose = false;
    fxSlot = k, fxPage = 0;
    focus = FFx + (fxType() == fx::Eq ? 5 : 0);
  }
  void SeqScreen::fxScan()
  {
    fxSaved.clear();
    if (!fxType()) return;
    const std::string dir = fxDir + "/" + fx::info(fxType()).id;
    if (DIR *d = opendir(dir.c_str()))
    {
      while (dirent *e = readdir(d))
      {
        const std::string n = e->d_name;
        if (n[0] != '.' && endsWith(n, ".txt")) fxSaved.push_back(n.substr(0, n.size() - 4));
      }
      closedir(d);
    }
    std::sort(fxSaved.begin(), fxSaved.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  }
  void SeqScreen::fxSave(const std::string &name)
  {
    if (name.empty() || !fxType()) return;
    const std::string dir = fxDir + "/" + fx::info(fxType()).id, file = dir + "/" + name + ".txt";
    mkdir(fxDir.c_str(), 0755), mkdir(dir.c_str(), 0755);
    const std::string line = rack().write(fxSlot) + "\n";
    FILE *f = fopen((file + ".tmp").c_str(), "wb");
    bool ok = f && fwrite(line.data(), 1, line.size(), f) == line.size();
    if (f) ok = !fclose(f) && ok;
    ok = ok && !rename((file + ".tmp").c_str(), file.c_str());
    say(ok ? "PRESET SAVED" : "NOT SAVED: IS THE DISK FULL?");
    fxScan();
  }
  void SeqScreen::fxLoad(int n)
  {
    const int t = fxType();
    std::string line, name;
    int at = 0;
    for (auto &q : presets)
      if (q.type == t && at++ == n) line = q.line, name = q.name;
    if (line.empty() && n - at < (int)fxSaved.size() && n >= at)
    {
      name = fxSaved[n - at];
      if (FILE *f = fopen((fxDir + "/" + fx::info(t).id + "/" + name + ".txt").c_str(), "rb"))
      {
        char a[1024] = "";
        if (fgets(a, sizeof a, f)) line = a;
        fclose(f);
      }
      char id[16] = "";
      if (sscanf(line.c_str(), "%15s", id) != 1 || fx::typeOf(id) != t) { say("THIS PRESET CANNOT BE READ"); return; }
    }
    if (line.empty()) return;
    fxKeep(-1);
    const float mix = fx::mixOf(t) >= 0 ? (float)rack().slot[fxSlot].v[fx::mixOf(t)] : 0;
    const float from = rack().slot[fxSlot].v[fx::KeySource];
    rack().read(fxSlot, line.c_str());
    if (fx::mixOf(t) >= 0 && onReturn()) rack().slot[fxSlot].v[fx::mixOf(t)] = mix;       // su un ritorno il suono diretto c'e' gia'
    if (t == fx::Comp && fx::real(t, fx::KeySource, rack().slot[fxSlot].v[fx::KeySource]) < 1)
    {
      rack().slot[fxSlot].v[fx::KeySource] = from;       // un preset non cambia da dove arriva la sidechain
      if (name.find("SIDECHAIN") == 0 && from == 0) { focus = FFx + fx::KeySource, say("NOW CHOOSE \"SIDECHAIN FROM\""); return; }
    }
    say("%s", name.c_str());
  }
  bool SeqScreen::fxAction(int k)
  {
    if (k >= FxOnOff && k < FxOnOff + fx::Slots)
    {
      if (!rack().slot[k - FxOnOff].type) { fxPick(k - FxOnOff); return true; }
      fxKeep(-1);
      rack().slot[k - FxOnOff].on = !rack().slot[k - FxOnOff].on;
      return true;
    }
    if (k >= FxNew && k < FxNew + fx::NTypes)
    {
      if (!fx::allowed(k - FxNew, fxStrip)) { say("THE LIMITER GOES ON THE MASTER"); return true; }
      fxKeep(-1);
      rack().put(fxSlot, k - FxNew);
      if (fx::mixOf(k - FxNew) >= 0 && onReturn()) rack().slot[fxSlot].v[fx::mixOf(k - FxNew)] = 1;
      fxChoose = false;
      fxPick(fxSlot), fxChoose = false;
      fxScan();
      {
        // Nel registro, per leggere il carico accanto agli effetti accesi
        int count[fx::NTypes] = {0};
        for (int i = 0; i < mix::Strips; i++)
          for (const fx::Slot &q : od::MixerTask::current()->rack[i].slot) if (q.on) count[q.type]++;
        printf("live: effects on:");
        for (int i = 1; i < fx::NTypes; i++) if (count[i]) printf(" %s %d", fx::info(i).id, count[i]);
        printf("\n"), fflush(stdout);
      }
      return true;
    }
    if (k >= FxPreset && k < FxPreset + 500) { fxLoad(k - FxPreset); return true; }
    if (k >= FxBand && k < FxBand + 6) { focus = FFx + (k - FxBand) * 4 + (k - FxBand < 5 ? 1 : 0); return true; }
    switch (k)
    {
    case FxOpen:
      fxStrip = mixSel, fxSlot = 0;
      setPage(Fx);
      return true;
    case FxMixer: setPage(Mix); return true;
    case FxChange: fxChoose = !fxChoose && fxType(); return true;
    case FxDrop:
      if (!fxType()) return true;
      fxKeep(-1), rack().put(fxSlot, fx::None), fxPick(fxSlot), fxChoose = false;
      return true;
    case FxLeft: case FxRight:
    {
      const int to = fxSlot + (k == FxLeft ? -1 : 1);
      if (to < 0 || to >= fx::Slots) return true;
      fxKeep(-1), rack().swap(fxSlot, to), fxPick(to), fxChoose = false;
      return true;
    }
    case FxCopy: fxClip = fxChain(), hasFxClip = true, say("EFFECTS OF %s COPIED", fx::pointName(fxStrip).c_str()); return true;
    case FxPaste:
    {
      if (!hasFxClip) { say("COPY THE EFFECTS FIRST"); return true; }
      fxKeep(-1);
      FxChain c = fxClip;
      c.strip = fxStrip;
      fxPut(c), fxPick(fxSlot), fxChoose = false, fxScan();
      return true;
    }
    case FxStore: keyboard = true, keyboardFor = 10, text = ""; return true;
    case FxMore: fxPage++; return true;
    case FxSee:
      fxSee = !fxSee;
      if (FILE *f = fopen((fxDir + "-view.txt").c_str(), "w")) fprintf(f, "spectrum %d\n", (int)fxSee), fclose(f);
      return true;
    }
    return false;
  }

  // ---- il grafico: si trascinano le bande, o la soglia
  static int fxHzX(double hz) { return FxGX + (int)(FxGW * log(hz / 20) / log(1000.0)); }
  static int fxDbY(float dB) { return FxT + FxGH / 2 - (int)(dB * (FxGH / 2 - 8) / 20); }
  static void fxNode(const float *v, int b, int &x, int &y)
  {
    const float *p = v + b * 4;
    const int t = (int)fx::real(fx::Eq, b * 4, p[0]);
    const bool cut = (b == 0 || b == 4) && (t == 1 || t == 2), off = t == ((b == 0 || b == 4) ? 3 : 1);
    x = fxHzX(fx::real(fx::Eq, b * 4 + 1, p[1]));
    y = off ? fxDbY(0) : cut ? fxDbY(20 * log10f(fx::real(fx::Eq, b * 4 + 3, p[3]))) : fxDbY(fx::real(fx::Eq, b * 4 + 2, p[2]));
  }
  void SeqScreen::openEffects(const std::string &dir)
  {
    fxDir = dir + "Effects";
    int on = 1;
    if (FILE *f = fopen((fxDir + "-view.txt").c_str(), "r")) { if (fscanf(f, "spectrum %d", &on) != 1) on = 1; fclose(f); }
    fxSee = on != 0;
  }
  // La sonda guarda lo slot aperto, e solo mentre lo si vede
  void SeqScreen::fxWatch()
  {
    fx::Probe &q = fx::Probe::get();
    const int t = page() == Fx && od::MixerTask::current() && !fxChoose ? fxType() : (int)fx::None;
    const fx::Slot *want = t == fx::Scope || (t == fx::Eq && fxSee) ? &rack().slot[fxSlot] : 0;
    if (want != q.slot)
    {
      if (want && t == fx::Scope) rack().slot[fxSlot].v[fx::ScFreeze] = 0;       // di prima non c'e' piu' niente da tenere fermo
      if (!fxSpec) fxSpec = new fx::Spectrum;
      fxSpec->clear();
      q.watch(want);
    }
    if (t == fx::Scope) q.hold = rack().slot[fxSlot].now(fx::ScFreeze) > .5f;
  }
  void SeqScreen::drawScope(const float *v)
  {
    const fx::Probe &q = fx::Probe::get();
    char a[96];
    auto val = [&](int p) { return fx::real(fx::Scope, p, v[p]); };
    const double rate = globalConfig.sampleRate;
    const float zoom = powf(10, val(fx::ScAmp) / 20), beats = fx::scopeBeats((int)val(fx::ScSync));
    const int H = FxGH / 2 - 2, N = FxGW / 2, how = (int)val(fx::ScTrigger);
    double n = val(fx::ScTime) / 1000 * rate, from = 0, length = 0;
    uint32_t base = 0;
    int now = N;                                     // in SYNC: la colonna a cui si e' arrivati
    const bool timed = beats > 0 && q.period(beats, rate, base, length);
    if (beats > 0) n = timed ? length : beats * 60 / std::max((float)s.bpm, 20.0f) * rate;
    n = std::min(std::max(n, 8.0), (double)fx::Probe::Ring / 2);
    const bool any = q.slot && q.have() > 64;
    if (timed) now = (int)((q.end() - base) / n * N);
    else if (any) { const double at = how && !beats ? q.trigger((int)n + 2, how == 1, val(fx::ScLevel) / 100) : (double)(uint32_t)(q.end() - (uint32_t)n - 2); base = (uint32_t)floor(at), from = at - floor(at); }
    for (int c = 0; c < 2; c++)
    {
      const int Y = FxT + c * (H + 4), mid = Y + H / 2;
      const uint32_t tone = c ? Teal : Amber;
      fill(FxGX, Y, FxGW, H, Well);
      const int parts = timed || beats > 0 ? 8 : 10;
      for (int i = 1; i < parts; i++) fill(FxGX + FxGW * i / parts, Y, 1, H, i * 2 == parts ? Beat : Fine);
      for (int i : {-1, 1}) fill(FxGX, mid - i * H / 4, FxGW, 1, Fine);
      fill(FxGX, mid, FxGW, 1, Beat);
      if (how && !beats) { const int y = mid - (int)(val(fx::ScLevel) / 100 * std::min(std::max(q.peak((int)n, 0), q.peak((int)n, 1)) * zoom, 1.0f) * (how == 1 ? 1 : -1) * (H / 2 - 2)); fill(FxGX, y - 5, 8, 11, Text); }
      if (any)
      {
        int was0 = 0, was1 = 0;
        const double each = n / N;
        const uint32_t oldest = q.end() - q.have();
        for (int i = 0; i < N; i++)
        {
          // In SYNC a destra del punto di adesso c'e' ancora il giro prima, piu' scuro
          const bool old = timed && i > now;
          const double p = from + i * each - (old ? n : 0);
          const uint32_t b = base + (uint32_t)(int64_t)floor(p);
          if ((int32_t)(b - oldest) < 0 || (int32_t)(q.end() - b) < 3) { was0 = was1 = 0; continue; }
          float lo, hi;
          if (each >= 1) { uint32_t e = b + (uint32_t)ceil(each); if ((int32_t)(q.end() - e) < 0) e = q.end(); q.range(b, e, c, lo, hi); }
          else { const float z = (float)(p - floor(p)); lo = hi = q.out(b, c) * (1 - z) + q.out(b + 1, c) * z; }
          auto yOf = [&](float x) { return mid - (int)lrintf(std::min(std::max(x * zoom, -1.0f), 1.0f) * (H / 2 - 2)); };
          int y0 = yOf(hi), y1 = yOf(lo);
          const int t0 = y0, t1 = y1;
          if (was1 && !(timed && i == now + 1)) y0 = std::min(y0, was1), y1 = std::max(y1, was0);          // attaccata alla colonna prima
          fill(FxGX + i * 2, y0 - 1, 2, y1 - y0 + 2, old ? mix(tone, Well, 80) : tone);
          was0 = t0, was1 = t1;
        }
      }
      if (timed && now < N) fill(FxGX + now * 2, Y, 2, H, Text);
      const float top = any ? q.peak((int)n, c) : 0;
      label(FxGX + 14, Y + 6, 15, tone, c ? "RIGHT" : "LEFT");
      if (top * zoom > 1.001f) label(FxGX + 80, Y + 7, 13, Red, "OUT OF THE SCREEN: TURN AMPLITUDE DOWN");
      snprintf(a, sizeof a, top > 1e-5f ? "PEAK %.1f dB" : "SILENCE", 20 * log10f(std::max(top, 1e-6f)));
      label(FxGX + FxGW - 10, Y + 6, 14, top >= 1 ? Red : Dim, a, 2);
    }
    const double ms = n / rate * 1000;
    if (beats > 0) snprintf(a, sizeof a, timed ? "THE WHOLE SCREEN IS %s  (%.0f ms)" : "%s WIDE (%.0f ms). PRESS PLAY TO LOCK IT TO THE BEAT", fx::text(fx::Scope, fx::ScSync, v[fx::ScSync]).c_str(), ms);
    else snprintf(a, sizeof a, ms < 10 ? "ONE DIVISION IS %.2f ms   THE WHOLE SCREEN %.1f ms" : ms < 100 ? "ONE DIVISION IS %.1f ms   THE WHOLE SCREEN %.0f ms" : "ONE DIVISION IS %.0f ms   THE WHOLE SCREEN %.0f ms", ms / 10, ms);
    label(FxGX, 432, 17, Text, a);
    if (val(fx::ScFreeze) > .5f) label(FxGX + FxGW, 432, 17, Teal, "FROZEN: YOU CAN STILL ZOOM", 2);
    label(FxGX, 460, 14, Dim, "DRAG ON THE SCREEN: LEFT AND RIGHT FOR THE TIME, UP AND DOWN FOR THE AMPLITUDE. IT SHOWS THE SOUND IN THIS SLOT, AFTER THE EFFECTS ON ITS LEFT.");
    hot(FxGX, FxT, FxGW, FxGH, FxCurveHit);
    for (int p = 0; p < fx::info(fx::Scope).params; p++) fxCell(16 + p * 209, FxQY, 203, p, focus - FFx < 4 ? (p < 4 ? p : -1) : p >= 4 ? p - 4 : -1);
  }

  void SeqScreen::fxTouch(Finger &f, int x, int y, bool first)
  {
    fx::Slot &q = rack().slot[fxSlot];
    const int t = fxType();
    if (t != fx::Eq)
    {
      // Orizzontale e verticale muovono i due valori principali
      static const struct { int x, y; float dx, dy; } pads[] = {{-1, -1, 0, 0}, {-1, -1, 0, 0}, {fx::Threshold, -1, 60 / 50.0f, 0}, {fx::ClipAt, -1, 48 / 24.0f, 0}, {fx::LimTop, -1, 24 / 12.0f, 0}, {fx::DrGain, fx::DrTone, 1, 1}, {fx::CrRate, fx::CrBits, 1, 1}, {fx::ChRate, fx::ChDepth, 1, 1}, {fx::PhCenter, fx::PhDepth, 1, 1}, {fx::TaTime, fx::TaBack, 1, 1}, {fx::ReDecay, fx::ReDamp, 1, 1}, {fx::GrPos, fx::GrPitch, -1.7f, 1}, {fx::ScTime, fx::ScAmp, .5f, .5f}};
      static_assert(sizeof pads / sizeof *pads == fx::NTypes, "trascinamenti");
      const auto &p = pads[t];
      if (first)
      {
        focus = FFx + p.x;
        f.v0 = q.now(p.x), f.lastId = p.y < 0 ? 0 : (int)lrintf(q.now(p.y) * 10000);
        return;
      }
      if (abs(x - f.x0) + abs(y - f.y0) < 6 && !f.b) return;
      f.b = 1;
      fxSet(p.x, f.v0 + (x - f.x0) / 306.0f * p.dx);
      if (p.y >= 0) fxSet(p.y, f.lastId / 10000.0f + (f.y0 - y) / 306.0f * p.dy);
      return;
    }
    float v[fx::MaxParams];
    for (int i = 0; i < fx::MaxParams; i++) v[i] = q.now(i);
    if (first)
    {
      int best = 1 << 30, px, py;
      for (int b = 0; b < 5; b++)
      {
        fxNode(v, b, px, py);
        const int d = (px - x) * (px - x) + (py - y) * (py - y) / 4;
        if (d < best) best = d, f.a = b;
      }
      fxNode(v, f.a, px, py);
      f.lastTick = px - x, f.lastId = py - y;            // la banda non salta sotto il dito
      focus = FFx + f.a * 4 + 1;
      return;
    }
    if (abs(x - f.x0) + abs(y - f.y0) < 6 && !f.b) return;
    f.b = 1;
    const int b = f.a, t0 = (int)fx::real(fx::Eq, b * 4, v[b * 4]);
    const bool end = b == 0 || b == 4;
    fxSet(b * 4 + 1, (x + f.lastTick - FxGX) / (float)FxGW);
    float dB = (fxDbY(0) - (y + f.lastId)) * 20.0f / (FxGH / 2 - 8);
    if (fabsf(dB) < 0.35f) dB = 0;
    if (end && (t0 == 1 || t0 == 2)) fxSet(b * 4 + 3, fx::unit(fx::Eq, b * 4 + 3, powf(10, dB / 20)));
    else if (t0 != (end ? 3 : 1)) fxSet(b * 4 + 2, fx::unit(fx::Eq, b * 4 + 2, dB));
  }

  void SeqScreen::fxCell(int x, int y, int ww, int p, int knob)
  {
    const int t = fxType();
    if (p >= fx::info(t).params) return;
    const fx::Param &q = fx::info(t).param[p];
    const fx::Slot &o = rack().slot[fxSlot];
    const float v = o.now(p);
    const int sync = t == fx::Chorus && p == fx::ChRate ? (int)fx::ChSync : t == fx::Phaser && p == fx::PhRate ? (int)fx::PhSync : t == fx::Tape && p == fx::TaTime ? (int)fx::TaSync : t == fx::Grain && p == fx::GrDensity ? (int)fx::GrSync : -1;
    const bool tied = sync >= 0 && fx::real(t, sync, o.now(sync)) >= 1;
    field(x, y, ww, FFx + p, q.name, tied ? (fx::text(t, sync, o.now(sync)) + " (SYNC)").c_str() : fxText(t, p, v).c_str(), 22);
    if (knob >= 0)
    {
      char a[4];
      snprintf(a, sizeof a, "Q%d", knob + 1);
      label(x + ww - 8, y + 6, 12, Amber, a, 2);
    }
    if (o.over[p] >= 0) fill(x + ww - 16, y + 30, 8, 8, Red);
    if (!fx::steps(t, p))
    {
      const float back = q.lo < 0 && q.hi > 0 ? fx::unit(t, p, 0) : 0;
      const int a = x + 6 + (int)((ww - 12) * std::min(v, back)), b = x + 6 + (int)((ww - 12) * std::max(v, back));
      fill(x + 6, y + 55, ww - 12, 3, Well);
      fill(a, y + 55, std::max(b - a, 2), 3, Teal);
    }
  }

  void SeqScreen::fxGraph(int t, const float *v, uint32_t line)
  {
    const int S = 306, X = FxGX, Y = FxT;
    fill(X, Y, S, S, Well);
    auto val = [&](int p) { return fx::real(t, p, v[p]); };
    // Una linea da sinistra a destra; f va da 0 (sotto) a 1 (sopra)
    auto plot = [&](uint32_t c, int thick, const std::function<float(float)> &f) {
      int was = -1;
      for (int i = 0; i < S; i += 2)
      {
        const int y = Y + (int)((S - thick) * (1 - std::min(std::max(f((i + 1.0f) / S), 0.0f), 1.0f))), p = was < 0 ? y : was;
        fill(X + i, std::min(y, p), 2, abs(y - p) + thick, c);
        was = y;
      }
    };
    if (t == fx::Comp || t == fx::Clip || t == fx::Limit)
    {
      // Ingresso in orizzontale, uscita in verticale, in dB
      const int lo = t == fx::Comp ? -60 : t == fx::Clip ? -48 : -24;
      const float edge = val(t == fx::Comp ? (int)fx::Threshold : t == fx::Clip ? (int)fx::ClipAt : (int)fx::LimTop);
      const float drive = t == fx::Clip ? val(fx::ClipIn) : t == fx::Limit ? val(fx::LimIn) : 0;
      for (int i = 1; i < -lo / 6; i++)
        if (lo > -48 || i % 2 == 0) fill(X + S * i * 6 / -lo, Y, 1, S, Fine), fill(X, Y + S * i * 6 / -lo, S, 1, Fine);
      for (int i = 0; i < S; i += 4) fill(X + i, Y + S - 3 - i, 2, 2, Line);
      const float at = std::min(std::max((edge - drive - lo) / -lo, 0.0f), 1.0f);
      fill(X + (int)(at * (S - 1)), Y, 1, S, Dim);
      plot(line, 3, [&](float x) {
        const float in = lo * (1 - x);
        const float out = t == fx::Comp ? fx::compDb(v, in) : t == fx::Limit ? std::min(in + drive, edge) : edge + 20 * log10f(std::max(fx::clipShape((int)val(fx::ClipStyle), powf(10, (in + drive - edge) / 20)), 1e-6f));
        return (out - lo) / -lo;
      });
      return;
    }
    if (t == fx::Grain)
    {
      // Il suono registrato scorre da destra a sinistra; ogni quadratino e' un grano vero, dove sta leggendo e a che altezza
      const float secs = 5;
      for (int i = 1; i < 5; i++) fill(X + S * i / 5, Y, 1, S, Fine);
      for (int o = -2; o <= 2; o++) fill(X, Y + S / 2 - o * S / 6, S, 1, o ? Fine : Beat);
      float now = val(fx::GrPos) / 1000, none;
      if (fx::Unit *u = rack().slot[fxSlot].on ? rack().slot[fxSlot].live.load() : 0) if (val(fx::GrWander) > 0) u->show(-1, now, none, none);
      const int x = X + S - 1 - (int)(now / secs * S), w = std::max((int)(val(fx::GrSpray) / 100 * 2 / secs * S), 2);
      const int left = std::max(x - w, X);
      fill(left, Y, x - left + 1, S, mix(line, Well, 40));
      fill(left, Y + S / 2 - (int)(val(fx::GrPitch) * S / 72), x - left + 1, 2, line);
      const fx::Slot &q = rack().slot[fxSlot];
      if (fx::Unit *u = q.on ? q.live.load() : 0)
      {
        // Il suono che c'e' in memoria, dietro ai grani: scorre mentre si registra, fermo in FREEZE
        const uint32_t tone = mix(val(fx::GrFreeze) > .5f ? Teal : Text, Well, 70), lit = mix(val(fx::GrFreeze) > .5f ? Teal : line, Well, 130);
        for (int i = 0; i < S; i += 2)
        {
          float lo, hi;
          const float ago = (S - 2 - i) * secs / S;
          if (!u->shape(ago, ago + 2 * secs / S, lo, hi)) continue;
          auto bend = [](float z) { return z < 0 ? -sqrtf(std::min(-z, 1.0f)) : sqrtf(std::min(z, 1.0f)); };       // i suoni piano si vedono lo stesso
          const int up = (int)(bend(hi) * S * .46f), dn = (int)(bend(lo) * S * .46f);
          fill(X + i, Y + S / 2 - up, 2, std::max(up - dn, 1), X + i >= left && X + i <= x ? lit : tone);
        }
        float a, b, c;
        for (int i = 0; u->show(i, a, b, c); i++)
          if (c > 0)
          {
            const int r = 3 + (int)(6 * c), gx = std::min(std::max(X + S - 1 - (int)(a / secs * S), X + r), X + S - r), gy = std::min(std::max(Y + S / 2 - (int)(b * S / 72), Y + r), Y + S - r);
            fill(gx - r, gy - r, 2 * r, 2 * r, mix(val(fx::GrFreeze) > .5f ? Teal : Text, Well, 90 + (int)(150 * c)));
          }
      }
      return;
    }
    if (t == fx::Tape || t == fx::Reverb)
    {
      const float secs = t == fx::Tape ? 4 : 6;
      for (int i = 1; i < (int)secs; i++) fill(X + (int)(S * i / secs), Y, 1, S, Fine);
      if (t == fx::Tape)
      {
        const float ms = fx::echoMs((int)val(fx::TaSync), val(fx::TaTime)), back = val(fx::TaBack) / 100;
        const int heads = (int)val(fx::TaHeads) + 1;
        const bool ping = val(fx::TaMode) > .5f, hold = val(fx::TaHold) > .5f;
        fill(X + 4, Y + 10, 3, S - 10, Dim);
        float high = 1;
        for (int n = 1; n < 200; n++)
        {
          for (int h = heads; h >= 1; h--)
          {
            const int x = X + 4 + (int)((n - 1 + h / (float)heads) * ms / 1000 / secs * S), y = (int)((S - 30) * std::min(high, 1.0f));
            if (x < X + S - 3) fill(x, Y + S - y, 3, y, h < heads ? Line : ping && n % 2 == 0 ? Teal : line);
          }
          if (n * ms / 1000 > secs) break;
          high *= hold ? 1 : back;
          if (high < .02f) break;
        }
        return;
      }
      const float pre = val(fx::RePre) / 1000 / secs, dec = val(fx::ReDecay), damp = v[fx::ReDamp], shim = val(fx::ReShimmer) / 100;
      const bool freeze = val(fx::ReFreeze) > .5f;
      fill(X + 4, Y + 10, 3, S - 10, Dim);
      // Dietro tutta la coda, davanti gli acuti, che se ne vanno prima; sopra, lo shimmer che cresce
      auto tail = [&](float x, float t60) { x -= .02f + pre; return x < 0 ? 0.0f : freeze ? .85f : .92f * std::max(1 - x * secs / t60, 0.0f); };      // in dB: fino a -60
      for (int i = 8; i < S; i += 4)
      {
        const float x = i / (float)S;
        const int a = (int)((S - 20) * tail(x, dec)), b = (int)((S - 20) * tail(x, dec * (.12f + .8f * damp)));
        fill(X + i, Y + S - a, 3, a, Panel2), fill(X + i, Y + S - b, 3, b, line);
        if (shim > 0 && a > 0) { const int c = (int)(a * shim * .8f * std::min((x - .02f - pre) * secs / 1.2f, 1.0f)); fill(X + i, Y + S - c, 3, c, Teal); }
      }
      return;
    }
    fill(X, Y + S / 2, S, 1, Beat);
    if (t == fx::Drive || t == fx::Crush)
    {
      for (int i = 1; i < 4; i++) if (i != 2) fill(X, Y + S * i / 4, S, 1, Fine);
      plot(Line, 2, [](float x) { return .5f + .4f * sinf(x * 12.566f); });
      if (t == fx::Drive)
      {
        const float g = powf(10, val(fx::DrGain) / 20), b = val(fx::DrBias) / 100;
        const int style = (int)val(fx::DrStyle);
        float mid = 0;                               // la continua se ne va
        for (int i = 0; i < 32; i++) mid += fx::driveShape(style, .8f * g * sinf(i * .19635f), b) / 32;
        plot(line, 3, [&](float x) { return .5f + .42f * (fx::driveShape(style, .8f * g * sinf(x * 12.566f), b) - mid); });
      }
      else
      {
        // Un'onda da 500 Hz, due giri: gli scalini in orizzontale sono la frequenza, in verticale i bit
        const float hz = val(fx::CrRate), bits = val(fx::CrBits), g = powf(10, val(fx::CrIn) / 20);
        const int code = (int)val(fx::CrCode);
        plot(line, 3, [&](float x) { const float n = hz / 500 * 2; return .5f + .45f * fx::crushShape(code, bits, .8f * g * sinf(floorf(x * n) / n * 12.566f)); });
      }
      return;
    }
    if (t == fx::Chorus)
    {
      const float depth = val(fx::ChDepth) / 100, wide = val(fx::ChWidth) / 100;
      const int mode = (int)val(fx::ChMode);
      const float level = .15f + .5f * v[fx::ChDelay];
      for (int s = 1; s >= 0; s--)
        plot(s ? Teal : line, 3, [&](float x) {
          const float o = sinf(6.2832f * (x + s * wide * (mode == 0 ? .25f : .5f)));
          return mode == 2 ? level * 1.4f * (1 - depth * .95f * (.5f - .5f * o)) : level + .14f * depth * o;
        });
      return;
    }
    // Phaser: la risposta al centro e ai due estremi del giro
    for (int h : {100, 1000, 10000}) fill(X + (int)(S * logf(h / 40.0f) / logf(500)), Y, 1, S, Fine);
    if (memcmp(fxWas, v, sizeof fxWas) || fxCurve.size() != 153 * 3)
    {
      fxCurve.resize(153 * 3);
      for (int k = 0; k < 3; k++)
        for (int i = 0; i < 153; i++) fxCurve[k * 153 + i] = fx::phaserDb(v, 40 * powf(500, (i + .5f) / 153), globalConfig.sampleRate, k == 0 ? -1 : k == 1 ? 1 : 0);
      memcpy(fxWas, v, sizeof fxWas), fxWasBand = -1;
    }
    for (int k = 0; k < 3; k++)
      plot(k == 2 ? line : Line, k == 2 ? 3 : 2, [&](float x) { return .7f + fxCurve[k * 153 + std::min((int)(x * 153), 152)] / 60; });
  }

  void SeqScreen::drawFx()
  {
    mix::Mixer *m = od::MixerTask::current();
    if (!m) return;
    char a[96];
    m->rack[fxStrip].sweep();
    field(16, 62, 250, FFxStrip, "EFFECTS OF", fxPoint(fxStrip).c_str(), 22);
    for (int k = 0; k < fx::Slots; k++)
    {
      const fx::Slot &q = rack().slot[k];
      const int x = 274 + k * 248, t = q.type;
      const bool sel = k == fxSlot, on = q.on;
      fill(x, 62, 244, 60, sel ? Panel2 : Panel);
      if (sel) frame(x, 62, 244, 60, Amber);
      snprintf(a, sizeof a, "%d", k + 1);
      label(x + 10, 68, 14, sel ? Amber : Dim, a);
      label(x + 10, 87, 23, !t ? Line : on ? Text : Dim, t ? fx::info(t).name : "EMPTY", 0, 170);
      hot(x, 60, 190, 64, FxSlotHit, k);
      if (t)
      {
        fill(x + 186, 70, 50, 44, on ? Amber : Well);
        label(x + 211, 83, 17, on ? Ink : Dim, on ? "ON" : "OFF", 1);
      }
      hot(x + 186, 60, 60, 64, Action, FxOnOff + k);
    }
    const int t = fxType();
    if (!t || fxChoose)
    {
      snprintf(a, sizeof a, "CHOOSE THE EFFECT FOR SLOT %d", fxSlot + 1);
      label(640, 152, 22, Text, a, 1);
      for (int i = 1; i < fx::NTypes; i++)
      {
        const int x = 16 + (i - 1) % 3 * 418, y = 196 + (i - 1) / 3 * 122;
        const bool can = fx::allowed(i, fxStrip);
        fill(x, y, 410, 114, i == t ? Amber : can ? Panel2 : Panel);
        label(x + 18, y + 26, 30, i == t ? Ink : can ? Text : Dim, fx::info(i).name);
        label(x + 18, y + 74, 15, i == t ? Ink : Dim, fx::info(i).about, 0, 380);
        hot(x, y, 418, 122, Action, FxNew + i);
      }
      label(640, 706, 15, Dim, "The signal goes through the four slots from left to right, then to the fader.", 1);
    }
    else
    {
      const fx::Slot &q = rack().slot[fxSlot];
      float v[fx::MaxParams];
      for (int i = 0; i < fx::MaxParams; i++) v[i] = q.now(i);
      const int at = std::min(std::max(focus - FFx, 0), fx::info(t).params - 1), row = at / 4;
      const uint32_t line = q.on ? Amber : Dim;
      if (t == fx::Eq)
      {
        fill(FxGX, FxT, FxGW, FxGH, Well);
        static const int hz[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
        for (int h : hz)
        {
          fill(fxHzX(h), FxT, 1, FxGH, h == 100 || h == 1000 || h == 10000 ? Beat : Fine);
          snprintf(a, sizeof a, h < 1000 ? "%d" : "%dk", h < 1000 ? h : h / 1000);
          label(fxHzX(h) + 4, FxT + FxGH - 16, 11, Dim, a);
        }
        for (int d = -18; d <= 18; d += 6)
        {
          fill(FxGX, fxDbY(d), FxGW, 1, d ? Fine : Beat);
          snprintf(a, sizeof a, "%+d", d);
          if (d) label(FxGX + 4, fxDbY(d) - 14, 11, Dim, a);
        }
        if (fxSee && fxSpec)
        {
          // Lo spettro: pieno cio' che esce, una linea cio' che entra. Inclinato di 4,5 dB per ottava, come in ANALYZE
          fxSpec->step(fx::Probe::get(), globalConfig.sampleRate);
          const int n = fx::Spectrum::Cols;
          auto top = [&](const float *d, int i) { const float x = (d[std::max(i - 1, 0)] + 2 * d[i] + d[std::min(i + 1, n - 1)]) / 4 + 4.5f * ((i + .5f) / n * 9.966f - 5.644f); return FxT + FxGH - 2 - (int)((FxGH - 6) * std::min(std::max((x + 78) / 78, 0.0f), 1.0f)); };
          const uint32_t body = mix(Teal, Well, 58), edge = mix(Teal, Well, 170), thin = mix(Text, Well, 110);
          int was = 0, had = 0;
          for (int i = 0; i < n; i++)
          {
            const int y = top(fxSpec->after, i), z = top(fxSpec->before, i), x = FxGX + i * 4, p = i ? was : y, h = i ? had : z;
            fill(x, y, 4, FxT + FxGH - y, body);
            fill(x, std::min(y, p), 4, abs(y - p) + 2, edge);
            fill(x, std::min(z, h), 4, abs(z - h) + 1, thin);
            was = y, had = z;
          }
          for (int h : hz) snprintf(a, sizeof a, h < 1000 ? "%d" : "%dk", h < 1000 ? h : h / 1000), label(fxHzX(h) + 4, FxT + FxGH - 16, 11, Text, a);
        }
        // La curva si ricalcola solo se qualcosa si e' mosso
        const int N = FxGW / 4;
        if (fxCurve.size() != (size_t)N * 2 || memcmp(fxWas, v, sizeof v) || fxWasBand != std::min(row, 4))
        {
          fxCurve.resize(N * 2);
          for (int i = 0; i < N; i++)
          {
            const double h = 20 * pow(1000.0, (i + .5) / N), r = globalConfig.sampleRate;
            fxCurve[i] = fx::eqDb(v, h, r), fxCurve[N + i] = fx::eqDb(v, h, r, std::min(row, 4));
          }
          memcpy(fxWas, v, sizeof v), fxWasBand = std::min(row, 4);
        }
        auto yOf = [&](float dB) { return std::min(std::max(fxDbY(dB), FxT), FxT + FxGH - 3); };
        const uint32_t area = mix(line, Well, 50);
        for (int i = 0; i < N; i++)
        {
          const int y = yOf(fxCurve[N + i]), z = yOf(0);
          fill(FxGX + i * 4, std::min(y, z), 4, std::max(abs(y - z), 1), area);
        }
        for (int i = 0; i < N; i++)
        {
          const int y = yOf(fxCurve[i]), p = i ? yOf(fxCurve[i - 1]) : y;
          fill(FxGX + i * 4, std::min(y, p), 4, abs(y - p) + 3, line);
        }
        for (int b = 0; b < 5; b++)
        {
          int x, y;
          fxNode(v, b, x, y);
          const bool off = (int)fx::real(t, b * 4, v[b * 4]) == (b == 0 || b == 4 ? 3 : 1), on = row == b;
          y = std::min(std::max(y, FxT + 14), FxT + FxGH - 14), x = std::min(std::max(x, FxGX + 14), FxGX + FxGW - 14);
          fill(x - 14, y - 14, 28, 28, on ? Text : off ? Panel : Panel2);
          frame(x - 14, y - 14, 28, 28, off ? Line : Text);
          snprintf(a, sizeof a, "%d", b + 1);
          label(x, y - 9, 17, on ? Ink : off ? Dim : Text, a, 1);
        }
        hot(FxGX, FxT, FxGW, FxGH, FxCurveHit);
        fill(FxGX + FxGW - 166, FxT + 6, 160, 34, fxSee ? mix(Teal, Well, 120) : Panel2);
        label(FxGX + FxGW - 86, FxT + 14, 15, Text, fxSee ? "SPECTRUM: ON" : "SPECTRUM: OFF", 1);
        hot(FxGX + FxGW - 176, FxT, 176, 48, Action, FxSee);
        if (fxSee) label(FxGX + 40, FxT + 8, 13, mix(Teal, Text, 128), "FULL: AFTER THE EQ"), label(FxGX + 200, FxT + 8, 13, Dim, "LINE: BEFORE");
        static const char *bands[] = {"1  LOW", "2  MID 1", "3  MID 2", "4  MID 3", "5  HIGH", "OUTPUT"};
        for (int b = 0; b < 6; b++) button(16 + b * 209, 434, 203, 52, bands[b], FxBand + b, Panel2, b == row);
        for (int i = 0; i < 4; i++) fxCell(16 + i * 313, FxQY, 309, row * 4 + i, i);
      }
      else if (t == fx::Scope) drawScope(v);
      else
      {
        fxGraph(t, v, line);
        const int S = 306;
        hot(FxGX, FxT, S, S, FxCurveHit);
        static const char *under[] = {"", "", "IN > OUT.  RIGHT: GAIN REDUCTION, dB", "IN > OUT.  RIGHT: PEAKS CUT, dB", "IN > OUT.  RIGHT: GAIN REDUCTION, dB", "WHAT IT DOES TO A WAVE.  DRAG: DRIVE, TONE", "WHAT IT DOES TO A WAVE.  DRAG: RATE, BITS", "THE DELAY, LEFT AND RIGHT.  DRAG: RATE, DEPTH", "THE NOTCHES.  DRAG: CENTER, DEPTH", "THE REPEATS, 4 SECONDS.  DRAG: TIME, FEEDBACK", "THE TAIL, 6 SECONDS.  DRAG: DECAY, HIGH DAMP", "LAST 5 SEC.  DRAG: POSITION, PITCH"};
        label(FxGX, FxT + S + 8, 13, Dim, under[t], 0, 370);
        if (t <= fx::Limit)
        {
          // Quanto sta togliendo
          fx::Unit *u = q.live;
          const float now = u && q.on ? u->reduction.exchange(0) : 0, full = t == fx::Comp ? 20 : 12;
          fxLess = std::max(now, fxLess * 0.88f);
          if (fxLess < 0.05f) fxLess = 0;
          fill(334, FxT, 40, S, Well);
          fill(334, FxT, 40, (int)(S * std::min(fxLess / full, 1.0f)), t == fx::Clip ? Red : Amber);
          for (int i = 1; i < 4; i++) fill(334, FxT + S * i / 4, 40, 1, Line), snprintf(a, sizeof a, "%d", (int)(-full * i / 4)), label(371, FxT + S * i / 4 - 13, 11, Dim, a, 2);
          snprintf(a, sizeof a, "%.1f", -fxLess);
          label(354, FxT + S + 26, 16, fxLess > 0 ? Text : Dim, fxLess > 0 ? a : "0", 1);
        }
        for (int p = 0; p < fx::info(t).params; p++) fxCell(392 + p % 4 * 220, FxT + p / 4 * 72, 212, p, p / 4 == row ? p % 4 : -1);
        static const char *helps[] = {"", "", "SIDECHAIN FROM takes any channel, return or submix before its fader, even if it is muted. The high pass works on both.",
            "With OVERSAMPLING the edges are cleaner, but a peak can go up to about 1 dB over the threshold. OFF cuts exactly there.",
            "Put it last, and leave the MASTER fader at 0 dB: the ceiling is measured before the fader. It delays everything by 1.6 ms.",
            "LOW CUT keeps the bass out of the distortion. With MIX under 100 the clean sound stays underneath.",
            "FILTER BEFORE keeps the false notes out, AFTER softens the steps. COMPANDED is finer on quiet sounds, like the old samplers.",
            "VIBRATO ignores MIX. The FLANGER sweeps from zero up to DELAY. SYNC follows the tempo of the sequencer.",
            "FEEDBACK makes the peaks sharper; negative, it moves them. SYNC follows the tempo of the sequencer.",
            "Over 100 % of FEEDBACK it feeds itself. HOLD loops what is on the tape. On a RETURN keep MIX at 100 %.",
            "SHIMMER sends the tail back in, transposed. FREEZE holds the sound forever. On a RETURN keep MIX at 100 %.",
            "FREEZE stops the recording. WANDER moves POSITION by itself: in SEC it glides, in BARS it jumps on the beat."};
        const char *help = helps[t];
        label(392, FxT + std::max((fx::info(t).params + 3) / 4, 3) * 72 + 14, 14, Dim, help, 0, 872);
      }
      // Preset: di fabbrica, poi i tuoi
      std::vector<std::string> names;
      for (auto &p : presets) if (p.type == t) names.push_back(p.name);
      const int mine = (int)names.size();
      names.insert(names.end(), fxSaved.begin(), fxSaved.end());
      const int per = 10, pages = ((int)names.size() + per - 1) / per, page = fxPage % std::max(pages, 1);
      const int PY = 588;
      label(16, PY - 14, 13, Dim, "PRESETS");
      snprintf(a, sizeof a, "AUDIO LOAD  %d%%", Audio_loadNow());
      label(1264, PY - 14, 13, Audio_loadNow() > 65 ? Red : Dim, a, 2);
      for (int i = 0; i < per && page * per + i < (int)names.size(); i++)
      {
        const int k = page * per + i, x = 16 + i % 5 * 209, y = PY + 4 + i / 5 * 66;
        fill(x, y, 203, 60, Panel2);
        if (k >= mine) fill(x, y, 4, 60, Teal);
        label(x + 101, y + 20, 18, Text, names[k].c_str(), 1, 190);
        hot(x, y, 209, 66, Action, FxPreset + k);
      }
      button(16 + 5 * 209, PY + 4, 203, 60, "SAVE...", FxStore, Panel);
      snprintf(a, sizeof a, "MORE  %d / %d", page + 1, pages);
      if (pages > 1) button(16 + 5 * 209, PY + 70, 203, 60, a, FxMore, Panel);
    }
    static const char *names[] = {"CHANGE", "REMOVE", "MOVE LEFT", "MOVE RIGHT", "COPY ALL", "PASTE ALL", "MIXER", "MAIN"};
    const bool lit[8] = {fxChoose && t};
    static const int codes[] = {FxChange, FxDrop, FxLeft, FxRight, FxCopy, FxPaste, FxMixer, MMain};
    keys(names, lit, codes, 8);
  }
