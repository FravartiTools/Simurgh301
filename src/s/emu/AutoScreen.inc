// Pagina AUTO: quattro corsie, una per Q-Link, e la curva di quella scelta. Incluso da SeqScreen.cpp
  static const int AX = 74, AW = 942, AY = 286, AH = 440;
  static const char *ccName(int n)
  {
    static const struct { int n; const char *t; } names[] = {{0, "BANK MSB"}, {1, "MOD WHEEL"}, {2, "BREATH"}, {4, "FOOT PEDAL"}, {5, "PORTAMENTO TIME"}, {7, "VOLUME"}, {10, "PAN"}, {11, "EXPRESSION"}, {32, "BANK LSB"}, {64, "SUSTAIN"}, {65, "PORTAMENTO"},
                                                            {71, "RESONANCE"}, {72, "RELEASE"}, {73, "ATTACK"}, {74, "CUTOFF"}, {75, "DECAY"}, {76, "VIBRATO RATE"}, {77, "VIBRATO DEPTH"}, {78, "VIBRATO DELAY"}, {91, "REVERB"}, {93, "CHORUS"}, {94, "DELAY"}};
    for (auto &q : names) if (q.n == n) return q.t;
    return "";
  }
  static std::string soundName(int p)
  {
    if (p == GlideTime) return "PORTAMENTO";
    if (p == Bend) return "PITCH BEND";
    const std::string n = smp::params[p].name;
    if (p == smp::Filter) return "FILTER TYPE";
    if (p == smp::PitchAmount) return "PITCH ENV AMOUNT";
    if (p == smp::VelPitch) return "VEL > PITCH ENV";
    if (p == smp::EnvAmount) return "FILTER ENV AMOUNT";
    if ((p >= smp::Attack && p <= smp::Release) || (p >= smp::CurveA && p <= smp::CurveR)) return "AMP " + n;
    if (p >= smp::FAttack && p <= smp::FCurveR) return "FILTER " + n;
    if (p >= smp::PAttack && p <= smp::PCurveR) return "PITCH " + n;
    if (p >= smp::LfoShapeP && p <= smp::LfoMorph) return "LFO " + n;
    return n;
  }
  static const char *mixNames[] = {"LEVEL", "PAN", "SEND A", "SEND B", "SEND C", "SEND D", "MUTE"};
  static std::string stripName(int i) { return fx::pointName(i); }
  static std::string rowName(int row)
  {
    char a[16];
    snprintf(a, sizeof a, "TRACK %02d", row + 1);
    return row < MaxTracks ? a : fx::pointName(row - MaxTracks);
  }
  // I parametri del suono, nell'ordine in cui si scorrono
  static std::vector<int> soundList(bool all, bool keys)
  {
    std::vector<int> v = {smp::Cutoff, smp::Reso, smp::Level, smp::Pan, smp::Tune, smp::Fine};
    if (all) v.push_back(Bend);
    if (all && keys) v.push_back(GlideTime);
    v.push_back(smp::Morph);
    for (int i = 0; i < smp::NParams; i++)
      if (smp::automatable(i) && (keys || i != smp::KeyCutoff) && std::find(v.begin(), v.end(), i) == v.end()) v.push_back(i);
    return v;
  }
  static int laneParam(int t) { return (t - SamplerParam) & 255; }
  static int lanePad(int t) { return (t - SamplerParam) >> 8; }
  static int fxStripOf(int t) { return (t - FxTarget) / 128; }
  static fx::Slot &fxSlotOf(int t) { return od::MixerTask::current()->rack[fxStripOf(t)].slot[(t & 127) / 32]; }
  static bool laneWhole(int t) { return t >= SamplerParam && lanePad(t) == AllPads && laneParam(t) <= smp::Fine; }   // si somma a quello dei pad

  int SeqScreen::laneTarget(Groove *g, int k) const
  {
    const int t = g->knobTarget(k), at = ghost();
    if (at >= 0)
    {
      // Traccia fantasma: solo il suo punto del mixer. Di partenza il volume, il pan, il muto (o una mandata) e il primo effetto
      if (stripOf(t) == at) return t;
      static const int first[] = {MixLevel, seq::MixPan, seq::MixMute, MixLevel};
      if ((k & 3) == 3)
        for (int i = 0; i < fx::Slots; i++) if (od::MixerTask::current()->rack[at].slot[i].type) return fxTarget(at, i, 0);
      return MixTarget + at * MixValues + first[k & 3];
    }
    if (t >= 0 && Groove::fits(t, s.program))
      return t;
    static const int cc[] = {74, 71, 1, PitchBend}, sound[] = {smp::Cutoff, smp::Reso, smp::EnvAmount, smp::Level};
    static const int bezier[] = {bez::cell(bez::ToPhase, 0, 1), bez::op(0, bez::W), bez::op(0, bez::Bp), bez::Volume};
    static const int mist[] = {fog::Position, fog::Size, fog::Density, fog::PitchRand};
    static const int tension[] = {cv::Mod, cv::Tune, cv::Glide, cv::Mod};
    return isCv(s.program) ? CvParam + tension[k & 3] : isFogg(s.program) ? FoggParam + mist[k & 3] : isSynth(s.program) ? SynthParam + bezier[k & 3] : isMidi(s.program) ? cc[k & 3] : isSampler(s.program) ? samplerTarget(AllPads, sound[k & 3]) : AutoTarget + (k & 3);
  }
  bool SeqScreen::laneCentred(int t)
  {
    if (isFx(t)) { const int k = fxSlotOf(t).type; if ((t & 31) >= fx::info(k).params) return false; const fx::Param &q = fx::info(k).param[t & 31]; return q.lo == -q.hi; }
    if (t >= CvParam) return t == CvParam + cv::Tune;
    if (t >= FoggParam) { const fog::Info &q = fog::info(t - FoggParam); return t == FoggParam + fog::BendNow || q.lo == -q.hi; }
    if (t >= SynthParam) { const bez::Info &q = bez::info(t - SynthParam); return t == SynthParam + bez::BendNow || q.lo == -q.hi; }
    if (t >= SamplerParam) return laneParam(t) == Bend || (laneParam(t) < smp::NParams && smp::params[laneParam(t)].lo < 0);
    return t == PitchBend || t == 10 || (isMix(t) && (t - MixTarget) % MixValues == seq::MixPan);
  }
  int SeqScreen::laneSteps(int t)
  {
    if (t < Pressure + 1) return t == PitchBend ? 0 : 127;
    if (isMix(t)) return (t - MixTarget) % MixValues == seq::MixMute;
    if (isFx(t)) return od::MixerTask::current()->fxSteps(fxStripOf(t), (t & 127) / 32, t & 31);
    if (t >= CvParam) return 0;
    if (t >= FoggParam) { const fog::Info &q = fog::info(t - FoggParam); return fog::stepped(t - FoggParam) ? (int)(q.hi - q.lo) : 0; }
    if (t >= SynthParam) { const bez::Info &q = bez::info(t - SynthParam); return bez::stepped(t - SynthParam) ? (int)(q.hi - q.lo) : 0; }
    if (t >= SamplerParam && smp::stepped(laneParam(t))) { const smp::ParamInfo &q = smp::params[laneParam(t)]; return (int)(q.hi - q.lo); }
    return 0;
  }
  float SeqScreen::laneBase(Groove *g, int t, bool *known) const
  {
    if (known) *known = true;
    if (isMix(t))
    {
      const mix::Strip &p = od::MixerTask::current()->strip[(t - MixTarget) / MixValues];
      const int k = (t - MixTarget) % MixValues;
      return k == MixLevel ? (float)p.level : k == seq::MixPan ? (p.pan + 1) / 2 : k == seq::MixMute ? (p.mute ? 1 : 0) : (float)p.send[std::min(k - 2, 3)];
    }
    if (isFx(t)) return (t & 31) < fx::MaxParams ? (float)fxSlotOf(t).v[t & 31] : 0;
    if (t < SamplerParam)
      return g->manual(t, known);
    if (t >= CvParam) return volts && isCv(s.program) ? cv::unit(t - CvParam, volts->v[cvNow()][t - CvParam]) : 0.5f;
    if (t >= FoggParam) return cloud && isFogg(s.program) ? fog::unit(t - FoggParam, cloud->v[fogNow()][t - FoggParam]) : 0.5f;
    if (t >= SynthParam) return synth && isSynth(s.program) ? bez::unit(t - SynthParam, synth->v[bezNow()][t - SynthParam]) : 0.5f;
    const int k = laneParam(t);
    if (k == Bend || !kit || !hasProg()) return 0.5f;
    if (k == GlideTime) return kit->state().programs[drumOf()].glide;
    if (k >= smp::NParams) return 0;
    const smp::ParamInfo &q = smp::params[k];
    if (laneWhole(t)) return (q.def - q.lo) / (q.hi - q.lo);
    return (kit->pad(drumOf(), lanePad(t) == AllPads ? slot() : std::min(lanePad(t), (int)smp::Pads - 1)).v[k] - q.lo) / (q.hi - q.lo);
  }
  std::string SeqScreen::laneName(int t) const
  {
    if (isAuto(t)) return "ER-301  auto" + std::to_string(t - AutoTarget + 1);
    if (isMix(t)) return stripName((t - MixTarget) / MixValues) + "  " + mixNames[std::min((t - MixTarget) % MixValues, 6)];
    if (isFx(t))
    {
      const int k = fxSlotOf(t).type, p = t & 31;
      std::string n = p < fx::info(k).params ? fx::info(k).param[p].name : "-";
      if (k == fx::Eq) n = "EQ " + n;
      return fx::pointName(fxStripOf(t)) + " #" + std::to_string((t & 127) / 32 + 1) + "  " + n;
    }
    if (t >= CvParam) return cv::info(t - CvParam).name;
    if (t >= FoggParam) return fog::info(t - FoggParam).name;
    if (t >= SynthParam) return bez::name(t - SynthParam);
    if (t >= SamplerParam)
      return (lanePad(t) == AllPads ? std::string("ALL") : isZones() ? "ZONE " + std::to_string(lanePad(t) + 1) : padName(lanePad(t) & 63)) + "  " + soundName(laneParam(t) < smp::NParams || laneParam(t) == Bend ? laneParam(t) : (int)GlideTime);
    if (t == PitchBend) return "PITCH BEND";
    if (t == Pressure) return "PRESSURE";
    return "CC " + std::to_string(t) + (*ccName(t) ? std::string("  ") + ccName(t) : "");
  }
  std::string SeqScreen::laneText(int t, float v) const
  {
    char a[32];
    if (isMix(t))
    {
      const int k = (t - MixTarget) % MixValues;
      if (k == seq::MixMute) return v > 0.5f ? "MUTE" : "ON";
      return paramText(k == seq::MixPan ? (int)smp::Pan : (int)smp::Level, k == seq::MixPan ? v * 2 - 1 : v);
    }
    if (isFx(t)) { const int k = fxSlotOf(t).type; return (t & 31) < fx::info(k).params ? fxText(k, t & 31, v) : "-"; }
    if (isAuto(t)) { snprintf(a, sizeof a, "%.3f", v); return a; }
    if (t >= CvParam) return cv::text(t - CvParam, cv::real(t - CvParam, v));
    if (t == FoggParam + fog::BendNow) { snprintf(a, sizeof a, "%+.2f st", (v * 2 - 1) * (cloud ? (float)cloud->v[fogNow()][fog::BendRange] : 2)); return a; }
    if (t >= FoggParam) return fog::text(t - FoggParam, fog::real(t - FoggParam, v));
    if (t == SynthParam + bez::BendNow) { snprintf(a, sizeof a, "%+.2f st", (v * 2 - 1) * (synth ? (float)synth->v[bezNow()][bez::BendRange] : 2)); return a; }
    if (t >= SynthParam) return bez::text(t - SynthParam, bez::real(t - SynthParam, v));
    if (t >= SamplerParam)
    {
      const int k = laneParam(t);
      if (k == Bend) { snprintf(a, sizeof a, "%+.2f st", (v * 2 - 1) * 2); return a; }
      if (k == GlideTime) return timeText(v * v * v * 10);
      if (k >= smp::NParams) return "";
      const smp::ParamInfo &q = smp::params[k];
      const float x = q.lo + v * (q.hi - q.lo);
      return paramText(k, smp::stepped(k) ? roundf(x) : x);
    }
    if (t == PitchBend) snprintf(a, sizeof a, "%+d", (int)lrintf(v * 16383) - 8192);
    else snprintf(a, sizeof a, "%d", (int)lrintf(v * 127));
    return a;
  }

  // Una manopola di questa pagina. Senza scrivere si sente lo stesso, fino allo STOP: il program resta com'e'
  void SeqScreen::laneMove(Groove *g, int k, float d)
  {
    const int t = laneTarget(g, k), n = laneSteps(t);
    curLane = k;
    bool known = true;
    float now;
    const float base = laneBase(g, t, &known);
    const bool moving = g->held(t, now) != 0;
    if (!moving) now = base;
    if (n && n < 127)
    {
      acc[k] += d * std::min(n, 24);
      const int by = (int)acc[k];
      if (!by && !s.erase) return;
      acc[k] -= by;
      d = (float)by / n;
    }
    float to = std::min(std::max(now + d, 0.0f), 1.0f);
    if (laneCentred(t) && !n && (now - 0.5f) * (to - 0.5f) < 0)
      to = 0.5f;
    g->touch(t, to, known || moving ? now : -1, isShared(t) ? autoHome(g, t) : -1);
  }
  // Un comando di PROGRAM. clicks: d e' gia' un numero intero di scatti
  bool SeqScreen::autoMove(Groove *g, int t, float d, int)
  {
    if (!smp::automatable(laneParam(t)) && laneParam(t) != GlideTime) return false;
    const bool write = s.erase || (s.automation == Groove::AutoWrite && s.playing);
    float now;
    const int moving = g->held(t, now);
    if (!write)
    {
      if (moving && SDL_GetTicks() - messageAt > 3000) say("AUTOMATED: CHANGE IT WITH WRITE");
      return false;
    }
    if (!moving) now = laneBase(g, t);
    return g->control(t, std::min(std::max(now + d, 0.0f), 1.0f), now);
  }
  // Quali program suonano in quali canali, pad con uscita propria compresi
  const Groove::Feeds &SeqScreen::autoFeeds()
  {
    static Groove::Feeds f;
    memset(f, 0, sizeof f);
    if (kit)
    {
      const smp::State &k = kit->state();
      for (int i = 0; i < (int)k.programs.size() && isSampler(FirstDrum + i); i++)
        for (const smp::Pad &p : k.programs[i].pad)
        {
          if (p.empty()) continue;
          const int out = ((int)p.v[smp::Out] ? (int)p.v[smp::Out] : k.programs[i].out) - 1;
          if (out >= 0 && out < mix::Channels) f[out][FirstDrum + i] = true;
        }
    }
    for (int i = 0; reel && i < AudioPrograms; i++)
    {
      const int out = reel->strip[i].out - 1;
      if (out >= 0 && out < mix::Channels) f[out][FirstAudio + i] = true;
    }
    for (int i = 0; synth && i < bez::Programs; i++)
    {
      const int out = (int)synth->v[i][bez::Out] - 1;
      if (out >= 0 && out < mix::Channels) f[out][FirstSynth + i] = true;
    }
    for (int i = 0; cloud && i < fog::Programs; i++)
    {
      const int out = (int)cloud->v[i][fog::Out] - 1;
      if (out >= 0 && out < mix::Channels) f[out][FirstFogg + i] = true;
    }
    return f;
  }
  int SeqScreen::autoHome(Groove *g, int t) { return g->homeOf(t, autoFeeds()); }
  void SeqScreen::autoGather(Groove *g)
  {
    if (const int n = g->gather(autoFeeds()))
      printf("live: automation lanes moved to their instrument's track: %d\n", n), fflush(stdout);
  }
  // Dal mixer e dagli effetti: si scrive nella traccia giusta e si ricorda dov'e', per aprirla poi in AUTO
  bool SeqScreen::autoWrite(Groove *g, int t, float v, float before)
  {
    const int home = autoHome(g, t);
    if (!g->control(t, v, before, true, home)) return false;
    if (!s.erase)
    {
      if (home != s.lane && (autoLast != t || autoLastTrack != home)) say("WRITTEN IN %s", rowName(home).c_str());
      autoLast = t, autoLastTrack = home, autoAsked = false;
    }
    return true;
  }
  void SeqScreen::autoRow(Groove *g, int row)
  {
    if (row >= MaxTracks) g->viewLanes(row);
    else g->setTrack(row);
    g->state(s);
  }
  // + e -: le 64 tracce, poi i canali senza strumento che hanno effetti o automazioni, i ritorni, i submix e il master; da 01 si torna al master
  void SeqScreen::autoStep(Groove *g, int d)
  {
    static LaneView v[512];
    const int n = g->lanesElsewhere(v, 512), way = d > 0 ? 1 : -1;
    int row = s.lane;
    for (int left = abs(d); left > 0; left--)
      for (;;)
      {
        row = (row + way + Rows) % Rows;
        if (s.lane >= MaxTracks && row < MaxTracks) { row = s.track, left = 0; break; }      // uscendo si torna alla traccia da cui si veniva
        const int i = row - MaxTracks;
        if (i < 0 || i >= mix::Channels) break;
        bool shown = std::any_of(v, v + n, [&](const LaneView &q) { return q.track == row; });
        for (int k = 0; k < fx::Slots && !shown; k++) shown = od::MixerTask::current()->rack[i].slot[k].type && autoHome(g, fxTarget(i, k, 0)) == row;
        if (shown) break;
      }
    autoRow(g, row);
    autoShow(g);
  }
  // Porta davanti una corsia: se un Q-Link ce l'ha gia' si sceglie quello, altrimenti la prende quello scelto
  void SeqScreen::autoFind(Groove *g, int t, int row)
  {
    if (row != s.lane) autoRow(g, row), say("NOW IN %s", rowName(row).c_str());
    for (int i = 0; i < 4; i++) if (laneTarget(g, i) == t) { curLane = i; return; }
    // Meglio un Q-Link libero: quello scelto puo' mostrare un'altra corsia che serve
    static LaneView v[128];
    const int n = g->lanes(v, 128);
    for (int i = 0; i < 4; i++)
    {
      const int at = laneTarget(g, i);
      if (g->knobTarget(i) < 0 && !std::any_of(v, v + n, [&](const LaneView &q) { return q.target == at; })) { curLane = i; break; }
    }
    g->setKnobTarget(curLane, t);
  }
  // Aprendo AUTO: il parametro chiesto o l'ultima cosa scritta, altrimenti cio' che questa traccia ha di automatizzato
  void SeqScreen::autoArrive(Groove *g)
  {
    autoGather(g);
    g->state(s);
    const int t = autoLast;
    const bool asked = autoAsked;
    autoLast = -1, autoAsked = false;
    if (t >= 0)
    {
      static LaneView v[512];
      const int home = autoHome(g, t);
      int n = g->lanes(v, 128);
      n += g->lanesElsewhere(v + n, 512 - n);
      if (asked || std::any_of(v, v + n, [&](const LaneView &q) { return q.target == t; })) { autoFind(g, t, home); return; }
    }
    autoShow(g);
  }
  // I Q-Link mai assegnati mostrano le corsie che esistono, invece di quelle di partenza vuote
  void SeqScreen::autoShow(Groove *g)
  {
    static LaneView v[128];
    const int n = g->lanes(v, 128);
    auto used = [&](int t) { return std::any_of(v, v + n, [&](const LaneView &q) { return q.target == t; }); };
    for (int i = 0; i < n; i++)
    {
      int place = -1;
      bool shown = false;
      for (int k = 0; k < 4; k++)
      {
        shown |= laneTarget(g, k) == v[i].target;
        if (place < 0 && g->knobTarget(k) < 0 && !used(laneTarget(g, k))) place = k;
      }
      if (!shown && place >= 0) g->setKnobTarget(place, v[i].target);
    }
    if (!used(laneTarget(g, curLane)))
      for (int k = 0; k < 4; k++) if (used(laneTarget(g, k))) { curLane = k; break; }
  }
  std::string SeqScreen::autoKey(Groove *g)
  {
    static LaneView v[512];
    const int n = g->lanes(v, 128) + g->lanesElsewhere(v, 512);      // questa traccia, piu' mixer ed effetti scritti nelle altre
    return n ? "AUTO  (" + std::to_string(n) + ")" : "AUTO";
  }
  bool SeqScreen::mixAuto(int i, int what, float v)
  {
    Groove *g = od::GrooveTask::current();
    mix::Mixer *m = od::MixerTask::current();
    if (!g || !m) return false;
    const mix::Strip &p = m->strip[i];
    auto unit = [&](float x) { return what == seq::MixPan ? (x + 1) / 2 : x; };
    if (s.erase || (s.automation == Groove::AutoWrite && s.playing))
      return autoWrite(g, MixTarget + i * MixValues + what, unit(v), unit(p.now(what)));
    if (p.over[what] > mix::Strip::Free && SDL_GetTicks() - messageAt > 3000) say("AUTOMATED: CHANGE IT WITH WRITE");
    return false;
  }
  float SeqScreen::mixNow(int i) const { return od::MixerTask::current()->strip[i].now(mixWhat(i)); }

  bool SeqScreen::autoChange(Groove *g, int f, int d)
  {
    if (f < FLaneOf || f >= FAutoEnd)
      return false;
    if (f == FAutoKnobs) { g->setKnobsAuto(!s.knobsAuto); return true; }
    const int one = d > 0 ? 1 : -1;
    int t = laneTarget(g, curLane);
    const int at = ghost();
    const bool own = at < 0 && (isMidi(s.program) || isSampler(s.program) || isSynth(s.program) || isFogg(s.program) || isCv(s.program));
    int of = isMix(t) ? 1 : isAuto(t) ? 2 : isFx(t) ? 3 : 0;
    if (f == FLaneOf)
    {
      if (at >= 0)
      {
        // Una traccia fantasma ha solo il suo punto del mixer e i suoi effetti
        if (one > 0 && of != 3)
        {
          for (int i = 0; i < fx::Slots; i++) if (od::MixerTask::current()->rack[at].slot[i].type) { g->setKnobTarget(curLane, fxTarget(at, i, 0)); return true; }
          say("NO EFFECTS ON %s", rowName(s.lane).c_str());
        }
        else if (one < 0) g->setKnobTarget(curLane, MixTarget + at * MixValues);
        return true;
      }
      of = std::min(std::max(of + one, own ? 0 : 1), 3);
      if (of == (isMix(t) ? 1 : isAuto(t) ? 2 : isFx(t) ? 3 : 0)) return true;
      if (of == 3)
      {
        // Il primo effetto che c'e'; senza effetti non c'e' niente da muovere
        for (int i = 0; i < mix::Strips * fx::Slots; i++)
        {
          const int q = (fxStrip * fx::Slots + i) % (mix::Strips * fx::Slots);
          if (od::MixerTask::current()->rack[q / fx::Slots].slot[q % fx::Slots].type) { g->setKnobTarget(curLane, fxTarget(q / fx::Slots, q % fx::Slots, 0)); return true; }
        }
        say("NO EFFECTS IN THE MIXER YET");
        return true;
      }
      // Il canale di partenza e' quello del program, se ne ha uno
      const int out = isFogg(s.program) && cloud ? (int)cloud->v[fogNow()][fog::Out] - 1 : isSynth(s.program) && synth ? (int)synth->v[bezNow()][bez::Out] - 1 : hasProg() && kit ? kit->state().programs[drumOf()].out - 1 : 0;
      t = of == 2 ? AutoTarget + curLane : of == 1 ? MixTarget + (out >= 0 && out < mix::Channels ? out : 0) * MixValues : isCv(s.program) ? (int)CvParam + cv::Mod : isFogg(s.program) ? (int)FoggParam + fog::Position : isSynth(s.program) ? SynthParam + bez::cell(bez::ToPhase, 0, 1) : isMidi(s.program) ? 74 : samplerTarget(AllPads, smp::Cutoff);
    }
    else if (f == FLaneWho && at >= 0)
    {
      if (of != 3) return true;
      for (int i = (t & 127) / 32 + one; i >= 0 && i < fx::Slots; i += one)
        if (od::MixerTask::current()->rack[at].slot[i].type) { t = fxTarget(at, i, 0); break; }
    }
    else if (f == FLaneWho)
    {
      if (of == 3)
      {
        // Di effetto in effetto, saltando i posti vuoti
        int at = fxStripOf(t) * fx::Slots + (t & 127) / 32;
        for (int i = at + one; i >= 0 && i < mix::Strips * fx::Slots; i += one)
          if (od::MixerTask::current()->rack[i / fx::Slots].slot[i % fx::Slots].type) { t = fxTarget(i / fx::Slots, i % fx::Slots, 0); break; }
      }
      else if (of == 1)
      {
        const int strip = std::min(std::max((t - MixTarget) / MixValues + d, 0), mix::Strips - 1), k = (t - MixTarget) % MixValues;
        t = MixTarget + strip * MixValues + (strip >= mix::Channels && k > seq::MixPan && k < seq::MixMute ? (int)MixLevel : k);
      }
      else if (of == 0 && isSampler(s.program))
      {
        const int at = lanePad(t) == AllPads ? 0 : lanePad(t) + 1, to = std::min(std::max(at + d, 0), (int)smp::Pads);
        t = samplerTarget(to ? to - 1 : (int)AllPads, laneParam(t) >= smp::NParams && to ? (int)smp::Tune : laneParam(t));
      }
    }
    else if (of == 3) t = (t & ~31) + std::min(std::max((t & 31) + d, 0), std::max(fx::info(fxSlotOf(t).type).params - 1, 0));
    else if (of == 2) t = std::min(std::max(t + d, (int)AutoTarget), AutoTarget + Autos - 1);
    else if (of == 1)
    {
      const int strip = (t - MixTarget) / MixValues;
      int k = std::min(std::max((t - MixTarget) % MixValues + one, 0), (int)seq::MixMute);
      if (strip >= mix::Channels && k > seq::MixPan && k < seq::MixMute) k = one > 0 ? (int)seq::MixMute : (int)seq::MixPan;
      t = MixTarget + strip * MixValues + k;
    }
    else if (isCv(s.program)) t = std::min(std::max(t + d, (int)CvParam + cv::Glide), (int)CvParam + cv::Mod);
    else if (isFogg(s.program))
    {
      int p = t - FoggParam;
      for (int n = abs(d); n > 0; n--)
      {
        int q = p + one;
        while (q >= 0 && q < fog::Params && !fog::automatable(q)) q += one;
        if (q < 0 || q >= fog::Params) break;
        p = q;
      }
      t = FoggParam + p;
    }
    else if (isSynth(s.program))
    {
      int p = t - SynthParam;
      for (int n = abs(d); n > 0; n--)
      {
        int q = p + one;
        while (q >= 0 && q < bez::Params && !bez::automatable(q)) q += one;
        if (q < 0 || q >= bez::Params) break;
        p = q;
      }
      t = SynthParam + p;
    }
    else if (isMidi(s.program)) t = std::min(std::max(t + d, 0), (int)Pressure);
    else
    {
      const std::vector<int> v = soundList(lanePad(t) == AllPads, isZones());
      const int at = (int)(std::find(v.begin(), v.end(), laneParam(t)) - v.begin());
      t = samplerTarget(lanePad(t), v[std::min(std::max((at < (int)v.size() ? at : 0) + d, 0), (int)v.size() - 1)]);
    }
    g->setKnobTarget(curLane, t);
    return true;
  }

  bool SeqScreen::autoAction(Groove *g, int k)
  {
    const int t = laneTarget(g, curLane);
    if (k >= AMode && k < AMode + 3) { g->setAutomation(k - AMode); return true; }
    switch (k)
    {
    case AOpen: setPage(Auto); autoArrive(g); return true;
    case ATool: if (wiping) wiping = false; else tool = (tool + 1) % 3; return true;
    case AErase: wiping = !wiping; return true;
    case ACopy: g->copyLane(t); say("COPIED  %s", laneName(t).c_str()); return true;
    case APaste: if (isShared(t) && autoHome(g, t) != s.lane) autoFind(g, t, autoHome(g, t)); if (!g->pasteLane(t)) say("COPY A LANE FIRST"); return true;
    case AClear:
    {
      static LaneView v[128];
      const int n = g->lanes(v, 128);
      if (std::any_of(v, v + n, [&](const LaneView &q) { return q.target == t; })) g->erasePoints(t, 0, 1 << 30, true), say("CLEARED (UNDO BRINGS IT BACK)");
      else say("THIS LANE IS EMPTY");
      return true;
    }
    }
    return false;
  }

  void SeqScreen::autoTouch(Groove *g, Finger &f, int x, int y, int phase)
  {
    const int t = laneTarget(g, curLane), n = laneSteps(t);
    auto tickOf = [&](int px) { return viewFrom + (int)((int64_t)std::min(std::max(px - AX, 0), AW - 1) * (viewTo - viewFrom) / AW); };
    const int at = tickOf(x);
    float v = std::min(std::max((AY + AH - 10 - y) / (float)(AH - 20), 0.0f), 1.0f);
    if (laneCentred(t) && fabsf(v - 0.5f) < 0.025f) v = 0.5f;
    if (n) v = roundf(v * n) / n;
    if (phase == 2)
    {
      if (lining) g->drawPoints(t, lineA, lineVa, lineB, lineVb, true);
      lining = false;
      return;
    }
    if (wiping)
    {
      const int a = tickOf(std::min(x, phase ? f.lastTick : x) - 10), b = tickOf(std::max(x, phase ? f.lastTick : x) + 10);
      g->erasePoints(t, a, b + 1, !phase);
      f.lastTick = x;
      return;
    }
    if (tool == LineTool)
    {
      if (!phase) lineA = at, lineVa = v, lining = true;
      lineB = at, lineVb = v;
      return;
    }
    if (tool == StepTool)
    {
      // Un dito veloce salta dei passi: si riempiono anche quelli in mezzo
      const int from = phase ? f.lastTick : at, n = std::max(1, abs(at - from) / std::max(s.step / 2, 30));
      for (int i = phase ? 1 : 0; i <= n; i++)
      {
        const float w = phase ? f.v0 + (v - f.v0) * i / n : v;
        g->drawStep(t, from + (int)((int64_t)(at - from) * i / n), w, !phase && !i);
        if (!phase) break;
      }
      f.lastTick = at, f.v0 = v;
      return;
    }
    if (!phase) f.lastTick = at, f.v0 = v;
    g->drawPoints(t, f.lastTick, n && n < 127 ? v : f.v0, at, v, !phase);
    f.lastTick = at, f.v0 = v;
  }

  void SeqScreen::drawAuto(Groove *g)
  {
    char a[96];
    viewUpdate(g);
    const int span = this->span(), y0 = 60;
    trackBox(y0);
    struct { int f; const char *n; std::string t; int x, ww; } fs[] = {{FTc, s.tcOff ? "T.C. OFF" : "T.C.", steps[s.stepIndex], 354, 100}, {FZoom, "ZOOM", std::to_string(span) + (span > 1 ? " BARS" : " BAR"), 460, 110}, {FAutoKnobs, "Q-LINKS IN THE OTHER PAGES", s.knobsAuto ? "THESE FOUR LANES" : "ER-301  q1 - q4", 964, 300}};
    for (auto &q : fs)
    {
      const bool on = focus == q.f;
      fill(q.x, y0, q.ww, 48, on ? Panel2 : Panel);
      if (on) frame(q.x, y0, q.ww, 48, Amber);
      label(q.x + 8, y0 + 5, 12, on ? Amber : Dim, q.n);
      label(q.x + 8, y0 + 19, 20, Text, q.t.c_str());
      hot(q.x, y0, q.ww, 48, Field, q.f);
    }
    static const char *modes[] = {"OFF", "READ", "WRITE"};
    for (int i = 0; i < 3; i++)
    {
      const bool on = s.automation == i;
      fill(576 + i * 128, y0, 124, 48, on ? (i == 2 ? Red : Amber) : Panel2);
      label(576 + i * 128 + 62, y0 + 13, 21, on ? (i == 2 ? OnRed : Ink) : Text, modes[i], 1);
      hot(576 + i * 128, y0, 128, 48, Action, AMode + i);
    }
    drawTime(g);

    // Le quattro corsie
    static LaneView used[128];
    int n = g->lanes(used, 128);
    std::sort(used, used + n, [](const LaneView &p, const LaneView &q) { return p.target < q.target; });
    int target = 0;
    for (int i = 0; i < 4; i++)
    {
      const int t = laneTarget(g, i), x = 16 + i * 313;
      const bool on = i == curLane, has = std::any_of(used, used + n, [&](const LaneView &q) { return q.target == t; });
      if (on) target = t;
      float v = laneBase(g, t);
      const int moved = g->held(t, v);
      fill(x, 148, 309, 60, on ? Panel2 : Panel);
      fill(x, 205, 309, 3, on ? Amber : has ? Teal : Line);
      snprintf(a, sizeof a, "Q%d", i + 1);
      label(x + 8, 153, 13, on ? Amber : Dim, a);
      label(x + 36, 152, 15, on ? Text : Dim, laneName(t).c_str(), 0, 264);
      label(x + 10, 174, 23, Text, laneText(t, v).c_str(), 0, 270);
      if (moved) fill(x + 288, 178, 12, 12, moved == 2 ? Amber : Red);
      hot(x, 146, 313, 64, AutoCard, i);
    }
    const int of = isMix(target) ? 1 : isAuto(target) ? 2 : isFx(target) ? 3 : 0;
    static const char *ofs[] = {"THIS PROGRAM", "MIXER", "ER-301 INPUT", "EFFECTS"};
    snprintf(a, sizeof a, "Q%d MOVES", curLane + 1);
    field(16, 216, 240, FLaneOf, a, of || !isMidi(s.program) ? ofs[of] : "MIDI", 22);
    const bool who = of == 1 || of == 3 || (!of && isSampler(s.program));
    std::string name = of == 3 ? fx::pointName(fxStripOf(target)) + " #" + std::to_string((target & 127) / 32 + 1) + "  " + fx::info(fxSlotOf(target).type).name : of == 1 ? stripName((target - MixTarget) / MixValues) : who ? (lanePad(target) == AllPads ? (isZones() ? "ALL ZONES" : "ALL PADS") : isZones() ? "ZONE " + std::to_string(lanePad(target) + 1) : padName(lanePad(target) & 63)) : "-";
    if (!of && who && lanePad(target) != AllPads && kit)
      if (const smp::Sample *q = kit->any(drumOf(), lanePad(target) & 63)) name += "  " + q->name;
    field(264, 216, 300, FLaneWho, of == 3 ? "EFFECT" : of == 1 ? "CHANNEL" : isSynth(s.program) || isFogg(s.program) || isCv(s.program) ? "SOUND" : isZones() ? "ZONE" : "PAD", (!of && (isSynth(s.program) || isFogg(s.program) || isCv(s.program)) ? programLabel(s.program) : name).c_str(), 22);
    std::string what = laneName(target);
    if (who && what.find("  ") != std::string::npos) what = what.substr(what.find("  ") + 2);
    field(572, 216, 444, FLaneWhat, "PARAMETER", what.c_str(), 22);

    // La curva
    const uint32_t kind = ghost() >= 0 ? Teal : programColor(s.program);
    const int low = AY + AH - 10, tall = AH - 20;
    const bool mid = laneCentred(target);
    auto xAt = [&](int t) { return AX + (int)((int64_t)(t - viewFrom) * AW / (viewTo - viewFrom)); };
    auto yAt = [&](float v) { return low - (int)(v * tall + 0.5f); };
    fill(16, AY, AX - 20, AH, Panel);
    fill(AX, AY, AW, AH, Well);
    for (int i = 0; i <= 4; i++)
    {
      fill(AX, yAt(i / 4.0f), AW, 1, i == 2 && mid ? Beat : Fine);
      std::string v = laneText(target, i / 4.0f);
      while (v.size() > 8 && v.find(' ') != std::string::npos) v = v.substr(0, v.rfind(' '));
      label(AX - 8, yAt(i / 4.0f) - 7 + (i == 0 ? -4 : i == 4 ? 4 : 0), 11, Dim, v.c_str(), 2, AX - 22);
    }
    for (int b = viewBar; b < viewBar + span; b++)
    {
      const int t0 = g->barStart(b), t1 = g->barStart(b + 1), beat = g->signature(b).beatTicks();
      if ((int64_t)s.step * AW / (viewTo - viewFrom) >= 6)
        for (int t = t0; t < t1; t += s.step) fill(xAt(t), AY, 1, AH, Fine);
      for (int t = t0; t < t1; t += beat) fill(xAt(t), AY, 1, AH, Beat);
      fill(xAt(t0), AY, 2, AH, BarLine);
      snprintf(a, sizeof a, "%d", b + 1);
      label(xAt(t0) + 5, AY, 12, Dim, a);
    }
    static PointView pts[4096];
    const int m = g->points(target, pts, 4096, viewFrom, viewTo);
    const uint32_t area = mix(kind, Well, 70);
    for (int i = 0; i < m;)
    {
      // Piu' punti nello stesso pixel: un solo rettangolo, alto quanto tutti
      const int x = xAt(pts[i].tick);
      float hi = pts[i].value, lo = hi;
      int k = i + 1;
      while (k < m && xAt(pts[k].tick) <= x) hi = std::max(hi, pts[k].value), lo = std::min(lo, pts[k].value), k++;
      const int x1 = k < m ? xAt(pts[k].tick) : AX + AW, y = yAt(pts[k - 1].value), zero = mid ? yAt(0.5f) : low;
      fill(x, std::min(y, zero), std::max(x1 - x, 1), std::max(abs(zero - y), 1), area);
      fill(x, y - 1, std::max(x1 - x, 1), 3, kind);
      const int from = i ? yAt(pts[i - 1].value) : y, top = std::min(std::min(from, y), yAt(hi)), bottom = std::max(std::max(from, y), yAt(lo));
      if (bottom - top > 2) fill(x, top - 1, 2, bottom - top + 3, kind);
      i = k;
    }
    if (lining)
      for (int i = 0, d = std::max(1, abs(xAt(lineB) - xAt(lineA))); i <= d; i += 3)
        fill(xAt(lineA) + (xAt(lineB) - xAt(lineA)) * i / d, yAt(lineVa + (lineVb - lineVa) * i / d) - 2, 4, 4, Amber);
    hot(AX, AY, AW, AH, AutoArea);
    if (!m)
    {
      // Il canale lo suona un'altra traccia: l'automazione sta di la', si dice dove e un tocco ci porta
      const int at = isShared(target) ? autoHome(g, target) : s.lane;
      if (at != s.lane)
      {
        static LaneView w[512];
        const int o = g->lanesElsewhere(w, 512);
        const bool there = std::any_of(w, w + o, [&](const LaneView &q) { return q.target == target; });
        label(AX + AW / 2, AY + 140, 20, Text, there ? "THIS IS AUTOMATED IN ANOTHER TRACK" : at < MaxTracks ? "THIS CHANNEL IS PLAYED BY ANOTHER TRACK" : "THIS HAS A TRACK OF ITS OWN", 1);
        fill(AX + AW / 2 - 140, AY + 180, 280, 60, Amber);
        label(AX + AW / 2, AY + 199, 20, Ink, ("OPEN " + rowName(at)).c_str(), 1);
        hot(AX, AY, AW, AH, AutoRow, target | (at + 1) << 20);
      }
      else
      {
        label(AX + AW / 2, AY + 176, 20, Dim, "NOTHING HERE YET", 1);
        label(AX + AW / 2, AY + 210, 15, Dim, s.automation == Groove::AutoWrite ? "Press PLAY and turn the Q-Link, or draw with a finger." : "Draw with a finger, or choose WRITE, press PLAY and turn the Q-Link.", 1);
      }
    }
    if (s.tick >= viewFrom && s.tick < viewTo)
      fill(xAt(s.tick), AY, 3, AH, s.playing ? Text : Amber);
    // Mentre si tocca si legge il valore
    for (const Finger &f : fingers)
      if (f.on && f.kind == AutoArea && !wiping)
      {
        float v = std::min(std::max((low - f.y) / (float)tall, 0.0f), 1.0f);
        if (mid && fabsf(v - 0.5f) < 0.025f) v = 0.5f;
        const int tx = std::min(std::max(f.x - 60, AX), AX + AW - 120), ty = f.y > AY + 90 ? f.y - 80 : f.y + 40;
        fill(tx, ty, 120, 34, Amber);
        label(tx + 60, ty + 8, 17, Ink, laneText(target, v).c_str(), 1, 114);
      }

    // Che cosa e' automatizzato in questa traccia
    fill(1024, 216, 240, 510, Panel);
    label(1036, 224, 14, Dim, (ghost() >= 0 ? (n ? "AUTOMATED ON " : "NOTHING YET ON ") + rowName(s.lane) : std::string(n ? "AUTOMATED IN THIS TRACK" : "NOTHING IN THIS TRACK YET")).c_str(), 0, 220);
    // Sotto, il mixer e gli effetti scritti nelle altre tracce: un tocco ci porta
    static LaneView other[512];
    const int o = g->lanesElsewhere(other, 512), Lines = 11, mine = std::min(n, o ? std::max(Lines - 1 - o, 6) : Lines);
    int y = 246;
    for (int i = 0; i < mine; i++, y += 43)
    {
      const bool on = used[i].target == target;
      fill(1028, y, 232, 40, on ? Panel2 : RowB);
      if (on) fill(1028, y, 4, 40, Amber);
      label(1040, y + 11, 14, on ? Text : Dim, laneName(used[i].target).c_str(), 0, 214);
      hot(1026, y - 1, 238, 43, AutoRow, used[i].target);
    }
    if (o)
    {
      label(1036, y + 14, 14, Dim, "IN OTHER TRACKS", 0, 220);
      y += 36;
      for (int i = 0; i < o && y + 40 <= 726; i++, y += 43)
      {
        fill(1028, y, 232, 40, RowB);
        fill(1028, y, 4, 40, Teal);
        if (y + 83 > 726 && i + 1 < o)
        {
          snprintf(a, sizeof a, "%d MORE: TRACK - AND +", o - i);
          label(1040, y + 11, 14, Dim, a, 0, 214);
          break;
        }
        label(1040, y + 4, 11, Teal, rowName(other[i].track).c_str());
        label(1040, y + 19, 14, Dim, laneName(other[i].target).c_str(), 0, 214);
        hot(1026, y - 1, 238, 43, AutoRow, other[i].target | (other[i].track + 1) << 20);
      }
    }
    static const char *tools[] = {"DRAW", "LINE", "STEPS"};
    const char *names[] = {tools[tool], "ERASE", "COPY", "PASTE", "CLEAR", "LIST", "GRID", "MAIN"};
    const bool lit[] = {!wiping, wiping, false, false, false, false, false, false};
    static const int codes[] = {ATool, AErase, ACopy, APaste, AClear, StOpen, MGrid, MMain};
    keys(names, lit, codes, 8);
  }
