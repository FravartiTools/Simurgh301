// La sessione Ableton Link: libreria ufficiale (GPL), accesa solo quando si sceglie Link come tempo.
#pragma once
#include <od/midi/Midi.h>
#include <memory>

namespace emu
{
  class LinkPeer : public midi::Session
  {
  public:
    LinkPeer();
    ~LinkPeer();
    void enable(bool on);                          // mai dal thread audio
    bool enabled() const;
    State look(double t, double quantum) override;
    void tempo(double bpm, double t) override;
    void align(double beat, double t, double quantum) override;
    void playing(bool on, double t) override;
  private:
    struct Impl;
    std::unique_ptr<Impl> p;
  };
}
