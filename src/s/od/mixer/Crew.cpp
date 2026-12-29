#include <od/mixer/Crew.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/futex.h>
#include <sched.h>
#include <sys/syscall.h>
#endif

namespace crew
{
  std::atomic<int> cores(1);
  static int count = 0;
  static std::atomic<int> bell(0), sleeping(0), inside(0);
  static std::atomic<bool> open(false);
  static void (*job)(void *) = 0;
  static void *jobFor = 0;
  static std::atomic<uint32_t> mode(0);              // come il thread audio tratta i numeri minuscoli: tutti uguali, o il suono cambierebbe
  static std::atomic<int64_t> rung(0);
  static std::atomic<int> busy[Max], wakeSum(0), wakeMax(0), entered(0), calls(0);
  static thread_local bool here = false;             // questo thread audio sta sul suo core

  static int64_t ns() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec; }
  static inline uint32_t floats()
  {
#if defined(__arm__)
    uint32_t v; __asm__ volatile("vmrs %0, fpscr" : "=r"(v)); return v & 0x07C00000;      // arrotondamento, denormali, NaN
#elif defined(__x86_64__)
    return __builtin_ia32_stmxcsr() & ~0x3Fu;
#else
    return 0;
#endif
  }
  static inline void setFloats(uint32_t v)
  {
#if defined(__arm__)
    __asm__ volatile("vmsr fpscr, %0" : : "r"(v));
#elif defined(__x86_64__)
    __builtin_ia32_ldmxcsr(v);
#endif
  }
  static inline void breathe()
  {
#if defined(__arm__) || defined(__aarch64__)
    __asm__ volatile("yield");
#elif defined(__x86_64__)
    __builtin_ia32_pause();
#endif
  }
  void rest(int &turns)
  {
    if (++turns < 8000) breathe();
    else { struct timespec t = {0, 20000}; nanosleep(&t, 0); }      // qualcosa non va per il verso giusto: si lascia respirare il core
  }

#ifdef __linux__
  static int total() { static const int n = (int)sysconf(_SC_NPROCESSORS_ONLN); return n; }
  static bool pin(int core)                          // -1 = tutti
  {
    cpu_set_t s;
    CPU_ZERO(&s);
    for (int i = 0; i < total(); i++) if (core < 0 || i == core) CPU_SET(i, &s);
    return !sched_setaffinity(0, sizeof s, &s);
  }
  static void nap(int seen) { syscall(SYS_futex, (int *)&bell, FUTEX_WAIT_PRIVATE, seen, (void *)0, (void *)0, 0); }
  static void ring() { syscall(SYS_futex, (int *)&bell, FUTEX_WAKE_PRIVATE, Max, (void *)0, (void *)0, 0); }
  static void urgent() { struct sched_param sp; memset(&sp, 0, sizeof sp), sp.sched_priority = 60; pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp); }
#else
  static int total() { return 1; }
  static bool pin(int) { return true; }
  static void nap(int) { usleep(100); }
  static void ring() {}
  static void urgent() {}
#endif
  // Quattro core: 0 resta a disco, schermo, MIDI e USB; 1 e' del thread audio; 2 e 3 degli aiutanti
  static int coreOf(int who) { return total() >= 4 ? 1 + who : who; }

  static void *helper(void *p)
  {
    const int me = (int)(intptr_t)p;
    if (!pin(coreOf(me + 1))) { printf("live: cores: helper %d has no core of its own\n", me + 1); fflush(stdout); }
    urgent();
    int seen = 0;
    while (true)
    {
      // Appena finito si aspetta svegli un momento: di solito il prossimo giro arriva subito
      for (int k = 0; k < 6000 && bell.load(std::memory_order_acquire) == seen; k++) breathe();
      while (bell.load() == seen)
      {
        sleeping++;
        if (bell.load() == seen) nap(seen);
        sleeping--;
      }
      seen = bell.load();
      inside++;
      if (open.load())
      {
        const int64_t t0 = ns();
        const int us10 = (int)((t0 - rung.load(std::memory_order_relaxed)) / 100);
        entered++, wakeSum += us10;
        if (us10 > wakeMax) wakeMax = us10;
        const uint32_t m = mode.load(std::memory_order_relaxed);
        if (m != floats()) setFloats(m);
        job(jobFor);
        busy[me] += (int)((ns() - t0) / 100);
      }
      inside--;
    }
    return 0;
  }

  int hire(int n)
  {
    if (count || total() < 2) return count;
    n = n < Max ? n : (int)Max;
    if (total() < 4 && !getenv("ER301_HELPERS")) n = 1;             // nelle prove si possono forzare
    for (int i = 0; i < n; i++)
    {
      pthread_t t;
      if (pthread_create(&t, 0, helper, (void *)(intptr_t)i)) break;
      pthread_detach(t);
      count++;
    }
    return count;
  }
  int helpers() { return count; }

  void call(void (*work)(void *), void *what)
  {
    const bool many = count && cores.load(std::memory_order_relaxed) > 1;
    // Mai due thread urgenti sullo stesso core: uno aspetterebbe l'altro per sempre
    if (many != here) here = many && pin(coreOf(0)), many || pin(-1);
    if (!here) return;
    job = work, jobFor = what;
    mode.store(floats(), std::memory_order_relaxed);
    rung.store(ns(), std::memory_order_relaxed);
    calls++;
    open.store(true);
    bell++;
    if (sleeping.load()) ring();
  }
  void dismiss()
  {
    open.store(false);
    for (int k = 0; inside.load();) rest(k);
  }

  Log log()
  {
    Log l;
    for (int i = 0; i < Max; i++) l.busy[i] = busy[i].exchange(0) * .1f;
    const int n = entered.exchange(0);
    l.wake = n ? wakeSum.exchange(0) * .1f / n : 0, l.wakeMax = wakeMax.exchange(0) * .1f;
    l.calls = calls.exchange(0), l.missed = l.calls * count - n;
    return l;
  }
}
