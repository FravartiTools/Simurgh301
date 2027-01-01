// Hardware MPC (gen 1) per l'emulatore ER-301: schermo DRM, touch evdev, pannello ALSA rawmidi.
// Attivo solo con ER301_LIVE=1. Parla con il kernel tramite interfacce standard.
#pragma once
#include "Lights.h"
#include "ForceKeys.h"
#include <SDL2/SDL.h>
#include <cstdint>
#include <vector>
#include <atomic>
#include <pthread.h>
#include <emu/SeqScreen.h>
#include <emu/MidiPorts.h>

struct _snd_rawmidi;

namespace emu
{
  class Live
  {
  public:
    static const int UnitsPerDetent = 7;
    static Live *get(); // 0 se la modalita' non e' attiva

    SDL_Surface *surface = 0; // 1280x800, XRGB8888
    bool frameDue();          // limita il disegno a circa 30 fotogrammi al secondo
    void present(const std::vector<SDL_Rect> &dirty);
    void finish();            // ferma i thread e salva il progetto
    SeqScreen screen;
    void button(int x, int y, bool down); // tasto dell'ER-301, in coordinate dell'emulatore
    void poll();              // touch e pannello -> eventi SDL
    int takeEncoder();        // scatti dell'encoder dall'ultima chiamata
    bool takeShift(bool &down);
    bool takeEnter(bool &down);

  private:
    Live();
    static const int W = 1280, H = 800, Slots = 10;

    // schermo
    bool flip = false, touchFlip = false;
    uint32_t lastFrame = 0;

    // touch
    enum Role { None, Exit, Panel };
    struct Touch { bool down, was; int rx, ry; Role role; uint32_t t0; } touch[Slots];
    int ts = -1, slot = 0, maxX = 1280, maxY = 720; // valori della MPC Live, poi letti dal dispositivo
    void openTouch();
    void readTouch();
    void touchChanged(Touch &t);

    // pannello
    struct Port { _snd_rawmidi *in, *out; std::vector<uint8_t> msg; uint8_t status; const char *name; } port[2];
    int productId = 0x3B, state = -1, logged = 0;
    uint32_t opened = 0; std::atomic<uint32_t> stopAt{0};   // SHIFT + STOP tenuti: uscita anche senza schermo
    std::vector<std::vector<uint8_t>> oled;          // MPC X: i piccoli schermi dei Q-Link, uno ogni 25 ms
    uint32_t lastOled = 0;
    void labels();
    int touchesSaid = 0;
    uint32_t lastBeat = 0;
    std::vector<uint8_t> queue; // sysex in uscita verso Public
    uint32_t lastSend = 0;
    void openPanel();
    void readPanel();
    void feed(Port &p, uint8_t b);
    void message(Port &p, const uint8_t *m, int n);
    void beat();
    void start();
    void pad(int index, int r, int g, int b);

    std::atomic<int> encoder{0}, shift{-1}, enter{-1};
    std::atomic<bool> running{true};
    int gripped = 0;
    bool shiftHeld = false, loaded = false, hasThread = false;
    pthread_t thread;
    static void *panelThread(void *);
    pthread_t cvThread;                              // uscite CV: un thread suo, al ritmo scelto
    bool hasCv = false;
    pthread_mutex_t outLock = PTHREAD_MUTEX_INITIALIZER; // la porta Private la scrivono in due: luci e CV
    static void *cvLoop(void *);
    void lights();
    void cc(int number, int value);
    seq::GrooveState ledState;
    bool undoWithShift = false;
    uint32_t ledPad[16], ledHits[16] = {0}, ledFlash[16] = {0}, lastLights = 0, lastSave = 0;
    Lights buttons;
    bool starting = false;                           // la sequenza di avvio del pannello non e' ancora uscita tutta
    uint32_t padAgain = 0;
    int padTurn = 0;
    bool busy = false;                               // si suona: niente scritture sul disco
    std::string padsFile, themeFile, mixerFile, midiFile, midiSetup;
    MidiPorts midiPorts;
    void mainVolume(int v); int knobAt = -1; std::string volumeFile;     // Key 37: manopola del volume
    void keyboard(uint8_t status, uint8_t a, uint8_t b);   // Key 37: tasti e leve
    int keyOctave = 0; uint8_t keySent[128] = {0};          // ottave; la nota mandata per ogni tasto giu', + 1
    uint32_t exitAt = 0;
    void saveTheme();
    void saveMixer();
    void saveMidi();

    // prove senza hardware: ER301_LIVE_SCRIPT="ms,slot,x,y,1;..." e ER301_LIVE_SHOT=prefisso
    struct Step { uint32_t ms; int slot, x, y, down; };
    std::vector<Step> script, midi;
    size_t midiStep = 0;
    size_t step = 0;
    const char *shot = 0;
    uint32_t splashUntil = 0;                        // fino a quando resta l'immagine di avvio (LiveScreen::clock); un dito la toglie
    bool splashOver();
    uint32_t lastShot = 0;
    int shots = 0;
  };
}
