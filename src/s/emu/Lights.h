// Luci dei tasti del pannello. Il pannello scarta le raffiche, soprattutto appena acceso: se ne mandano poche per volta, e quelle gia'
// mandate si ripetono una alla volta, in giro continuo. Cosi' una luce persa si rimette a posto da sola in un paio di secondi.
#pragma once
#include <stdint.h>
#include <string.h>

namespace emu
{
  struct Lights
  {
    enum { AtOnce = 3, Again = 60 };                 // quante novita' per giro (20 ms); ogni quanti ms si ripete una luce
    int8_t sent[128];                                // -1 = mai mandata
    int left = 0, turn = 0;
    uint32_t last = 0;
    Lights() { forget(); }
    void forget() { memset(sent, -1, sizeof sent); }
    void begin() { left = AtOnce; }
    template <class Send> void set(int n, int v, Send send)
    {
      if (sent[n] == v || left <= 0) return;         // chi non ci sta aspetta il giro dopo
      left--, sent[n] = v, send(n, v);
    }
    // A fine giro, se non c'erano novita'
    template <class Send> void repeat(uint32_t now, Send send)
    {
      if (left < AtOnce || now - last < Again) return;
      last = now;
      for (int i = 0; i < 128; i++)
        if (sent[turn = (turn + 1) & 127] >= 0) { send(turn, sent[turn]); return; }
    }
  };
}
