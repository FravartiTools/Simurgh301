// Progetti: cartelle in home/front/Projects con sequenze, stato dell'ER-301 e campioni raccolti.
// Le sequenze si salvano qui; la parte ER-301 la fa xroot/Project.lua, a cui si manda una richiesta.
#pragma once
#include <string>
#include <vector>
#include <od/groove/Groove.h>
#include <od/sampler/Kit.h>
#include <od/sampler/Reel.h>
#include <od/synth/Bezier.h>
#include <od/synth/Fogg.h>
#include <od/midi/Rack.h>
#include <od/scale/Scale.h>

namespace emu
{
  class Projects
  {
  public:
    tune::Book *scales = 0;
    void open(const char *sequencerFile);          // il file di lavoro, home/front/sequencer.txt
    void refresh();
    bool exists(const std::string &name) const;
    static std::string clean(const std::string &name);
    bool save(seq::Groove *g, const std::string &name);
    bool load(seq::Groove *g, const std::string &name);
    void create(seq::Groove *g);
    void leave();                                  // uscita regolare
    void poll();                                   // risposte dell'ER-301
    const std::string &current() const { return now; }

    smp::Kit *kit = 0;
    smp::Reel *reel = 0; std::string reelDir, reelFile;   // tracce AUDIO: cartella e file di lavoro
    bez::Synth *synth = 0; std::string bezFile;    // BEZIER
    cv::Rack *volts = 0;                           // program CV
    fog::Synth *cloud = 0;                         // FOGG
    // Cio' che si vede nella cartella aperta (at): progetti e cartelle. Un progetto fuori da home/front/Projects si chiama con il percorso
    struct Item { std::string name, path; bool folder; };
    std::vector<Item> items;
    std::string at;
    const std::string &home() const { return root; }
    std::string idOf(const std::string &path) const { return path.compare(0, root.size() + 1, root + "/") || path.find('/', root.size() + 1) != std::string::npos ? path : path.substr(root.size() + 1); }
    std::string dirOf(const std::string &id) const { return !id.empty() && id[0] == '/' ? id : root + "/" + id; }
    static std::string shortName(const std::string &id) { return id.substr(id.rfind('/') + 1); }
    bool collect = false, waiting = false, failed = false;
    std::string status;
    unsigned changed = 0;                          // cresce a ogni messaggio nuovo

  private:
    uint32_t sign = 0;                             // ultimo segno di vita dell'ER-301
    std::string work, root, now, mixer, midiFile;
    void setCurrent(const std::string &name);
    void tell(const std::string &text, bool error);
    void lua(const std::string &call);
    bool backup(seq::Groove *g);
  };
}
