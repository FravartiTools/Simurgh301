#include <od/mixer/Gauge.h>
#include <od/mixer/Crew.h>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace gauge
{
  std::atomic<int> now[Parts];
  static const int Window = 3750;                                    // 10 secondi
  struct Set { int blocks; double all, part[Parts]; float worst, worstPart[Parts]; };
  static Set cur, done;
  static std::atomic<bool> ready(false);
  static float length = 2667;
  static int64_t started;

  void begin() { for (auto &n : now) n.store(0, std::memory_order_relaxed); started = ns(); }
  void end(float us)
  {
    length = us;
    const float all = (ns() - started) * .001f;
    Set &s = cur;
    s.blocks++, s.all += all;
    float p[Parts];
    for (int i = 0; i < Parts; i++) p[i] = now[i].load(std::memory_order_relaxed) * .1f, s.part[i] += p[i];
    if (all > s.worst) s.worst = all, memcpy(s.worstPart, p, sizeof p);
    if (s.blocks < Window) return;
    if (!ready.load(std::memory_order_acquire)) done = s, ready.store(true, std::memory_order_release);
    memset(&s, 0, sizeof s);
  }

  static bool line(const char *path, char *b, int n)
  {
    FILE *f = fopen(path, "r");
    const bool ok = f && fgets(b, n, f);
    if (f) fclose(f);
    if (ok) b[strcspn(b, "\n")] = 0;
    return ok;
  }
  static void processors(std::string &o)
  {
    static long long was[8][2];
    char b[256], p[96];
    o += "live: cores: busy";
    if (FILE *f = fopen("/proc/stat", "r"))
    {
      while (fgets(b, sizeof b, f))
      {
        int c; long long v[8] = {0};
        if (sscanf(b, "cpu%d %lld %lld %lld %lld %lld %lld %lld %lld", &c, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7) < 5 || c > 7) continue;
        long long all = 0;
        for (long long x : v) all += x;
        const long long idle = v[3] + v[4], da = all - was[c][0], di = idle - was[c][1];
        if (was[c][0] && da > 0) snprintf(p, sizeof p, "  %d: %d%%", c, (int)(100 * (da - di) / da)), o += p;
        was[c][0] = all, was[c][1] = idle;
      }
      fclose(f);
    }
    for (int c = 0; c < 4; c++)
    {
      snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", c);
      if (line(p, b, sizeof b)) snprintf(p, sizeof p, "%s%d", c ? "/" : ", MHz ", atoi(b) / 1000), o += p;
    }
    if (line("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", b, sizeof b)) snprintf(p, sizeof p, " of %d", atoi(b) / 1000), o += p;
    if (line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", b, sizeof b)) o += std::string(" ") + b;
    for (int t = 0; t < 4; t++)
    {
      snprintf(p, sizeof p, "/sys/class/thermal/thermal_zone%d/temp", t);
      if (line(p, b, sizeof b)) snprintf(p, sizeof p, "%s%d", t ? "/" : ", temperature ", atoi(b) / 1000), o += p;
    }
    o += "\n";
  }

  bool report(std::string &o)
  {
    if (!ready.load(std::memory_order_acquire)) return false;
    const Set s = done;
    ready.store(false, std::memory_order_release);
    static const char *names[Parts] = {"sequencer", "ER-301", "sampler", "bezier", "fogg", "effects", "waiting"};
    char b[160];
    const double k = 100.0 / length / s.blocks, w = 100.0 / length;
    const crew::Log l = crew::log();
    const int cores = crew::cores > 1 ? 1 + crew::helpers() : 1;
    o.clear();
    snprintf(b, sizeof b, "live: cores: using %d, block average %.1f%%, worst %.1f%%.  Work, average and in the worst block:", cores, s.all * k, s.worst * w), o += b;
    for (int i = 0; i < Parts; i++) snprintf(b, sizeof b, "  %s %.1f %.1f", names[i], s.part[i] * k, s.worstPart[i] * w), o += b;
    o += "\n";
    if (cores > 1)
    {
      o += "live: cores: helpers busy";
      for (int i = 0; i < crew::helpers(); i++) snprintf(b, sizeof b, " %.1f%%", l.busy[i] * k), o += b;
      snprintf(b, sizeof b, ", arrived after %.1f us, at most %.1f, not needed or late %d of %d\n", l.wake, l.wakeMax, l.missed, l.calls * crew::helpers()), o += b;
    }
    static int turn = 0;
    if (turn++ % 3 == 0) processors(o);
    return true;
  }
}
