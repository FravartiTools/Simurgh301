// Risposta dei pad: soglia, sensibilita' e curva applicate alla velocity che arriva dal pannello.
// Vale per la macchina, non per il progetto. Letto dal thread del pannello, cambiato dallo schermo.
#pragma once
#include <atomic>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

namespace emu
{
  struct PadFeel
  {
    std::atomic<int> threshold{0}, sense{100}, curve{0};   // 0-60 (su 127), 25-400 %, -100 LOG ... +100 EXP
    std::atomic<int> in[16], out[16], hits[16], last{-1};
    std::atomic<bool> dirty{false};
    std::atomic<int> panelPress{-1}, panelRelease{-1};     // letti dal pannello, solo per informazione
    PadFeel() { for (int i = 0; i < 16; i++) in[i] = out[i] = hits[i] = 0; }

    float shape(int raw) const   // 0 = sotto la soglia
    {
      int t = threshold;
      if (raw <= t)
        return 0;
      float x = (float)(raw - t) / (127 - t) * sense / 100.0f;
      if (x > 1)
        x = 1;
      x = powf(x, powf(4.0f, curve / 100.0f));
      return x < 1 / 127.0f ? 1 / 127.0f : x;
    }
    float hit(int pad, int raw)
    {
      float v = shape(raw);
      in[pad] = raw;
      out[pad] = (int)(v * 127 + 0.5f);
      hits[pad]++;
      last = pad;
      return v;
    }
    void change(std::atomic<int> &v, int d, int lo, int hi)
    {
      int n = v + d;
      v = n < lo ? lo : n > hi ? hi : n;
      dirty = true;
    }
    void reset() { threshold = 0; sense = 100; curve = 0; dirty = true; }
    void load(const char *path)
    {
      int a, b, c;
      if (FILE *f = fopen(path, "r"))
      {
        if (fscanf(f, "pads %d %d %d", &a, &b, &c) == 3 && a >= 0 && a <= 60 && b >= 25 && b <= 400 && c >= -100 && c <= 100)
          threshold = a, sense = b, curve = c;
        fclose(f);
      }
    }
    void save(const char *path)
    {
      dirty = false;
      if (FILE *f = fopen(path, "w"))
      {
        fprintf(f, "pads %d %d %d\n", (int)threshold, (int)sense, (int)curve);
        fclose(f);
      }
    }
  };
}
