// Gli altri core al lavoro per il thread audio. Il thread audio apre un giro (call), gli aiutanti entrano e si prendono i lavori liberi,
// lui fa la sua parte e poi chiude (dismiss), aspettando chi e' ancora dentro. Se un aiutante non arriva in tempo, il lavoro lo fa il thread audio:
// il suono non dipende mai dal fatto che qualcuno si svegli.
#pragma once
#include <atomic>
#include <stdint.h>

namespace crew
{
  enum { Max = 2 };
  int hire(int helpers = Max);                       // crea i thread, una volta; quanti ce ne sono
  int helpers();
  extern std::atomic<int> cores;                     // quanti core usare: 1 = tutto sul thread audio, come sempre
  // ---- solo thread audio
  void call(void (*work)(void *), void *what);
  void dismiss();
  // ---- chi aspetta un altro core
  void rest(int &turns);                             // turns = 0 alla prima
  // ---- misure: microsecondi da quando sono state lette
  struct Log { float busy[Max]; float wake, wakeMax; int calls, missed; };
  Log log();
}
