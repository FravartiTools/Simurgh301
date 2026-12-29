// Quanto costa ogni parte del suono, per il log. Poche letture dell'orologio per blocco: sull'MPC non sono gratis.
#pragma once
#include <atomic>
#include <stdint.h>
#include <string>
#include <time.h>

namespace gauge
{
  enum Part { Seq, Er, Sampler, Bezier, Fogg, Effects, Waiting, Parts };   // Sampler, Bezier ed Effects possono girare su un altro core
  extern std::atomic<int> now[Parts];                                // nanosecondi / 100 in questo blocco
  inline int64_t ns() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec; }
  struct Span
  {
    const Part to; const int64_t from;
    explicit Span(Part p) : to(p), from(ns()) {}
    ~Span() { now[to] += (int)((ns() - from) / 100); }
  };
  void begin();
  void end(float us);                                                // us: durata del blocco
  bool report(std::string &out);                                     // thread dello schermo: vero ogni 10 secondi
}
