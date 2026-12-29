// Pagina ARP: l'arpeggiatore della traccia scelta. Incluso da SeqScreen.cpp
  static const char *arpNames[] = {"UP", "DOWN", "UP / DOWN", "PINKY UP / DOWN", "THUMB UP / DOWN", "AS PLAYED", "RANDOM", "CHORD"};

  bool SeqScreen::arpChange(Groove *g, int f, int d)
  {
    if (f < FArpMode || f >= FArpEnd || !d) return false;
    ArpView v;
    g->arpView(v);
    ArpSet a = v.set;
    if (f == FArpMode) a.mode = (uint8_t)std::min(std::max(a.mode + (d > 0 ? 1 : -1), 0), ArpSet::NModes - 1);
    else if (f == FArpRate) a.rate = (uint8_t)std::min(std::max(a.rate + (d > 0 ? 1 : -1), 0), ArpSet::NRates - 1);
    else if (f == FArpGate) a.gate = (uint8_t)std::min(std::max(a.gate + d * (shift ? 1 : 5), 5), 100);
    else a.octaves = (uint8_t)std::min(std::max(a.octaves + (d > 0 ? 1 : -1), 1), (int)ArpSet::MaxOctaves);
    g->setArp(a);
    return true;
  }
  bool SeqScreen::arpAction(Groove *g, int k)
  {
    ArpView v;
    g->arpView(v);
    ArpSet a = v.set;
    if (k == ArOpen) { setPage(Arp); return true; }
    if (k == ArOn) a.on = !a.on;
    else if (k == ArLatch) a.latch = !a.latch;
    else if (k >= ArMode && k < ArMode + ArpSet::NModes) a.mode = (uint8_t)(k - ArMode), focus = FArpMode;
    else return false;
    if (k == ArOn && a.on && !v.can) { say("ONLY ON KEY, KEYS, BEZIER AND MIDI TRACKS"); return true; }
    g->setArp(a);
    return true;
  }

  static uint32_t shuffled(uint32_t x) { x = (x + 7) * 2654435761u; x ^= x >> 15; x *= 2246822519u; return (x ^ x >> 13) & 0xFFFFFF; }
  // Disegna i passi: x0, y0, larghezza, altezza. at = il passo che suona, -1 = nessuno
  void SeqScreen::arpDraw(const ArpSet &a, const int *notes, int n, int steps, int at, int x0, int y0, int ww, int h, uint32_t c, int thick)
  {
    std::vector<std::vector<int>> all(steps);
    int low = 127, high = 0, last = -1, out[ArpSet::MaxNotes];
    for (int i = 0; i < steps; i++)
    {
      const int k = arpStep(a, notes, n, stepsPerOctave, i, shuffled((uint32_t)i), last, out);
      all[i].assign(out, out + k);
      for (int q : all[i]) low = std::min(low, q), high = std::max(high, q);
    }
    const int range = std::max(high - low, 1), wide = ww / steps;
    for (int i = 0; i < steps; i++)
      for (int q : all[i])
        fill(x0 + i * wide, y0 + (h - thick) * (high - q) / range, std::max(wide * a.gate / 100 - (a.gate < 100 ? 0 : 1), 3), thick, i == at ? Text : c);
  }

  void SeqScreen::drawArp(Groove *g)
  {
    char b[96];
    static ArpView v;
    g->arpView(v);
    const ArpSet &a = v.set;
    const bool on = a.on && v.can;
    trackBox(60);
    fill(354, 60, 220, 48, on ? Amber : Panel2);
    label(464, 72, 24, on ? Ink : v.can ? Text : Dim, on ? "ARP ON" : "ARP OFF", 1);
    hot(354, 58, 224, 54, Action, ArOn);
    fill(582, 60, 220, 48, a.latch ? Amber : Panel2);
    label(692, 72, 24, a.latch ? Ink : Text, a.latch ? "LATCH ON" : "LATCH OFF", 1);
    hot(582, 58, 224, 54, Action, ArLatch);
    label(1264, 66, 15, Dim, v.can ? "The chord you hold is what gets recorded." : "Only where the pads are a keyboard:", 2);
    label(1264, 86, 15, Dim, v.can ? "The arpeggio is played again from it, every time." : "KEY, KEYS, BEZIER and MIDI tracks.", 2);

    stepsPerOctave = std::max(v.octave, 1);
    static const int example[] = {60, 64, 67, 71};
    for (int i = 0; i < ArpSet::NModes; i++)
    {
      const int x = 16 + i % 4 * 314, y = 120 + i / 4 * 100;
      const bool sel = a.mode == i;
      fill(x, y, 306, 92, sel ? Panel2 : Panel);
      if (sel) frame(x, y, 306, 92, Amber);
      label(x + 14, y + 10, 20, sel ? Amber : Text, arpNames[i], 0, 280);
      ArpSet p;
      p.mode = (uint8_t)i, p.gate = 70;
      const int was = stepsPerOctave;
      stepsPerOctave = 12;
      arpDraw(p, example, 4, 12, -1, x + 14, y + 42, 280, 38, sel ? Amber : Dim, 5);
      stepsPerOctave = was;
      hot(x, y, 314, 100, Action, ArMode + i);
    }
    field(16, 330, 306, FArpMode, "PATTERN   Q1", arpNames[a.mode], 24);
    field(330, 330, 306, FArpRate, "RATE   Q2", ArpSet::rateName(a.rate));
    snprintf(b, sizeof b, a.gate >= 100 ? "100%%  LEGATO" : "%d%%", a.gate);
    field(644, 330, 306, FArpGate, "GATE   Q3", b);
    snprintf(b, sizeof b, "%d", a.octaves);
    field(958, 330, 306, FArpOctaves, "OCTAVES   Q4", b);

    // Che cosa suona: le note tenute, o un accordo d'esempio
    const int Y = 402, H = 326, steps = 32;
    fill(16, Y, 1248, H, Well);
    const bool mine = v.n > 0 && v.can;
    const int n = mine ? v.n : 4;
    const int *notes = mine ? v.notes : example;
    for (int i = 1; i < 8; i++) fill(16 + i * 156, Y, 1, H, i % 4 ? Fine : Beat);
    label(28, Y + 8, 14, mine ? Amber : Dim, mine ? "WHAT YOU HOLD, OR WHAT IS WRITTEN" : "EXAMPLE CHORD: PLAY ONE TO SEE YOURS");
    if (a.mode == ArpSet::Random) label(1252, Y + 8, 14, Dim, "RANDOM: EVERY PASS IS DIFFERENT", 2);
    arpDraw(a, notes, n, steps, mine && v.on ? (v.step + steps - 1) % steps : -1, 16, Y + 44, 1248, H - 76, on ? mix(programColor(s.program), Well, 220) : Line, 12);
    if (v.on)
    {
      std::string t;
      for (int i = 0; i < v.on; i++) t += (i ? "  " : "") + stepName(v.sounding[i]);
      label(1252, Y + H - 24, 16, Text, t.c_str(), 2);
    }
    if (mine)
    {
      std::string t;
      for (int i = 0; i < v.n; i++) t += (i ? "  " : "") + stepName(v.notes[i]);
      label(28, Y + H - 24, 16, Dim, t.c_str(), 0, 900);
    }
    static const char *names[] = {"ARP", "LATCH", "TR -", "TR +", "SCALE", "GRID", "PROGRAM", "MAIN"};
    const bool lit[] = {on, a.latch, false, false, false, false, false, false};
    static const int codes[] = {ArOn, ArLatch, KTrackMinus, KTrackPlus, ScOpen, MGrid, ArProg, MMain};
    keys(names, lit, codes, 8);
  }
