// Da 48000 a 44100 Hz e ritorno, stereo: per la MPC One, il cui driver audio accetta solo 44100.
// Filtro a fasi, 64 punti, finestra di Kaiser: piatto fino a 20 kHz, oltre 80 dB sotto dove si specchierebbe.
#pragma once
#include <math.h>
#include <string.h>
#include <vector>

class Resample
{
public:
  enum { Taps = 64, Room = 2048 };
  void set(int from, int to)
  {
    int a = from, b = to;
    while (b) { const int t = a % b; a = b; b = t; }
    up = to / a, down = from / a, phase = 0;
    table.assign(up * Taps, 0);
    const double pi = 3.14159265358979, cut = 22050.0 / from, beta = 8.0;
    for (int p = 0; p < up; p++)
    {
      double sum = 0;
      for (int k = 0; k < Taps; k++)
      {
        const double x = k - (Taps / 2 - 1) - (double)p / up, r = (x) / (Taps / 2), y = 2 * cut * x;
        const double v = fabs(r) >= 1 ? 0 : (fabs(y) < 1e-12 ? 1 : sin(pi * y) / (pi * y)) * bessel(beta * sqrt(1 - r * r)) / bessel(beta);
        table[p * Taps + k] = (float)v, sum += v;
      }
      for (int k = 0; k < Taps; k++)
        table[p * Taps + k] /= (float)sum;
    }
    clear();
  }
  void clear() { memset(line, 0, sizeof line); have = Taps - 1; phase = 0; }
  int space() const { return Room - have; }
  void push(float l, float r) { if (have < Room) line[0][have] = l, line[1][have++] = r; }
  // Rende fino a max campioni, quanti ne permette cio' che e' entrato
  int pull(float *l, float *r, int max)
  {
    int n = 0, at = 0;
    while (n < max && at + Taps <= have)
    {
      const float *t = &table[phase * Taps], *a = line[0] + at, *b = line[1] + at;
      float x = 0, y = 0;
      for (int k = 0; k < Taps; k++)
        x += a[k] * t[k], y += b[k] * t[k];
      l[n] = x, r[n++] = y;
      phase += down;
      at += phase / up;
      phase %= up;
    }
    if (at)
    {
      if (at > have) at = have;
      memmove(line[0], line[0] + at, (have - at) * sizeof(float));
      memmove(line[1], line[1] + at, (have - at) * sizeof(float));
      have -= at;
    }
    return n;
  }

private:
  static double bessel(double x) { double s = 1, t = 1; for (int i = 1; i < 40; i++) t *= x / (2 * i) * (x / (2 * i)), s += t; return s; }
  int up = 1, down = 1, phase = 0, have = 0;
  std::vector<float> table;
  float line[2][Room];
};
