// Akai Force: ogni tasto fa quello del tasto MPC corrispondente, e il quadrato 4x4 in basso a sinistra fa i 16 pad.
// Scelta dei tasti di Bank Side Leopards (https://www.instagram.com/banksideleopards/), che ha cominciato la versione per la Force. I numeri sono quelli dell'SDK di Akai (controller-mode-midi, MIT);
// pad, Q-Link, rotella, luci e scheda audio sono verificati sul rapporto della sua Force (31/12/2026).
#pragma once
#include <stdint.h>

namespace emu
{
  namespace force
  {
    static const uint8_t keys[][2] = {               // {Force, MPC}
        {0x31, 0x31}, {0x43, 0x43}, {0x49, 0x49}, {0x51, 0x51}, {0x52, 0x52}, {0x35, 0x35}, {0x36, 0x36}, {0x37, 0x37}, {0x7A, 0x7A},   // SHIFT UNDO REC STOP PLAY TAP + - COPY
        {0x01, 0x6F}, {0x02, 0x7B}, {0x05, 0x34}, {0x26, 0x09}, {0x5B, 0x2B}, {0x23, 0x32}, {0x24, 0x7D}, {0x25, 0x02}, {0x0B, 0x03},   // KNOBS MENU MASTER ERASE MUTE LOAD SAVE EDIT MIXER
        {0x75, 0x29}, {0x76, 0x0B}, {0x04, 0x05}, {0x09, 0x2A}, {0x74, 0x50}, {0x03, 0x53},                                             // STEP SEQ, ARP, NOTE, CLIP, LAUNCH, MATRIX
        {0x38, 0x23}, {0x39, 0x24}, {0x3A, 0x25}, {0x3B, 0x26}, {0x3C, 0x27}, {0x3D, 0x28}, {0x3E, 0x08}, {0x3F, 0x06},                 // scene 1-8
        {0x7C, 0x4B}, {0x70, 0x38}, {0x72, 0x38}, {0x71, 0x39}, {0x73, 0x39}};                                                          // ASSIGN B, frecce

    static inline int toMpc(int note)                // -1 = tasto che non usiamo
    {
      if (note >= 0x53 && note <= 0x5A) return note + 1;      // dita sugli otto Q-Link
      for (auto &k : keys) if (k[0] == note) return k[1];
      return -1;
    }
    static inline int fromMpc(int note)
    {
      for (auto &k : keys) if (k[1] == note) return k[0];
      return -1;
    }
    static inline int pad(int note)                  // 0-15, o -1: fuori dal quadrato
    {
      const int n = note - 0x36;                     // 64 pad, 8 per riga, dal basso
      return n >= 0 && n < 32 && n % 8 < 4 ? n / 8 * 4 + n % 8 : -1;
    }
    static inline int light(int pad) { return pad / 4 * 8 + pad % 4; }
  }
}
