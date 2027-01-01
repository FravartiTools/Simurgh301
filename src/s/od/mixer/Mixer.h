// Mixer interno: 64 canali, 4 bus di mandata, 4 submix stereo e master, verso le uscite della MPC: 6 sulla Live, 8 sulla X, 2 sulla One.
// Mandata e ritorno sono lo stesso bus: al ritorno A arriva sempre e solo la somma delle mandate A dei canali.
// I comandi arrivano dallo schermo come variabili atomiche: il thread audio non aspetta mai nessuno.
#pragma once
#include <od/mixer/Fx.h>
#include <atomic>
#include <math.h>
#include <stdint.h>

namespace mix
{
  enum { Channels = 64, Sends = 4, Subs = 4, FirstReturn = Channels, FirstSub = FirstReturn + Sends, Master = FirstSub + Subs, Strips = Master + 1, Outs = 8, MaxFrames = 256 };
  // I numeri finiscono nei progetti: le voci nuove (il campionatore) si aggiungono in fondo
  enum Input { NoInput, Er1, Er2, Er3, Er4, Er12, Er34, InL, InR, InLR, NInputs };
  enum Output { NoOutput, ToMaster, ToSub1, ToSub2, ToSub3, ToSub4, Out12, Out34, Out56, Out78, NOutputs };

  struct Strip
  {
    std::atomic<int> input, output;
    std::atomic<float> level, pan;                 // level 0..1 = corsa del fader; pan -1..1
    std::atomic<float> send[Sends];                // 0..1, stessa scala del fader
    std::atomic<bool> pre[Sends];                  // mandata presa prima del fader (solo canali)
    std::atomic<bool> mute, solo;
    // Automazioni: coprono level, pan, mandate e muto (nell'ordine di seq::MixValue) senza cambiarli; Free = nessuna
    enum { NOver = 7 };
    static constexpr float Free = -9;
    std::atomic<float> over[NOver];
    float now(int k) const { const float o = over[k]; return o > Free ? o : k == 0 ? (float)level : k == 1 ? (float)pan : k == 6 ? (mute ? 1.0f : 0.0f) : (float)send[k - 2]; }
    bool muted() const { return now(6) > 0.5f; }
    std::atomic<float> peakL, peakR;               // massimo dall'ultima lettura
  };

  class Mixer
  {
  public:
    Mixer();
    Strip strip[Strips];
    fx::Rack rack[Strips];                         // effetti, prima del fader
    std::atomic<bool> dirty;
    std::atomic<int> tap;                          // canale, ritorno, submix o master da registrare, dopo il fader; -1 = nessuno

    std::atomic<int> moves[Strips];                // volte che il fader si e' mosso, e lo scatto piu' grande, dall'ultima lettura
    std::atomic<float> jump[Strips];
    std::atomic<int> still{0};                     // blocchi passati dall'ultimo suono uscito dal master

    static const float Unity;                      // posizione del fader a 0 dB
    static float dB(float position);               // sotto -90 = silenzio
    static float gain(float position);
    static bool stereo(int input) { return input == Er12 || input == Er34 || input == InLR; }
    static bool allowed(int strip, int output);    // niente giri: i submix non vanno in altri submix

    void automate(int strip, int what, float value);   // valore 0..1, -1 = torna libero
    void automateFx(int strip, int slot, int param, float value);
    int fxSteps(int strip, int slot, int param) const { const int t = rack[strip].slot[slot].type; return param < fx::info(t).params ? fx::steps(t, param) : 0; }
    void reset();
    bool save(const char *path);
    bool load(const char *path);                   // file mancante o rovinato: non cambia nulla

    // thread audio. er: 4 canali intercalati; in: ingressi fisici L e R; click: metronomo
    void process(const float *er, const float *inL, const float *inR, const float *click, int frames, const float *(*drum)[2] = 0) { begin(inL, inR, frames, drum); end(er, click); }
    // Lo stesso in due tempi, perche' altri core possano aiutare: begin (puo' farlo un altro thread), poi serve() da chi vuole, intanto che l'ER-301
    // suona; end dal thread audio, che finisce il lavoro rimasto. Gli effetti di ogni canale si calcolano a parte; le somme si fanno sempre
    // nello stesso ordine: il risultato e' identico, bit per bit, con uno o piu' core.
    void begin(const float *inL, const float *inR, int frames, const float *(*drum)[2]);
    void serve();                                  // prende canali finche' ce ne sono; quelli che ascoltano l'ER-301 aspettano end()
    void end(const float *er, const float *click);
    // drum: 72 bus stereo del campionatore (64 canali, master, 4 submix, 3 uscite), 0 = zitto
    const float *out(int c) const { return out_[c]; }
    const float *sendBus(int s, int side) const { return send_[s][side]; }
    void listen(const float *l, const float *r, float gain) { mon_[0] = l, mon_[1] = r, monTo_ = gain; }   // prima di process(), dal thread audio
    const float *tapBus(int side) const { return tap_[side]; }
    bool printing = false;                         // esportazione: il master dopo il fader, senza metronomo, al livello delle uscite
    const float *print(int side) const { return print_[side]; }
    int looking = -1;                              // analisi: un punto qualsiasi, dopo il fader
    const float *look(int side) const { return look_[side]; }
    const float *erIn(int c) const { return er_[c]; }
    const float *subBus(int s, int side) const { return sub_[s][side]; }

    static const float ErScale;                    // le uscite dell'ER-301 entrano a meta' livello, come prima del mixer

  private:
    float out_[Outs][MaxFrames], send_[Sends][2][MaxFrames], sub_[Subs][2][MaxFrames], master_[2][MaxFrames];
    float er_[4][MaxFrames], drumIn_[2][MaxFrames], print_[2][MaxFrames], look_[2][MaxFrames], tap_[2][MaxFrames];
    int tapNow_;
    const float *mon_[2] = {0, 0};
    float monAt_ = 0, monTo_ = 0;
    // Fader, pan e mandate non saltano: due passi morbidi in fila, una curva a S di circa 15 ms. Il muto invece resta netto
    struct Ease { float a = -1, b = -1; float go(float to, float k, bool now)
    {
      if (now || a < 0) return a = b = to;           // la prima volta si parte gia' al proprio posto
      a += (to - a) * k, b += (a - b) * k;
      if (fabsf(to - a) < 1e-5f && fabsf(to - b) < 1e-5f) a = b = to;
      return b;
    } };
    struct Eased { Ease level[2], side[2], send[Sends]; } ease_[Strips + Channels];
    float was_[Strips + Channels][2], wasSend_[Strips + Channels][Sends][2];   // in fondo: il campionatore sui canali
    bool drumOn_[Channels];
    float key_[Strips][2][MaxFrames];   // segnale verso gli effetti; i punti presi come sidechain, prima del fader
    bool keyed_[Strips], racked_[Strips], late_[Strips];
    // Il lavoro di un blocco
    struct Lane { float s[2][MaxFrames]; bool mono, awake; char far[62]; };   // far: due core non scrivono mai nella stessa riga di cache
    Lane lane_[Strips];                            // il segnale di ogni punto con effetti, dopo gli effetti
    int n_, input_[Strips], order_[Strips], todo_[Strips], todos_;     // order_: i canali nell'ordine di sempre; todo_: i lavori di questo giro
    bool active_[Strips], soloing_;
    float seen_[Strips];
    uint32_t before_[Strips][3];                   // chi deve aver finito prima (sidechain)
    const float *inL_, *inR_, *drum_[Channels + 8][2];
    bool drums_;
    std::atomic<bool> claimed_[Strips], done_[Strips], erReady_;
    void source(int i, const float *&l, const float *&r) const;
    bool ready(int i) const;
    void prepare(int i);
    void channel(int i);
    void depend(int first, int count);
    void groups(int first, int count, float (*bus)[2][MaxFrames]);
    static void help(void *m) { ((Mixer *)m)->serve(); }
    float *target(int output, int side);
    void run(int i, const float *l, const float *r, bool mono, bool audible, int n, int memory = -1, bool fresh = false);
  };
}
