// Pagina FOGG: il granulare. Sta al posto di PROGRAM quando la traccia suona un program FOGG. Incluso da SeqScreen.cpp
  static const int fogCloud[4][4] = {{fog::Position, fog::Scan, fog::Start, fog::End}, {fog::Size, fog::Density, fog::Sync, fog::Shape}, {fog::KeyMode, fog::Root, fog::Spread, fog::AtEnd}, {fog::Follow, fog::Tune, fog::Cents, fog::Glide}};
  static const int fogChance[2][4] = {{fog::Spray, fog::TimeRand, fog::SizeRand, fog::LevelRand}, {fog::PitchRand, fog::PitchTo, fog::Reverse, fog::Width}};
  static const int fogShape[4][4] = {{fog::Attack, fog::Decay, fog::Sustain, fog::Release}, {fog::CurveA, fog::CurveD, fog::CurveR, fog::Velocity}, {fog::Filter, fog::Cutoff, fog::Reso, fog::EnvAmount}, {fog::FAttack, fog::FDecay, fog::FSustain, fog::FRelease}};
  static const int fogMotion[4][4] = {{fog::LfoShape, fog::LfoRate, fog::LfoSync, fog::LfoLevel}, {fog::LfoPosition, fog::LfoPitch, fog::LfoCutoff, fog::LfoSize}, {fog::VelPosition, fog::VelCutoff, fog::VelSize, fog::BendRange}, {fog::Volume, fog::Poly, fog::Out, -1}};
  static const int FgX = 16, FgW = 1248, FgY = 118;

  int SeqScreen::cloudAt(int ch) const
  {
    for (int i = 0; cloud && i < fog::Programs; i++) if ((int)cloud->v[i][fog::Out] == ch + 1) return i;
    return -1;
  }
  void SeqScreen::openFogg(const std::string &dir)
  {
    if (cloud || !(cloud = od::MixerTask::fogg())) return;
    fogFile = dir + "fogg.txt", fogDir = dir + "Fogg";
    cloud->load(fogFile);
    cloud->dirty = false;
    projects.cloud = cloud;
    if (kit) kit->lend(cloud);
    fogList();
  }
  void SeqScreen::saveFogg() { if (cloud && cloud->dirty && !cloud->save(fogFile)) printf("live: fogg: NOT SAVED\n"), fflush(stdout); }
  void SeqScreen::fogList()
  {
    fogMine.clear();
    if (DIR *d = opendir(fogDir.c_str()))
    {
      while (dirent *e = readdir(d)) { const std::string n = e->d_name; if (n[0] != '.' && n.size() > 5 && n.substr(n.size() - 5) == ".fogg") fogMine.push_back(n.substr(0, n.size() - 5)); }
      closedir(d);
    }
    std::sort(fogMine.begin(), fogMine.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  }
  bool SeqScreen::fogSave(const std::string &n)
  {
    mkdir(fogDir.c_str(), 0755);
    const std::string to = fogDir + "/" + n + ".fogg", tmp = to + ".tmp";
    fog::Sound q = cloud->get(fogNow());
    for (int p = 0; p < fog::Params; p++) if (fog::ofSample(p)) q.v[p] = fog::info(p).def;
    FILE *f = fopen(tmp.c_str(), "w");
    bool ok = f && fprintf(f, "FOGG SOUND 1\n%s\n", q.write().c_str()) > 0;
    if (f) ok = !fclose(f) && ok;
    ok = ok && !rename(tmp.c_str(), to.c_str());
    if (ok) cloud->label[fogNow()] = n, cloud->dirty = true, say("SAVED  %s", n.c_str());
    else say("NOT SAVED: IS THE DISK FULL?");
    fogList();
    if (ok) fogPage = fogAt() / 32;
    return ok;
  }
  int SeqScreen::fogAt() const
  {
    const std::string &n = cloud->label[fogNow()];
    for (int i = 0; i < (int)fogMine.size(); i++) if (fogMine[i] == n) return fog::nPresets + i;
    for (int i = 1; i < fog::nPresets; i++) if (n == fog::presets[i].name) return i;
    return 0;
  }
  void SeqScreen::fogLoad(int i, bool follow)
  {
    if (follow) fogPage = i / 32;
    fog::Sound q;
    if (i < fog::nPresets) q.read(fog::presets[i].text), q.name = i ? fog::presets[i].name : "";
    else if ((i -= fog::nPresets) < (int)fogMine.size())
    {
      char line[4096] = "";
      FILE *f = fopen((fogDir + "/" + fogMine[i] + ".fogg").c_str(), "r");
      const bool ok = f && fgets(line, sizeof line, f) && !strncmp(line, "FOGG SOUND ", 11) && fgets(line, sizeof line, f) && q.read(line);
      if (f) fclose(f);
      if (!ok) { say("THIS SOUND CANNOT BE READ"); return; }
      q.name = fogMine[i];
    }
    else return;
    fogKeep(follow ? 10000 : -1);
    cloud->put(fogNow(), q);
  }

  void SeqScreen::fogKeep(int what, int program)
  {
    if (program < 0) program = fogNow();
    if (what >= 0) what += program * 100000;         // lo stesso comando di un altro program e' un'altra cosa
    const uint32_t t = SDL_GetTicks();
    if (what < 0 || what != fogLast || t - fogWhen > 900 || fogUndo.empty())
    {
      if (fogUndo.size() > 60) fogUndo.erase(fogUndo.begin());
      fogUndo.push_back({program, cloud->get(program), kit ? kit->grain(program) : 0});
      fogRedo.clear();
    }
    fogLast = what, fogWhen = t;
  }
  bool SeqScreen::fogBack(bool undo)
  {
    auto &a = undo ? fogUndo : fogRedo, &b = undo ? fogRedo : fogUndo;
    if (!cloud || a.empty()) return false;
    FogStep q = a.back();
    a.pop_back();
    b.push_back({q.program, cloud->get(q.program), kit ? kit->grain(q.program) : 0});
    q.sound.v[fog::Out] = cloud->v[q.program][fog::Out];
    cloud->put(q.program, q.sound, true);
    if (kit && (!q.sample || kit->sample(q.sample))) kit->setGrain(q.program, q.sample);
    fogNew = 0, fogPage = fogAt() / 32;
    if (q.program != fogNow()) say("CHANGED  %s", cloud->nameOf(q.program).c_str());
    fogLast = -1;
    return true;
  }
  // Un altro sample nello stesso suono. Nota e parte si leggono appena il file e' in memoria
  void SeqScreen::fogTake(int id)
  {
    if (!cloud || !kit || !isFogg(s.program) || !kit->sample(id)) return;
    fogKeep(-1);
    kit->setGrain(fogNow(), id);
    fogNew = id, fogNewOf = fogNow();
    say("IN FOGG  %s", kit->sample(id)->name.c_str());
    setPage(Prog);
  }
  void SeqScreen::fogService()
  {
    if (!cloud || !kit) return;
    if (fogNew)
    {
      const smp::Sample *q = kit->sample(fogNew);
      if (!q || q->missing || kit->grain(fogNewOf) != fogNew) fogNew = 0;
      else if (q->data)
      {
        int a, b;
        const int n = q->data->root >= 0 ? q->data->root : smp::noteIn(q->name);
        cloud->set(fogNewOf, fog::Root, n >= 0 ? (float)n : 60);
        if (kit->sampleRegion(fogNew, a, b)) cloud->set(fogNewOf, fog::Start, a / (float)q->data->frames), cloud->set(fogNewOf, fog::End, b / (float)q->data->frames);
        fogNew = 0;
      }
    }
    if (!isFogg(s.program)) return;
    if (!(int)cloud->v[fogNow()][fog::Out]) cloud->set(fogNow(), fog::Out, (float)kit->openChannel());
    if (page() == Prog && !(focus >= FFog && focus < FFog + fog::Params)) { int n; focus = FFog + fogRows(n)[0][0]; }
  }

  // Le righe della scheda aperta, e quella che i Q-Link muovono
  const int (*SeqScreen::fogRows(int &n) const)[4]
  {
    n = fogTab == 1 ? 2 : 4;
    return fogTab == 1 ? fogChance : fogTab == 2 ? fogShape : fogTab == 3 ? fogMotion : fogCloud;
  }
  const int *SeqScreen::fogRow() const
  {
    int n;
    const int (*r)[4] = fogRows(n);
    for (int y = 0; y < n; y++) for (int i = 0; i < 4; i++) if (r[y][i] == focus - FFog) return r[y];
    return r[0];
  }
  void SeqScreen::fogSet(Groove *g, int p, float x)
  {
    const int t = FoggParam + p, i = fogNow();
    if (p < 0 || p >= fog::Params) return;
    if (fog::automatable(p))
    {
      float now;
      const int moving = g->held(t, now);
      if (s.erase || (s.automation == Groove::AutoWrite && s.playing))
      {
        if (!moving) now = fog::unit(p, cloud->v[i][p]);
        g->control(t, fog::unit(p, x), now);
        return;
      }
      if (moving && SDL_GetTicks() - messageAt > 3000) say("AUTOMATED: CHANGE IT WITH WRITE");
    }
    fogKeep(p);
    if (p == fog::Start) x = std::min(x, cloud->v[i][fog::End] - 0.001f);
    if (p == fog::End) x = std::max(x, cloud->v[i][fog::Start] + 0.001f);
    cloud->set(i, p, x);
  }
  float SeqScreen::fogGet(Groove *g, int p) const
  {
    float now;
    return fog::automatable(p) && g->held(FoggParam + p, now) ? fog::real(p, now) : (float)cloud->v[fogNow()][p];
  }
  bool SeqScreen::fogChange(Groove *g, int f, int d)
  {
    if (f < FFog || f >= FFog + fog::Params || !d) return false;
    if (!cloud || !isFogg(s.program)) return true;
    const int p = f - FFog;
    float x = fogGet(g, p);
    if (fog::stepped(p) || p == fog::Cents) x += d;
    else if (p == fog::Size || p == fog::Density || p == fog::LfoRate) x *= powf(shift ? 1.005f : 1.06f, (float)d);
    else
    {
      const float step = fog::info(p).step * (shift ? 0.1f : 1), was = x;
      x += d * step;
      if (p == fog::Scan) { x = roundf(x / step) * step; if (fabsf(x) < 1e-4f || was * x < 0) x = 0; }                // fermo si prende sempre
      if ((p == fog::PitchRand || p == fog::LfoPitch) && !shift) x = roundf(was * 2 + d) / 2;
    }
    fogSet(g, p, x);
    return true;
  }
  bool SeqScreen::fogKeys(Groove *g, int j, int e, int pm, const int *q)
  {
    if (!cloud || !isFogg(s.program) || page() != Prog) return false;
    if (fogTab == 4)
    {
      const int all = fog::nPresets + (int)fogMine.size();
      if (j) fogLoad(std::min(std::max(fogAt() + j, 0), all - 1), true);
      if (pm) fogPage = std::min(std::max(fogPage + (pm > 0 ? 1 : -1), 0), (all - 1) / 32);
      return true;
    }
    if (j) fogChange(g, focus, j);
    if (e)
    {
      const int *r = fogRow();
      for (int i = 0; i < 4; i++) if (r[i] == focus - FFog) { focus = FFog + (i < 3 && r[i + 1] >= 0 ? r[i + 1] : r[0]); break; }
    }
    if (pm)                                          // un'altra riga per i Q-Link
    {
      int n, at = 0;
      const int (*r)[4] = fogRows(n);
      for (int y = 0; y < n; y++) if (r[y] == fogRow()) at = y;
      focus = FFog + r[(at + (pm > 0 ? 1 : n - 1)) % n][0];
    }
    for (int i = 0; i < 4; i++)
    {
      const int p = q[i] ? fogRow()[i] : -1;
      if (p < 0) continue;
      if (focus != FFog + p) focus = FFog + p;
      if (fog::stepped(p) || p == fog::Cents)
      {
        acc[i] += q[i] * (p == fog::Cents ? 0.4f : 0.12f);
        if (int n = (int)acc[i]) acc[i] -= n, fogChange(g, FFog + p, n);
      }
      else fogSet(g, p, fog::real(p, std::min(std::max(fog::unit(p, fogGet(g, p)) + q[i] / (shift ? 2000.0f : 200.0f), 0.0f), 1.0f)));
    }
    return true;
  }
  bool SeqScreen::fogAction(Groove *g, int k)
  {
    if (k < FgTab || k >= FgEnd) return false;
    if (k == FgUse) { setType(g, FoggType); return true; }
    if (!cloud || !isFogg(s.program)) return true;
    const int i = fogNow();
    if (k < FgTile)
    {
      fogTab = k - FgTab;
      if (fogTab == 4) fogList(), fogPage = fogAt() / 32;
      int n;
      focus = FFog + fogRows(n)[0][0];
    }
    else if (k < FgSample) fogLoad(fogPage * 32 + k - FgTile);
    else switch (k)
    {
    case FgSample:
      showSamples = kit && !kit->state().samples.empty() && kit->grain(i);
      if (showSamples) { const std::vector<int> v = kit->ids(); poolPick = (int)(std::find(v.begin(), v.end(), kit->grain(i)) - v.begin()); }
      setPage(Files);
      break;
    case FgPool: if (picked()) fogTake(picked()); break;
    case FgEdit: if (kit && kit->grain(i)) editSample(g, kit->grain(i)); else say("NO SAMPLE YET"); break;
    case FgSave: keyboard = true, keyboardFor = 13, text = cloud->label[i]; break;
    case FgDrop:
    {
      const std::string n = cloud->label[i];
      if (std::find(fogMine.begin(), fogMine.end(), n) == fogMine.end()) say("ONLY SOUNDS YOU SAVED CAN BE DELETED");
      else ask(8, "DELETE THIS SAVED SOUND?", n);
      break;
    }
    case FgLeft: fogPage = std::max(fogPage - 1, 0); break;
    case FgRight: fogPage = std::min(fogPage + 1, (fog::nPresets + (int)fogMine.size() - 1) / 32); break;
    case FgMixer: { const int o = (int)cloud->v[i][fog::Out] - 1; if (o >= 0 && o < mix::Channels) mixSel = o, mixView = o / 8; setPage(Mix); break; }
    }
    return true;
  }
  // Un dito sulla forma d'onda: le bandierine muovono START ed END, il resto POSITION
  void SeqScreen::fogDrag(Groove *g, Finger &f, int x, int y, bool down)
  {
    const float u = std::min(std::max((x - FgX) / (float)FgW, 0.0f), 1.0f), a = fogGet(g, fog::Start), b = fogGet(g, fog::End);
    if (down)
    {
      const int xa = FgX + (int)(a * FgW), xb = FgX + (int)(b * FgW);
      f.b = y < FgY + 34 && x > xa - 20 && x < xa + 60 ? 1 : y > FgY + f.a - 34 && x > xb - 60 && x < xb + 20 ? 2 : 3;
      focus = FFog + (f.b == 1 ? fog::Start : f.b == 2 ? fog::End : fog::Position);
      if (f.b < 3) return;
    }
    if (f.b == 1) fogSet(g, fog::Start, u);
    else if (f.b == 2) fogSet(g, fog::End, u);
    else if (f.b == 3) fogSet(g, fog::Position, std::min(std::max((u - a) / std::max(b - a, 0.001f), 0.0f), 1.0f));
  }

  void SeqScreen::fogField(Groove *g, int x, int y, int p)
  {
    if (p < 0) return;
    const int *r = fogRow();
    std::string n = fog::info(p).name;
    float now;
    const bool moving = fog::automatable(p) && g->held(FoggParam + p, now);
    for (int i = 0; i < 4; i++) if (r[i] == p) n += "   Q" + std::to_string(i + 1);
    const float v = fogGet(g, p);
    const auto &all = cloud->v[fogNow()];
    const bool idle = (p == fog::Density && all[fog::Sync] > 0) || (p == fog::LfoRate && all[fog::LfoSync] > 0) || (p == fog::Spread && !all[fog::KeyMode]) || (p == fog::PitchTo && !all[fog::PitchRand]) || (p >= fog::Cutoff && p <= fog::EnvAmount && !all[fog::Filter]);
    field(x, y, 306, FFog + p, n.c_str(), p == fog::Out ? outText((int)v).c_str() : fog::text(p, v).c_str(), 24);
    if (idle) label(x + 294, y + 34, 13, Dim, "NOT USED", 2);
    if (moving) fill(x + 288, y + 8, 10, 10, Red);
    if (!fog::stepped(p) || p == fog::Tune)
    {
      const float u = fog::unit(p, v), mid = fog::info(p).lo == -fog::info(p).hi ? .5f : 0;
      const int a = x + (int)(306 * std::min(u, mid)), b = x + (int)(306 * std::max(u, mid));
      fill(a, y + 57, std::max(b - a, 2), 3, focus == FFog + p ? Amber : Teal);
    }
  }
  void SeqScreen::fogEnv(int x, int y, int w, int h, int k, uint32_t c, bool thick)
  {
    const auto &v = cloud->v[fogNow()];
    const bool amp = k == fog::Attack;
    const float A = v[k], D = v[k + 1], S = v[k + 2], R = v[k + 3], ca = amp ? (float)v[fog::CurveA] : 1, cd = amp ? (float)v[fog::CurveD] : 0, cr = amp ? (float)v[fog::CurveR] : 0;
    const float wa = 4 + A * w * 0.28f, wd = 4 + D * w * 0.28f, wr = 4 + R * w * 0.28f, ws = w * 0.14f;
    int was = -1;
    for (int i = 0; i < w - 1; i += 2)
    {
      float t = i, e;
      if (t < wa) e = smp::shape(ca, true, t / wa);
      else if ((t -= wa) < wd) e = 1 - (1 - S) * smp::shape(cd, false, t / wd);
      else if ((t -= wd) < ws) e = S;
      else if ((t -= ws) < wr) e = S * (1 - smp::shape(cr, false, t / wr));
      else break;
      const int at = y + h - 8 - (int)(e * (h - 18));
      if (thick) fill(x + i, at, 2, y + h - 8 - at, mix(c, Well, 70));
      const int to = was < 0 ? at : was;
      fill(x + i, std::min(at, to), 2, abs(at - to) + (thick ? 3 : 2), c);
      was = at;
    }
  }
  // La forma d'onda, la zona, il punto di partenza e i grani mentre nascono
  void SeqScreen::fogView(Groove *g, int y, int h)
  {
    const int me = fogNow(), N = FgW / 2;
    const uint32_t t = SDL_GetTicks(), kind = programColor(s.program);
    fill(FgX, y, FgW, h, Well);
    const smp::Sample *q = kit ? kit->sample(kit->grain(me)) : 0;
    const smp::Data *d = q ? q->data.get() : 0;
    if (!d)
    {
      label(640, y + h / 2 - 34, 24, q && q->missing ? Red : Text, !q ? "FOGG NEEDS A SAMPLE" : q->missing ? "THE FILE IS MISSING" : "LOADING...", 1);
      if (!q || q->missing) button(490, y + h / 2 + 8, 300, 60, "CHOOSE A SAMPLE", FgSample, Green);
      return;
    }
    if (fogWaveOf != d || (int)fogWave.size() != N)
    {
      fogWaveOf = d, fogWave.resize(N);
      for (int i = 0; i < N; i++)
      {
        const int f0 = (int)((double)d->frames * i / N), f1 = std::max(f0 + 1, (int)((double)d->frames * (i + 1) / N));
        float lo, hi;
        d->range(f0, f1 + 1, lo, hi);
        fogWave[i] = {(short)(-std::min(hi, 1.0f) * 1000), (short)(-std::max(lo, -1.0f) * 1000)};
      }
    }
    const float a = fogGet(g, fog::Start), b = fogGet(g, fog::End), pos = a + (b - a) * fogGet(g, fog::Position);
    const int xa = FgX + (int)(a * FgW), xb = FgX + (int)(b * FgW), mid = y + h / 2;
    fill(xa, y, std::max(xb - xa, 1), h, Panel);
    if (cloud->v[me][fog::KeyMode] > 0)              // i tasti, uno per fetta
      for (int i = 1, n = (int)cloud->v[me][fog::Spread]; i < n; i++) fill(xa + (xb - xa) * i / n, y, 1, h, BarLine);
    for (int i = 0; i < N; i++)
    {
      const int x = FgX + i * 2, up = fogWave[i].first * (h / 2 - 6) / 1000, dn = fogWave[i].second * (h / 2 - 6) / 1000;
      fill(x, mid + up, 2, std::max(1, dn - up), x >= xa && x < xb ? mix(kind, Panel, 110) : Line);
    }
    // I grani: dove (in orizzontale), da che parte (in verticale), quanto forti; svaniscono in mezzo secondo
    const uint32_t made = cloud->dots[me];
    if (sparkOf != me || made - sparkSeen > fog::Dots) sparkSeen = made - std::min(made, sparkOf != me ? 0u : (uint32_t)fog::Dots), sparkOf = me;
    if (sparks.size() > 200) sparks.erase(sparks.begin(), sparks.begin() + sparks.size() / 2);
    for (; sparkSeen != made; sparkSeen++) sparks.push_back({cloud->dot[me][sparkSeen % fog::Dots], t});
    size_t keep = 0;
    for (const Spark &k : sparks)
    {
      const int age = (int)(t - k.at);
      if (age > 500) continue;
      sparks[keep++] = k;
      const int x = FgX + (int)((int64_t)(k.mark & 65535) * FgW / 65535), py = mid + ((int)(k.mark >> 16 & 255) - 127) * (h / 2 - 16) / 127, r = 3 + (int)(k.mark >> 24) * 6 / 255;
      const uint32_t c = mix(Panel, Text, age * 256 / 500);
      fill(x, mid - h / 2 + 4, 1, h - 8, mix(c, Panel, 70));
      fill(x - r, py - r, r * 2, r * 2, c);
    }
    sparks.resize(keep);
    const float head = cloud->head[me];
    if (head >= 0) fill(std::min(FgX + (int)(head * FgW), FgX + FgW - 2), y, 2, h, Text);
    const bool fa = focus == FFog + fog::Start, fb = focus == FFog + fog::End, fp = focus == FFog + fog::Position;
    const int px = std::min(FgX + (int)(pos * FgW), FgX + FgW - 3);
    fill(px, y, 3, h, Amber);
    fill(std::min(std::max(px - 34, FgX), FgX + FgW - 70), mid - 12, 70, 24, fp ? Amber : Panel2);
    label(std::min(std::max(px - 34, FgX), FgX + FgW - 70) + 35, mid - 8, 13, fp ? Ink : Amber, "POSITION", 1);
    fill(xa, y, 2, h, fa ? Amber : Dim), fill(std::max(xb - 2, xa), y, 2, h, fb ? Amber : Dim);
    fill(xa, y, 54, 26, fa ? Amber : Text), label(xa + 27, y + 6, 14, Ink, "START", 1);
    fill(xb - 44, y + h - 26, 44, 26, fb ? Amber : Text), label(xb - 22, y + h - 20, 14, Ink, "END", 1);
    hot(FgX, y, FgW, h, FogWave, h);
  }

  void SeqScreen::drawFogg(Groove *g)
  {
    if (!cloud) return;
    char a[200];
    const int me = fogNow();
    const uint32_t kind = programColor(s.program);
    trackBox(60);
    const smp::Sample *q = kit ? kit->sample(kit->grain(me)) : 0;
    fill(354, 60, 470, 48, Panel);
    label(364, 66, 13, Dim, "SAMPLE");
    label(364, 82, 20, q ? q->missing ? Red : Text : Dim, q ? q->name.c_str() : "NONE: TOUCH TO CHOOSE", 0, 330);
    if (q && q->data) label(814, 84, 15, Dim, (timeText(q->data->frames / (double)q->data->rate) + (q->data->channels > 1 ? "  ST" : "  MONO")).c_str(), 2);
    hot(354, 58, 470, 54, Action, FgSample);
    button(832, 60, 216, 48, "EDIT THE SAMPLE", FgEdit, q ? Panel2 : Panel);
    fill(1056, 60, 208, 48, Panel);
    label(1066, 66, 13, Dim, "SOUND");
    label(1066, 82, 20, Text, cloud->nameOf(me).c_str(), 0, 190);
    hot(1056, 58, 208, 54, Action, FgTab + 4);

    int n;
    const int (*r)[4] = fogRows(n);
    if (fogTab == 0)
    {
      fogView(g, FgY, 236);
      for (int y = 0; y < n; y++) for (int i = 0; i < 4; i++) fogField(g, 16 + i * 314, 364 + y * 68, r[y][i]);
      label(16, 646, 16, Dim, "Touch the wave to move POSITION; drag START and END by their flags. SCAN 0 freezes the sound, 100% is its own speed, below 0 goes backwards.");
      label(16, 672, 16, Dim, "KEYS PLAY PITCH: a normal keyboard. POSITION: every key starts from its own slice, at the original pitch. NOTES START TOGETHER: chords scan as one.");
    }
    else if (fogTab == 1)
    {
      fogView(g, FgY, 236);
      for (int y = 0; y < n; y++) for (int i = 0; i < 4; i++) fogField(g, 16 + i * 314, 364 + y * 68, r[y][i]);
      // Un grano da solo, e quanti se ne sovrappongono
      const auto &v = cloud->v[me];
      fill(16, 506, 620, 130, Well);
      for (int i = 0; i < 600; i += 2) { const int e = (int)(110 * fog::window(v[fog::Shape], (i + 1) / 600.0f)); fill(26 + i, 626 - e, 2, e, mix(kind, Well, 150)); }
      label(26, 512, 14, Dim, "ONE GRAIN");
      static const float beats[] = {0, 2, 1, 2 / 3.0f, 0.5f, 1 / 3.0f, 0.25f, 1 / 6.0f, 0.125f, 1 / 12.0f, 0.0625f, 1 / 24.0f, 0.03125f};
      const int sy = (int)v[fog::Sync];
      const float gap = sy ? 60 / std::max((float)s.bpm, 20.0f) * beats[sy] : 1 / v[fog::Density], over = v[fog::Size] / gap;
      snprintf(a, sizeof a, "%s LONG, ONE EVERY %.1f ms", fog::text(fog::Size, v[fog::Size]).c_str(), gap * 1000);
      label(652, 516, 20, Text, a);
      snprintf(a, sizeof a, over < 1 ? "GAPS BETWEEN THE GRAINS" : "%.1f GRAINS AT A TIME ON EVERY NOTE", over);
      label(652, 546, 20, over > 64 ? Red : Text, a);
      label(652, 580, 16, Dim, "All the FOGG tracks together share 8 notes and 128 grains.");
      label(652, 604, 16, Dim, "When there are not enough, the grains come a little less often.");
      label(16, 652, 16, Dim, "POSITION +- blurs where each grain comes from. PITCH GOES TO decides which notes PITCH +- can reach. WIDTH spreads the grains left and right.");
    }
    else if (fogTab == 2)
    {
      fill(16, 118, 620, 226, Well), fill(644, 118, 620, 226, Well);
      fogEnv(16, 118, 620, 226, fog::Attack, Amber, true);
      fogEnv(644, 118, 620, 226, fog::FAttack, cloud->v[me][fog::Filter] > 0 ? kind : Line, true);
      label(622, 126, 16, Dim, "LEVEL", 2), label(1250, 126, 16, Dim, "FILTER", 2);
      for (int y = 0; y < n; y++) for (int i = 0; i < 4; i++) fogField(g, 16 + i * 314, 354 + y * 68, r[y][i]);
      label(16, 640, 16, Dim, "These shape the whole note, like in the sampler. The shape of every single grain is SHAPE, in CLOUD.");
    }
    else if (fogTab == 3)
    {
      static const char *rows[] = {"LFO", "WHAT IT MOVES", "PLAYING HARDER", "OUTPUT"};
      for (int y = 0; y < n; y++)
      {
        label(16, 122 + y * 100, 15, Dim, rows[y]);
        for (int i = 0; i < 4; i++) fogField(g, 16 + i * 314, 144 + y * 100, r[y][i]);
      }
      label(958, 446, 13, Dim, "LEVEL");
      for (int c = 0; c < 2; c++)
      {
        fogMeter[c] = std::max(cloud->level[me][c].exchange(0), fogMeter[c] * .85f);
        const float dB = 20 * log10f(std::max(fogMeter[c], 1e-5f));
        fill(958, 466 + c * 20, 306, 14, Well);
        fill(958, 466 + c * 20, (int)(306 * std::min(std::max((dB + 60) / 66, 0.0f), 1.0f)), 14, dB > 0 ? Red : dB > -12 ? Amber : Teal);
      }
      label(16, 540, 16, Dim, "A slow LFO on POSITION with SCAN at 0 rocks back and forth over the same place. Every note has its own LFO.");
      label(16, 566, 16, Dim, "VEL > POSITION: harder notes start further on. BEND RANGE is for the pitch wheel, and the PITCH BEND lane in AUTO.");
      label(16, 592, 16, Dim, "Everything here with a bar under it can be automated: in WRITE, turn it while it plays.");
    }
    else
    {
      const int all = fog::nPresets + (int)fogMine.size();
      fogPage = std::min(fogPage, (all - 1) / 32);
      for (int i = 0; i < 32 && fogPage * 32 + i < all; i++)
      {
        const int k = fogPage * 32 + i, x = 16 + i % 4 * 314, y = 118 + i / 4 * 62;
        const bool mine = k >= fog::nPresets;
        const std::string t = mine ? fogMine[k - fog::nPresets] : fog::presets[k].name;
        const bool on = cloud->label[me] == t || (!k && cloud->label[me].empty());
        fill(x, y, 306, 54, on ? Amber : Panel2);
        fill(x, y, 5, 54, mine ? Amber : kind);
        label(x + 18, y + 15, 21, on ? Ink : Text, t.c_str(), 0, 276);
        hot(x, y, 314, 62, Action, FgTile + i);
      }
      button(16, 630, 306, 54, "SAVE THIS SOUND", FgSave, Green);
      button(330, 630, 306, 54, "DELETE", FgDrop, Danger);
      if (all > 32)
      {
        snprintf(a, sizeof a, "PAGE %d OF %d", fogPage + 1, (all - 1) / 32 + 1);
        label(1264, 646, 19, Text, a, 2);
        button(644, 630, 146, 54, "<", FgLeft, fogPage ? Panel2 : Panel), button(804, 630, 146, 54, ">", FgRight, (fogPage + 1) * 32 < all ? Panel2 : Panel);
      }
      label(16, 700, 15, Dim, "A sound works on any sample: loading one keeps your sample, POSITION, START, END and ROOT. Turn the jog to try them; UNDO goes back. Yours: home/front/Fogg.");
    }
    static const char *names[] = {"CLOUD", "CHANCE", "ENVELOPES", "MOTION", "PRESETS", "MIXER", "AUTO", "MAIN"};
    const bool lit[] = {fogTab == 0, fogTab == 1, fogTab == 2, fogTab == 3, fogTab == 4, false, false, false};
    static const int codes[] = {FgTab, FgTab + 1, FgTab + 2, FgTab + 3, FgTab + 4, FgMixer, AOpen, MMain};
    keys(names, lit, codes, 8);
  }
