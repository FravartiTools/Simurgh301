#include <od/scale/Scale.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace tune
{
  static std::string trim(std::string s)
  {
    while (!s.empty() && (unsigned char)s.back() <= 32) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (unsigned char)s[i] <= 32) i++;
    return s.substr(i);
  }
  static std::string stem(const std::string &path)
  {
    const size_t a = path.rfind('/');
    std::string n = a == std::string::npos ? path : path.substr(a + 1);
    const size_t d = n.rfind('.');
    return d == std::string::npos || !d ? n : n.substr(0, d);
  }
  static bool readFile(const std::string &path, std::string &text)
  {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char b[4096];
    size_t n;
    while (text.size() < 1 << 20 && (n = fread(b, 1, sizeof b, f)) > 0) text.append(b, n);
    fclose(f);
    return true;
  }
  // Le righe che contano: senza commenti. "description" puo' essere vuota, le altre no
  static bool line(const std::string &t, size_t &at, std::string &out, bool blankOk)
  {
    while (at < t.size())
    {
      size_t e = t.find_first_of("\r\n", at);
      if (e == std::string::npos) e = t.size();
      out = t.substr(at, e - at);
      at = e < t.size() && t[e] == '\r' && e + 1 < t.size() && t[e + 1] == '\n' ? e + 2 : e + 1;
      if (!out.empty() && out[0] == '!') continue;
      out = trim(out);
      if (out.empty() && !blankOk) continue;
      return true;
    }
    return false;
  }
  static bool fail(std::string *why, const char *t) { if (why) *why = t; return false; }

  // Con il punto sono centesimi, altrimenti un rapporto o un intero. Dopo il numero puo' esserci qualsiasi cosa
  static bool pitch(const std::string &s, double &cents)
  {
    const size_t n = s.find_first_of(" \t");
    std::string v = s.substr(0, n);
    if (n != std::string::npos)                      // "3 / 2"
    {
      const std::string rest = trim(s.substr(n));
      if (!rest.empty() && rest[0] == '/') v += "/" + trim(rest.substr(1));
      else if (!v.empty() && v.back() == '/') v += rest;
    }
    if (v.empty()) return false;
    const char *p = v.c_str();
    char *e;
    const double a = strtod(p, &e);
    if (e == p) return false;
    if (v.find('.') < (size_t)(e - p)) { cents = a; return fabs(a) < 1e5; }
    double b = 1;
    if (*e == '/') { const char *q = e + 1; b = strtod(q, &e); if (e == q) return false; }
    if (!(a > 0) || !(b > 0)) return false;
    cents = 1200 * log2(a / b);
    return true;
  }

  bool Scale::parse(const std::string &t, std::string *why)
  {
    size_t at = 0;
    std::string s, info;
    if (t.compare(0, 3, "\xEF\xBB\xBF") == 0) at = 3;
    if (!line(t, at, info, true) || !line(t, at, s, false)) return fail(why, "NOT A SCALA FILE");
    char *e;
    const long n = strtol(s.c_str(), &e, 10);
    if (e == s.c_str() || n < 0) return fail(why, "NOT A SCALA FILE");
    if (n > 1024) return fail(why, "TOO MANY NOTES");
    std::vector<double> v;
    for (long i = 0; i < n; i++)
    {
      double c;
      if (!line(t, at, s, false)) return fail(why, "NOTES ARE MISSING");
      if (!pitch(s, c)) return fail(why, "A NOTE CANNOT BE READ");
      v.push_back(c);
    }
    if (v.empty()) v.push_back(1200);
    about.clear();
    for (char c : info) if ((unsigned char)c >= 32) about += c;
    cents.swap(v);
    return true;
  }
  bool Scale::read(const std::string &path, std::string *why)
  {
    std::string t;
    if (!readFile(path, t)) return fail(why, "THE FILE CANNOT BE READ");
    if (!parse(t, why)) return false;
    name = stem(path);
    return true;
  }
  bool Scale::lastIsTop() const
  {
    for (double c : cents) if (c > cents.back() + 1e-6) return false;
    return !cents.empty() && cents.back() > 0;
  }

  bool Map::parse(const std::string &t, std::string *why)
  {
    size_t at = 0;
    std::string s;
    double v[7];
    for (double &x : v)
    {
      char *e;
      if (!line(t, at, s, false)) return fail(why, "NOT A KEYBOARD MAP");
      x = strtod(s.c_str(), &e);
      if (e == s.c_str()) return fail(why, "NOT A KEYBOARD MAP");
    }
    if (v[0] < 0 || v[0] > 1024 || !(v[5] > 0)) return fail(why, "NOT A KEYBOARD MAP");
    size = (int)v[0], low = (int)v[1], high = (int)v[2], middle = (int)v[3], reference = (int)v[4], hertz = v[5], octave = (int)v[6];
    key.assign(size, -1);                            // le righe che mancano sono tasti vuoti
    for (int i = 0; i < size && line(t, at, s, false); i++)
      if (s[0] != 'x' && s[0] != 'X') key[i] = std::max(0, atoi(s.c_str()));
    return true;
  }
  bool Map::read(const std::string &path, std::string *why)
  {
    std::string t;
    if (!readFile(path, t)) return fail(why, "THE FILE CANNOT BE READ");
    if (!parse(t, why)) return false;
    name = stem(path);
    return true;
  }

  static Scale make(const char *name, const char *about, std::vector<double> c) { Scale s; s.name = name, s.about = about, s.cents.swap(c); return s; }
  static Scale steps(const char *name, const char *about, const char *semis)
  {
    std::vector<double> c;
    for (const char *p = semis; *p;) { char *e; c.push_back(100 * strtol(p, &e, 10)); p = e; while (*p == ' ') p++; }
    return make(name, about, c);
  }
  static Scale equal(const char *name, const char *about, int n, double period = 1200)
  {
    std::vector<double> c;
    for (int i = 1; i <= n; i++) c.push_back(period * i / n);
    return make(name, about, c);
  }
  static Scale just(const char *name, const char *about, const char *ratios)
  {
    std::vector<double> c;
    for (const char *p = ratios; *p;) { char *e; const double a = strtod(p, &e), b = strtod(e + 1, &e); c.push_back(1200 * log2(a / b)); p = e; while (*p == ' ') p++; }
    return make(name, about, c);
  }
  const std::vector<Scale> &builtin()
  {
    static const std::vector<Scale> v = {
      equal("12 EQUAL", "The usual twelve notes", 12),
      steps("MAJOR", "Ionian", "2 4 5 7 9 11 12"), steps("MINOR", "Natural minor, aeolian", "2 3 5 7 8 10 12"),
      steps("HARMONIC MINOR", "", "2 3 5 7 8 11 12"), steps("MELODIC MINOR", "Ascending, also called jazz minor", "2 3 5 7 9 11 12"),
      steps("DORIAN", "", "2 3 5 7 9 10 12"), steps("PHRYGIAN", "", "1 3 5 7 8 10 12"), steps("LYDIAN", "", "2 4 6 7 9 11 12"),
      steps("MIXOLYDIAN", "", "2 4 5 7 9 10 12"), steps("LOCRIAN", "", "1 3 5 6 8 10 12"),
      steps("MAJOR PENTATONIC", "", "2 4 7 9 12"), steps("MINOR PENTATONIC", "", "3 5 7 10 12"), steps("BLUES", "", "3 5 6 7 10 12"),
      steps("PHRYGIAN DOMINANT", "Close to maqam hijaz", "1 4 5 7 8 10 12"), steps("DOUBLE HARMONIC", "Close to maqam hijaz kar", "1 4 5 7 8 11 12"),
      steps("HUNGARIAN MINOR", "", "2 3 6 7 8 11 12"), steps("HIRAJOSHI", "", "2 3 7 8 12"), steps("IN SEN", "", "1 5 7 10 12"),
      steps("WHOLE TONE", "", "2 4 6 8 10 12"), steps("DIMINISHED", "Half step, whole step", "1 3 4 6 7 9 10 12"),
      steps("DIMINISHED 2", "Whole step, half step", "2 3 5 6 8 9 11 12"), steps("AUGMENTED", "", "3 4 7 8 11 12"),
      just("JUST 12", "Five limit just intonation", "16/15 9/8 6/5 5/4 4/3 45/32 3/2 8/5 5/3 9/5 15/8 2/1"),
      just("JUST MAJOR", "Pure thirds and fifths", "9/8 5/4 4/3 3/2 5/3 15/8 2/1"),
      just("PYTHAGOREAN 12", "Only pure fifths", "256/243 9/8 32/27 81/64 4/3 729/512 3/2 128/81 27/16 16/9 243/128 2/1"),
      make("MEANTONE", "Quarter comma: pure major thirds", {76.049, 193.157, 310.265, 386.314, 503.422, 579.471, 696.578, 772.627, 889.735, 1006.843, 1082.892, 1200}),
      just("HARMONICS 8-16", "The overtone series from 8 to 16", "9/8 10/8 11/8 12/8 13/8 14/8 15/8 16/8"),
      equal("17 EQUAL", "", 17), equal("19 EQUAL", "", 19), equal("22 EQUAL", "", 22), equal("24 EQUAL", "Quarter tones", 24), equal("31 EQUAL", "", 31),
      equal("53 EQUAL", "", 53), equal("5 EQUAL", "Close to slendro", 5), equal("7 EQUAL", "", 7),
      equal("BOHLEN-PIERCE", "13 equal parts of an octave and a fifth", 13, 1901.955)};
    return v;
  }

  // ------------------------------------------------------------- accordatura

  void Tuning::take(const Scale &s)
  {
    scale = s;
    sorted = !s.lastIsTop();
    octave = false;
    if (keys == ByMap && map.name.empty()) keys = OneByOne;
  }
  void Tuning::degrees(std::vector<double> &n, double &period) const
  {
    n.assign(1, 0);
    n.insert(n.end(), scale.cents.begin(), scale.cents.end());
    if (octave)
    {
      // Tutte le note del file dentro un'ottava; quelle che cadono sulla prima non servono due volte
      period = 1200;
      for (double &c : n) c -= 1200 * floor(c / 1200 + 1e-6);
      for (size_t i = n.size(); i-- > 1;) if (fabs(n[i]) < 0.01) n.erase(n.begin() + i);
      if (sorted) std::sort(n.begin(), n.end());
      return;
    }
    if (sorted)
    {
      std::sort(n.begin(), n.end());
      const double low = n[0];
      for (double &c : n) c -= low;
      for (size_t i = n.size(); i-- > 1;) if (n[i] - n[i - 1] < 0.01) n.erase(n.begin() + i);
    }
    period = n.back();
    if (n.size() > 1) n.pop_back();
    if (!(period > 0.01)) period = 1200;
  }
  int Tuning::count() const { std::vector<double> n; double p; degrees(n, p); return (int)n.size(); }
  static int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
  static double at(const std::vector<double> &n, double period, int d) { const int o = floorDiv(d, (int)n.size()); return n[d - o * n.size()] + o * period; }

  void Tuning::table(float *out) const
  {
    std::vector<double> n;
    double period;
    degrees(n, period);
    if (keys == ByMap)
    {
      auto grade = [&](int k, int &d) {
        const int i = k - map.middle;
        if (!map.size) { d = i; return true; }
        const int o = floorDiv(i, map.size), g = map.key[i - o * map.size];
        d = (g < 0 ? 0 : g) + o * (map.octave > 0 ? map.octave : (int)n.size());
        return g >= 0;
      };
      int d;
      grade(map.reference, d);
      const double shift = 69 + 12 * log2(map.hertz / 440) - at(n, period, d) / 100 + fine / 100;
      for (int k = 0; k < 128; k++)
        out[k] = k < map.low || k > map.high || !grade(k, d) ? Mute : (float)(at(n, period, d) / 100 + shift);
    }
    else
      for (int k = 0; k < 128; k++)
      {
        double c = 100.0 * (k - root);
        if (keys == OneByOne) c = at(n, period, k - root);
        else
        {
          double best = 1e9, to = c;
          for (double g : n)
            for (int o = -1; o <= 1; o++)
            {
              const double q = g + (floor((c - g) / period + 0.5) + o) * period;
              if (fabs(q - c) < best - 1e-6) best = fabs(q - c), to = q;
            }
          c = to;
        }
        out[k] = (float)(root + (c + fine) / 100);
      }
    // Cio' che nessuno potrebbe sentire si tace, invece di suonare a caso
    for (int k = 0; k < 128; k++)
      if (out[k] != Mute && !(out[k] > -24 && out[k] < 152)) out[k] = Mute;
  }
  int Tuning::degree(int k) const
  {
    if (keys != OneByOne) return -1;
    const int n = count();
    return k - root - n * floorDiv(k - root, n);
  }
  bool Tuning::plain() const
  {
    if (fine || (keys == ByMap)) return false;
    float p[128];
    table(p);
    for (int k = 0; k < 128; k++) if (fabsf(p[k] - k) > 1e-4f) return false;
    return true;
  }

  // -------------------------------------------------------------------- file

  const Tuning &Book::of(int p) const
  {
    const auto i = own_.find(p);
    if (i != own_.end()) return i->second;
    const auto k = keys_.find(p);
    if (k == keys_.end() || k->second == main_.keys) return main_;
    auto s = seen_.find(p);
    if (s == seen_.end()) s = seen_.insert(std::make_pair(p, main_)).first, s->second.keys = k->second;
    return s->second;
  }
  void Book::setOwn(int p, bool on)
  {
    if (on == own(p)) return;
    if (on) { const Tuning t = of(p); own_[p] = t; }
    else own_.erase(p);
    dirty = true;
  }
  void Book::set(int p, const Tuning &t)
  {
    dirty = true;
    if (own(p)) { own_[p] = t; return; }
    const int keys = main_.keys, mine = t.keys;
    main_ = t;
    main_.keys = keys;
    if (mine == keys) keys_.erase(p);
    else keys_[p] = mine;
    seen_.clear();
  }
  void Book::mapAll() { if (!main_.map.name.empty()) main_.keys = Tuning::ByMap, keys_.clear(), seen_.clear(), dirty = true; }
  void Book::clear() { main_ = Tuning(), own_.clear(), keys_.clear(), seen_.clear(), dirty = true; }
  // La scala intera sta nel progetto: funziona anche dove quel file .scl non c'e'
  bool Book::save(const char *path)
  {
    dirty = false;
    std::string o = "SCALES 2\n";
    char b[200];
    auto put = [&](const Tuning &t) {
      snprintf(b, sizeof b, "%d %.2f %d %d %d\n", t.root, t.fine, t.keys, t.sorted, t.octave);
      o += b;
      o += "name " + t.scale.name + "\nabout " + t.scale.about + "\nnotes";
      for (double c : t.scale.cents) snprintf(b, sizeof b, " %.5f", c), o += b;
      o += "\n";
      if (!t.map.name.empty())
      {
        snprintf(b, sizeof b, "map %d %d %d %d %d %.6f %d\n", t.map.size, t.map.low, t.map.high, t.map.middle, t.map.reference, t.map.hertz, t.map.octave);
        o += b;
        o += "mapname " + t.map.name + "\nmapkeys";
        for (int k : t.map.key) o += " " + std::to_string(k);
        o += "\n";
      }
    };
    o += "project ", put(main_);
    for (auto &k : keys_) o += "keys " + std::to_string(k.first) + " " + std::to_string(k.second) + "\n";
    for (auto &i : own_) o += "program " + std::to_string(i.first) + " ", put(i.second);
    o += "end\n";
    const std::string tmp = std::string(path) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    bool ok = f && fwrite(o.data(), 1, o.size(), f) == o.size();
    if (f) ok = !fclose(f) && ok;
    if (ok) { remove(path); ok = !rename(tmp.c_str(), path); }
    if (!ok) dirty = true;
    return ok;
  }
  bool Book::load(const char *path)
  {
    clear();
    dirty = false;
    std::string text;
    if (!readFile(path, text)) return false;
    size_t at = 0;
    Tuning *t = 0;
    bool head = false;
    while (at < text.size())
    {
      size_t e = text.find('\n', at);
      if (e == std::string::npos) e = text.size();
      const std::string l = text.substr(at, e - at);
      at = e + 1;
      int p, r, k, s, o, a, b, c, d;
      float f;
      double h;
      auto numbers = [&](size_t from) { std::vector<double> v; const char *q = l.c_str() + from; char *z; for (double x = strtod(q, &z); z != q && v.size() < 1024; x = strtod(q, &z)) v.push_back(x), q = z; return v; };
      if (l == "SCALES 1" || l == "SCALES 2") head = true;   // nella prima ogni program aveva la sua
      else if (!head) return false;
      else if (sscanf(l.c_str(), "program %d %d %f %d %d %d", &p, &r, &f, &k, &s, &o) == 6)
      {
        t = &own_[p];
        t->root = std::min(std::max(r, 0), 127), t->fine = f >= -100 && f <= 100 ? f : 0, t->keys = k >= 0 && k < Tuning::NKeys ? k : 0, t->sorted = s != 0, t->octave = o != 0;
      }
      else if (sscanf(l.c_str(), "project %d %f %d %d %d", &r, &f, &k, &s, &o) == 5)
      {
        t = &main_;
        t->root = std::min(std::max(r, 0), 127), t->fine = f >= -100 && f <= 100 ? f : 0, t->keys = k >= 0 && k < Tuning::NKeys ? k : 0, t->sorted = s != 0, t->octave = o != 0;
      }
      else if (sscanf(l.c_str(), "keys %d %d", &p, &k) == 2 && k >= 0 && k < Tuning::NKeys) keys_[p] = k;
      else if (!t) continue;
      else if (!l.compare(0, 5, "name ")) t->scale.name = l.substr(5);
      else if (!l.compare(0, 6, "about ")) t->scale.about = l.substr(6);
      else if (!l.compare(0, 6, "notes ")) { const std::vector<double> v = numbers(6); if (!v.empty()) t->scale.cents = v; }
      else if (!l.compare(0, 8, "mapname ")) t->map.name = l.substr(8);
      else if (!l.compare(0, 8, "mapkeys ")) { t->map.key.clear(); for (double x : numbers(8)) t->map.key.push_back((int)x); t->map.key.resize(t->map.size, -1); }
      else if (sscanf(l.c_str(), "map %d %d %d %d %d %lf %d", &r, &a, &b, &c, &d, &h, &o) == 7 && r >= 0 && r <= 1024 && h > 0)
        t->map.size = r, t->map.low = a, t->map.high = b, t->map.middle = c, t->map.reference = d, t->map.hertz = h, t->map.octave = o, t->map.key.assign(r, -1);
    }
    auto check = [](Tuning &t) { const bool ok = !t.map.name.empty() && (int)t.map.key.size() == t.map.size; if (!ok) { t.map = Map(); if (t.keys == Tuning::ByMap) t.keys = 0; } return ok; };
    for (auto &i : own_) check(i.second);
    if (!check(main_)) for (auto i = keys_.begin(); i != keys_.end();) i->second == Tuning::ByMap ? i = keys_.erase(i) : ++i;
    return head;
  }
}
