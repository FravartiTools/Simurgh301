// Pagina BEZIER: il sintetizzatore a quattro operatori. Sta al posto di PROGRAM quando la traccia suona un program BEZIER. Incluso da SeqScreen.cpp
  static const int bezOps[3][4] = {{bez::Ratio, bez::Fine, bez::Feedback, bez::Gain}, {bez::Bp, bez::X1, bez::X2, bez::W}, {bez::Velocity, bez::Left, bez::Right, -1}};
  static const int bezEnv[2][4] = {{bez::Attack, bez::Decay, bez::Sustain, bez::Release}, {bez::CurveA, bez::CurveD, bez::CurveR, bez::Velocity}};
  static const int bezOut[2][4] = {{bez::Volume, bez::Poly, bez::GlideTime, bez::GlideWhen}, {bez::Out, bez::BendRange, bez::Tune, bez::Cents}};
  static const char *const bezKinds[] = {"PHASE", "BP", "X1", "X2"};

  int SeqScreen::synthAt(int ch) const
  {
    for (int i = 0; synth && i < bez::Programs; i++) if ((int)synth->v[i][bez::Out] == ch + 1) return i;
    return -1;
  }
  void SeqScreen::openBezier(const std::string &dir)
  {
    if (synth || !(synth = od::MixerTask::bezier())) return;
    bezFile = dir + "bezier.txt", bezDir = dir + "Bezier";
    synth->load(bezFile);
    synth->dirty = false;
    projects.synth = synth, projects.bezFile = bezFile;
    bezList();
  }
  void SeqScreen::saveBezier() { if (synth && synth->dirty && !synth->save(bezFile)) printf("live: bezier: NOT SAVED\n"), fflush(stdout); }
  void SeqScreen::bezList()
  {
    bezMine.clear();
    if (DIR *d = opendir(bezDir.c_str()))
    {
      while (dirent *e = readdir(d)) { const std::string n = e->d_name; if (n[0] != '.' && n.size() > 4 && n.substr(n.size() - 4) == ".bez") bezMine.push_back(n.substr(0, n.size() - 4)); }
      closedir(d);
    }
    std::sort(bezMine.begin(), bezMine.end(), [](const std::string &a, const std::string &b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  }
  bool SeqScreen::bezSave(const std::string &n)
  {
    mkdir(bezDir.c_str(), 0755);
    const std::string to = bezDir + "/" + n + ".bez", tmp = to + ".tmp";
    FILE *f = fopen(tmp.c_str(), "w");
    bool ok = f && fprintf(f, "BEZIER SOUND 1\n%s\n", synth->get(bezNow()).write().c_str()) > 0;
    if (f) ok = !fclose(f) && ok;
    ok = ok && !rename(tmp.c_str(), to.c_str());
    if (ok) synth->label[bezNow()] = n, synth->dirty = true, say("SAVED  %s", n.c_str());
    else say("NOT SAVED: IS THE DISK FULL?");
    bezList();
    if (ok) bezPage = bezAt() / 32;                  // si vede subito dov'e' finito
    return ok;
  }
  // Il suono di adesso nell'elenco; se ha un nome che non c'e', il primo
  int SeqScreen::bezAt() const
  {
    const std::string &n = synth->label[bezNow()];
    for (int i = 0; i < (int)bezMine.size(); i++) if (bezMine[i] == n) return bez::nPresets + i;
    for (int i = 1; i < bez::nPresets; i++) if (n == bez::presets[i].name) return i;
    return 0;
  }
  void SeqScreen::bezLoad(int i, bool follow)
  {
    if (follow) bezPage = i / 32;
    bez::Sound q;
    if (i < bez::nPresets) q.read(bez::presets[i].text), q.name = i ? bez::presets[i].name : "";
    else if ((i -= bez::nPresets) < (int)bezMine.size())
    {
      FILE *f = fopen((bezDir + "/" + bezMine[i] + ".bez").c_str(), "r");
      static char line[8192];
      const bool ok = f && fgets(line, sizeof line, f) && !strncmp(line, "BEZIER SOUND", 12) && fgets(line, sizeof line, f) && q.read(line);
      if (f) fclose(f);
      if (!ok) { say("THIS SOUND CANNOT BE READ"); return; }
      q.name = bezMine[i];
    }
    else return;
    bezKeep(follow ? 10000 : -1);                    // scorrendo con la jog, UNDO riporta a prima di cominciare
    synth->put(bezNow(), q);
  }
  // Un passo per UNDO: le mosse vicine dello stesso comando sono una sola
  void SeqScreen::bezKeep(int what, int program)
  {
    if (program < 0) program = bezNow();
    if (what >= 0) what += program * 100000;         // lo stesso comando di un altro program e' un'altra cosa
    const uint32_t t = SDL_GetTicks();
    if (what < 0 || what != bezLast || t - bezWhen > 900 || bezUndo.empty())
    {
      if (bezUndo.size() > 60) bezUndo.erase(bezUndo.begin());
      bezUndo.push_back({program, synth->get(program)});
      bezRedo.clear();
    }
    bezLast = what, bezWhen = t;
  }
  bool SeqScreen::bezBack(bool undo)
  {
    auto &a = undo ? bezUndo : bezRedo, &b = undo ? bezRedo : bezUndo;
    if (!synth || a.empty()) return false;
    const auto q = a.back();
    a.pop_back();
    b.push_back({q.first, synth->get(q.first)});
    synth->put(q.first, q.second);
    bezPage = bezAt() / 32;
    if (q.first != bezNow()) say("CHANGED  %s", synth->nameOf(q.first).c_str());
    bezLast = -1;
    return true;
  }

  // Prima volta su questo program: un canale del mixer tutto suo
  void SeqScreen::bezService(Groove *g)
  {
    if (!synth || !isSynth(s.program)) return;
    if (!(int)synth->v[bezNow()][bez::Out] && kit)
      synth->set(bezNow(), bez::Out, (float)kit->openChannel());
    if (page() == Prog && !(focus >= FBez && focus < FBez + bez::Params)) focus = FBez + (bezTab == 1 ? bez::cell(bezKind, bezOp, 0) : bezTab == 2 ? bez::op(bezOp, bez::Attack) : bezTab >= 3 ? (int)bez::Volume : bez::op(bezOp, bez::Ratio));
    (void)g;
  }
  const int *SeqScreen::bezRow() const
  {
    static int r[4];
    const int p = focus - FBez;
    for (int &x : r) x = -1;
    if (bezTab == 1) { for (int i = 0; i < 4; i++) r[i] = bez::cell(bezKind, bezOp, i); return r; }
    if (bezTab >= 3)
    {
      int at = p >= bez::Volume ? (p == bez::Out || p >= bez::BendRange) + 2 : p % bez::Stride == bez::Right;
      for (int i = 0; i < 4; i++) r[i] = at >= 2 ? bezOut[at - 2][i] : bez::op(i, at ? bez::Right : bez::Left);
      return r;
    }
    const int k = bez::isOp(p) ? p % bez::Stride : 0, rows = bezTab == 2 ? 2 : 3;
    int at = 0;
    for (int y = 0; y < rows; y++) for (int i = 0; i < 4; i++) if ((bezTab == 2 ? bezEnv[y][i] : bezOps[y][i]) == k) at = y;
    for (int i = 0; i < 4; i++) { const int q = bezTab == 2 ? bezEnv[at][i] : bezOps[at][i]; r[i] = q < 0 ? -1 : bez::op(bezOp, q); }
    return r;
  }
  // Il valore nuovo di un parametro: nell'automazione se si sta scrivendo, altrimenti nel program
  void SeqScreen::bezSet(Groove *g, int p, float x)
  {
    const int t = SynthParam + p, i = bezNow();
    if (!bez::exists(p)) return;
    if (bez::automatable(p))
    {
      float now;
      const int moving = g->held(t, now);
      if (s.erase || (s.automation == Groove::AutoWrite && s.playing))
      {
        if (!moving) now = bez::unit(p, synth->v[i][p]);
        g->control(t, bez::unit(p, x), now);
        return;
      }
      if (moving && SDL_GetTicks() - messageAt > 3000) say("AUTOMATED: CHANGE IT WITH WRITE");
    }
    bezKeep(p);
    synth->set(i, p, x);
  }
  float SeqScreen::bezGet(Groove *g, int p) const
  {
    float now;
    return bez::automatable(p) && g->held(SynthParam + p, now) ? bez::real(p, now) : (float)synth->v[bezNow()][p];
  }
  bool SeqScreen::bezChange(Groove *g, int f, int d)
  {
    if (f < FBez || f >= FBez + bez::Params || !d) return false;
    if (!synth || !isSynth(s.program)) return true;
    const int p = f - FBez, k = bez::isOp(p) ? p % bez::Stride : -1;
    float x = bezGet(g, p);
    if (k == bez::Ratio)
    {
      const float step = shift ? 0.01f : 0.5f;
      x = shift ? x + d * step : (d > 0 ? floorf(x / step + 1e-3f) : ceilf(x / step - 1e-3f)) * step + d * step;       // a scatti si torna sempre sui mezzi
    }
    else if (k == bez::W) x *= powf(shift ? 1.002f : 1.03f, (float)d);
    else if (k == bez::Gain || p == bez::Volume) x += d * (shift ? 0.1f : 0.5f);
    else if (bez::stepped(p) || k == bez::Fine || p == bez::Cents) x += d;
    else x += d * bez::info(p).step * (shift ? 0.1f : 1);
    bezSet(g, p, x);
    return true;
  }
  bool SeqScreen::bezKeys(Groove *g, int j, int e, int pm, int copy, const int *q)
  {
    if (!synth || !isSynth(s.program) || page() != Prog) return false;
    if (bezTab == 4)                                 // PRESETS: la jog passa da un suono all'altro, + e - cambiano pagina; i Q-Link qui non muovono niente
    {
      const int all = bez::nPresets + (int)bezMine.size();
      if (j) bezLoad(std::min(std::max(bezAt() + j, 0), all - 1), true);
      if (pm) bezPage = std::min(std::max(bezPage + (pm > 0 ? 1 : -1), 0), (all - 1) / 32);
      return true;
    }
    if (j) bezChange(g, focus, j);
    if (e)
    {
      // Il pulsante della jog passa al comando accanto
      const int *r = bezRow();
      for (int i = 0; i < 4; i++) if (r[i] == focus - FBez) { focus = FBez + (i < 3 && r[i + 1] >= 0 ? r[i + 1] : r[0]); break; }
    }
    if (pm)
    {
      if (bezTab < 3) bezPick((bezOp + (pm > 0 ? 1 : 3)) & 3);
      else return false;
    }
    if (copy) bezAction(g, copy > 1 ? BzPaste : BzCopy);
    for (int i = 0; i < 4; i++)
    {
      const int p = q[i] ? bezRow()[i] : -1;
      if (p < 0) continue;
      const int k = bez::isOp(p) ? p % bez::Stride : -1;
      if (bezTab != 4 && focus != FBez + p) focus = FBez + p;
      if (bez::stepped(p) || k == bez::Ratio || k == bez::Fine || p == bez::Cents)
      {
        acc[i] += q[i] * (k == bez::Fine || p == bez::Cents ? 0.4f : 0.12f);
        if (int n = (int)acc[i]) acc[i] -= n, bezChange(g, FBez + p, n);
      }
      else bezSet(g, p, bez::real(p, std::min(std::max(bez::unit(p, bezGet(g, p)) + q[i] / (shift ? 2000.0f : 200.0f), 0.0f), 1.0f)));
    }
    return true;
  }
  void SeqScreen::bezPick(int k)
  {
    bezOp = k;
    const int p = focus - FBez;
    focus = FBez + (bezTab == 1 ? bez::cell(bezKind, k, bez::isCell(p) ? p & 3 : 0) : bez::op(k, bez::isOp(p) ? p % bez::Stride : bezTab == 2 ? (int)bez::Attack : (int)bez::Ratio));
  }
  bool SeqScreen::bezAction(Groove *g, int k)
  {
    if (k < BzTab || k >= BzEnd) return false;
    if (k == BzUse) { setType(g, SynthType); return true; }
    if (!synth || !isSynth(s.program)) return true;
    const int i = bezNow();
    if (k < BzOp)
    {
      bezTab = k - BzTab;
      if (bezTab == 4) bezList(), bezPage = bezAt() / 32;
      focus = FBez + (bezTab == 1 ? bez::cell(bezKind, bezOp, 0) : bezTab == 2 ? bez::op(bezOp, bez::Attack) : bezTab >= 3 ? (int)bez::Volume : bez::op(bezOp, bez::Ratio));
    }
    else if (k < BzKind) bezPick(k - BzOp);
    else if (k < BzTile) bezKind = k - BzKind, bezPick(bezOp);
    else if (k < BzCopy) bezLoad(bezPage * 32 + k - BzTile);
    else switch (k)
    {
    case BzCopy: for (int p = 0; p < bez::OpParams; p++) bezClip[p] = synth->v[i][bez::op(bezOp, p)]; bezHas = true; say("OP %d COPIED", bezOp + 1); break;
    case BzPaste:
      if (!bezHas) { say("COPY AN OPERATOR FIRST"); break; }
      bezKeep(-1);
      for (int p = 0; p < bez::OpParams; p++) synth->set(i, bez::op(bezOp, p), bezClip[p]);
      say("PASTED ON OP %d", bezOp + 1);
      break;
    case BzClear:                                    // solo la matrice che si vede
      bezKeep(-1);
      for (int c = 0; c < 16; c++) synth->set(i, bez::FirstMatrix + bezKind * 16 + c, 0);
      say("%s MATRIX CLEARED", bezKinds[bezKind]);
      break;
    case BzSave: keyboard = true, keyboardFor = 12, text = synth->label[i]; break;
    case BzDrop:
    {
      const std::string n = synth->label[i];
      if (std::find(bezMine.begin(), bezMine.end(), n) == bezMine.end()) say("ONLY SOUNDS YOU SAVED CAN BE DELETED");
      else ask(6, "DELETE THIS SAVED SOUND?", n);
      break;
    }
    case BzLeft: bezPage = std::max(bezPage - 1, 0); break;
    case BzRight: bezPage = std::min(bezPage + 1, (bez::nPresets + (int)bezMine.size() - 1) / 32); break;
    case BzMixer: { const int o = (int)synth->v[i][bez::Out] - 1; if (o >= 0 && o < mix::Channels) mixSel = o, mixView = o / 8; setPage(Mix); break; }
    }
    (void)g;
    return true;
  }
  void SeqScreen::bezDrag(Groove *g, Finger &f, int x, bool down)
  {
    const int p = f.a;
    if (down) { bezPick(p - bez::FirstMatrix - bezKind * 16 >> 2 & 3), focus = FBez + p, f.v0 = bezGet(g, p); return; }
    if (abs(x - f.x0) > 8 || f.b) f.b = 1, bezSet(g, p, f.v0 + (x - f.x0) / (shift ? 2300.0f : 230.0f));
  }

  // Un comando con il suo valore; quelli della riga attiva portano il nome del Q-Link
  void SeqScreen::bezField(Groove *g, int x, int y, int p)
  {
    if (p < 0) return;
    const int *r = bezRow();
    std::string n = bezTab == 3 && bez::isOp(p) ? "OP " + std::to_string(p / bez::Stride + 1) + "  " + bez::info(p).name : bez::info(p).name;
    if (p == bez::Cents) n = "FINE TUNE";
    float now;
    const bool moving = bez::automatable(p) && g->held(SynthParam + p, now);
    for (int i = 0; i < 4; i++) if (r[i] == p) n += "   Q" + std::to_string(i + 1);
    const float v = bezGet(g, p);
    field(x, y, 306, FBez + p, n.c_str(), p == bez::Out ? outText((int)v).c_str() : bez::text(p, v).c_str(), 24);
    if (moving) fill(x + 288, y + 8, 10, 10, Red);
    if (p != bez::Out && p != bez::Poly && p != bez::GlideWhen)
    {
      const float u = bez::unit(p, v), mid = bez::info(p).lo < 0 && bez::info(p).lo == -bez::info(p).hi ? .5f : 0;
      const int a = x + (int)(306 * std::min(u, mid)), b = x + (int)(306 * std::max(u, mid));
      fill(a, y + 57, std::max(b - a, 2), 3, focus == FBez + p ? Amber : Teal);
    }
  }
  void SeqScreen::bezCurve(int x, int y, int w, int h, int k, uint32_t c, bool thick)
  {
    const auto &v = synth->v[bezNow()];
    const float A = v[bez::op(k, bez::Attack)], D = v[bez::op(k, bez::Decay)], S = v[bez::op(k, bez::Sustain)], R = v[bez::op(k, bez::Release)];
    const float ca = v[bez::op(k, bez::CurveA)], cd = v[bez::op(k, bez::CurveD)], cr = v[bez::op(k, bez::CurveR)];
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

  void SeqScreen::drawBezier(Groove *g)
  {
    if (!synth) return;
    char a[160];
    const int me = bezNow();
    const uint32_t kind = programColor(s.program);
    trackBox(60);
    // Gli operatori: quello scelto, e quanto suona ognuno adesso
    if (bezTab < 3)
      for (int k = 0; k < 4; k++)
      {
        const int x = 354 + k * 118;
        const bool on = bezOp == k;
        fill(x, 60, 112, 48, on ? Amber : Panel2);
        label(x + 56, 70, 22, on ? Ink : Text, ("OP " + std::to_string(k + 1)).c_str(), 1);
        fill(x, 104, (int)(112 * std::min((float)synth->shown[me][k], 1.0f)), 4, on ? Text : Teal);
        hot(x, 58, 118, 54, Action, BzOp + k);
      }
    if (bezTab < 3) button(834, 60, 104, 48, bezTab == 1 ? "CLEAR" : "COPY", bezTab == 1 ? BzClear : BzCopy, Panel2);
    if (bezTab == 0 || bezTab == 2) button(944, 60, 104, 48, "PASTE", BzPaste, bezHas ? Panel2 : Panel);
    fill(1056, 60, 208, 48, Panel);
    label(1066, 66, 13, Dim, "SOUND");
    label(1066, 82, 20, Text, synth->nameOf(me).c_str(), 0, 190);
    hot(1056, 58, 208, 54, Action, BzTab + 4);

    if (bezTab == 0)
    {
      for (int k = 0; k < 4; k++)
      {
        const int x = 16 + k * 314, y = 118, w = 306, h = 226;
        const bool on = bezOp == k;
        auto val = [&](int p) { return bezGet(g, bez::op(k, p)); };
        fill(x, y, w, h, on ? Panel2 : Panel);
        if (on) frame(x, y, w, h, Amber);
        label(x + 12, y + 8, 20, on ? Amber : Dim, ("OP " + std::to_string(k + 1)).c_str());
        const float l = val(bez::Left), r = val(bez::Right);
        label(x + w - 12, y + 8, 20, Text, ("x " + bez::text(bez::op(k, bez::Ratio), val(bez::Ratio))).c_str(), 2);
        fill(x + 10, y + 38, w - 20, 138, Well);
        fill(x + 10, y + 107, w - 20, 1, Line);
        const float bp = val(bez::Bp), x1 = val(bez::X1), x2 = val(bez::X2), ww = val(bez::W);
        int was = y + 107;
        for (int i = 0; i < w - 20; i += 2)
        {
          const int at = y + 107 - (int)(62 * bez::wave((i + 1) / (float)(w - 20), bp, x1, x2, ww));
          fill(x + 10 + i, std::min(at, was), 3, abs(at - was) + 3, on ? Amber : kind);
          was = at;
        }
        // Chi lo muove, e dove esce
        std::string from;
        for (int j = 0; j < 4; j++)
        {
          bool any = false;
          for (int m = 0; m < 4; m++) any |= synth->v[me][bez::cell(m, k, j)] > 0;
          if (any) from += (from.empty() ? "" : " ") + std::to_string(j + 1);
        }
        label(x + 12, y + 186, 15, from.empty() ? Dim : Text, from.empty() ? "NOT MODULATED" : ("MOVED BY OP " + from).c_str());
        label(x + w - 12, y + 186, 15, l + r > 0 ? Text : Dim, l + r > 0 ? "HEARD" : "NOT HEARD", 2);
        snprintf(a, sizeof a, "GAIN %s", bez::text(bez::op(k, bez::Gain), val(bez::Gain)).c_str());
        label(x + 12, y + 206, 13, Dim, a);
        hot(x, y, 314, h, Action, BzOp + k);
      }
      for (int y = 0; y < 3; y++) for (int i = 0; i < 4; i++) if (bezOps[y][i] >= 0) bezField(g, 16 + i * 314, 354 + y * 68, bez::op(bezOp, bezOps[y][i]));
      label(16, 572, 16, Dim, "BP is where the first hump ends and the second begins. X1 and X2 lean their tips. W pulls the curve: 1.6 is almost a sine, high is straight lines.");
      label(16, 598, 16, Dim, "RATIO moves by halves; with SHIFT by hundredths. Near zero it is slower than a note, so an operator can work as an LFO.");
      label(16, 624, 16, Dim, "An operator is heard when OUT LEFT or OUT RIGHT is up. MATRIX decides who moves whom. GAIN sets how strong it is there, too.");
    }
    else if (bezTab == 1)
    {
      static const char *help[] = {"Phase modulation: the classic FM sound. 1.000 is one full cycle.", "Moves the point between the two humps: like pulse width, at audio speed.", "Leans the tip of the first hump back and forth.", "Leans the tip of the second hump back and forth."};
      for (int m = 0; m < 4; m++)
      {
        int used = 0;
        for (int c = 0; c < 16; c++) used += synth->v[me][bez::FirstMatrix + m * 16 + c] > 0;
        const int y = 150 + m * 74;
        const bool on = m == bezKind;
        fill(16, y, 190, 66, on ? Amber : Panel2);
        label(28, y + 10, 24, on ? Ink : Text, bezKinds[m]);
        snprintf(a, sizeof a, used == 1 ? "1 CONNECTION" : used ? "%d CONNECTIONS" : "EMPTY", used);
        label(28, y + 42, 13, on ? Ink : Dim, a);
        hot(16, y, 196, 74, Action, BzKind + m);
      }
      label(16, 460, 15, Dim, "Drag a cell sideways,");
      label(16, 480, 15, Dim, "or pick a row and use");
      label(16, 500, 15, Dim, "Q1 to Q4.");
      label(16, 530, 15, Dim, "SHIFT: ten times finer.");
      for (int j = 0; j < 4; j++) label(300 + j * 242 + 118, 122, 17, Dim, ("FROM OP " + std::to_string(j + 1)).c_str(), 1);
      for (int k = 0; k < 4; k++)
      {
        const int y = 150 + k * 128;
        const bool row = bezOp == k;
        fill(222, y, 70, 120, row ? Amber : Panel2);
        label(257, y + 32, 15, row ? Ink : Dim, "MOVES", 1);
        label(257, y + 54, 22, row ? Ink : Text, ("OP " + std::to_string(k + 1)).c_str(), 1);
        hot(222, y, 74, 124, Action, BzOp + k);
        for (int j = 0; j < 4; j++)
        {
          const int p = bez::cell(bezKind, k, j), x = 300 + j * 242;
          const float v = bezGet(g, p);
          const bool on = focus == FBez + p;
          float now;
          fill(x, y, 236, 120, row ? Panel2 : Panel);
          fill(x, y, (int)(236 * v), 120, mix(on ? Amber : kind, Panel, on ? 130 : 100));
          if (on) frame(x, y, 236, 120, Amber);
          label(x + 118, y + 38, 32, v > 0 ? Text : Dim, v > 0 ? bez::text(p, v).c_str() : "-", 1);
          if (row) snprintf(a, sizeof a, "Q%d", j + 1), label(x + 10, y + 8, 15, on ? Amber : Dim, a);
          if (g->held(SynthParam + p, now)) fill(x + 218, y + 8, 10, 10, Red);
          hot(x, y, 242, 124, BezCell, p);
        }
      }
      label(300, 672, 17, Text, help[bezKind]);
      snprintf(a, sizeof a, "What arrives is OP times its envelope and its GAIN. With GAIN above 0 dB even a small number goes far.");
      label(300, 696, 15, Dim, a);
    }
    else if (bezTab == 2)
    {
      fill(16, 118, 1248, 330, Well);
      for (int k = 0; k < 4; k++) if (k != bezOp) bezCurve(16, 118, 1248, 330, k, Line, false);
      bezCurve(16, 118, 1248, 330, bezOp, Amber, true);
      snprintf(a, sizeof a, "ENVELOPE OF OP %d", bezOp + 1);
      label(1250, 128, 16, Dim, a, 2);
      for (int y = 0; y < 2; y++) for (int i = 0; i < 4; i++) bezField(g, 16 + i * 314, 458 + y * 68, bez::op(bezOp, bezEnv[y][i]));
      label(16, 606, 16, Dim, "The same envelope as the sampler. On an operator that is heard it shapes the volume; on one that modulates, it shapes the colour.");
      label(16, 632, 16, Dim, "VEL > LEVEL: how much playing harder raises this operator. On a modulator, harder means brighter.");
      label(16, 658, 16, Dim, "A note ends when all the operators that are heard have finished their release.");
    }
    else if (bezTab == 3)
    {
      for (int i = 0; i < 4; i++) bezField(g, 16 + i * 314, 118, bez::op(i, bez::Left)), bezField(g, 16 + i * 314, 186, bez::op(i, bez::Right));
      for (int y = 0; y < 2; y++) for (int i = 0; i < 4; i++) bezField(g, 16 + i * 314, 270 + y * 68, bezOut[y][i]);
      label(16, 424, 14, Dim, "LEVEL");
      for (int c = 0; c < 2; c++)
      {
        bezMeter[c] = std::max(synth->level[me][c].exchange(0), bezMeter[c] * .85f);
        const float dB = 20 * log10f(std::max(bezMeter[c], 1e-5f));
        const int w = (int)(1248 * std::min(std::max((dB + 60) / 66, 0.0f), 1.0f));
        fill(16, 444 + c * 24, 1248, 18, Well);
        fill(16, 444 + c * 24, w, 18, dB > 0 ? Red : dB > -12 ? Amber : Teal);
      }
      label(16, 512, 16, Dim, "POLY: how many notes this sound can hold. All the BEZIER tracks together share 16 voices; when they run out, the quietest gives way.");
      label(16, 538, 16, Dim, "GLIDE WHEN: always, only between tied notes, or SLIDE with POLY on MONO: the pitch moves and the envelopes do not start again.");
      label(16, 564, 16, Dim, "BEND RANGE is for the pitch wheel, and the PITCH BEND lane in AUTO. SCALE and ARP work here as on the other tracks.");
    }
    else
    {
      const int all = bez::nPresets + (int)bezMine.size();
      bezPage = std::min(bezPage, (all - 1) / 32);
      for (int i = 0; i < 32 && bezPage * 32 + i < all; i++)
      {
        const int k = bezPage * 32 + i, x = 16 + i % 4 * 314, y = 118 + i / 4 * 62;
        const bool mine = k >= bez::nPresets;
        const std::string n = mine ? bezMine[k - bez::nPresets] : bez::presets[k].name;
        const bool on = synth->label[me] == n || (!k && synth->label[me].empty());
        fill(x, y, 306, 54, on ? Amber : Panel2);
        fill(x, y, 5, 54, mine ? Teal : kind);
        label(x + 18, y + 15, 21, on ? Ink : Text, n.c_str(), 0, 276);
        hot(x, y, 314, 62, Action, BzTile + i);
      }
      button(16, 630, 306, 54, "SAVE THIS SOUND", BzSave, Green);
      button(330, 630, 306, 54, "DELETE", BzDrop, Danger);
      if (all > 32)
      {
        snprintf(a, sizeof a, "PAGE %d OF %d", bezPage + 1, (all - 1) / 32 + 1);
        label(1264, 646, 19, Text, a, 2);
        button(644, 630, 146, 54, "<", BzLeft, bezPage ? Panel2 : Panel), button(804, 630, 146, 54, ">", BzRight, (bezPage + 1) * 32 < all ? Panel2 : Panel);
      }
      label(16, 700, 15, Dim, "Touch a sound to load it, or turn the jog to try them one after the other; UNDO goes back. + and - change page. Yours are in home/front/Bezier.");
    }
    static const char *names[] = {"OPERATORS", "MATRIX", "ENVELOPES", "OUTPUT", "PRESETS", "MIXER", "AUTO", "MAIN"};
    const bool lit[] = {bezTab == 0, bezTab == 1, bezTab == 2, bezTab == 3, bezTab == 4, false, false, false};
    static const int codes[] = {BzTab, BzTab + 1, BzTab + 2, BzTab + 3, BzTab + 4, BzMixer, AOpen, MMain};
    keys(names, lit, codes, 8);
  }
