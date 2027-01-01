// Le porte MIDI vere: DIN A e B sulla scheda del pannello, piu' tutto cio' che si attacca via USB, anche a programma aperto.
#pragma once
#include <od/midi/Midi.h>
#include <deque>
struct _snd_rawmidi;
struct _snd_seq;
struct snd_midi_event;

namespace emu
{
  class LinkPeer;
  class MidiPorts
  {
  public:
    void start();
    void stop();                                   // spegne le note e chiude
    void keyboard(const uint8_t *m, int n);        // la tastiera della macchina: arriva dal pannello, entra come una porta
    static std::string describe();                 // per il log: schede, porte, USB verso il computer, rete

  private:
    struct Port { std::string name, hw; int card, device, sub; _snd_rawmidi *in, *out; bool dead; std::deque<uint8_t> wait;
                  _snd_seq *seq; snd_midi_event *code; int mine; };        // porte di rete: passano dal sequencer di ALSA
    struct Found { std::string name, hw; int card, device, sub; bool in, out; };
    midi::Hub *hub = 0;
    pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;   // la lista; chi suona la tiene per pochi microsecondi
    std::vector<Port *> ports;
    std::deque<uint8_t> keys;                      // con il mutex
    std::atomic<bool> running{false};
    pthread_t io, watch;
    bool hasIo = false, hasWatch = false;
    LinkPeer *link = 0;
    void session();                                // accende e spegne Link
    static void *ioThread(void *);
    static void *watchThread(void *);
    static std::vector<Found> find();
    static void findNetwork(std::vector<Found> &all);
    static bool openNetwork(Port &p, bool in, bool out);
    static void close(Port &p);
    static ssize_t read(Port &p, uint8_t *b, int n);
    void scan();
    void publish();
    void play();
    void write(Port &p, const uint8_t *b, int n);
  };
}
