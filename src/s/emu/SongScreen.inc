// Pagina SONG: i passi a sinistra, a destra il passo scelto e le sequenze da aggiungere. Incluso da SeqScreen.cpp
  static std::string clockText(double sec) { char a[24]; snprintf(a, sizeof a, "%d:%02d", (int)sec / 60, (int)sec % 60); return a; }

  void SeqScreen::songStore(Groove *g, const seq::Song &n)
  {
    // Una raffica della stessa modifica (la jog che gira) si annulla in un colpo
    const uint32_t now = SDL_GetTicks();
    const int key = focus * 1000 + songPick;
    if (songUndo.empty() || key != songKey || now - songAt > 1200 || n.steps.size() != g->song(s.song).steps.size())
      songUndo.push_back({s.song, g->song(s.song)});
    if (songUndo.size() > 40) songUndo.erase(songUndo.begin());
    songKey = key, songAt = now;
    songRedo.clear();
    g->setSong(s.song, n);
  }
  bool SeqScreen::songBack(Groove *g, bool undo)
  {
    std::vector<std::pair<int, seq::Song>> &from = undo ? songUndo : songRedo, &to = undo ? songRedo : songUndo;
    if (from.empty()) return false;
    const std::pair<int, seq::Song> q = from.back();
    if (q.first != s.song && !g->selectSong(q.first)) return true;
    from.pop_back();
    to.push_back({q.first, g->song(q.first)});
    g->setSong(q.first, q.second);
    songKey = -1;
    return true;
  }
  // Da fermi il passo scelto e' anche quello da cui parte PLAY
  void SeqScreen::songSelect(Groove *g, int k)
  {
    const int n = (int)g->song(s.song).steps.size();
    songPick = std::min(std::max(k, 0), std::max(0, n - 1));
    if (!s.playing) g->songCue(songPick);
  }
  void SeqScreen::songAdd(Groove *g, int sequence)
  {
    seq::Song q = g->song(s.song);
    if ((int)q.steps.size() >= MaxSongSteps) { say("THE SONG IS FULL"); return; }
    const int at = q.steps.empty() ? 0 : std::min(songPick + 1, (int)q.steps.size());
    q.steps.insert(q.steps.begin() + at, {sequence, 1, false, 0});
    if (q.loopTo >= at) q.loopTo++;
    songStore(g, q);
    songSelect(g, at);
  }

  bool SeqScreen::songChange(Groove *g, int f, int d)
  {
    if (f < FSongIndex || f >= FSongEnd) return false;
    const int one = d > 0 ? 1 : -1;
    if (f == FSongIndex)
    {
      if (!g->selectSong(std::min(std::max(s.song + d, 0), Songs - 1))) say("STOP THE SONG FIRST");
      songPick = songFirst = 0;
      return true;
    }
    if (f == FSongPick) { songSelect(g, songPick + d); return true; }
    seq::Song q = g->song(s.song);
    if (f == FSongEndAt) { q.loopTo = std::min(std::max(q.loopTo + d, -1), (int)q.steps.size() - 1); songStore(g, q); return true; }
    if (songPick >= (int)q.steps.size()) return true;
    SongStep &p = q.steps[songPick];
    if (f == FSongSeq) p.seq = std::min(std::max(p.seq + d, 0), Sequences - 1);
    else if (f == FSongReps) p.reps = std::min(std::max(p.reps + d, 1), (int)MaxReps);
    else if (f == FSongMutes)
    {
      // OWN parte dai muti che la sequenza ha adesso, cosi' come si sentono
      if (one > 0 && !p.own) p.own = true, p.mutes = g->mutesOf(p.seq);
      else if (one < 0) p.own = false;
    }
    songStore(g, q);
    if (f == FSongSeq) songSelect(g, songPick);
    return true;
  }
  bool SeqScreen::songAction(Groove *g, int k)
  {
    seq::Song q = g->song(s.song);
    const int n = (int)q.steps.size();
    const bool any = songPick < n;
    if (k >= SgMute && k < SgMute + MaxTracks)
    {
      if (!any) return true;
      SongStep &p = q.steps[songPick];
      if (!p.own) p.own = true, p.mutes = g->mutesOf(p.seq);
      p.mutes ^= 1ull << (k - SgMute);
      songStore(g, q);
      return true;
    }
    switch (k)
    {
    case SgOpen: setPage(Song); return true;
    case SgOn:
      if (s.playing || s.waiting || s.counting) say("STOP FIRST");
      else if (!n && !s.songOn) say("ADD SOME SEQUENCES FIRST");
      else g->setSongOn(!s.songOn), g->songCue(songPick);
      return true;
    case SgCopy:
      if (any) q.steps.insert(q.steps.begin() + songPick + 1, q.steps[songPick]), q.loopTo += q.loopTo > songPick, songStore(g, q), songSelect(g, songPick + 1);
      return true;
    case SgDrop:
      if (any)
      {
        q.steps.erase(q.steps.begin() + songPick);
        if (q.loopTo > songPick || q.loopTo >= (int)q.steps.size()) q.loopTo--;
        songStore(g, q), songSelect(g, songPick);
      }
      return true;
    case SgUp: case SgDown:
    {
      const int to = songPick + (k == SgUp ? -1 : 1);
      if (any && to >= 0 && to < n) std::swap(q.steps[songPick], q.steps[to]), songStore(g, q), songSelect(g, to);
      return true;
    }
    case SgName: keyboard = true, keyboardFor = 8, text = q.name; return true;
    case SgWrite: pickOpen(g, PickSong); return true;
    }
    return false;
  }

  void SeqScreen::drawSong(Groove *g)
  {
    char a[120];
    const seq::Song q = g->song(s.song);
    const int n = (int)q.steps.size();
    if (s.songPlays && s.playing && s.songStep != songSeen) songPick = s.songStep;   // suonando si segue il passo
    songSeen = s.songPlays ? s.songStep : -1;
    songPick = std::min(songPick, std::max(0, n - 1));
    for (int p = songPads.exchange(0); p; p = 0) songAdd(g, p - 1);

    snprintf(a, sizeof a, "%02d  %s", s.song + 1, q.name.empty() ? "-" : q.name.c_str());
    field(16, 62, 250, FSongIndex, "SONG", a, 22);
    button(274, 62, 104, 60, "NAME", SgName, Panel2);
    snprintf(a, sizeof a, "BACK TO STEP %d", q.loopTo + 1);
    field(386, 62, 216, FSongEndAt, "AT THE END", q.loopTo < 0 ? "STOP" : a, 20);
    int bars = 0;
    double sec = 0, here = 0;
    std::vector<int> len(n);
    for (int i = 0; i < n; i++)
    {
      double t;
      len[i] = g->lengthOf(q.steps[i].seq, &t);
      if (i < s.songStep) here += t * q.steps[i].reps;
      bars += len[i] * q.steps[i].reps, sec += t * q.steps[i].reps;
    }
    fill(610, 62, 232, 60, Panel);
    label(620, 68, 14, Dim, "LENGTH");
    snprintf(a, sizeof a, "%d BARS   %s", bars, clockText(sec).c_str());
    label(620, 89, 20, Text, a, 0, 216);
    button(850, 62, 414, 60, s.songOn ? "SONG MODE IS ON" : "TURN SONG MODE ON", SgOn, Panel2, s.songOn);

    // I passi
    const int Y = 156, H = 46, N = 12;
    label(24, 134, 13, Dim, "STEP");
    label(84, 134, 13, Dim, "SEQUENCE");
    label(420, 134, 13, Dim, "REPEATS");
    label(520, 134, 13, Dim, "BARS");
    label(596, 134, 13, Dim, "MUTES");
    songFirst = std::min(std::max(songFirst, songPick - N + 1), songPick);
    songFirst = std::min(std::max(songFirst, 0), std::max(0, n - N));
    for (int i = 0; i < N && songFirst + i < n; i++)
    {
      const int k = songFirst + i, y = Y + i * H;
      const SongStep &p = q.steps[k];
      const bool on = k == songPick, now = s.songOn && k == s.songStep;
      SeqView v;
      g->seqView(p.seq, v);
      fill(16, y, 682, H - 3, on ? Panel2 : i & 1 ? RowA : RowB);
      if (now)
      {
        if (s.songPlays) fill(16, y + H - 7, (int)(682 * std::min(1.0f, (s.songRep + s.tick / (float)std::max(1, g->barStart(s.bars))) / p.reps)), 4, Amber);
        fill(16, y, 6, H - 3, s.songPlays ? Amber : Text);
      }
      if (on) frame(16, y, 682, H - 3, focus == FSongPick ? Amber : Line);
      snprintf(a, sizeof a, "%d", k + 1);
      label(62, y + 11, 19, on ? Amber : Dim, a, 2);
      snprintf(a, sizeof a, "%02d  %s", p.seq + 1, v.name);
      label(84, y + 10, 21, v.used ? Text : Dim, a, 0, 320);
      if (now && s.songPlays) snprintf(a, sizeof a, "%d / %d", s.songRep + 1, p.reps); else snprintf(a, sizeof a, "x %d", p.reps);
      label(446, y + 10, 21, p.reps > 1 || now ? Text : Dim, a, 1);
      snprintf(a, sizeof a, "%d", len[k] * p.reps);
      label(538, y + 11, 18, Dim, a, 1);
      int off = 0;
      for (int t = 0; t < MaxTracks; t++) off += p.mutes >> t & 1;
      snprintf(a, sizeof a, "%d OFF", off);
      label(596, y + 11, 17, p.own ? Red : Dim, p.own ? a : "-");
      if (k == q.loopTo) label(690, y + 11, 15, Amber, "<<", 2);
      hot(16, y, 682, H, SongRow, k);
    }
    if (!n)
    {
      label(357, 330, 22, Dim, "THE SONG IS EMPTY", 1);
      label(357, 366, 16, Dim, "Hit the pads, or touch a sequence on the right, to add them one after the other.", 1, 660);
    }
    else if (n > N)
    {
      const int all = N * H - 3, h = std::max(20, all * N / n);
      fill(702, Y, 6, all, Well);
      fill(702, Y + (all - h) * songFirst / std::max(1, n - N), 6, h, Line);
    }

    // Il passo scelto
    const int X = 718;
    if (songPick < n)
    {
      const SongStep &p = q.steps[songPick];
      SeqView v;
      g->seqView(p.seq, v);
      snprintf(a, sizeof a, "%02d  %s", p.seq + 1, v.name);
      field(X, 134, 264, FSongSeq, "SEQUENCE", a, 21);
      snprintf(a, sizeof a, "%d", p.reps);
      field(X + 272, 134, 104, FSongReps, "REPEATS", a);
      field(X + 384, 134, 162, FSongMutes, "MUTES", p.own ? "OF THIS STEP" : "AS IN SEQ.", 19);
      // 64 tracce: accesa, muta, vuota
      const uint64_t m = p.own ? p.mutes : g->mutesOf(p.seq), used = g->tracksIn(p.seq);
      for (int t = 0; t < MaxTracks; t++)
      {
        const int x = X + t % 16 * 34, y = 202 + t / 16 * 34;
        const bool in = used >> t & 1, mute = m >> t & 1;
        fill(x, y, 31, 31, mute && in ? Red : in ? Teal : Panel);
        snprintf(a, sizeof a, "%d", t + 1);
        label(x + 15, y + 9, 12, mute && in ? OnRed : in ? Ink : mute ? Red : Line, a, 1);
        hot(x, y, 34, 34, Action, SgMute + t);
      }
      label(X, 340, 13, Dim, p.own ? "Touch a track to mute it in this step only. While it plays, the MUTE page changes this step too." : "Touch a track to give this step its own mutes.", 0, 546);
    }
    // Le sequenze da aggiungere, come i pad
    snprintf(a, sizeof a, "ADD AFTER STEP %d", songPick + 1);
    label(X, 366, 14, Amber, n ? a : "ADD THE FIRST STEP");
    label(X + 170, 366, 13, Dim, s.playing ? "Touch. The pads add only when stopped." : "Touch, or hit a pad.", 0, 370);
    for (int i = 0; i < 16; i++)
    {
      const int k = s.bank * 16 + i, x = X + i % 4 * 122, y = 390 + (3 - i / 4) * 82;
      SeqView v;
      g->seqView(k, v);
      fill(x, y, 118, 78, v.used ? Panel2 : Panel);
      snprintf(a, sizeof a, "%02d", k + 1);
      label(x + 8, y + 6, 18, v.used ? Amber : Line, a);
      label(x + 8, y + 32, 15, v.used ? Text : Line, v.name, 0, 104);
      snprintf(a, sizeof a, v.bars == 1 ? "%d BAR" : "%d BARS", v.bars);
      label(x + 8, y + 54, 12, v.used ? Dim : Line, a);
      hot(x, y, 122, 82, SongTile, k);
    }
    for (int i = 0; i < 4; i++)
    {
      const char t[2] = {(char)('A' + 3 - i), 0};
      fill(X + 490, 390 + i * 82, 56, 78, s.bank == 3 - i ? Amber : Panel2);
      label(X + 518, 390 + i * 82 + 26, 22, s.bank == 3 - i ? Ink : Text, t, 1);
      hot(X + 488, 390 + i * 82, 60, 82, Bank, 3 - i);
    }
    if (songMadeAt && SDL_GetTicks() - songMadeAt < 9000)
    {
      snprintf(a, sizeof a, songMixed ? "Written in sequence %02d. No free tracks left: some notes play with the program of the first step." : "Written in sequence %02d. Turn song mode off and choose it to play it.", songMade + 1);
      label(24, 716, 15, songMixed ? Amber : Text, a);
    }
    static const char *names[] = {"DUPLICATE", "DELETE", "MOVE UP", "MOVE DOWN", "TO SEQUENCE", "EXPORT WAV", "SEQ", "MAIN"};
    static const bool lit[8] = {false};
    static const int codes[] = {SgCopy, SgDrop, SgUp, SgDown, SgWrite, ExSong, SgSeqs, MMain};
    keys(names, lit, codes, 8);
  }
