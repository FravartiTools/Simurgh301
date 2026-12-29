// CV TEST: prova delle uscite CV/gate, solo sulle MPC che le hanno (da MIDI). Incluso da SeqScreen.cpp
  static const char *cvTests[] = {"HOLD", "COUNT THE OUTPUTS", "OCTAVES", "SEMITONES", "GLIDE", "LFO", "LFO ON ALL 8"};

  void SeqScreen::cvService()
  {
    cv::Box &b = cv::Box::get();
    if (b.open && page() != CvPg) cvSay(), b.zero(), b.open = false;      // fuori dalla pagina le uscite stanno a 0 V
  }
  // Nel log: che cosa e' stato provato e quanto ha retto il pannello
  void SeqScreen::cvSay()
  {
    cv::Box &b = cv::Box::get();
    if (b.ticks > 100)
      printf("live: cv: %s, pitch %d gate %d, %d updates/s: %u turns, %u values sent, %u turns skipped, waiting at most %d bytes\n", cvTests[b.test()], b.pitch + 1, b.gate + 1, (int)b.rate, (unsigned)b.ticks, (unsigned)b.sent, (unsigned)b.skipped, (int)b.waitingMost), fflush(stdout);
  }

  bool SeqScreen::cvChange(int f, int d)
  {
    if (f < FCvVolts || f >= FCvEnd) return false;
    cv::Box &b = cv::Box::get();
    static const int rates[] = {50, 100, 200, 375, 500, 750, 1000};
    if (f == FCvVolts)
    {
      if (b.test()) cvSay(), b.start(cv::Box::Hold);
      // Un semitono per scatto; con SHIFT un gradino solo, il piu' piccolo che c'e'
      const int c = b.hold[cvAt];
      b.hold[cvAt] = shift ? std::min(std::max(c + d, 0), (int)cv::Full) : cv::fromVolts((lround(cv::toVolts(c) * 12) + d) / 12.0);
    }
    else if (f == FCvPitch || f == FCvGate)
    {
      std::atomic<int> &me = f == FCvPitch ? b.pitch : b.gate;
      const int other = f == FCvPitch ? b.gate : b.pitch, one = d > 0 ? 1 : -1;
      int n = me + one;
      if (n == other) n += one;                      // sulla stessa uscita il gate sparirebbe
      if (n >= 0 && n < cv::Outs) me = n;
    }
    else
    {
      int i = 0;
      while (i < 6 && rates[i] < b.rate) i++;
      cvSay();
      b.rate = rates[std::min(std::max(i + d, 0), 6)], b.clearMeasure();
    }
    return true;
  }
  bool SeqScreen::cvAction(int k)
  {
    if (k < CvOpen || k >= CvEnd) return false;
    cv::Box &b = cv::Box::get();
    if (k == CvOpen) { setPage(CvPg); focus = FCvVolts; b.zero(); b.clearMeasure(); b.open = true; return true; }
    if (k == CvZero) { cvSay(), b.zero(), b.start(cv::Box::Hold); return true; }
    if (k >= CvRun) { const int t = b.test() == k - CvRun ? (int)cv::Box::Hold : k - CvRun; cvSay(), b.zero(), b.start(t); return true; }
    if (b.test()) cvSay(), b.start(cv::Box::Hold);
    if (k >= CvVolt) b.hold[cvAt] = cv::fromVolts(k - CvVolt);
    else cvAt = k - CvOut;
    focus = FCvVolts;
    return true;
  }

  void SeqScreen::drawCv()
  {
    cv::Box &b = cv::Box::get();
    char a[160];
    label(16, 62, 14, Dim, "TOUCH AN OUTPUT, THEN CHOOSE ITS VOLTAGE");
    label(1264, 62, 14, Dim, (std::string(Model::here().name) + (Model::here().id == 0x3A ? ": EIGHT JACKS" : ": ON EACH JACK TWO OUTPUTS, 1/5  2/6  3/7  4/8. A MONO CABLE GIVES THE FIRST")).c_str(), 2);
    for (int i = 0; i < cv::Outs; i++)
    {
      const int x = 16 + i * 157, c = b.now[i];
      const bool sel = i == cvAt, moves = b.test();
      fill(x, 86, 149, 130, sel ? Panel2 : Panel);
      if (sel) frame(x, 86, 149, 130, Amber);
      snprintf(a, sizeof a, "CV %d", i + 1);
      label(x + 12, 94, 20, sel ? Amber : Text, a);
      if (moves && (i == b.pitch || i == b.gate) && b.test() != cv::Box::Find && b.test() != cv::Box::LfoAll && !(i == b.gate && b.test() == cv::Box::Lfo))
        label(x + 138, 98, 14, Dim, i == b.pitch ? (b.test() == cv::Box::Lfo ? "LFO" : "PITCH") : "GATE", 2);
      snprintf(a, sizeof a, "%.3f V", cv::toVolts(c));
      label(x + 12, 128, 26, Text, a);
      snprintf(a, sizeof a, "%d", c);
      label(x + 12, 166, 14, Dim, a);
      fill(x + 10, 196, 129, 10, Well);
      fill(x + 10, 196, 129 * c / cv::Full, 10, Teal);
      hot(x, 86, 149, 130, Action, CvOut + i);
    }

    const int c = b.hold[cvAt];
    snprintf(a, sizeof a, "%.3f V   = +%.2f SEMITONES", cv::toVolts(c), cv::toVolts(c) * 12);
    char name[40];
    snprintf(name, sizeof name, "CV %d  (JOG: SEMITONES, SHIFT: FINE)", cvAt + 1);
    field(16, 232, 400, FCvVolts, name, a, 22);
    for (int i = 0; i < 6; i++)
    {
      snprintf(a, sizeof a, "%d V", i);
      button(428 + i * 106, 232, 98, 60, a, CvVolt + i, Panel2, !b.test() && c == cv::fromVolts(i));
    }
    button(1068, 232, 196, 60, "ALL TO 0 V", CvZero, Panel2);

    label(16, 316, 14, Dim, "TESTS: TOUCH TO START, AGAIN TO STOP");
    static const char *hints[] = {"", "out 1 one pulse, out 2 two...", "0 to 5 V, one volt a second", "two octaves up, in tune?", "0 to 5 V in 10 seconds", "0 to 5 V, once a second", "the heaviest: all together"};
    for (int i = 1; i < cv::Box::Tests; i++)
    {
      const int x = 16 + (i - 1) % 3 * 418, y = 340 + (i - 1) / 3 * 88;
      const bool on = b.test() == i;
      fill(x, y, 410, 80, on ? Amber : Panel2);
      label(x + 16, y + 12, 23, on ? Ink : Text, cvTests[i]);
      label(x + 16, y + 48, 15, on ? Ink : Dim, hints[i]);
      hot(x, y, 410, 80, Action, CvRun + i);
    }
    snprintf(a, sizeof a, "CV %d", b.pitch + 1);
    field(16, 532, 200, FCvPitch, "PITCH / LFO ON", a, 24);
    snprintf(a, sizeof a, "CV %d", b.gate + 1);
    field(224, 532, 200, FCvGate, "GATE ON", a, 24);
    snprintf(a, sizeof a, "%d A SECOND", (int)b.rate);
    field(434, 532, 270, FCvRate, "UPDATES", a, 24);

    // Misura: se il pannello non sta dietro i byte aspettano, e qualche giro si salta
    const uint32_t t = SDL_GetTicks(), sent = b.sent;
    if (t - cvSeenAt >= 1000) cvPerSecond = sent >= cvSeen ? (int)((sent - cvSeen) * 1000.0 / (t - cvSeenAt)) : 0, cvSeen = sent, cvSeenAt = t;
    fill(714, 532, 550, 60, Panel);
    label(726, 538, 14, Dim, "THE PANEL");
    const uint32_t turns = b.ticks, lost = b.skipped;
    snprintf(a, sizeof a, "%d VALUES/S    WAITING %d, MOST %d    SKIPPED %.1f%%", cvPerSecond, (int)b.waitingNow, (int)b.waitingMost, turns ? 100.0 * lost / turns : 0.0);
    label(726, 562, 18, lost ? Red : Text, a, 0, 530);

    static const char *help[] = {
        "1. A multimeter or a synth on CV 1: touch 0 V, 1 V, 2 V... Write down what you measure or hear (one volt = one octave).",
        "2. COUNT THE OUTPUTS: put the gate input of the synth on each output in turn. CV 3 must give three pulses, CV 8 eight.",
        "3. Pitch on CV 1 and gate on CV 2: OCTAVES, SEMITONES, GLIDE. The glide must rise smoothly, with no steps or clicks.",
        "4. LFO ON ALL 8, then raise UPDATES up to 1000. Listen on one output and watch SKIPPED. Then EXIT and send simurgh301.log."};
    for (int i = 0; i < 4; i++) label(16, 616 + i * 26, 16, Dim, help[i], 0, 1240);
    const char *names[] = {"MIDI", "ALL TO 0 V", 0, 0, 0, "MAIN"};
    const bool lit[6] = {false};
    static const int codes[] = {MSetup, CvZero, 0, 0, 0, MMain};
    keys(names, lit, codes);
  }
