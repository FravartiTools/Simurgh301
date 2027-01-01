// ABOUT: versione, autori, ringraziamenti e il mecha (da MENU). Incluso da SeqScreen.cpp
// I disegni stanno in Simurgh301/art, fuori dal programma: hanno la loro licenza. Senza, la pagina mostra solo il testo
  const SeqScreen::Art &SeqScreen::picture(int i)
  {
    Art &a = art[i];
    if (a.tried) return a;
    a.tried = true;
    const char *dir = getenv("ER301_ART");
    if (!dir) return a;
    std::vector<unsigned char> file, out;
    unsigned pw = 0, ph = 0;
    lodepng::State state;
    if (lodepng::load_file(file, std::string(dir) + (i ? "/about.png" : "/credits.png")) || file.empty()) return a;
    if (lodepng_inspect(&pw, &ph, &state, file.data(), file.size()) || pw < 1 || ph < 1 || pw > 1280 || ph > 744) return a;
    if (lodepng::decode(out, pw, ph, file) || out.size() != (size_t)pw * ph * 4) return a;
    a.px.resize((size_t)pw * ph);
    for (size_t k = 0; k < a.px.size(); k++)
      a.px[k] = out[k * 4] << 16 | out[k * 4 + 1] << 8 | out[k * 4 + 2];
    a.w = pw, a.h = ph;
    return a;
  }
  // Fuori dalla pagina la memoria dei disegni torna libera
  void SeqScreen::artService()
  {
    if (page() == About) return;
    for (Art &a : art) if (a.tried) a = Art();
  }
  bool SeqScreen::aboutAction(int k)
  {
    if (k < AbOpen || k >= AbEnd) return false;
    if (k == AbOpen) aboutView = 0, setPage(About);
    else aboutView = k - AbCredits;
    return true;
  }

  void SeqScreen::drawAbout()
  {
    const Art &a = picture(aboutView);
    if (aboutView)
    {
      if (a.w)
      {
        fill(0, 56, 1280, 688, a.px[0]);               // il fondo del disegno continua fino ai bordi
        canvas.image(a.px.data(), a.w, a.h, (1280 - a.w) / 2, 60 + std::max(0, 680 - a.h) / 2, 1, 1002);
      }
      else label(640, 380, 20, Dim, "The drawing is not here: the art folder of Simurgh301 is missing.", 1);
    }
    else
    {
      if (a.w) canvas.image(a.px.data(), a.w, a.h, 1280 - a.w, 60, 1, 1001);
      const int X = 32, R = 772;
      int y = 78;
      auto head = [&](const char *t) { y += 14; label(X, y, 16, Amber, t); y += 26; };
      auto line = [&](const char *t, uint32_t c) { label(X, y, 18, c, t, 0, R - X); y += 26; };
      label(X, y, 44, Text, "Simurgh301"), y += 56;
      const char *v = getenv("ER301_VERSION");
      line(v && *v ? (std::string("Version ") + v).c_str() : "Fravarti Tools", Dim);
      line("The ER-301, a 64-track sequencer and a sampler.", Text);
      head("AUTHORS");
      line("Giona Vinti (Fravarti Tools): the idea, the design, the tests", Text);
      line("Srosh (Claude): the code", Text);
      head("BETA TESTERS");
      line("Valley B,  Richard Devine,  Pete Cannon,  Opser,", Text);
      line("Bank Side Leopards (Force),  DustFace (Key 37).  Thank you!", Text);
      head("BUILT ON, OR INSPIRED BY");
      line("Brian Clarkson (Orthogonal Devices): the ER-301.  stolmine: its firmware fork", Text);
      line("Ableton Link,  TheKikGen,  smashdownbabylon,  JJOS", Text);
      line("Emilie Gillet (Mutable Instruments).  Manuel Op de Coul, Huygens-Fokker Foundation: Scala", Text);
      head("SUPPORT THE PROJECT");
      line("Free, and always will be. If you like it: paypal.me/fravartitools", Text);
      line("github.com/FravartiTools/Simurgh301", Text);
      y += 14;
      label(X, y, 14, Dim, "Free software, GNU GPL 2 or later, no warranty.  Artwork: Giona Vinti, CC BY-NC-SA 4.0.", 0, R - X), y += 20;
      label(X, y, 14, Dim, "Not made or endorsed by Akai, inMusic, Ableton, Orthogonal Devices or Anthropic.", 0, R - X);
    }
    button(16, 750, 200, 44, "CREDITS", AbCredits, Panel2, !aboutView);
    button(224, 750, 200, 44, "THE MECHA", AbMecha, Panel2, aboutView);
  }
