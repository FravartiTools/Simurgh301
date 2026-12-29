// Program di altre macchine: Akai .xpm (MPC 2 e MPC 3), .pgm (MPC1000/2500/500 e JJOS), .akp (S5000/S6000/Z4/Z8).
// Si legge solo il testo del program: i sample restano dove sono e si caricano dopo.
#pragma once
#include <od/sampler/Kit.h>

namespace smp
{
  // I tagli non distruttivi che MPC OS e JJOS scrivono dentro il WAV
  struct Cut { int start, end, loop, loopAt, fade; };
  std::vector<Cut> cutsIn(const std::string &wav);
  bool isProgramFile(const std::string &name);     // dal nome
  // s = uno stato vuoto; ci finisce un program solo, nel primo posto dei drum o dei keygroup.
  // note = cosa non ha un corrispondente qui
  bool importProgram(const std::string &path, State &s, std::string &error, std::string &note);
}
