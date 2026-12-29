#include <od/sampler/Home.h>
#include <emu/Projects.h>
#include <emu/Control.h>
#include <od/tasks/MixerTask.h>
#include <SDL2/SDL.h>
#include <algorithm>
#include <dirent.h>
#include <stdio.h>
#include <strings.h>
#include <od/midi/Midi.h>
#include <sys/stat.h>

namespace emu
{
  static bool isFile(const std::string &p) { struct stat s; return !stat(p.c_str(), &s) && S_ISREG(s.st_mode); }

  void Projects::open(const char *file)
  {
    work = file;
    size_t k = work.rfind('/');
    root = (k == std::string::npos ? "." : work.substr(0, k)) + "/Projects";
    mixer = (k == std::string::npos ? "." : work.substr(0, k)) + "/mixer.txt";
    midiFile = (k == std::string::npos ? "." : work.substr(0, k)) + "/midi.txt";
    mkdir(root.c_str(), 0755);
    char line[1024] = "";
    if (FILE *f = fopen((root + "/current.txt").c_str(), "r"))
    {
      if (fgets(line, sizeof line, f))
        for (char *c = line; *c; c++)
          if (*c == '\n' || *c == '\r')
            *c = 0;
      fclose(f);
    }
    smp::home = k == std::string::npos ? "" : work.substr(0, k);
    const std::string last = smp::found(line);
    if (exists(last))
      now = last;
    refresh();
  }
  bool Projects::exists(const std::string &n) const { return !n.empty() && isFile(dirOf(n) + "/sequencer.txt"); }
  void Projects::refresh()
  {
    items.clear();
    if (at.empty())
      at = root;
    DIR *d = opendir(at.c_str());
    if (!d && at != root)                            // disco scollegato
      d = opendir((at = root).c_str());
    if (d)
    {
      while (dirent *e = readdir(d))
      {
        struct stat st;
        const std::string p = at + "/" + e->d_name;
        if (e->d_name[0] == '.' || stat(p.c_str(), &st) || !S_ISDIR(st.st_mode))
          continue;
        const bool project = isFile(p + "/sequencer.txt");
        if (project || at != root)
          items.push_back({e->d_name, p, !project});
      }
      closedir(d);
    }
    std::sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.folder != b.folder ? a.folder : strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
  }
  std::string Projects::clean(const std::string &n)
  {
    std::string o;
    for (char c : n)
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' || c == '_' || c == '+' || c == '.')
        o += c;
    while (!o.empty() && (o[0] == ' ' || o[0] == '.'))
      o.erase(0, 1);
    while (!o.empty() && (o[o.size() - 1] == ' ' || o[o.size() - 1] == '.'))
      o.erase(o.size() - 1);
    return o;
  }
  void Projects::tell(const std::string &t, bool error)
  {
    status = t;
    failed = error;
    changed++;
    printf("live: project: %s\n", t.c_str());
    fflush(stdout);
  }
  void Projects::setCurrent(const std::string &n)
  {
    now = n;
    if (FILE *f = fopen((root + "/current.txt").c_str(), "w"))
    {
      fprintf(f, "%s\n", n.c_str());
      fclose(f);
    }
  }
  // Si esegue nel thread dell'ER-301, tra un evento e l'altro
  void Projects::lua(const std::string &call)
  {
    waiting = true;
    sign = SDL_GetTicks();
    controlChannel().enqueueLua(("require('Application').post(function() require('Project')." + call + " end)").c_str());
  }
  static std::string quoted(const std::string &n)
  {
    std::string o = "\"";
    for (char c : n)
    {
      if (c == '"' || c == '\\')
        o += '\\';
      o += c;
    }
    return o + "\"";
  }

  bool Projects::save(seq::Groove *g, const std::string &n)
  {
    if (waiting) { tell("WAIT: THE ER-301 IS STILL BUSY", true); return false; }
    std::string dir = dirOf(n);
    mkdir(root.c_str(), 0755);
    mkdir(dir.c_str(), 0755);
    mix::Mixer *m = od::MixerTask::current();
    midi::Hub *h = midi::Hub::current();
    if (!g->save((dir + "/sequencer.txt").c_str()) || !m->save((dir + "/mixer.txt").c_str()) || !h->saveSlots((dir + "/midi.txt").c_str()))
    {
      tell("NOT SAVED: IS THE DISK FULL?", true);
      return false;
    }
    g->save(work.c_str());       // anche il file di lavoro: il salvataggio automatico crede di averlo gia' scritto
    m->save(mixer.c_str());
    h->saveSlots(midiFile.c_str());
    if (scales)
    {
      if (!scales->save((dir + "/scales.txt").c_str())) tell("THE SCALES WERE NOT SAVED", true);
      scales->dirty = true;                          // anche nel file di lavoro
    }
    if (kit)
      kit->save(dir + "/sampler.txt", dir + "/samples", collect);
    if (reel)
    {
      std::vector<int> used;
      g->usedTakes(used);
      if (!reel->save(dir + "/audio.txt", dir, reelDir, collect, &used)) tell("THE AUDIO TRACKS WERE NOT SAVED", true);
      reel->dirty = true;                            // anche nel file di lavoro, con i posti nuovi
    }
    if (synth)
    {
      if (!synth->save(dir + "/bezier.txt")) tell("THE BEZIER SOUNDS WERE NOT SAVED", true);
      synth->dirty = true;                           // anche nel file di lavoro
    }
    if (cloud)
    {
      if (!cloud->save(dir + "/fogg.txt")) tell("THE FOGG SOUNDS WERE NOT SAVED", true);
      cloud->dirty = true;
    }
    if (volts && !volts->save(dir + "/cv.txt")) tell("THE CV PROGRAMS WERE NOT SAVED", true);
    setCurrent(n);
    refresh();
    tell("SEQUENCES SAVED, SAVING THE ER-301...", false);
    lua("save(" + quoted(n) + (collect ? ", true)" : ", false)"));
    return true;
  }
  bool Projects::backup(seq::Groove *g) { return g->save((root + "/before-last-load.txt").c_str()); }
  bool Projects::load(seq::Groove *g, const std::string &n)
  {
    if (waiting) { tell("WAIT: THE ER-301 IS STILL BUSY", true); return false; }
    g->stop();
    if (!backup(g)) { tell("NOT LOADED: IS THE DISK FULL?", true); return false; }
    if (!g->load((dirOf(n) + "/sequencer.txt").c_str()))
    {
      tell("THIS PROJECT CANNOT BE READ", true);
      return false;
    }
    g->save(work.c_str());
    // I progetti fatti prima del mixer partono dalle impostazioni di base
    mix::Mixer *m = od::MixerTask::current();
    if (!m->load((dirOf(n) + "/mixer.txt").c_str()))
      m->reset();
    m->save(mixer.c_str());
    midi::Hub::current()->loadSlots((dirOf(n) + "/midi.txt").c_str());
    midi::Hub::current()->saveSlots(midiFile.c_str());
    if (scales) scales->load((dirOf(n) + "/scales.txt").c_str()), scales->dirty = true, scales->apply(g, seq::Programs, seq::isMelodic);
    if (kit && !kit->load(dirOf(n) + "/sampler.txt"))
      kit->clear();                                  // progetto fatto prima del campionatore
    if (reel) reel->load(dirOf(n) + "/audio.txt"), reel->dirty = true;     // senza file: niente tracce AUDIO
    if (synth) synth->load(dirOf(n) + "/bezier.txt"), synth->dirty = true;
    if (cloud) cloud->load(dirOf(n) + "/fogg.txt"), cloud->dirty = true;
    if (volts) volts->load(dirOf(n) + "/cv.txt"), volts->dirty = true;
    setCurrent(n);
    tell("SEQUENCES LOADED, LOADING THE ER-301...", false);
    lua("load(" + quoted(n) + ")");
    return true;
  }
  void Projects::create(seq::Groove *g)
  {
    if (waiting) { tell("WAIT: THE ER-301 IS STILL BUSY", true); return; }
    g->stop();
    if (!backup(g)) { tell("NOTHING CHANGED: IS THE DISK FULL?", true); return; }
    g->clearAll();
    g->save(work.c_str());
    od::MixerTask::current()->reset();
    od::MixerTask::current()->save(mixer.c_str());
    midi::Hub::current()->clearAll();
    if (scales) scales->clear(), scales->apply(g, seq::Programs, seq::isMelodic);
    midi::Hub::current()->saveSlots(midiFile.c_str());
    if (kit)
      kit->clear();
    if (reel) reel->clear();
    if (synth) synth->clear();
    if (cloud) cloud->clear();
    if (volts) volts->clear();
    setCurrent("");
    tell("CLEARING THE ER-301...", false);
    lua("clear()");
  }

  // L'avviso "patch in caricamento" serve solo se il programma si blocca: qui si esce regolarmente
  void Projects::leave() { remove((root + "/loading.txt").c_str()); }

  void Projects::poll()
  {
    std::string r;
    if (waiting && SDL_GetTicks() - sign > 20000)
    {
      waiting = false;
      tell("THE ER-301 DID NOT ANSWER: TRY AGAIN", true);
    }
    while (controlChannel().popReply(r))
    {
      sign = SDL_GetTicks();
      if (!r.compare(0, 14, "project saved "))
        waiting = false, tell("SAVED  " + shortName(r.substr(14)), false);
      else if (!r.compare(0, 15, "project loaded "))
        waiting = false, tell("READY  " + shortName(r.substr(15)), false);
      else if (!r.compare(0, 14, "project error "))
        waiting = false, tell(r.substr(14), true);
      else if (!r.compare(0, 4, "err "))
        waiting = false, tell("ER-301: " + r.substr(4), true);
    }
  }
}
