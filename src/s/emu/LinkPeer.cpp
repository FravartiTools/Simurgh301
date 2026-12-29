#if defined(__linux__)
#define LINK_PLATFORM_UNIX 1
#define LINK_PLATFORM_LINUX 1
#include <ableton/Link.hpp>
#include <emu/LinkPeer.h>

namespace emu
{
  typedef std::chrono::microseconds Micros;
  struct LinkPeer::Impl
  {
    ableton::Link link{120};
    // Il nostro orologio e quello di Link contano gli stessi secondi da un punto diverso, e si allontanano piano
    Micros at(double t) const { return link.clock().micros() + Micros((long long)((t - midi::Hub::now()) * 1e6)); }
  };
  LinkPeer::LinkPeer() : p(new Impl) { p->link.enableStartStopSync(true); }
  LinkPeer::~LinkPeer() { p->link.enable(false); }
  void LinkPeer::enable(bool on) { p->link.enable(on); }
  bool LinkPeer::enabled() const { return p->link.isEnabled(); }
  midi::Session::State LinkPeer::look(double t, double q)
  {
    const auto s = p->link.captureAudioSessionState();
    return {s.beatAtTime(p->at(t), q), s.tempo(), s.isPlaying(), (int)p->link.numPeers()};
  }
  void LinkPeer::tempo(double bpm, double t)
  {
    auto s = p->link.captureAudioSessionState();
    s.setTempo(bpm, p->at(t));
    p->link.commitAudioSessionState(s);
  }
  void LinkPeer::align(double beat, double t, double q)
  {
    auto s = p->link.captureAudioSessionState();
    s.requestBeatAtTime(beat, p->at(t), q);
    p->link.commitAudioSessionState(s);
  }
  void LinkPeer::playing(bool on, double t)
  {
    auto s = p->link.captureAudioSessionState();
    s.setIsPlaying(on, p->at(t));
    p->link.commitAudioSessionState(s);
  }
}
#endif
