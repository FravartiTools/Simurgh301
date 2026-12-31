// I dischi interni di Akai si vedono, ma in sola lettura:  boot --guard <cartella dell'app> programma argomenti...
// Il divieto lo mette Linux, in una vista dei dischi che vale solo per il programma: vale anche per l'ER-301 e i suoi pacchetti.
// Per il resto della macchina non cambia niente, e quando il programma si chiude la vista sparisce da sola.
// Le chiavette collegate dopo l'avvio si vedono lo stesso (MS_SLAVE).
#pragma once
#include <errno.h>
#include <limits.h>
#include <sched.h>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <vector>

struct Guard
{
  struct Mount { std::string dev, at; };
  static std::string plain(const char *s)           // \040 = spazio
  {
    std::string o;
    for (; *s; s++)
      if (*s == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] && s[3]) o += (char)((s[1] - '0') << 6 | (s[2] - '0') << 3 | (s[3] - '0')), s += 3;
      else o += *s;
    return o;
  }
  static std::vector<Mount> mounts()
  {
    std::vector<Mount> v;
    if (FILE *f = fopen("/proc/self/mountinfo", "r"))
    {
      char *line = 0;
      size_t cap = 0;
      while (getline(&line, &cap, f) > 0)
      {
        std::vector<char> dev(strlen(line) + 1), at(strlen(line) + 1);
        if (sscanf(line, "%*s %*s %s %*s %s", dev.data(), at.data()) == 2) v.push_back({dev.data(), plain(at.data())});
      }
      free(line), fclose(f);
    }
    return v;
  }
  static bool akai(const std::string &at, const std::string &media)
  {
    if (at.compare(0, media.size() + 1, media + "/")) return false;
    const std::string n = at.substr(media.size() + 1);
    return !n.compare(0, 4, "acvs") || (!n.compare(0, 3, "az0") && n.find("-internal") != std::string::npos);
  }
  static bool inside(const std::string &p, const std::string &dir) { return p == dir || dir == "/" || !p.compare(0, dir.size() + 1, dir + "/"); }
  static bool locked(const std::string &at) { struct statvfs s; return !statvfs(at.c_str(), &s) && (s.f_flag & ST_RDONLY); }

  static bool lock(const char *home)
  {
    const char *m = getenv("ER301_MEDIA");
    const std::string media = m ? m : "/media";
    if (unshare(CLONE_NEWNS) || mount(0, "/", 0, MS_REC | MS_SLAVE, 0)) { printf("disks: the Akai drives are NOT locked: %s\n", strerror(errno)); return false; }
    const std::vector<Mount> all = mounts();
    std::set<std::string> dev;
    for (const Mount &i : all) if (akai(i.at, media)) dev.insert(i.dev);
    if (dev.empty()) printf("disks: no Akai drive to lock\n");
    char real[PATH_MAX];
    const std::string own = realpath(home, real) ? real : home;
    // Se l'app sta proprio su un disco interno, la sua cartella resta scrivibile: li' ci sono i progetti
    for (const Mount &i : all)
      if (dev.count(i.dev) && i.at != "/" && inside(own, i.at)) { if (mount(own.c_str(), own.c_str(), 0, MS_BIND, 0)) { printf("disks: the Akai drives are NOT locked: %s\n", strerror(errno)); return false; } break; }
    bool ok = true;
    for (const Mount &i : all)
    {
      if (!dev.count(i.dev) || locked(i.at)) continue;
      struct statvfs s;
      unsigned long keep = MS_RELATIME;
      if (!statvfs(i.at.c_str(), &s)) keep |= (s.f_flag & ST_NOSUID ? MS_NOSUID : 0) | (s.f_flag & ST_NODEV ? MS_NODEV : 0) | (s.f_flag & ST_NOEXEC ? MS_NOEXEC : 0);
      const bool good = !mount(0, i.at.c_str(), 0, MS_REMOUNT | MS_BIND | MS_RDONLY | keep, 0) && locked(i.at);
      printf("disks: %s is %s\n", i.at.c_str(), good ? "read only for this app" : "NOT locked");
      ok &= good;
    }
    // Le impostazioni della macchina (reti wifi, account) non servono: qui si vedono vuote
    std::vector<std::string> hide = {"/var/lib/connman"};
    for (const Mount &i : all) if (dev.count(i.dev) && i.at != "/") hide.push_back(i.at + "/system");
    for (const std::string &d : hide)
    {
      struct stat st;
      if (stat(d.c_str(), &st) || !S_ISDIR(st.st_mode) || inside(own, d)) continue;
      const bool good = !mount("none", d.c_str(), "tmpfs", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, "size=4k,mode=700");
      printf("disks: %s is %s\n", d.c_str(), good ? "hidden from this app" : "NOT hidden");
    }
    return ok;
  }
};
