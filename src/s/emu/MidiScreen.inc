// Pagina MIDI (porte, orologio) e pagina PROGRAM delle tracce MIDI. Incluso da SeqScreen.cpp
  static std::string portLabel(const std::string &p, bool there) { return p + (there ? "" : "  (NOT CONNECTED)"); }
  static std::string midiName(int slot)
  {
    midi::Hub *h = midi::Hub::current();
    if (!h) return "MIDI";
    const midi::Slot q = h->slot(slot);
    // Finche' non ha un nome suo, si legge dove va
    if (q.name.compare(0, 4, "Midi")) return q.name;
    std::string p = q.port;
    for (const char *tail : {" MIDI 1", " _ KEYBOARD", " MIDI"})
      if (p.size() > strlen(tail) + 2 && !p.compare(p.size() - strlen(tail), strlen(tail), tail)) p.resize(p.size() - strlen(tail));
    if (p.size() > 11) p.resize(11);
    return p + "  " + std::to_string(q.channel + 1);
  }

  bool SeqScreen::midiChange(Groove *g, int f, int d)
  {
    midi::Hub *h = midi::Hub::current();
    if (!h || f < FMidi || f >= FMidiEnd)
      return false;
    const int one = d > 0 ? 1 : -1;
    std::vector<std::string> known = h->known();
    if (f >= FMidiChan)
    {
      if (f - FMidiChan >= (int)known.size()) return true;
      midi::PortSetup p = h->port(known[f - FMidiChan]);
      p.channel = std::min(std::max(p.channel + d, -1), 15);
      h->setPort(known[f - FMidiChan], p);
      return true;
    }
    if (f == FMidiSync)
    {
      std::vector<std::string> v = {"", "LINK", "*"};
      v.insert(v.end(), known.begin(), known.end());
      const int at = (int)(std::find(v.begin(), v.end(), h->syncFrom()) - v.begin());
      h->setSyncFrom(v[std::min(std::max((at < (int)v.size() ? at : 0) + one, 0), (int)v.size() - 1)]);
      return true;
    }
    if (f == FLinkQuantum) { h->quantum = std::min(std::max(h->quantum + d, 1), 32); h->dirtySetup = true; return true; }
    if (f == FLinkShare) { h->share = one > 0; h->dirtySetup = true; return true; }
    if (f == FMidiOutDelay) { h->outDelay = std::min(std::max(h->outDelay + d, -5), 50); h->dirtySetup = true; return true; }
    if (f == FMidiInOffset) { h->inOffset = std::min(std::max(h->inOffset + d, -50), 50); h->dirtySetup = true; return true; }
    if (f == FMidiPc) { h->pcOnPlay = one > 0; h->dirtySetup = true; return true; }
    if (!isMidi(s.program))
      return true;
    const int n = s.program - FirstMidi;
    midi::Slot q = h->slot(n);
    auto to = [&](int v, int lo, int hi) { return std::min(std::max(v + d, lo), hi); };
    switch (f)
    {
    case FMidiPort:
    {
      const int at = (int)(std::find(known.begin(), known.end(), q.port) - known.begin());
      q.port = known[std::min(std::max((at < (int)known.size() ? at : 0) + one, 0), (int)known.size() - 1)];
      break;
    }
    case FMidiChannel: q.channel = to(q.channel, 0, 15); break;
    case FMidiTranspose: q.transpose = to(q.transpose, -48, 48); break;
    case FMidiMsb: q.msb = to(q.msb, -1, 127); break;
    case FMidiLsb: q.lsb = to(q.lsb, -1, 127); break;
    case FMidiProgram: q.program = to(q.program, -1, 127); break;
    case FMidiNote:
      if (!isMidiDrum(s.program)) return true;
      q.note[s.padSelected & 63] = (uint8_t)to(q.note[s.padSelected & 63], 0, 127);
      break;
    default: return true;
    }
    h->set(n, q);
    if (f == FMidiNote && !s.playing)                // si sente la nota scelta
      g->audition(s.padSelected, 0.8f), midiOff = SDL_GetTicks() + 200, midiOffId = s.padSelected;
    return true;
  }

  const int *SeqScreen::midiRow() const
  {
    static const int rows[][4] = {{FMidiPort, FMidiChannel, FMidiTranspose, FMidiNote}, {FMidiMsb, FMidiLsb, FMidiProgram, 0}};
    for (const auto &r : rows)
      for (int k : r)
        if (k && k == focus) return r;
    return rows[0];
  }

  bool SeqScreen::midiAction(Groove *g, int k)
  {
    midi::Hub *h = midi::Hub::current();
    if (!h) return false;
    if (k >= MPortNotes && k < MPortNotes + 32)
    {
      const std::vector<std::string> v = h->known();
      const int i = (k - MPortNotes) % 16;
      if (i >= (int)v.size()) return true;
      midi::PortSetup p = h->port(v[i]);
      if (k < MPortClock) p.notes = !p.notes; else p.clock = (p.clock + 1) % 3;
      h->setPort(v[i], p);
      return true;
    }
    switch (k)
    {
    case MPanic: g->stop(); h->askPanic(); say("MIDI: ALL NOTES OFF"); return true;
    case MSend: if (isMidi(s.program)) h->sendPrograms(1ull << (s.program - FirstMidi)), say("BANK AND PROGRAM SENT"); return true;
    case MRename: if (isMidi(s.program)) keyboard = true, keyboardFor = 6, text = h->slot(s.program - FirstMidi).name; return true;
    case MSetup: setPage(Midi); return true;
    case MProgram: setPage(Prog); return true;
    case MNotesReset:
      if (isMidiDrum(s.program))
      {
        midi::Slot q = h->slot(s.program - FirstMidi);
        for (int i = 0; i < 64; i++) q.note[i] = (uint8_t)(36 + i);
        h->set(s.program - FirstMidi, q);
        say("NOTES FROM C2 (36) UP");
      }
      return true;
    }
    return false;
  }

  void SeqScreen::drawMidi()
  {
    midi::Hub *h = midi::Hub::current();
    if (!h) return;
    char a[96];
    const std::string from = h->syncFrom();
    double bpm = 0;
    const bool on = h->synced(&bpm);
    const bool link = h->linked();
    if (link)
    {
      const int n = h->peers;
      field(16, 66, 236, FMidiSync, "TEMPO COMES FROM", "ABLETON LINK", 22);
      fill(260, 66, 176, 60, Panel);
      label(270, 72, 14, Dim, "OTHER DEVICES");
      snprintf(a, sizeof a, "%d CONNECTED", n);
      label(270, 93, 20, n ? Green : Amber, n ? a : "NONE YET", 0, 162);
      field(444, 66, 160, FLinkShare, "START AND STOP", h->share ? "SHARED" : "ONLY MINE", 20);
      snprintf(a, sizeof a, h->quantum == 1 ? "%d BEAT" : "%d BEATS", (int)h->quantum);
      field(612, 66, 150, FLinkQuantum, "IN STEP EVERY", a, 20);
    }
    else
    {
      field(16, 66, 420, FMidiSync, "TEMPO COMES FROM", from.empty() ? "THIS MACHINE" : from == "*" ? "MIDI CLOCK, ANY PORT" : ("MIDI CLOCK, " + from).c_str(), 22);
      fill(444, 66, 200, 60, Panel);
      label(454, 72, 14, Dim, "MIDI CLOCK IN");
      snprintf(a, sizeof a, "%.1f BPM", bpm);
      label(454, 93, 22, from.empty() ? Dim : on ? Green : Red, from.empty() ? "NOT USED" : on ? a : "WAITING", 0, 184);
    }
    const int x0 = link ? 770 : 652, w0 = link ? 154 : 196;
    snprintf(a, sizeof a, "%+d ms", (int)h->inOffset);
    field(x0, 66, w0, FMidiInOffset, link ? "LINK OFFSET" : "CLOCK IN OFFSET", h->inOffset ? a : "0", 22);
    snprintf(a, sizeof a, "%+d ms", (int)h->outDelay);
    field(x0 + w0 + 8, 66, w0, FMidiOutDelay, "MIDI OUT DELAY", h->outDelay ? a : "0", 22);
    field(x0 + 2 * w0 + 16, 66, 1264 - x0 - 2 * w0 - 16, FMidiPc, "PROGRAM CHANGES", h->pcOnPlay ? "ALSO ON PLAY" : "ON LOAD", 20);
    label(24, 142, 15, Dim, "PORT");
    label(560, 142, 15, Dim, "IN");
    label(620, 142, 15, Dim, "OUT");
    label(684, 142, 15, Dim, "NOTES IN PLAY THE SELECTED TRACK");
    label(1090, 142, 15, Dim, "SEND CLOCK");
    const std::vector<std::string> v = h->known(), here = h->ports();
    const int N = 8, n = (int)v.size(), H = 66;
    if (focus >= FMidiChan) midiFirst = std::min(std::max(midiFirst, focus - FMidiChan - N + 1), focus - FMidiChan);
    midiFirst = std::min(std::max(midiFirst, 0), std::max(0, n - N));
    const uint32_t now = SDL_GetTicks();
    for (int r = 0; r < N && midiFirst + r < n; r++)
    {
      const int i = midiFirst + r, y = 166 + r * H;
      const int at = (int)(std::find(here.begin(), here.end(), v[i]) - here.begin());
      const bool there = at < (int)here.size();
      const midi::PortSetup p = h->port(v[i]);
      fill(16, y, 1248, H - 6, Panel);
      label(32, y + 18, 22, there ? Text : Dim, v[i].c_str(), 0, there ? 500 : 330);
      if (!there) label(530, y + 22, 15, Dim, "NOT CONNECTED", 2);
      for (int k = 0; k < 2 && there; k++)
      {
        midi::Hub::Light &l = h->light[at];
        const uint32_t c = k ? l.out : l.in;
        if (c != midiSeen[at][k]) midiSeen[at][k] = c, midiFlash[at][k] = now;
        fill(560 + k * 66, y + 20, 20, 20, now - midiFlash[at][k] < 100 && midiFlash[at][k] ? Green : Well);
      }
      button(684, y + 4, 160, H - 14, p.notes ? "ON" : "OFF", MPortNotes + i, Panel2, p.notes);
      snprintf(a, sizeof a, "CH %d", p.channel + 1);
      const bool sel = focus == FMidiChan + i;
      fill(852, y + 4, 200, H - 14, Panel2);
      if (sel) frame(852, y + 4, 200, H - 14, Amber);
      label(952, y + 17, 20, p.notes ? Text : Dim, p.channel < 0 ? "ALL CHANNELS" : a, 1);
      hot(852, y, 200, H - 6, Field, FMidiChan + i);
      button(1090, y + 4, 160, H - 14, p.clock == 2 ? "SWING" : p.clock ? "STRAIGHT" : "OFF", MPortClock + i, Panel2, p.clock);
    }
    if (link)
      label(24, 680, 15, Dim, h->peers ? "The tempo belongs to everybody: whoever changes it changes it for all. PLAY waits for the next common step." : "Put this machine and the computer on the same wifi, then turn Link on in Ableton (or any other Link app).");
    label(24, 702, 15, Dim, "MIDI tracks: in MAIN choose TYPE MIDI, or MIDI DR for one note per pad, then turn PROGRAM to pick port and channel.");
    const char *names[] = {"PANIC", "MAPPING", Model::here().cv ? "CV TEST" : 0, 0, "PROGRAM", "MAIN"};
    const bool lit[6] = {false};
    static const int codes[] = {MPanic, MpOpen, CvOpen, 0, MProgram, MMain};
    keys(names, lit, codes);
  }

  void SeqScreen::drawMidiProg(Groove *g)
  {
    midi::Hub *h = midi::Hub::current();
    if (!h) return;
    const int n = s.program - FirstMidi;
    const bool drum = isMidiDrum(s.program);
    const midi::Slot q = h->slot(n);
    // Un pad colpito porta la jog sulla sua nota
    uint32_t hit = 0;
    for (uint32_t k : s.hits) hit += k;
    if (drum && hit > midiHits && midiHitsOf == s.program * 4 + s.bank) focus = FMidiNote;
    midiHits = hit, midiHitsOf = s.program * 4 + s.bank;
    const std::vector<std::string> here = h->ports();
    const bool there = std::find(here.begin(), here.end(), q.port) != here.end();
    char a[96];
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
    field(274, 62, 120, FType, "TYPE", typeNames[typeOf(s.program)], 20);
    snprintf(a, sizeof a, "%02d  %s", (drum ? n - MidiKeys : n) + 1, q.name.c_str());
    field(402, 62, 300, FProgram, "MIDI PROGRAM", a, 22);
    button(710, 62, 150, 60, "RENAME", MRename, Panel2);

    label(24, 146, 16, Dim, "WHERE IT GOES");
    field(16, 170, 400, FMidiPort, "PORT", portLabel(q.port, there).c_str(), 22);
    if (!there) label(26, 236, 14, Amber, "Nothing is lost: it plays again when the port comes back.");
    snprintf(a, sizeof a, "%d", q.channel + 1);
    field(424, 170, 200, FMidiChannel, "CHANNEL", a);
    snprintf(a, sizeof a, q.transpose ? "%+d" : "0", q.transpose);
    field(632, 170, 228, FMidiTranspose, "TRANSPOSE", a);
    label(24, 274, 16, Dim, "WHICH SOUND");
    auto num = [&](int v, int plus) { return v < 0 ? std::string("OFF") : std::to_string(v + plus); };
    field(16, 298, 276, FMidiMsb, "BANK MSB  (CC 0)", num(q.msb, 0).c_str());
    field(300, 298, 276, FMidiLsb, "BANK LSB  (CC 32)", num(q.lsb, 0).c_str());
    field(584, 298, 276, FMidiProgram, "PROGRAM  (1 - 128)", num(q.program, 1).c_str());
    button(16, 372, 276, 60, "SEND NOW", MSend, Panel2);
    label(308, 384, 15, Dim, "Sent when you change it, when a project is loaded");
    label(308, 406, 15, Dim, h->pcOnPlay ? "and every time you press PLAY." : "and when the port is connected.");
    const int *row = midiRow();
    for (int i = 0; i < 4; i++)
    {
      static const int x[2][4] = {{16, 424, 632, 884}, {16, 300, 584, 0}}, w[2][4] = {{400, 200, 228, 380}, {276, 276, 276, 0}};
      const int k = row[0] == FMidiMsb;
      if (!row[i] || (row[i] == FMidiNote && !drum)) continue;
      const int y = k ? 298 : row[i] == FMidiNote ? 62 : 170;
      snprintf(a, sizeof a, "Q%d", i + 1);
      fill(x[k][i], y + 60, w[k][i], 3, Amber);
      label(x[k][i] + w[k][i] - 8, y + 6, 12, Amber, a, 2);
    }
    if (drum)
    {
      const int pad = s.padSelected & 63, note = q.note[pad];
      snprintf(a, sizeof a, "%s%d   (%d)", noteNames[note % 12], note / 12 - 1, note);
      field(884, 62, 380, FMidiNote, ("NOTE OF PAD " + padName(pad)).c_str(), a);
      for (int i = 0; i < 16; i++)
      {
        const int id = s.bank * 16 + i, x = 884 + i % 4 * 96, y = 134 + (3 - i / 4) * 104, m = q.note[id];
        fill(x, y, 92, 100, id == pad ? Amber : Panel2);
        label(x + 8, y + 8, 14, id == pad ? Ink : Dim, padName(id).c_str());
        snprintf(a, sizeof a, "%s%d", noteNames[m % 12], m / 12 - 1);
        label(x + 46, y + 36, 24, id == pad ? Ink : Text, a, 1);
        label(x + 46, y + 72, 14, id == pad ? Ink : Dim, std::to_string(m).c_str(), 1);
        hot(x, y, 92, 100, MidiPad, id);
      }
      for (int i = 0; i < 4; i++)
      {
        fill(884 + i * 96, 556, 92, 44, i == s.bank ? Amber : Panel2);
        const char t[2] = {(char)('A' + i), 0};
        label(884 + i * 96 + 46, 567, 20, i == s.bank ? Ink : Text, t, 1);
        hot(884 + i * 96, 552, 96, 52, Bank, i);
      }
      label(884, 616, 15, Dim, "Hit a pad, then turn the jog wheel to choose its note.");
    }
    else
    {
      fill(884, 134, 380, 200, Panel);
      label(900, 150, 18, Text, "THE PADS ARE A KEYBOARD");
      label(900, 184, 15, Dim, "+ and - change octave, pad banks go up by 16 notes.");
      label(900, 208, 15, Dim, "One note of your choice per pad: set TYPE to MIDI DR.");
      label(900, 250, 15, Dim, "Wheels, knobs and pedals of a connected keyboard");
      label(900, 272, 15, Dim, "go straight to this instrument.");
    }
    label(24, 702, 15, Dim, "Several tracks can use the same MIDI program. Give it a name: MAIN will show it instead of port and channel.");
    const char *names[] = {"PANIC", drum ? "NOTES FROM C2" : 0, 0, "GRID", "MIDI SETUP", "MAIN"};
    const bool lit[6] = {false};
    static const int codes[] = {MPanic, MNotesReset, 0, MGrid, MSetup, MMain};
    keys(names, lit, codes);
    (void)g;
  }
