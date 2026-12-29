// MIDI LEARN: le manopole di un controller legate ai parametri, e la pagina MAPPING (da MIDI). Incluso da SeqScreen.cpp
  static bool ofProgram(int t) { return t >= SamplerParam; }

  // Che cosa c'e' sotto il dito, se una manopola lo puo' muovere. Il comando si sceglie soltanto: il valore resta com'e'
  bool SeqScreen::mapPick(Groove *g, const Hit &h)
  {
    int t = -1, program = -1;
    const int a = h.a;
    if (h.kind == Field || h.kind == BezCell)
    {
      if (h.kind == Field && a >= FPar && a < FPar + smp::NParams && page() == Prog && hasProg() && smp::automatable(a - FPar)) t = samplerTarget(toAll(a - FPar) ? (int)AllPads : slot(), a - FPar), program = s.program;
      else if (h.kind == Field && a >= FFx && a < FFx + fx::MaxParams && page() == Fx && a - FFx < fx::info(fxType()).params) t = fxTarget(fxStrip, fxSlot, a - FFx);
      else if (a >= FCvProg && a < FCvProg + cv::Params && h.kind == Field && isCv(s.program) && cv::automatable(a - FCvProg)) t = CvParam + a - FCvProg, program = s.program;
      else if (a >= FFog && a < FFog + fog::Params && h.kind == Field && isFogg(s.program) && fog::automatable(a - FFog)) t = FoggParam + a - FFog, program = s.program;
      else if (isSynth(s.program) && page() == Prog)
      {
        const int p = h.kind == BezCell ? a : a - FBez;
        if (p >= 0 && bez::exists(p) && bez::automatable(p)) t = SynthParam + p, program = s.program;
      }
      if (t >= 0 && h.kind == Field) focus = a;
    }
    else if (h.kind == FogWave) t = FoggParam + fog::Position, program = s.program, focus = FFog + fog::Position;
    else if (h.kind == MixFader) t = MixTarget + a * MixValues + mixWhat(a), mixSel = a;
    else if (h.kind == MixPan) t = MixTarget + a * MixValues + seq::MixPan, mixSel = a;
    else if (h.kind == MixMute) t = MixTarget + a * MixValues + seq::MixMute, mixSel = a;
    else if (h.kind == AutoCard && isShared(laneTarget(g, a))) t = laneTarget(g, a), curLane = a;
    if (t < 0) return false;
    mapTarget = t, mapProgram = program, messageAt = 0;
    return true;
  }

  std::string SeqScreen::mapName(const Link &q) const
  {
    if (q.target < 0) return "";
    if (!ofProgram(q.target)) return laneName(q.target);
    std::string n = programLabel(q.program) + "  ";
    if (q.target >= CvParam) return n + cv::info(q.target - CvParam).name;
    if (q.target >= FoggParam) return n + fog::info(q.target - FoggParam).name;
    if (q.target >= SynthParam) return n + bez::name(q.target - SynthParam);
    if (lanePad(q.target) < AllPads) n += (isKeygroup(q.program) ? "ZONE " + std::to_string(lanePad(q.target) + 1) : padName(lanePad(q.target))) + "  ";
    return n + soundName(laneParam(q.target));
  }
  std::string SeqScreen::mapText(const Link &q, float v) const { return laneText(q.target, v); }

  // Il valore di partenza di un parametro qualsiasi, 0..1. Falso = in questo momento non c'e'
  bool SeqScreen::mapPlace(int program, int t, float &now) const
  {
    if (isAuto(t)) { bool known; now = od::GrooveTask::current()->manual(t, &known); return true; }
    if (isMix(t)) { now = laneBase(od::GrooveTask::current(), t); return true; }
    if (isFx(t)) { const fx::Slot &q = fxSlotOf(t); if (!q.type || (t & 31) >= fx::info(q.type).params) return false; now = q.v[t & 31]; return true; }
    if (t >= CvParam) { if (!volts || !isCv(program)) return false; now = cv::unit(t - CvParam, volts->v[program - FirstCv][t - CvParam]); return true; }
    if (t >= FoggParam) { if (!cloud || !isFogg(program)) return false; now = fog::unit(t - FoggParam, cloud->v[program - FirstFogg][t - FoggParam]); return true; }
    if (t >= SynthParam) { if (!synth || !isSynth(program)) return false; now = bez::unit(t - SynthParam, synth->v[program - FirstSynth][t - SynthParam]); return true; }
    if (t < SamplerParam || !kit || !isSampler(program) || laneParam(t) >= smp::NParams) return false;
    int pad = lanePad(t);
    if (pad >= AllPads) for (pad = 0; pad < smp::Pads - 1 && kit->pad(program - FirstDrum, pad).empty(); pad++) ;
    const smp::Pad &p = kit->pad(program - FirstDrum, pad);
    if (p.empty()) return false;
    const smp::ParamInfo &q = smp::params[laneParam(t)];
    now = (p.v[laneParam(t)] - q.lo) / (q.hi - q.lo);
    return true;
  }

  void SeqScreen::mapMove(Groove *g, const Link &q, int value)
  {
    const int t = q.target, program = q.program;
    midi::Hub *h = midi::Hub::current();
    float base;
    if (!mapPlace(program, t, base)) return;
    const float to = q.lo + (q.hi - q.lo) * value / 127.0f;
    // Scrivendo, si parte da cio' che si sente; altrimenti dal valore di partenza
    int home = -1;
    bool write = s.erase || (s.automation == Groove::AutoWrite && s.playing);
    if (write && ofProgram(t))
    {
      if (s.program == program) home = s.track;
      else for (int i = 0; i < MaxTracks && home < 0; i++) { TrackView v; g->trackView(i, v); if (v.program == program) home = i; }
      write = home >= 0;                             // un program che nessuna traccia suona non si automatizza
    }
    else if (write) home = autoHome(g, t);
    float now = base;
    const bool whole = laneWhole(t);                 // la corsia di tutto il program si somma ai pad: qui si traduce
    const smp::ParamInfo *sp = t >= SamplerParam && t < SynthParam ? &smp::params[laneParam(t)] : 0;
    const float rest = whole ? (sp->def - sp->lo) / (sp->hi - sp->lo) : 0;
    if (write)
    {
      float v;
      if (isMix(t)) { const int k = (t - MixTarget) % MixValues; v = od::MixerTask::current()->strip[(t - MixTarget) / MixValues].now(k); now = k == seq::MixPan ? (v + 1) / 2 : v; }
      else if (isFx(t)) now = fxSlotOf(t).now(t & 31);
      else if (g->held(t, v, ofProgram(t) ? program : -2)) now = whole ? base + v - rest : v;
    }

    // Aggancio: la manopola comanda solo dopo essere passata dal valore di adesso
    Grip &m = grips[std::make_pair(program, t)];
    const float was = m.knob, span = std::max(fabsf(q.hi - q.lo) / 127, 0.002f);
    const int steps = isAuto(t) ? 0 : t >= SamplerParam && t < SynthParam && smp::stepped(laneParam(t)) ? (int)(sp->hi - sp->lo) : t >= CvParam ? 0 : t >= FoggParam && fog::stepped(t - FoggParam) ? (int)(fog::info(t - FoggParam).hi - fog::info(t - FoggParam).lo) : t < SamplerParam ? laneSteps(t) : 0;
    const float near = std::max(span * 2.5f, steps ? 0.6f / steps : 0);
    m.knob = to;
    const float low = std::min(q.lo, q.hi), high = std::max(q.lo, q.hi), goal = std::min(std::max(now, low), high);      // fuori dai limiti scelti ci si aggancia al bordo piu' vicino
    const bool caught = h->jumps || steps == 1 || (m.left >= 0 && fabsf(now - m.left) < std::max(0.003f, steps ? 0.6f / steps : 0)) || fabsf(to - goal) <= near || (was >= 0 && (was - goal) * (to - goal) <= 0);
    if (!caught)
    {
      if (SDL_GetTicks() - mapSaidAt > 150)
      {
        // Quale comando aspetta, e da che parte va girata la manopola
        std::string n = mapName(q);
        const std::string rest = std::string((to < goal) == (q.hi >= q.lo) ? ": UP TO " : ": DOWN TO ") + mapText(q, goal);
        if (n.size() + rest.size() > 32 && n.rfind("  ") != std::string::npos) n = n.substr(n.rfind("  ") + 2);
        say("%s%s", n.c_str(), rest.c_str());
        mapSaidAt = SDL_GetTicks();
      }
      m.left = -1;
      return;
    }
    if (write)
    {
      const float v = whole ? std::min(std::max(rest + to - base, 0.0f), 1.0f) : steps == 1 ? (to >= 0.5f) : to;
      const float before = whole ? std::min(std::max(rest + now - base, 0.0f), 1.0f) : now;
      if (isShared(t) ? autoWrite(g, t, v, before) : g->control(t, v, before, true, home)) { m.left = to; return; }
    }
    if (isAuto(t)) g->control(t, to, now, true, autoHome(g, t));
    else if (isMix(t))
    {
      mix::Mixer *x = od::MixerTask::current();
      mix::Strip &p = x->strip[(t - MixTarget) / MixValues];
      const int k = (t - MixTarget) % MixValues;
      if (k == MixLevel) p.level = to; else if (k == seq::MixPan) p.pan = fabsf(to - 0.5f) < 0.006f ? 0 : to * 2 - 1; else if (k == seq::MixMute) p.mute = to >= 0.5f; else p.send[std::min(k - 2, 3)] = to;
      x->dirty = true;
    }
    else if (isFx(t))
    {
      if (fxStripOf(t) == fxStrip) fxKeep(999999);
      fxSlotOf(t).v[t & 31] = steps ? roundf(to * steps) / steps : to;
      od::MixerTask::current()->dirty = true;
    }
    else if (t >= CvParam) cvKeep(9000 + program), volts->set(program - FirstCv, t - CvParam, cv::real(t - CvParam, to));
    else if (t >= FoggParam) fogKeep(9000, program - FirstFogg), cloud->set(program - FirstFogg, t - FoggParam, fog::real(t - FoggParam, to));
    else if (t >= SynthParam) bezKeep(9000, program - FirstSynth), synth->set(program - FirstSynth, t - SynthParam, bez::real(t - SynthParam, to));
    else
    {
      const int p = laneParam(t), pr = program - FirstDrum;
      float v = sp->lo + to * (sp->hi - sp->lo);
      if (steps) v = roundf(v);
      kit->together = true;                          // due manopole girate insieme si annullano insieme, senza riempire UNDO
      // Tutte le zone: livello, pan e intonazione si spostano della stessa quantita', le differenze restano
      if (lanePad(t) >= AllPads && isKeygroup(program) && p <= smp::Fine) kit->nudge(pr, p, (to - base) * (sp->hi - sp->lo));
      else kit->set(pr, std::min(lanePad(t), (int)smp::Pads - 1), p, v, lanePad(t) >= AllPads);
      kit->together = false;
    }
    float after;
    m.left = mapPlace(program, t, after) ? after : -1;
  }

  void SeqScreen::mapService(Groove *g)
  {
    midi::Hub *h = midi::Hub::current();
    if (!h) return;
    static std::vector<midi::Hub::Move> v;
    h->moves(v);
    if (v.empty()) return;
    std::vector<Link> all = h->links();
    for (const midi::Hub::Move &m : v)
    {
      mapLast = m;
      if (h->learning)
      {
        if (mapTarget < 0) continue;
        // Lo stesso parametro segue una manopola sola; la stessa manopola puo' muovere piu' parametri
        Link q = {m.port, m.channel, m.cc, mapProgram, mapTarget, 0, 1};
        int others = 0;
        for (size_t i = all.size(); i-- > 0;)
        {
          if (all[i].target == q.target && all[i].program == q.program) q.lo = all[i].lo, q.hi = all[i].hi, all.erase(all.begin() + i);
          else others += all[i].port == m.port && all[i].channel == m.channel && all[i].cc == m.cc;
        }
        if (all.size() >= midi::Hub::MaxLinks) { say("%d MAPPINGS ARE THE MOST", (int)midi::Hub::MaxLinks); continue; }
        all.push_back(q);
        h->setLinks(all);
        grips.erase(std::make_pair(q.program, q.target));
        mapAt = (int)all.size() - 1, mapTarget = -1;
        say(others ? "CC %d DONE (IT MOVES %d MORE)" : "CC %d DONE", m.cc, others);
        continue;
      }
      for (const Link &q : all)
        if (q.cc == m.cc && q.channel == m.channel && q.port == m.port) mapMove(g, q, m.value);
    }
  }

  bool SeqScreen::mapChange(int f, int d)
  {
    if (f < FMapRow || f >= FMapEnd) return false;
    midi::Hub *h = midi::Hub::current();
    std::vector<Link> all = h->links();
    if (all.empty()) return true;
    mapAt = std::min(std::max(mapAt, 0), (int)all.size() - 1);
    if (f == FMapRow) { mapAt = std::min(std::max(mapAt + d, 0), (int)all.size() - 1); return true; }
    float &v = f == FMapLo ? all[mapAt].lo : all[mapAt].hi;
    v = std::min(std::max(roundf((v + d * (shift ? 0.001f : 0.01f)) * 1000) / 1000, 0.0f), 1.0f);
    h->setLinks(all);
    return true;
  }
  bool SeqScreen::mapAction(Groove *g, int k)
  {
    if (k < MpOpen || k >= MpEnd) return false;
    midi::Hub *h = midi::Hub::current();
    if (!h) return true;
    std::vector<Link> all = h->links();
    if (k == MpOpen) { setPage(Maps); focus = FMapRow; return true; }
    if (k == MpLearn) { h->learning = !h->learning, mapTarget = -1, messageAt = 0; return true; }
    if (k == MpJump) { h->jumps = !h->jumps, h->dirty = true; return true; }
    if (k >= MpAuto && k < MpAuto + Autos)
    {
      const int t = AutoTarget + k - MpAuto;
      if (h->learning) { mapTarget = t, mapProgram = -1, messageAt = 0; return true; }
      for (size_t i = 0; i < all.size(); i++) if (all[i].target == t) { mapAt = (int)i, focus = FMapRow; return true; }
      say("TURN LEARN ON FIRST");
      return true;
    }
    if (all.empty()) { say("NO MAPPINGS YET"); return true; }
    mapAt = std::min(std::max(mapAt, 0), (int)all.size() - 1);
    if (k >= MpLine) { mapAt = std::min(mapFirst + k - MpLine, (int)all.size() - 1), focus = FMapRow; return true; }
    if (k == MpDrop) { all.erase(all.begin() + mapAt); h->setLinks(all); say("REMOVED"); }
    if (k == MpFlip) { std::swap(all[mapAt].lo, all[mapAt].hi); h->setLinks(all); }
    if (k == MpClear) ask(10, "REMOVE ALL THE MAPPINGS?", std::to_string(all.size()) + " mappings of this project");
    (void)g;
    return true;
  }

  void SeqScreen::drawMap(Groove *g)
  {
    midi::Hub *h = midi::Hub::current();
    if (!h) return;
    char a[160];
    const std::vector<Link> all = h->links();
    const std::vector<std::string> here = h->ports();
    const bool on = h->learning;
    fill(16, 62, 300, 64, on ? Amber : Panel2);
    if (!on) frame(16, 62, 300, 64, Amber);
    label(166, 70, 24, on ? Ink : Text, on ? "LEARN IS ON" : "LEARN", 1);
    label(166, 102, 13, on ? Ink : Dim, on ? "TOUCH TO TURN IT OFF" : "TOUCH TO MAP YOUR KNOBS", 1);
    hot(16, 62, 300, 64, Action, MpLearn);
    fill(324, 62, 300, 64, Panel);
    label(336, 68, 13, Dim, "LAST KNOB MOVED");
    if (mapLast.cc < 0) label(336, 90, 20, Line, "NONE YET");
    else
    {
      snprintf(a, sizeof a, "CC %d   CH %d   = %d", mapLast.cc, mapLast.channel + 1, mapLast.value);
      label(336, 84, 20, Text, a);
      label(336, 108, 12, Dim, mapLast.port.c_str(), 0, 280);
    }
    button(632, 62, 300, 64, h->jumps ? "KNOBS: JUMP" : "KNOBS: CATCH", MpJump, Panel2);
    label(944, 70, 14, Dim, h->jumps ? "The value goes at once where" : "A knob takes hold only when", 0, 320);
    label(944, 92, 14, Dim, h->jumps ? "the knob is." : "it passes the value of now: no jumps.", 0, 320);

    label(16, 138, 14, Dim, on ? "ER-301: TOUCH ONE OF THESE AND MOVE A KNOB" : "FOR THE ER-301: THE SOURCES auto1 - auto16");
    for (int i = 0; i < Autos; i++)
    {
      const int x = 16 + i % 8 * 156, y = 160 + i / 8 * 50, t = AutoTarget + i;
      const Link *q = 0;
      for (const Link &k : all) if (k.target == t) q = &k;
      const bool wait = on && mapTarget == t;
      fill(x, y, 150, 44, wait ? Amber : q ? Panel2 : Panel);
      snprintf(a, sizeof a, "auto%d", i + 1);
      label(x + 10, y + 13, 17, wait ? Ink : q ? Text : Dim, a);
      if (q) snprintf(a, sizeof a, "CC %d", q->cc);
      label(x + 140, y + 14, 15, wait ? Ink : q ? Amber : Line, wait ? "MOVE" : q ? a : "-", 2);
      if (q) { float v; mapPlace(-1, t, v); fill(x, y + 41, (int)(150 * v), 3, Teal); }
      hot(x, y, 156, 50, Action, MpAuto + i);
    }

    const int N = 9, H = 42, n = (int)all.size(), Y = 290;
    mapAt = std::min(std::max(mapAt, 0), std::max(n - 1, 0));
    mapFirst = std::min(std::max(mapFirst, mapAt - N + 1), std::min(mapAt, std::max(n - N, 0)));
    static const struct { int x; const char *t; } head[] = {{28, "KNOB"}, {330, "MOVES"}, {840, "FROM"}, {985, "TO"}, {1130, "NOW"}};
    for (auto &q : head) label(q.x, 268, 13, Dim, q.t);
    if (n > N) { snprintf(a, sizeof a, "%d OF %d", mapAt + 1, n); label(1264, 268, 13, Dim, a, 2); }
    fill(16, Y, 1248, N * H, Well);
    if (!n)
    {
      label(640, Y + 90, 22, Dim, "NO KNOBS MAPPED YET", 1);
      label(640, Y + 134, 17, Dim, "Turn LEARN on, go to any page (MIXER, PROGRAM, EFFECTS...) and touch a value: it is only chosen, it does not change.", 1);
      label(640, Y + 160, 17, Dim, "Then move a knob of your controller. Touch the orange LEARN at the top when you are done.", 1);
    }
    for (int i = 0; i < N && mapFirst + i < n; i++)
    {
      const Link &q = all[mapFirst + i];
      const int y = Y + i * H;
      const bool sel = mapFirst + i == mapAt, there = std::find(here.begin(), here.end(), q.port) != here.end();
      fill(18, y + 1, 1244, H - 2, sel ? Panel2 : Panel);
      if (sel) fill(18, y + 1, 4, H - 2, Amber);
      snprintf(a, sizeof a, "CC %d  CH %d", q.cc, q.channel + 1);
      label(28, y + 11, 18, there ? Text : Dim, a);
      label(170, y + 13, 14, there ? Dim : Red, q.port.c_str(), 0, 150);
      float v;
      const bool ok = mapPlace(q.program, q.target, v);
      label(330, y + 11, 18, ok ? Text : Dim, mapName(q).c_str(), 0, 500);
      for (int k = 0; k < 2; k++)
      {
        const int x = k ? 975 : 830, f = k ? FMapHi : FMapLo;
        const bool lit = sel && focus == f;
        if (sel) fill(x, y + 4, 137, H - 8, lit ? Amber : Well);
        label(x + 10, y + 12, 16, lit ? Ink : Text, mapText(q, k ? q.hi : q.lo).c_str(), 0, 122);
      }
      hot(16, y, 1248, H, Action, MpLine + i);
      if (sel) hot(830, y, 140, H, Field, FMapLo), hot(975, y, 140, H, Field, FMapHi);
      label(1130, y + 11, 17, ok ? Text : Dim, ok ? mapText(q, v).c_str() : "NOT THERE", 0, 126);
    }
    label(16, 684, 15, Dim, "FROM and TO: what the knob does at its two ends (Q1, Q2). In WRITE its movements are recorded as automation. The mappings are saved in the project.");
    const char *names[] = {"MIDI", "REMOVE", "REVERSE", "REMOVE ALL", "MIXER", "MAIN"};
    const bool lit[6] = {false};
    static const int codes[] = {MSetup, MpDrop, MpFlip, MpClear, 0, MMain};
    keys(names, lit, codes);
    hits[hits.size() - 2].kind = Tab, hits[hits.size() - 2].a = Mix;
    (void)g;
  }
