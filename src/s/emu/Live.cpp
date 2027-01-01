#include <emu/Live.h>
#include <emu/constants.h>
#include <od/tasks/GrooveTask.h>
#include <od/tasks/MixerTask.h>
#include <od/ui/DialState.h>
#include <hal/log.h>

#ifndef __linux__
namespace emu { Live *Live::get() { return 0; } bool Live::frameDue() { return true; } void Live::present(const std::vector<SDL_Rect> &) {} void Live::poll() {} void Live::finish() {}
int Live::takeEncoder() { return 0; } bool Live::takeShift(bool &) { return false; } bool Live::takeEnter(bool &) { return false; } }
#else

#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <linux/input.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
#include <poll.h>
#include <atomic>
#include <emu/LiveScreen.h>
#include <execinfo.h>
#include <signal.h>
#include <sys/prctl.h>
#include <ucontext.h>
#include <emu/Model.h>
#include <od/midi/Rack.h>
#include <algorithm>
#include <string>
extern "C" void LiveAudio_volume(float g);

#define SAY(...) do { printf("live: " __VA_ARGS__); printf("\n"); fflush(stdout); } while (0)

namespace emu
{
  static LiveScreen display;
  static const SDL_Rect ExitBox = {1196, 6, 68, 42};

  Live *Live::get()
  {
    static bool done = false;
    static Live *live = 0;
    if (!done)
    {
      done = true;
      const char *e = getenv("ER301_LIVE");
      if (e && *e == '1')
        live = new Live();
    }
    return live;
  }

  // Se il programma cade, nel log resta il punto: indirizzi da leggere con il file non ridotto
  static void crashed(int sig, siginfo_t *info, void *context)
  {
    static volatile sig_atomic_t once = 0;
    if (once++) _exit(128 + sig);
    char b[256], who[20] = "";
    prctl(PR_GET_NAME, who);
    uintptr_t pc = 0, lr = 0;
#ifdef __arm__
    pc = ((ucontext_t *)context)->uc_mcontext.arm_pc, lr = ((ucontext_t *)context)->uc_mcontext.arm_lr;
#endif
    auto put = [&](int n) { if (write(1, b, std::min(n, (int)sizeof b - 1)) < 0) return; };
    put(snprintf(b, sizeof b, "\nlive: CRASH: signal %d, address %p, pc %#lx, lr %#lx, thread \"%s\", at %u ms\n", sig, info->si_addr, (unsigned long)pc, (unsigned long)lr, who, SDL_GetTicks()));
    // Dove sono caricati programma e librerie: servono a leggere gli indirizzi
    if (int f = open("/proc/self/maps", O_RDONLY))
    {
      char m[4096], line[256];
      int at = 0;
      for (ssize_t n; (n = read(f, m, sizeof m)) > 0;)
        for (ssize_t i = 0; i < n; i++)
        {
          if (at < (int)sizeof line - 1) line[at++] = m[i];
          if (m[i] != '\n') continue;
          line[at] = 0, at = 0;
          if (strstr(line, " r-xp ") && strchr(line, '/')) put(snprintf(b, sizeof b, "live: CRASH: map %s", line));
        }
    }
    void *t[40];
    const int n = backtrace(t, 40);
    for (int i = 0; i < n; i++) put(snprintf(b, sizeof b, "live: CRASH: #%d %p\n", i, t[i]));
    signal(sig, SIG_DFL);
    raise(sig);
  }

  Live::Live()
  {
    {
      void *warm[2];
      backtrace(warm, 2);                            // carica adesso cio' che servira' allora
      static char stack[65536];
      stack_t alt;
      memset(&alt, 0, sizeof alt);
      alt.ss_sp = stack, alt.ss_size = sizeof stack;
      sigaltstack(&alt, 0);
      struct sigaction a;
      memset(&a, 0, sizeof a);
      a.sa_sigaction = crashed, a.sa_flags = SA_SIGINFO | SA_ONSTACK;
      for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(s, &a, 0);
      if (getenv("ER301_CRASH")) raise(SIGSEGV);     // prova
    }
    od::DialState::sUnitsPerDetent = UnitsPerDetent;
    memset(touch, 0, sizeof(touch));
    for (int i = 0; i < 2; i++)
      port[i].in = port[i].out = 0, port[i].status = 0, port[i].name = i ? "Private" : "Public";
    surface = SDL_CreateRGBSurface(0, W, H, 32, 0xFF0000, 0xFF00, 0xFF, 0);

    const Model &model = Model::here();
    productId = model.id;
    flip = Model::rotation("ER301_LIVE_ROTATION") == 90;
    touchFlip = Model::rotation("ER301_TOUCH_ROTATION") == 90;
    SAY("%s (%s), screen %d, touch %d degrees", model.name, model.code, flip ? 90 : 270, touchFlip ? 90 : 270);
    shot = getenv("ER301_LIVE_SHOT");
    if (const char *s = getenv("ER301_LIVE_SCRIPT"))
    {
      Step k;
      int used;
      while (sscanf(s, "%u,%d,%d,%d,%d;%n", &k.ms, &k.slot, &k.x, &k.y, &k.down, &used) == 5)
        script.push_back(k), s += used;
    }

    // Prove: ER301_LIVE_MIDI="ms,stato,dato1,dato2;..." simula i tasti del pannello
    if (const char *m = getenv("ER301_LIVE_MIDI"))
    {
      Step k;
      int used;
      while (sscanf(m, "%u,%x,%x,%x;%n", &k.ms, (unsigned *)&k.slot, (unsigned *)&k.x, (unsigned *)&k.y, &used) == 4)
        midi.push_back(k), m += used;
    }

    // L'immagine di avvio resta sullo schermo almeno due secondi in tutto. Intanto qui si carica, e l'audio parte lo stesso
    const char *dir = getenv("ER301_SPLASH");
    std::string first;
    if (dir)
    {
      first = std::string(dir) + "/splash.raw";
      unsigned at = 0;
      if (FILE *f = fopen((std::string(dir) + "/splash.at").c_str(), "r"))
      {
        if (fscanf(f, "%u", &at) != 1) at = 0;
        fclose(f);
      }
      const uint32_t now = LiveScreen::clock();
      if (at && now - at < 2000) splashUntil = at + 2000;
      if (at) SAY("splash: on the screen for %u ms so far", now - at);
    }
    const bool shown = display.open("/dev/dri/card0", W, H, dir ? first.c_str() : 0) || display.open("/dev/dri/card1", W, H, dir ? first.c_str() : 0);
    if (dir)
    {
      // Il programma di avvio teneva viva l'immagine: ora puo' chiudersi
      if (FILE *f = fopen((std::string(dir) + "/splash.done").c_str(), "w")) fclose(f);
      remove(first.c_str());
    }
    if (!shown)
    {
      SAY("screen: no usable DRM output");
      if (!shot)
      {
        SDL_Event q;
        q.type = SDL_QUIT;
        SDL_PushEvent(&q);
      }
    }
    openTouch();
    openPanel();
    if (Model::here().cv && pthread_create(&cvThread, 0, cvLoop, this) == 0)
    {
      sched_param sp;
      sp.sched_priority = 45;                        // sotto l'audio e i pad
      pthread_setschedparam(cvThread, SCHED_FIFO, &sp);
      hasCv = true;
    }
  }

  // Spedisce le uscite CV cambiate. Se il pannello e' indietro non si accumula: si salta il giro e poi parte il valore piu' nuovo
  void *Live::cvLoop(void *p)
  {
    Live *l = (Live *)p;
    cv::Box &box = cv::Box::get();
    uint8_t b[cv::MaxBytes];
    snd_rawmidi_t *out = l->port[1].out;
    size_t size = 0;
    snd_rawmidi_status_t *st = 0;
    snd_rawmidi_status_malloc(&st);
    if (out)
    {
      snd_rawmidi_params_t *q = 0;
      snd_rawmidi_params_malloc(&q);
      if (snd_rawmidi_params_current(out, q) == 0) size = snd_rawmidi_params_get_buffer_size(q);
      snd_rawmidi_params_free(q);
    }
    auto waiting = [&] { return out && size && snd_rawmidi_status(out, st) == 0 ? (int)size - (int)snd_rawmidi_status_get_avail(st) : 0; };
    auto put = [&](int n)
    {
      if (!n || !out) return;
      pthread_mutex_lock(&l->outLock);
      snd_rawmidi_write(out, b, n);
      pthread_mutex_unlock(&l->outLock);
    };
    cv::Rack &rack = cv::Rack::get();
    box.tuned = [](int o, double volts) { return cv::Rack::get().pitchCode(o, volts); };
    auto time = [] { timespec q; clock_gettime(CLOCK_MONOTONIC, &q); return q.tv_sec + q.tv_nsec * 1e-9; };
    int codes[cv::Outs];
    bool said = false;
    double next = time();
    while (l->running)
    {
      const double t = midi::Hub::now(), here = time();
      rack.run(t, codes);
      const int n = box.step(here, waiting(), b, codes);
      put(n);
      if (n && !said) { SAY("cv: outputs in use, panel buffer %d bytes%s", (int)size, out ? "" : " (no panel here)"); said = true; }
      // Al ritmo scelto per cio' che si muove; prima, se una nota o un clock devono partire
      if (here >= next) next = std::max(next + 1.0 / (box.open ? std::max(box.rate.load(), 10) : 375), here - 0.02);
      const double wake = std::min(next - time(), rack.next() - midi::Hub::now());
      if (wake > 0) usleep((useconds_t)(wake * 1e6) + 1);
    }
    if (said)
    {
      box.open = false;                              // uscendo, tutte le uscite a 0 V
      for (int i = 0; i < 20 && (i == 0 || !box.idle()); i++) { put(box.step(1e9, waiting(), b)); usleep(5000); }
    }
    snd_rawmidi_status_free(st);
    return 0;
  }

  // ---------------------------------------------------------------- schermo

  bool Live::frameDue()
  {
    uint32_t now = SDL_GetTicks();
    if (lastFrame && now - lastFrame < 33)
      return false;
    lastFrame = now ? now : 1;
    return true;
  }

  // Si spediscono al pannello solo le zone ridisegnate
  bool Live::splashOver()
  {
    if (!splashUntil) return true;
    if ((int32_t)(splashUntil - LiveScreen::clock()) > 0) return false;
    splashUntil = 0;
    return true;
  }
  void Live::present(const std::vector<SDL_Rect> &changed)
  {
    static bool held = false;
    static const std::vector<SDL_Rect> all = {{0, 0, W, H}};
    const bool over = splashOver();
    const std::vector<SDL_Rect> &dirty = held && over ? all : changed;      // finito lo splash, tutta la pagina in una volta
    if (held && over) SAY("splash: over");
    held = !over;
    const uint32_t *s = (const uint32_t *)surface->pixels;
    const int sp = surface->pitch / 4, B = 16;
    if (display.pixels && over)
      for (const SDL_Rect &r : dirty)
        // Orizzontale (x, y) -> pannello verticale (y, 1279 - x), a blocchi per la cache
        for (int by = r.y; by < r.y + r.h; by += B)
          for (int bx = r.x; bx < r.x + r.w; bx += B)
            for (int x = bx; x < bx + B; x++)
            {
              uint32_t *d = display.pixels + (flip ? x : W - 1 - x) * display.pitch;
              if (flip)
                for (int y = by; y < by + B; y++)
                  d[H - 1 - y] = s[y * sp + x];
              else
                for (int y = by; y < by + B; y++)
                  d[y] = s[y * sp + x];
            }
    if (shot && SDL_GetTicks() - lastShot > 1000)
    {
      lastShot = SDL_GetTicks();
      SDL_SaveBMP(surface, (std::string(shot) + std::to_string(shots++) + ".bmp").c_str());
    }
  }

  // ------------------------------------------------------------------ touch

  void Live::openTouch()
  {
    for (int i = 0; i < 16; i++)
    {
      std::string path = "/dev/input/event" + std::to_string(i);
      int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
      if (fd < 0)
        continue;
      input_absinfo ax, ay;
      char name[80] = "?";
      ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name);
      if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax) >= 0 && ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay) >= 0 && ax.maximum > 0 && ay.maximum > 0)
      {
        ts = fd;
        maxX = ax.maximum;
        maxY = ay.maximum;
        SAY("touch %s \"%s\": 0..%d x 0..%d", path.c_str(), name, maxX, maxY);
        return;
      }
      close(fd);
    }
    SAY("touch: not found");
  }

  void Live::button(int x, int y, bool down)
  {
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
    e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x;
    e.button.y = y;
    SDL_PushEvent(&e);
  }

  void Live::touchChanged(Touch &t)
  {
    int x = W - (int)((int64_t)t.ry * W / maxY), y = (int)((int64_t)t.rx * H / maxX);
    if (touchFlip)
      x = W - x, y = H - y;
    int k = (int)(&t - touch);
    if (t.down && !t.was)
    {
      if (!Model::here().original && touchesSaid < 12)
      {
        touchesSaid++;
        SAY("touch: raw %d,%d = %d,%d on the screen", t.rx, t.ry, x, y);
      }
      t.t0 = SDL_GetTicks();
      t.role = x >= ExitBox.x - 4 && y < 54 ? Exit : Panel;
      if (!splashOver()) splashUntil = 0, t.role = None;       // toglie lo splash, e non preme cio' che c'e' sotto
      if (t.role == Panel)
        screen.down(this, k, x, y);
    }
    else if (t.down && t.role == Panel)
      screen.move(k, x, y);
    else if (!t.down && t.was)
    {
      if (t.role == Panel)
        screen.up(this, k, x, y);
      t.role = None;
    }
    t.was = t.down;
  }

  void Live::saveMixer()
  {
    mix::Mixer *m = od::MixerTask::current();
    if (m && m->dirty && !m->save(mixerFile.c_str()))
      SAY("mixer: NOT SAVED");
  }

  void Live::saveMidi()
  {
    midi::Hub *h = midi::Hub::current();
    if (!h) return;
    if (h->dirty && !h->saveSlots(midiFile.c_str())) SAY("midi: NOT SAVED");
    if (h->dirtySetup) h->saveSetup(midiSetup.c_str());
    if (int n = h->lost.exchange(0)) SAY("midi: %d messages lost", n);
  }

  void Live::saveTheme()
  {
    if (!screen.themeChanged)
      return;
    screen.themeChanged = false;
    if (FILE *f = fopen(themeFile.c_str(), "w"))
    {
      fprintf(f, "theme %d\n", screen.theme());
      fclose(f);
    }
  }

  void Live::readTouch()
  {
    input_event ev[32];
    ssize_t n;
    while (ts >= 0 && (n = read(ts, ev, sizeof(ev))) > 0)
      for (size_t i = 0; i < n / sizeof(ev[0]); i++)
      {
        const input_event &e = ev[i];
        if (e.type == EV_ABS && e.code == ABS_MT_SLOT)
          slot = e.value;
        else if (e.type == EV_ABS && slot >= 0 && slot < Slots)
        {
          if (e.code == ABS_MT_TRACKING_ID)
            touch[slot].down = e.value >= 0;
          else if (e.code == ABS_MT_POSITION_X)
            touch[slot].rx = e.value;
          else if (e.code == ABS_MT_POSITION_Y)
            touch[slot].ry = e.value;
        }
        else if (e.type == EV_SYN && e.code == SYN_REPORT)
          for (int k = 0; k < Slots; k++)
            touchChanged(touch[k]);
      }

    for (; step < script.size() && SDL_GetTicks() >= script[step].ms; step++)
    {
      const Step &k = script[step];
      Touch &t = touch[k.slot];
      t.down = k.down;
      t.rx = (touchFlip ? H - k.y : k.y) * maxX / H;
      t.ry = (touchFlip ? k.x : W - k.x) * maxY / W;
      touchChanged(t);
    }

    for (int k = 0; k < Slots; k++)
      if (touch[k].role == Exit && touch[k].down && SDL_GetTicks() - touch[k].t0 > 1000)
      {
        SAY("exit requested from the screen");
        touch[k].role = None;
        if (!exitAt)
          exitAt = std::max<uint32_t>(1, SDL_GetTicks()); // mai nel futuro: la differenza e' senza segno
      }
    const uint32_t held = stopAt;
    if (held && SDL_GetTicks() - held > 2000 && SDL_GetTicks() > held && !exitAt)
    {
      stopAt = 0;
      SAY("exit requested with SHIFT + STOP");
      exitAt = std::max<uint32_t>(1, SDL_GetTicks());
    }
    // Un progetto a meta' salvataggio si lascia finire (al massimo due minuti)
    if (exitAt && screen.projects.reel && screen.projects.reel->state() == smp::Reel::Rolling)
      if (seq::Groove *g = od::GrooveTask::current()) if (g->taping()) g->stop();
    if (exitAt && screen.recording())
      screen.endRecording();
    if (exitAt && ((!screen.recording() && !screen.projects.waiting && !(screen.projects.reel && (screen.projects.reel->saving() || screen.projects.reel->state() >= smp::Reel::Rolling)) && !(screen.projects.kit && screen.projects.kit->saving())) || SDL_GetTicks() - exitAt > 120000))
    {
      exitAt = 0;
      SDL_Event q;
      q.type = SDL_QUIT;
      SDL_PushEvent(&q);
    }
    screen.closing(exitAt != 0);
  }

  // --------------------------------------------------------------- pannello

  void Live::openPanel()
  {
    int card = -1;
    while (snd_card_next(&card) == 0 && card >= 0)
    {
      char *name = 0;
      if (snd_card_get_name(card, &name) < 0)
        continue;
      std::string n = name;
      free(name);
      const bool mine = Model::here().panelCard(card, n);
      if (!Model::here().original)
        SAY("card %d \"%s\" %s%s", card, n.c_str(), Model::usbId(card).c_str(), mine ? " = panel" : "");
      if (!mine)
        continue;
      for (int i = 0; i < 2; i++)
      {
        char hw[24];
        snprintf(hw, sizeof(hw), "hw:%d,0,%d", card, i);
        int r = snd_rawmidi_open(&port[i].in, &port[i].out, hw, SND_RAWMIDI_NONBLOCK);
        SAY("panel \"%s\" %s (%s): %s", n.c_str(), hw, port[i].name, r < 0 ? snd_strerror(r) : "open");
        if (r < 0)
          port[i].in = port[i].out = 0;
      }
      if (port[0].in || port[1].in)
      {
        opened = std::max<uint32_t>(1, SDL_GetTicks());
        pthread_t t;
        if (pthread_create(&t, 0, panelThread, this) == 0)
        {
          sched_param sp;
          sp.sched_priority = 50;
          pthread_setschedparam(t, SCHED_FIFO, &sp);
          thread = t;
          hasThread = true;
        }
      }
      return;
    }
    SAY("panel: not found");
  }

  // Il pannello accetta un nuovo programma solo dopo che la sessione precedente e' scaduta (circa 9 s).
  void Live::beat()
  {
    const uint8_t m[] = {0xF0, 0x47, 0x00, (uint8_t)productId, 0x52, 0x00, 0x04, 0x11, 0x22, 0x33, 0x44, 0xF7};
    queue.insert(queue.end(), m, m + sizeof(m));
  }

  void Live::pad(int i, int r, int g, int b)
  {
    if (Model::here().force()) i = force::light(i);
    const uint8_t m[] = {0xF0, 0x47, 0x7F, (uint8_t)productId, 0x65, 0x00, 0x04, (uint8_t)i, (uint8_t)r, (uint8_t)g, (uint8_t)b, 0xF7};
    queue.insert(queue.end(), m, m + sizeof(m));
  }

  void Live::start()
  {
    // Sequenza di avvio osservata sulla MPC Live (wiki MPC-LiveXplore), senza la parte non necessaria
    const uint8_t cmd[][5] = {{0x62, 1, 0x65, 0, 0}, {0x64, 3, 0, 1, 1}, {0x64, 3, 1, 1, 1}, {0x64, 3, 2, 0, 0}, {0x64, 3, 3, 0, 0}, {0x63, 3, 0, 0, 0}, {0x63, 3, 1, 0, 0}};
    for (auto &c : cmd)
    {
      const uint8_t head[] = {0xF0, 0x47, 0x7F, (uint8_t)productId, c[0], 0x00, c[1]};
      queue.insert(queue.end(), head, head + sizeof(head));
      queue.insert(queue.end(), c + 2, c + 2 + c[1]);
      queue.push_back(0xF7);
    }
    // Sola lettura della pad configuration: la risposta va nel log e nella pagina PADS
    const uint8_t ask[] = {0xF0, 0x47, 0x7F, (uint8_t)productId, 0x5A, 0x00, 0x00, 0xF7};
    queue.insert(queue.end(), ask, ask + sizeof(ask));
    if (Model::here().knobs == 16)
      labels();
    if (Model::here().force())                       // l'app MPC li lascia accesi: quelli che non usiamo si spengono
      for (int i = 0; i < 64; i++)
      {
        const uint8_t off[] = {0xF0, 0x47, 0x7F, (uint8_t)productId, 0x65, 0x00, 0x04, (uint8_t)i, 0, 0, 0, 0xF7};
        queue.insert(queue.end(), off, off + sizeof off);
      }
    for (int i = 0; i < 16; i++)
      ledPad[i] = 0xFFFFFFFF;
    buttons.forget(), starting = true;
  }

  // Thread del pannello: i pad arrivano al motore senza aspettare il disegno
  void *Live::panelThread(void *p)
  {
    Live *l = (Live *)p;
    pollfd fds[8];
    int n = 0;
    for (int i = 0; i < 2; i++)
      if (l->port[i].in && n < 5)
        n += snd_rawmidi_poll_descriptors(l->port[i].in, fds + n, 4);
    while (l->running)
    {
      ::poll(fds, n, l->queue.empty() ? 10 : 2);
      l->readPanel();
    }
    return 0;
  }

  // Nel log solo i tasti (premuti) e i messaggi di sistema
  static bool kindToLog(const uint8_t *m, int n)
  {
    static int knob = 0, keys[2] = {0};
    if (m[0] == 0xF0 && n > 4 && m[4] == 0x5B) return knob++ < 3;                                    // manopola del volume
    if ((m[0] == 0x99 || m[0] == 0x9F || m[0] == 0xBF || m[0] == 0xEF) && n > 2) return keys[m[0] != 0x99]++ < 6;    // i primi di pad e tastiera
    return (m[0] == 0x90 && n > 2 && m[2]) || m[0] == 0xF0;
  }

  void Live::message(Port &p, const uint8_t *m, int n)
  {
    if (n >= 13 && m[0] == 0xF0 && m[1] == 0x47 && m[4] == 0x53)
    {
      int s = m[11];
      if (s != state)
        SAY("panel: state %d -> %d", state, s);
      gripped = 0;
      if (seq::Groove *q = od::GrooveTask::current()) q->grip(false);
      if (s == 2 || (s == 1 && state != 2 && state != 1))
        start();
      state = s;
      return;
    }
    if (n >= 9 && m[0] == 0xF0 && m[1] == 0x47 && m[4] == 0x5B && Model::here().key37()) mainVolume(m[7]), screen.tell("MAIN VOLUME %d%%", (knobAt * 100 + 63) / 127);
    if (n >= 40 && m[0] == 0xF0 && m[1] == 0x47 && m[4] == 0x5A)
    {
      auto word = [&](int at) { return m[7 + at] << 12 | m[8 + at] << 8 | m[9 + at] << 4 | m[10 + at]; };
      screen.feel.panelRelease = word(0);
      screen.feel.panelPress = word(4);
      std::string hex;
      char h[4];
      for (int i = 0; i < n; i++)
        snprintf(h, sizeof(h), "%02X ", m[i]), hex += h;
      SAY("pad configuration: %s", hex.c_str());
      return;
    }
    if (logged < 300 && kindToLog(m, n) && !(m[0] == 0x90 && m[1] >= 0x54 && m[1] <= 0x63))
    {
      {
        char hex[3 * 40 + 1] = "";
        for (int i = 0; i < n && i < 40; i++)
          snprintf(hex + 3 * i, 4, "%02X ", m[i]);
        SAY("%s: %s", p.name, hex);
        logged++;
      }
    }
    if (n < 3)
      return;
    int kind = m[0] & 0xF0, chan = m[0] & 0x0F;
    static const uint8_t notes[16] = {37, 36, 42, 82, 40, 38, 46, 44, 48, 47, 45, 43, 49, 55, 51, 53};
    uint8_t mpc[3] = {m[0], m[1], m[2]};
    if (Model::here().force() && (kind == 0x90 || kind == 0x80))
    {
      const int pad = force::pad(m[1]), to = chan != 9 ? force::toMpc(m[1]) : pad < 0 ? -1 : notes[pad];
      if (to < 0) return;
      mpc[1] = to, m = mpc;
    }
    if (chan == 15 && Model::here().key37()) { keyboard(m[0], m[1], m[2]); return; }
    seq::Groove *g = od::GrooveTask::current();
    if (kind == 0xB0 && chan == 0)
    {
      int d = m[2] < 64 ? m[2] : m[2] - 128;
      if (m[1] == 100) // encoder grande
      {
        if (screen.page() == SeqScreen::Er301) encoder += d; else screen.jog += d;
      }
      else if (m[1] >= 16 && m[1] < 16 + Model::here().knobs && (state == 1 || state == 2)) // Q-Link
        screen.qlink[(m[1] - 16) & 3] += d;          // X: ogni riga di quattro manopole comanda Q1-Q4
      return;
    }
    bool on = kind == 0x90 && m[2] > 0, off = kind == 0x80 || (kind == 0x90 && !m[2]);
    if (!on && !off)
      return;
    if (chan == 9)
    {
      for (int i = 0; i < 16; i++)
        if (notes[i] == m[1] && g)
        {
          if (on && screen.page() == SeqScreen::Menu)
            screen.menuPad = i + 1;
          else if (!on)
            g->pad(i, 0);
          else
          {
            float v = screen.feel.hit(i, m[2]);
            if (v > 0 && !screen.padHit(i, v))
              g->pad(i, v);
          }
        }
      return;
    }
    if (m[1] == 0x51)                                // SHIFT + STOP tenuti due secondi
      stopAt = on && shiftHeld ?  std::max<uint32_t>(1, SDL_GetTicks()) : 0;
    // Tasti della MPC Live, dal log del 22/12/2026
    switch (m[1])
    {
    case 0x31: shift = on; shiftHeld = on; screen.shift = on; if (g) g->latchNext(on); return;
    case 0x6F: if (screen.page() == SeqScreen::Er301) enter = on; else if (on) screen.push++; return;
    case 0x09: if (g) g->setErase(on); return;
    case 0x0B: if (g) g->setRepeat(on); return;
    case 0x54: case 0x55: case 0x56: case 0x57: case 0x58: case 0x59: case 0x5A: case 0x5B:      // dita sui Q-Link
    case 0x5C: case 0x5D: case 0x5E: case 0x5F: case 0x60: case 0x61: case 0x62: case 0x63:
      gripped = on ? gripped | 1 << (m[1] - 0x54) : gripped & ~(1 << (m[1] - 0x54));
      if (g) g->grip(gripped != 0);
      return;
    }
    if (!on || !g)
      return;
    switch (m[1])
    {
    case 0x23: case 0x24: case 0x25: case 0x26: g->setBank(m[1] - 0x23); screen.bank = m[1] - 0x23; break; // BANK A-D
    case 0x27: g->toggleFull(); break;
    case 0x28: g->toggleLevels(); break;
    case 0x34: screen.goMain = 1; break;
    case 0x7B: screen.goMenu = 1; break;
    case 0x43: if (screen.ownUndo()) screen.undoKey = shiftHeld ? 2 : 1; else shiftHeld ? g->redo() : g->undo(); break;
    case 0x7A: screen.copyKey = shiftHeld ? 2 : 1; break;
    case 0x49: g->record(1); break;
    case 0x50: g->record(2); break;
    case 0x51: screen.stopKey = 1; g->stop(); break;
    case 0x52: g->play(false); break;
    case 0x53: g->play(true); break;
    case 0x35: g->tap(SDL_GetTicks() / 1000.0); break;
    case 0x36: screen.plus++; break;
    case 0x37: screen.plus--; break;
    }
    if (Model::here().original)
      return;
    // Gli altri modelli hanno piu' tasti (elenco dall'SDK di Akai): portano dritti alle pagine
    const bool live2 = Model::here().id == 0x47, one = Model::here().id == 0x46 || Model::here().id == 0x56;
    int to = -1;
    if (Model::here().key37())
    {
      switch (m[1])
      {
      case 0x07: keyOctave = shiftHeld ? 0 : std::max(keyOctave - 1, -4); screen.tell("KEYBOARD: OCTAVE %+d", keyOctave); return;
      case 0x0A: keyOctave = shiftHeld ? 0 : std::min(keyOctave + 1, 3); screen.tell("KEYBOARD: OCTAVE %+d", keyOctave); return;
      case 0x70: g->addClick(1); return;                                          // METRONOME
      case 0x2A: screen.goPage = SeqScreen::Proj + 1; return;                     // SAVE
      case 0x0C: screen.goPage = SeqScreen::Tc + 1; return;
      case 0x75: screen.goPage = SeqScreen::Grid + 1; return;
      case 0x76: case 0x77: screen.goPage = SeqScreen::Arp + 1; return;           // ARP, LATCH
      case 0x78: screen.goPage = SeqScreen::Scale + 1; return;                    // KEYBOARD CONTROL
      case 0x79: screen.goPage = SeqScreen::Lib + 1; return;                      // SOUNDS
      case 0x08: case 0x04: case 0x44: case 0x45: case 0x46: case 0x47: case 0x48: case 0x7D: return;
      }
    }
    switch (m[1])
    {
    case 0x02: to = SeqScreen::Prog; break;                       // PROGRAM EDIT
    case 0x03: case 0x73: case 0x74: to = SeqScreen::Mix; break;  // PROGRAM MIX, PAD MIXER, CHANNEL MIXER
    case 0x05: case 0x29: to = SeqScreen::Grid; break;            // SEQ EDIT, STEP SEQ
    case 0x06: to = SeqScreen::Trim; break;                       // SAMPLE EDIT
    case 0x08: to = SeqScreen::Song; break;
    case 0x0C: if (one) to = SeqScreen::Tc; break;                // TC sulla One
    case 0x2A: to = SeqScreen::Seqs; break;                       // NEXT SEQ
    case 0x2B: to = SeqScreen::Mute; break;                       // TRACK MUTE
    case 0x32: to = SeqScreen::Files; break;                      // BROWSE
    case 0x4C: if (live2) to = SeqScreen::Mute; break;            // MUTE della Live II
    case 0x7D: to = live2 ? SeqScreen::Tc : SeqScreen::Rec; break; // TC sulla Live II, SAMPLER sulle altre
    case 0x4B: g->setAutomation(ledState.automation == seq::Groove::AutoRead ? seq::Groove::AutoWrite : seq::Groove::AutoRead); break;
    case 0x38: case 0x41: case 0x44: screen.jog -= 1; break;      // frecce della X, passo indietro
    case 0x39: case 0x42: case 0x45: screen.jog += 1; break;
    case 0x3A: screen.push++; break;
    case 0x77: screen.trackStep++; break;
    case 0x78: screen.trackStep--; break;
    case 0x7C: screen.deleteKey = 1; break;
    }
    if (to >= 0)
      screen.goPage = to + 1;
  }

  // All'avvio non si sa dov'e' la manopola: vale l'ultima posizione vista, ma mai oltre la meta'. Appena si muove comanda lei
  void Live::mainVolume(int v)
  {
    knobAt = std::min(std::max(v, 0), 127);
    const float x = knobAt / 127.0f;
    LiveAudio_volume(x * x * x);
  }
  // La tastiera entra nel MIDI come una porta sua: note, leve, registrazione e MIDI LEARN sono quelli di ogni altra tastiera
  void Live::keyboard(uint8_t status, uint8_t a, uint8_t b)
  {
    const int kind = status & 0xF0;
    a &= 127, b &= 127;
    if (kind == 0x90 || kind == 0x80)
    {
      const bool on = kind == 0x90 && b;
      if (!on && !keySent[a]) return;
      const int note = on ? a + 12 * keyOctave : keySent[a] - 1;      // un tasto tenuto finisce la sua nota, anche se intanto si cambia ottava
      if (note < 0 || note > 127) return;
      keySent[a] = on ? note + 1 : 0;
      a = note, status = on ? 0x90 : 0x80;
    }
    const uint8_t m[] = {(uint8_t)(status & 0xF0), a, b};
    midiPorts.keyboard(m, kind == 0xC0 || kind == 0xD0 ? 2 : 3);
  }
  void Live::feed(Port &p, uint8_t b)
  {
    if (b >= 0xF8)
      return;
    if (b & 0x80)
    {
      if (b == 0xF7 && !p.msg.empty() && p.msg[0] == 0xF0)
      {
        p.msg.push_back(b);
        message(p, p.msg.data(), (int)p.msg.size());
        p.msg.clear();
        return;
      }
      p.msg.assign(1, b);
      p.status = b < 0xF0 ? b : 0;
      return;
    }
    if (p.msg.empty())
    {
      if (!p.status)
        return;
      p.msg.push_back(p.status);
    }
    p.msg.push_back(b);
    if (p.msg.size() > 512)
      p.msg.clear();
    else if (p.msg[0] < 0xF0)
    {
      int hi = p.msg[0] & 0xF0;
      size_t need = (hi == 0xC0 || hi == 0xD0) ? 2 : 3;
      if (p.msg.size() == need)
      {
        message(p, p.msg.data(), (int)need);
        p.msg.clear();
      }
    }
  }

  void Live::cc(int number, int value)
  {
    const uint8_t m[] = {0xB0, (uint8_t)number, (uint8_t)value};
    if (!port[1].out) return;
    pthread_mutex_lock(&outLock);
    snd_rawmidi_write(port[1].out, m, 3);
    pthread_mutex_unlock(&outLock);
  }

  // Luci: si spedisce solo cio' che cambia
  void Live::lights()
  {
    seq::Groove *g = od::GrooveTask::current();
    if (starting && queue.empty())                   // prima l'avvio del pannello, tutto; poi le luci
    {
      starting = false;
      SAY("panel: started, now the lights");
    }
    if (!g || (state != 1 && state != 2) || queue.size() > 200 || starting)
      return;
    seq::GrooveState &s = ledState;
    g->state(s);
    uint32_t now = SDL_GetTicks();
    bool blink = (now / 200) & 1;
    for (int i = 0; i < 16; i++)
    {
      if (s.hits[i] != ledHits[i])
        ledHits[i] = s.hits[i], ledFlash[i] = now;
      uint32_t c;
      typedef seq::Groove G;
      if (screen.page() == SeqScreen::Menu)
        c = SeqScreen::menuColor(i);
      else if (screen.page() == SeqScreen::Song && !s.playing)
        c = s.seqUsed[i] ? 0x301400 : 0x020202;
      else if (s.padMode == G::NextSeq)
        c = s.bank * 16 + i == s.sequence ? 0x7F3800 : s.bank * 16 + i == s.pending ? (blink ? 0x505050 : 0) : s.seqUsed[i] ? 0x141414 : 0x020202;
      else if (s.padMode == G::PadMute)
        c = s.padMute >> i & 1 ? 0x300000 : s.hasNotes >> i & 1 ? 0x301400 : 0x020202;
      else if (s.padMode == G::TrackPick)
        c = s.bank * 16 + i == s.track ? 0x7F3800 : s.trackUsed[i] ? 0x141414 : 0x020202;
      else if (s.padMode != G::Play) // muto e solo
        c = (s.soloing ? !s.trackSolo[i] : s.trackMuted[i]) ? 0x300000 : s.trackUsed[i] ? 0x301400 : 0x020202;
      else if (s.levels)
        c = (uint32_t)(2 + i * 6) << 16 | (uint32_t)(1 + i * 3) << 8;
      else if (seq::isMelodic(s.program) && screen.page() != SeqScreen::Trim)
      {
        const int n = s.firstKey + 16 * s.bank + i;
        c = screen.padDark >> i & 1 ? (screen.tunedNow() ? 0x101010 : 0x020202) : screen.tunedNow() || n % 12 == 0 ? 0x301400 : 0x141414;
      }
      else
        c = screen.page() == SeqScreen::Trim ? screen.padLight(i) : now - ledFlash[i] < 80 ? 0x7F3800 : seq::isDrum(s.program) ? (s.bank * 16 + i == s.padSelected ? 0x402000 : screen.padFull >> i & 1 ? 0x241000 : 0x080808) : s.hasNotes >> i & 1 ? 0x241000 : 0x080808;
      if (c != ledPad[i] || (i == padTurn && now - padAgain >= 250))
        ledPad[i] = c, pad(i, c >> 16, c >> 8 & 127, c & 127);
    }
    if (now - padAgain >= 250) padAgain = now, padTurn = (padTurn + 1) & 15;      // anche i pad si ripetono, uno alla volta
    int pg = screen.page();
    const int want[][2] = {{0x49, s.rec == 1 ? 3 : 1}, {0x50, s.rec == 2 ? 3 : 1}, {0x51, s.playing ? 1 : 3}, {0x52, s.playing ? 3 : (s.counting || s.waiting) && blink ? 3 : 1}, {0x53, 1},
                           {0x23, s.bank == 0 ? 3 : 1}, {0x24, s.bank == 1 ? 3 : 1}, {0x25, s.bank == 2 ? 3 : 1}, {0x26, s.bank == 3 ? 3 : 1}, {0x09, s.erase ? 3 : 1}, {0x31, shiftHeld ? 3 : 1},
                           {0x35, s.playing && s.pos.tick < 240 ? 3 : 1}, {0x36, 1}, {0x37, 1}, {0x0B, s.repeat ? 3 : 1}, {0x27, s.full ? 3 : 1}, {0x28, s.levels ? 3 : 1},
                           {0x43, s.undo ? 3 : 1}, {0x7A, 1}, {0x34, pg == SeqScreen::Main ? 3 : 1}, {0x7B, pg == SeqScreen::Menu || pg == SeqScreen::Er301 ? 3 : 1}};
    // La X ha quasi tutti i tasti senza mezzo tono: li' "disponibile" = spento
    static const uint8_t dimmed[] = {0x4E, 0x7B, 0x32, 0x29, 0x7D, 0x7E, 0x7F, 0x4A, 0x4B, 0x4C, 0x4D};
    auto send = [&](int n, int v) { if (Model::here().force()) n = force::fromMpc(n); if (n >= 0) cc(n, v); };
    buttons.begin();
    auto light = [&](int n, int v) {
      if (v == 1 && !Model::here().dim && std::find(std::begin(dimmed), std::end(dimmed), n) == std::end(dimmed)) v = 0;
      buttons.set(n, v, send);
    };
    for (auto &w : want)
      light(w[0], w[1]);
    if (Model::here().original)
    {
      buttons.repeat(now, send);
      return;
    }
    const bool live2 = Model::here().id == 0x47, one = Model::here().id == 0x46 || Model::here().id == 0x56;
    const int pages[][2] = {{0x02, SeqScreen::Prog}, {0x03, SeqScreen::Mix}, {0x74, SeqScreen::Mix}, {0x05, SeqScreen::Grid}, {0x06, SeqScreen::Trim}, {0x08, SeqScreen::Song}, {0x2A, SeqScreen::Seqs}, {0x2B, SeqScreen::Mute},
                            {0x32, SeqScreen::Files}, {0x7D, live2 ? SeqScreen::Tc : SeqScreen::Rec}, {one ? 0x0C : 0x7D, one || live2 ? SeqScreen::Tc : SeqScreen::Rec}, {live2 ? 0x4C : 0x2B, SeqScreen::Mute}};
    if (Model::here().key37())
    {
      const int own[][2] = {{0x02, SeqScreen::Prog}, {0x74, SeqScreen::Mix}, {0x06, SeqScreen::Trim}, {0x2B, SeqScreen::Mute}, {0x32, SeqScreen::Files}, {0x2A, SeqScreen::Proj}, {0x0C, SeqScreen::Tc},
                            {0x75, SeqScreen::Grid}, {0x76, SeqScreen::Arp}, {0x78, SeqScreen::Scale}, {0x79, SeqScreen::Lib}};
      for (auto &p : own) light(p[0], pg == p[1] ? 3 : 1);
      light(0x07, keyOctave < 0 ? 3 : 1), light(0x0A, keyOctave > 0 ? 3 : 1), light(0x70, s.clickMode ? 3 : 1);
      light(0x4B, s.automation == seq::Groove::AutoWrite ? 3 : 1);
      buttons.repeat(now, send);
      return;
    }
    for (auto &p : pages)
      light(p[0], pg == p[1] ? 3 : 1);
    light(0x4B, s.automation == seq::Groove::AutoWrite ? 3 : 1);
    buttons.repeat(now, send);
  }

  // MPC X: "Q1".."Q4" sugli schermi delle manopole, al posto di cio' che ci aveva lasciato l'app MPC (sysex 0x0B dell'SDK di Akai)
  void Live::labels()
  {
    static const char keys[] = "Q1234MPC0";
    static const uint8_t font[][5] = {{0x3E, 0x41, 0x51, 0x21, 0x5E}, {0x00, 0x42, 0x7F, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4B, 0x31}, {0x18, 0x14, 0x12, 0x7F, 0x10},
                                      {0x7F, 0x02, 0x0C, 0x02, 0x7F}, {0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x41, 0x41, 0x22}, {0x3E, 0x51, 0x49, 0x45, 0x3E}};
    oled.clear();
    for (int d = 0; d <= 16; d++)
    {
      const std::string t = d == 16 ? "301" : "Q" + std::to_string((d & 3) + 1);
      uint8_t image[512] = {0};
      const int size = 3, wide = (int)t.size() * 6 * size - size;
      for (size_t i = 0; i < t.size(); i++)
        for (int x = 0; x < 5 * size; x++)
          for (int y = 0; y < 7 * size; y++)
            if (font[strchr(keys, t[i]) - keys][x / size] >> (y / size) & 1)
            {
              const int px = 64 - wide / 2 + (int)i * 6 * size + x, py = 5 + y;
              image[py / 8 * 128 + px] |= 1 << (py & 7);
            }
      std::vector<uint8_t> packed;
      int acc = 0, bits = 0;
      for (uint8_t b : image)
      {
        acc = (acc << 8 | b) & 0xFFFFF, bits += 8;
        while (bits >= 7) bits -= 7, packed.push_back(acc >> bits & 0x7F);
      }
      if (bits) packed.push_back(acc << (7 - bits) & 0x7F);
      const int n = 5 + (int)packed.size();
      std::vector<uint8_t> m = {0xF0, 0x47, 0x7F, (uint8_t)productId, 0x0B, (uint8_t)(n >> 7), (uint8_t)(n & 0x7F), (uint8_t)d, 0, 3, 0, 127};
      m.insert(m.end(), packed.begin(), packed.end());
      m.push_back(0xF7);
      oled.push_back(m);
    }
  }

  void Live::readPanel()
  {
    uint8_t buf[256];
    for (int i = 0; i < 2; i++)
      if (port[i].in)
      {
        ssize_t n;
        while ((n = snd_rawmidi_read(port[i].in, buf, sizeof(buf))) > 0)
          for (ssize_t k = 0; k < n; k++)
            feed(port[i], buf[k]);
      }
    if (!port[0].out)
      return;
    uint32_t now = SDL_GetTicks();
    // Un pannello che non dichiara il suo stato: dopo sei secondi si prova lo stesso
    if (!Model::here().original && state < 0 && opened && now - opened > 6000)
    {
      SAY("panel: no state received, starting anyway");
      start();
      state = 1;
    }
    if (!oled.empty() && queue.empty() && now - lastOled >= 25)
    {
      lastOled = now;
      queue = oled.front();
      oled.erase(oled.begin());
    }
    if (now - lastBeat >= (state == 1 || state == 2 ? 3000u : 1000u))
    {
      lastBeat = now;
      beat();
    }
    if (now - lastLights >= 20)
    {
      lastLights = now;
      lights();
    }
    // Un messaggio ogni 2 ms al massimo: il pannello scarta le raffiche
    if (now - lastSend >= 2 && !queue.empty())
    {
      lastSend = now;
      size_t end = 0;
      while (end < queue.size() && queue[end] != 0xF7)
        end++;
      end = end < queue.size() ? end + 1 : end;
      ssize_t w = snd_rawmidi_write(port[0].out, queue.data(), end);
      if (w > 0)
        queue.erase(queue.begin(), queue.begin() + w);
    }
    if (queue.size() > 8192)
      queue.clear();
  }

  // ------------------------------------------------------------------------

  void Live::poll()
  {
    for (; midiStep < midi.size() && SDL_GetTicks() >= midi[midiStep].ms; midiStep++)
    {
      if (midi[midiStep].slot & 0x100)               // prove: un controller finto
      {
        midi::Hub *h = midi::Hub::current();
        std::vector<midi::Bytes> none;
        if (h->ports().empty()) h->setPorts({"TEST KNOBS"});
        for (int b : {midi[midiStep].slot & 255, midi[midiStep].x, midi[midiStep].y}) h->receive(0, (uint8_t)b, 0, none);
        continue;
      }
      if (midi[midiStep].slot == 0xF0)               // prove: la manopola del volume della Key 37
      {
        const uint8_t v[] = {0xF0, 0x47, 0x7F, 0x57, 0x5B, 0, 1, (uint8_t)midi[midiStep].x, 0xF7};
        message(port[1], v, 9);
        continue;
      }
      const uint8_t m[3] = {(uint8_t)midi[midiStep].slot, (uint8_t)midi[midiStep].x, (uint8_t)midi[midiStep].y};
      state = 1;
      message(port[1], m, 3);
    }
    readTouch();
    screen.service();
    if (seq::Groove *g = od::GrooveTask::current())
      if (const char *path = getenv("ER301_LIVE_GROOVE"))
      {
        uint32_t now = SDL_GetTicks();
        if (!loaded)
        {
          loaded = true;
          std::string dir = path;
          dir.erase(dir.rfind('/') + 1);
          padsFile = dir + "pads.txt";
          screen.feel.load(padsFile.c_str());
          if (Model::here().key37())
          {
            volumeFile = dir + "volume.txt";
            int v = 64;
            if (FILE *f = fopen(volumeFile.c_str(), "r")) { if (fscanf(f, "%d", &v) != 1) v = 64; fclose(f); }
            if (knobAt < 0) mainVolume(std::min(v, 64)), screen.tell("MOVE THE VOLUME KNOB TO SET THE LEVEL", 0);
          }
          screen.projects.open(path);
          mixerFile = dir + "mixer.txt";
          if (od::MixerTask::current())
            od::MixerTask::current()->load(mixerFile.c_str());
          midiFile = dir + "midi.txt", midiSetup = dir + "midi-setup.txt";
          if (midi::Hub *h = midi::Hub::current())
          {
            h->loadSlots(midiFile.c_str());
            h->loadSetup(midiSetup.c_str());
            midiPorts.start();
          }
          themeFile = dir + "theme.txt";
          int look = 0;
          if (FILE *f = fopen(themeFile.c_str(), "r"))
          {
            if (fscanf(f, "theme %d", &look) != 1)
              look = 0;
            fclose(f);
          }
          screen.setTheme(look);
          screen.openKit(dir);
          screen.openReel(dir);
          screen.openBezier(dir);
          screen.openFogg(dir);
          screen.openCv(dir);
          screen.openScales(dir);
          screen.openExports(dir);
          screen.openEffects(dir);
          SAY("sequencer: %s", g->load(path) ? "project loaded" : "new project");
          screen.autoGather(g);
          if (!remove((dir + "put-aside.txt").c_str())) screen.tellAside();
        }
        else if (now - lastSave > 3000)
        {
          lastSave = now;
          static seq::GrooveState s;
          g->state(s);
          // Mentre si suona non si scrive sul disco: sta sullo stesso USB della scheda audio, e su certe MPC ogni scrittura si sente.
          // Da fermi si aspetta un secondo di silenzio; se il silenzio non arriva mai (un drone, un ingresso aperto) si salva dopo due minuti
          static uint32_t stoppedAt = now;
          if (s.playing) stoppedAt = now;
          mix::Mixer *m = od::MixerTask::current();
          busy = s.playing || (m && m->still < 375 && now - stoppedAt < 120000);
          if (!busy) stoppedAt = now;
          if (!busy)
          {
          if (!s.playing && g->dirty() && !g->save(path))
            SAY("sequencer: NOT SAVED");
          if (screen.feel.dirty)
            screen.feel.save(padsFile.c_str());
          saveTheme();
          saveMixer();
          saveMidi();
          screen.saveScales();
          if (!s.playing) screen.saveReel(), screen.saveBezier(), screen.saveFogg();
          screen.saveCv();
          screen.saveFolder();
          if (screen.projects.kit)
            screen.projects.kit->autosave();
          }
          static uint32_t lastWait = 0;
          double wait = 0;
          if (now - lastWait > 30000 && (lastWait = now, (wait = g->worstWait()) > 0.2))
            SAY("audio: waited for the sequencer up to %.2f ms", wait);
        }
      }
    // Segno di vita per il watchdog dello script di avvio
    static uint32_t last = 0;
    if (const char *path = getenv("ER301_LIVE_ALIVE"))
      if (!last || SDL_GetTicks() - last > 2000)
      {
        last = SDL_GetTicks() + 1;
        if (FILE *f = fopen(path, "w"))
        {
          fprintf(f, "%u%s\n", last, busy || (od::GrooveTask::current() && od::GrooveTask::current()->running()) ? " playing" : "");      // lo script di avvio rimanda le sue scritture
          fclose(f);
        }
      }
  }
  void Live::finish()
  {
    running = false;
    if (hasThread)
      pthread_join(thread, 0);
    if (hasCv)
      pthread_join(cvThread, 0);
    seq::Groove *g = od::GrooveTask::current();
    const char *path = getenv("ER301_LIVE_GROOVE");
    if (g && path && loaded)
    {
      screen.audioLanded(true);
      screen.huntStop();
      screen.stemStop();
      screen.projects.leave();
      if (screen.feel.dirty)
        screen.feel.save(padsFile.c_str());
      if (!volumeFile.empty() && knobAt >= 0)
        if (FILE *f = fopen(volumeFile.c_str(), "w")) fprintf(f, "%d\n", knobAt), fclose(f);
      saveTheme();
      saveMixer();
      saveMidi();
      screen.saveScales();
      if (screen.projects.reel) screen.projects.reel->wait();
      screen.saveReel();
      screen.saveBezier();
      screen.saveFogg();
      screen.saveCv();
      screen.saveFolder();
      if (smp::Kit *k = screen.projects.kit)
      {
        k->wait();                                   // letture e scritture in corso
        k->autosave();
        k->wait();
        if (k->saveFailed)
          SAY("sampler: NOT SAVED");
      }
      g->stop();
      midiPorts.stop();
      if (g->dirty())
        SAY("sequencer: %s", g->save(path) ? "project saved" : "NOT SAVED");
    }
  }
  int Live::takeEncoder() { return encoder.exchange(0); }
  bool Live::takeShift(bool &d) { int v = shift.exchange(-1); d = v > 0; return v >= 0; }
  bool Live::takeEnter(bool &d) { int v = enter.exchange(-1); d = v > 0; return v >= 0; }
}
#endif
