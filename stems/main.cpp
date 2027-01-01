// simurgh-stems: un programma a parte, che Simurgh301 avvia quando serve. Cosi' la memoria torna libera appena finisce, si puo' fermare in
// ogni momento, e se qualcosa va storto qui la musica non se ne accorge. Per cambiare rete si cambia questo programma: il dialogo resta.
//   simurgh-stems suono canali velocita' fotogrammi modello uscita      (float grezzi; scrive uscita.0 .. uscita.3: drums, bass, other, vocals)
//   scrive:  "P 0.123" quanto e' fatto   "E testo" errore   "D" finito
//   legge:   "f" tutti i core che puo' (mai l'1, che e' dell'audio)   "l" solo il core 0   "g" solo il core 0, e a meta' del tempo.   Se chi l'ha avviato sparisce, smette
#include "Scnet.h"
#include <dirent.h>
#include <new>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <thread>
#include <unistd.h>

int main(int n, char **v)
{
  if (n != 7) return 2;
  for (int i = 3; i < 1024; i++) close(i);           // la scheda audio e il resto di chi ci ha avviato: qui non servono
  for (int i = 1; i < 32; i++) if (i != SIGKILL && i != SIGSTOP) signal(i, SIG_DFL);
  sigset_t none; sigemptyset(&none), sigprocmask(SIG_SETMASK, &none, 0);
  setvbuf(stdout, 0, _IOLBF, 0);
  sched_param sp; memset(&sp, 0, sizeof sp); sched_setscheduler(0, SCHED_OTHER, &sp);
  setpriority(PRIO_PROCESS, 0, 19);
  if (FILE *f = fopen("/proc/self/oom_score_adj", "w")) fputs("1000", f), fclose(f);      // se manca memoria si ferma questo, non Simurgh301
  const int cores = (int)sysconf(_SC_NPROCESSORS_ONLN);
  stems::Job job;
  job.threads = cores >= 4 ? 3 : cores > 1 ? 2 : 1;
  if (cores >= 4) stems::allCores(), stems::onCores({0, 2, 3});
  stems::use(stems::ways() > 1 ? 1 : 0);
  std::thread([] { char c; while (read(0, &c, 1) == 1) stems::gentle = c == 'g', stems::allowed = c == 'f' ? 99 : 1; _exit(3); }).detach();
  stems::Audio in, out[stems::Parts];
  in.channels = atoi(v[2]), in.rate = atoi(v[3]), in.frames = atoi(v[4]);
  if (in.channels < 1 || in.channels > 2 || in.rate < 1000 || in.frames < 1) return 2;
  auto fail = [](const char *t) { printf("E %s\n", t); fflush(stdout); _exit(1); };
  try
  {
    in.x.resize((size_t)in.frames * in.channels);
    FILE *f = fopen(v[1], "rb");
    if (!f || fread(in.x.data(), 4, in.x.size(), f) != in.x.size()) fail("CANNOT READ THE SOUND");
    fclose(f);
    unlink(v[1]);
    job.model = v[5];
    job.go = [](double x) { printf("P %.4f\n", x); return true; };
    if (!stems::split(in, out, job)) fail(job.error.c_str());
  }
  catch (const std::bad_alloc &) { fail("NOT ENOUGH MEMORY"); }
  for (int p = 0; p < stems::Parts; p++)
  {
    FILE *f = fopen((std::string(v[6]) + "." + std::to_string(p)).c_str(), "wb");
    const bool ok = f && fwrite(out[p].x.data(), 4, out[p].x.size(), f) == out[p].x.size();
    if (!f || fclose(f) || !ok) fail("NOT ENOUGH MEMORY");
    std::vector<float>().swap(out[p].x);
  }
  printf("D %.1f\n", job.net + job.rest), fflush(stdout);
  _exit(0);
}
