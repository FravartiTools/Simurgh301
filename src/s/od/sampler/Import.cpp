#include <od/sampler/Import.h>
#include <od/mixer/Mixer.h>
#include <miniz.h>
#include <algorithm>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace smp
{
  static const char *ext(const std::string &n) { const size_t k = n.rfind('.'); return k == std::string::npos ? "" : n.c_str() + k + 1; }
  bool isProgramFile(const std::string &n)
  {
    const char *e = ext(n);
    if (n[0] == '.')
      return false;
    if (!strcasecmp(e, "pgm") || !strcasecmp(e, "akp"))
      return true;
    if (strcasecmp(e, "xpm"))
      return false;
    // La MPC salva allo stesso modo anche i program senza sample
    for (const char *w : {".audio.xpm", ".midi.xpm", ".cv.xpm", ".plugin.xpm", ".clip.xpm"})
      if (n.size() > strlen(w) && !strcasecmp(n.c_str() + n.size() - strlen(w), w))
        return false;
    return true;
  }

  static float limit(float v, float lo, float hi) { return v >= lo ? std::min(v, hi) : lo; }   // anche i NaN diventano lo

  // ------------------------------------------------------------ un albero solo per XML e JSON
  struct Tree
  {
    std::string name, text;
    std::vector<Tree> kids;
    const Tree *get(const char *n) const { for (const Tree &k : kids) if (k.name == n) return &k; return 0; }
    const Tree &operator[](const char *n) const { static const Tree none; const Tree *k = get(n); return k ? *k : none; }
    explicit operator bool() const { return !text.empty() || !kids.empty(); }
    float num(float def = 0) const { if (text.empty()) return def; char *e; const float v = strtof(text.c_str(), &e); return e == text.c_str() ? yes() : v; }
    bool yes(bool def = false) const { return text.empty() ? def : !strcasecmp(text.c_str(), "true") || text == "1"; }
  };
  static void utf8(std::string &o, unsigned c)
  {
    if (c < 0x80) o += (char)c;
    else if (c < 0x800) o += (char)(0xC0 | c >> 6), o += (char)(0x80 | (c & 63));
    else o += (char)(0xE0 | (c >> 12 & 15)), o += (char)(0x80 | (c >> 6 & 63)), o += (char)(0x80 | (c & 63));
  }
  static std::string plain(const char *p, const char *e)
  {
    std::string o;
    while (p < e)
    {
      const char *q = *p == '&' ? (const char *)memchr(p, ';', std::min<size_t>(e - p, 12)) : 0;
      if (!q) { o += *p++; continue; }
      const std::string w(p + 1, q);
      if (w == "amp") o += '&';
      else if (w == "lt") o += '<';
      else if (w == "gt") o += '>';
      else if (w == "quot") o += '"';
      else if (w == "apos") o += '\'';
      else if (w[0] == '#') utf8(o, w[1] == 'x' ? strtoul(w.c_str() + 2, 0, 16) : strtoul(w.c_str() + 1, 0, 10));
      p = q + 1;
    }
    return o;
  }
  // I pezzi grossi che non servono (effetti, colori, Q-Link) si saltano senza tenerli
  static bool xml(const char *&p, const char *e, Tree &t, int depth)
  {
    const char *text = p;
    while (p < e)
    {
      const char *lt = (const char *)memchr(p, '<', e - p);
      if (!lt)
        return depth == 0;
      p = lt + 1;
      if (p < e && (*p == '?' || *p == '!'))
      {
        const bool note = e - p > 3 && !strncmp(p, "!--", 3);
        const char *end = note ? strstr(p, "-->") : (const char *)memchr(p, '>', e - p);
        if (!end) return false;
        p = end + (note ? 3 : 1);
        continue;
      }
      if (p < e && *p == '/')
      {
        if (t.kids.empty())
          t.text = plain(text, lt);
        const char *end = (const char *)memchr(p, '>', e - p);
        p = end ? end + 1 : e;
        return end != 0;
      }
      const char *gt = p;                            // le virgolette possono contenere >
      for (char quote = 0; gt < e && (quote || *gt != '>'); gt++)
        if (quote) quote = *gt == quote ? 0 : quote;
        else if (*gt == '"' || *gt == '\'') quote = *gt;
      if (gt >= e)
        return false;
      Tree k;
      const char *n = p;
      while (n < gt && !isspace((unsigned char)*n) && *n != '/') n++;
      k.name.assign(p, n);
      const bool closed = gt[-1] == '/';
      const std::string head(n, gt);
      for (const char *w : {"number=\"", "type=\"", "LfoNum=\""})
      {
        const size_t a = head.find(w), b = a == std::string::npos ? a : head.find('"', a + strlen(w));
        if (b != std::string::npos)
          k.kids.push_back(Tree()), k.kids.back().name = std::string("@") + std::string(w, strlen(w) - 2), k.kids.back().text = plain(head.c_str() + a + strlen(w), head.c_str() + b);
      }
      p = gt + 1;
      if (!closed)
      {
        if (depth > 40)
          return false;
        const size_t had = k.kids.size();
        const char *start = p;
        if (!xml(p, e, k, depth + 1))
          return false;
        if (had && k.kids.size() == had && k.text.empty())   // solo attributi: resta il testo
        {
          const char *end = (const char *)memchr(start, '<', e - start);
          k.text = plain(start, end);
        }
      }
      static const char *skip[] = {"Insert1", "Insert2", "Insert3", "Insert4", "DrumPadEffects", "QLinkAssignments"};
      bool keep = true;
      for (const char *w : skip) keep &= k.name != w;
      if (keep)
        t.kids.push_back(std::move(k));
    }
    return depth == 0;
  }

  static void blank(const char *&p, const char *e) { while (p < e && isspace((unsigned char)*p)) p++; }
  static bool quoted(const char *&p, const char *e, std::string &o)
  {
    for (p++; p < e && *p != '"'; p++)
      if (*p != '\\') o += *p;
      else if (++p < e)
      {
        if (*p == 'u' && e - p > 4) utf8(o, strtoul(std::string(p + 1, p + 5).c_str(), 0, 16)), p += 4;
        else o += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p == 'r' ? '\r' : *p;
      }
    return p < e && *p++ == '"';
  }
  static bool json(const char *&p, const char *e, Tree &t, int depth)
  {
    blank(p, e);
    if (p >= e || depth > 60)
      return false;
    if (*p == '"')
      return quoted(p, e, t.text);
    if (*p != '{' && *p != '[')
    {
      const char *a = p;
      while (p < e && !strchr(",]} \t\r\n", *p)) p++;
      t.text.assign(a, p);
      if (t.text == "null") t.text.clear();
      return p > a;
    }
    const bool object = *p++ == '{';
    const char close = object ? '}' : ']';
    for (blank(p, e); p < e && *p != close; blank(p, e))
    {
      Tree k;
      if (object)
      {
        if (*p != '"' || !quoted(p, e, k.name)) return false;
        blank(p, e);
        if (p >= e || *p++ != ':') return false;
      }
      if (!json(p, e, k, depth + 1))
        return false;
      t.kids.push_back(std::move(k));
      blank(p, e);
      if (p < e && *p == ',') p++;
      else if (p >= e || *p != close) return false;
    }
    return p < e && *p++ == close;
  }

  static bool slurp(const std::string &path, std::string &o)
  {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
      return false;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    bool ok = n > 0 && n < 64 << 20;
    if (ok)
      o.resize(n), ok = fread(&o[0], 1, n, f) == (size_t)n;
    fclose(f);
    if (!ok || o.size() < 18 || (uint8_t)o[0] != 0x1F || (uint8_t)o[1] != 0x8B)
      return ok;
    // gzip
    const int flags = o[3];
    size_t at = 10;
    if (flags & 4) at += 2 + (uint8_t)o[at] + (uint8_t)o[at + 1] * 256;
    for (int w : {8, 16})
      if (flags & w) { while (at < o.size() && o[at]) at++; at++; }
    if (flags & 2) at += 2;
    if (at + 8 >= o.size())
      return false;
    // La misura del testo e' scritta in fondo; un file rovinato non deve chiedere memoria a caso
    const uint8_t *z = (const uint8_t *)&o[o.size() - 4];
    const size_t len = z[0] | z[1] << 8 | z[2] << 16 | (size_t)z[3] << 24;
    if (!len || len > (64u << 20) || len / 1040 > o.size())
      return false;
    std::string t(len, 0);
    if (tinfl_decompress_mem_to_mem(&t[0], len, &o[at], o.size() - at - 8, 0) != len)
      return false;
    o.swap(t);
    return true;
  }

  // ------------------------------------------------------------ cio' che tutti hanno in comune

  // I sample accanto al program, senza badare a maiuscole e minuscole
  struct Shelf
  {
    State &s;
    std::string dir;
    std::map<std::string, std::string> files;        // nome minuscolo -> percorso
    std::map<std::string, int> ids;
    std::map<int, std::vector<Cut>> cuts;            // sample -> tagli scritti nel suo file
    int lost = 0;
    static std::string low(std::string n) { for (char &c : n) c = (char)tolower((unsigned char)c); return n; }
    void look(const std::string &d)
    {
      if (DIR *q = opendir(d.c_str()))
      {
        while (dirent *e = readdir(q))
          if (e->d_name[0] != '.' && isAudio(e->d_name))
            files.insert({low(e->d_name), d + "/" + e->d_name});
        closedir(q);
      }
    }
    Shelf(State &st, const std::string &path) : s(st), dir(path.substr(0, path.rfind('/')))
    {
      look(dir);
      const std::string stem = path.substr(0, path.rfind('.'));
      for (const std::string &d : {stem + "_[ProgramData]", stem + "_[TrackData]", stem, dir + "/Samples", dir + "/samples"})
        look(d);
    }
    int get(std::string n)
    {
      const size_t k = n.find_last_of("/\\");
      if (k != std::string::npos) n = n.substr(k + 1);
      while (!n.empty() && n[n.size() - 1] == ' ' && !files.count(low(n) + ".wav")) n.erase(n.size() - 1);
      if (n.empty())
        return 0;
      const std::string key = low(n);
      if (ids.count(key))
        return ids[key];
      std::string path;
      for (const char *e : {"", ".wav", ".aif", ".aiff"})
        if (path.empty() && files.count(key + e))
          path = files[key + e];
      const int id = ids[key] = s.next++;
      Sample &q = s.samples[id];
      q.name = isAudio(n) ? n.substr(0, n.rfind('.')) : n;
      q.file = path.empty() ? dir + "/" + q.name + ".wav" : path;
      q.missing = path.empty();
      lost += path.empty();
      for (const Cut &c : cuts[id] = cutsIn(path))
        q.slices.push_back({c.start, c.end});
      return id;
    }
  };

  // Nota e loop scritti in un WAV, senza leggerlo tutto
  struct Tag { int root = -1, from = -1, to = -1, kind = 0; };
  static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; for (int i = n; i--;) v = v << 8 | p[i]; return v; }
  static Tag tagOf(const std::string &path)
  {
    Tag t;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
      return t;
    uint8_t h[60];
    if (fread(h, 1, 12, f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4))
      for (int n = 0; n < 200 && fread(h, 1, 8, f) == 8; n++)
      {
        const uint32_t len = le(h + 4, 4);
        const bool smpl = !memcmp(h, "smpl", 4);
        const long next = ftell(f) + (long)len + (len & 1);
        if (smpl && len >= 36 && fread(h, 1, 36, f) == 36)
        {
          t.root = le(h + 12, 4) < 128 ? (int)le(h + 12, 4) : -1;
          if (le(h + 28, 4) && len >= 60 && fread(h, 1, 24, f) == 24 && le(h + 12, 4) < 0x7FFFFFFF && le(h + 12, 4) > le(h + 8, 4))
            t.kind = le(h + 4, 4) == 1 ? PingPong : Forward, t.from = (int)le(h + 8, 4), t.to = (int)le(h + 12, 4) + 1;
          break;
        }
        if (len > 0x7FFFFFF0 || fseek(f, next, SEEK_SET))
          break;
      }
    fclose(f);
    return t;
  }

  static const Tree *holder(const Tree &t, const char *n)
  {
    if (t.get(n)) return &t;
    for (const Tree &k : t.kids)
      if (const Tree *q = holder(k, n)) return q;
    return 0;
  }
  std::vector<Cut> cutsIn(const std::string &path)
  {
    std::vector<Cut> v;
    FILE *f = path.empty() ? 0 : fopen(path.c_str(), "rb");
    if (!f)
      return v;
    std::string atem, slic, smpl;
    uint8_t h[12];
    if (fread(h, 1, 12, f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4))
      for (int n = 0; n < 200 && fread(h, 1, 8, f) == 8; n++)
      {
        const uint32_t len = le(h + 4, 4);
        const long next = ftell(f) + (long)len + (len & 1);
        std::string *o = !memcmp(h, "atem", 4) ? &atem : !memcmp(h, "slic", 4) ? &slic : !memcmp(h, "smpl", 4) ? &smpl : 0;
        if (o && len < 1 << 20) { o->resize(len); o->resize(fread(&(*o)[0], 1, len, f)); }
        if (len > 0x7FFFFFF0 || fseek(f, next, SEEK_SET))
          break;
      }
    fclose(f);
    auto add = [&](double a, double b, int loop, double at, double fade) {
      if (v.size() < MaxSlices && a >= 0 && b > a && b < 0x7FFFFFFF)
        v.push_back({(int)a, (int)b, loop == 1 ? Forward : loop == 2 ? PingPong : 0, at >= a && at < b ? (int)at : (int)a, fade > 0 && fade < b ? (int)fade : 0});
    };
    // MPC OS: un JSON con tutte le slice, anche sovrapposte
    Tree t;
    const char *p = atem.data();
    if (!atem.empty() && json(p, p + atem.size(), t, 0))
      if (const Tree *q = holder(t, "Num slices"))
        for (int i = 0, n = (int)limit((*q)["Num slices"].num(), 0, MaxSlices); i < n; i++)
        {
          const Tree &c = (*q)[("Slice " + std::to_string(i)).c_str()];
          auto num = [&](const char *k) { return strtod(c[k].text.c_str(), 0); };
          if (c) add(num("Start"), num("End"), (int)num("LoopMode"), num("LoopStart"), num("LoopCrossfadeLength"));
          if ((int)v.size() != i + 1) { v.clear(); break; }                    // i numeri dei pad devono corrispondere
        }
    // Lo stesso elenco in binario
    const uint8_t *b = (const uint8_t *)slic.data();
    if (v.empty() && slic.size() >= 6)
      for (size_t i = 0, n = le(b + 2, 4); i < n && 6 + (i + 1) * 14 <= slic.size(); i++)
        add(le(b + 6 + i * 14, 4), le(b + 6 + i * 14 + 4, 4), 0, 0, 0);
    // JJOS: sempre 32 coppie in coda al blocco smpl. Tagliando in 8, dalla nona in poi restano i 32 pezzi uguali di partenza
    b = (const uint8_t *)smpl.data();
    if (v.empty() && smpl.size() >= 36)
    {
      const size_t at = 36 + 24 * (size_t)std::min<uint32_t>(le(b + 28, 4), 1000);
      if (le(b + 32, 4) == 276 && at + 276 <= smpl.size() && b[at] == 2)
      {
        auto from = [&](int i) { return (double)le(b + at + 20 + i * 8, 4); };
        auto to = [&](int i) { return (double)le(b + at + 24 + i * 8, 4); };
        const double step = to(31) / 32;
        int n = 32;
        while (n > 0 && fabs(from(n - 1) - (n - 1) * step) <= 2 && fabs(to(n - 1) - n * step) <= 2) n--;
        if (n < 1 || n > 31 || from(n) >= from(n - 1)) n = 32;                  // non sono resti: quei pezzi seguono gli altri
        for (int i = 0; i < n; i++)
        {
          add(from(i), to(i), 0, from(i), 0);
          if ((int)v.size() != i + 1) break;
        }
      }
    }
    return v;
  }

  static float fader(float gain)                     // la posizione che da' quel guadagno
  {
    if (!(gain > 1e-5f))
      return 0;
    float a = 0, b = 1;
    for (int i = 0; i < 24; i++)
      (mix::Mixer::gain((a + b) / 2) < gain ? a : b) = (a + b) / 2;
    return fabsf(a - mix::Mixer::Unity) < 0.002f ? mix::Mixer::Unity : a;
  }
  static float slider(float seconds) { return seconds < 0.002f ? 0 : limit(cbrtf(seconds / 10), 0, 1); }   // i nostri tempi: x^3 * 10 secondi
  static float speed(float hz) { return limit(logf(std::max(hz, 0.05f) / 0.05f) / logf(600), 0, 1); }
  static float bend(float semis) { return limit((semis < 0 ? -1 : 1) * sqrtf(fabsf(semis) / 12), -1, 1); }
  static void tune(float *v, int coarse, int fine, float semis)
  {
    semis = limit(semis, -36, 36);
    const float whole = truncf(semis + (semis < 0 ? -0.001f : 0.001f));
    v[coarse] = whole, v[fine] = roundf((semis - whole) * 100);
  }

  // Un layer com'era nell'altra macchina
  struct Voice
  {
    int sample = 0, slice = 0, start = 0, end = -1, loop = 0, loopAt = 0, fade = 0, low = 0, high = 127, root = -1;
    float gain = 1, pan = 0, semis = 0;
    bool reverse = false, fixed = false;
    // Il pad suona il taglio n (da 0): i punti sono nel WAV, non nel program
    void cut(Shelf &shelf, int n, bool held)
    {
      const std::vector<Cut> &c = shelf.cuts[sample];
      if (n < 0 || n >= (int)c.size())
        return;
      slice = n + 1, start = c[n].start, end = c[n].end;
      loop = held ? c[n].loop : 0, loopAt = c[n].loopAt, fade = c[n].fade;
    }
  };

  // I layer sul pad: per velocity se le fasce sono diverse, altrimenti insieme
  static void lay(Pad &p, std::vector<Voice> v, int pick, bool keys, State &s, std::set<std::string> &odd)
  {
    v.erase(std::remove_if(v.begin(), v.end(), [](const Voice &q) { return !q.sample; }), v.end());
    if (v.empty())
      return;
    bool same = true;
    for (const Voice &q : v)
      same &= q.low == v[0].low && q.high == v[0].high;
    if (pick < 0)
      pick = same ? Together : ByVelocity;
    if (pick == ByVelocity)
    {
      std::stable_sort(v.begin(), v.end(), [](const Voice &a, const Voice &b) { return a.low < b.low; });
      for (size_t i = 1; i < v.size(); i++)
        if (v[i].low <= v[i - 1].high && v[i].low == v[i - 1].low)
          odd.insert("LAYERS THAT OVERLAP IN VELOCITY");
    }
    if (v.size() > (size_t)Layers)
    {
      odd.insert("MORE THAN 4 LAYERS");
      std::vector<Voice> few;
      for (int i = 0; i < Layers; i++)
        few.push_back(v[pick == ByVelocity ? i * (v.size() - 1) / (Layers - 1) : i]);
      v = few;
    }
    p.v[LayerPick] = v.size() > 1 ? pick : ByVelocity;
    if (keys)
    {
      // Una nota originale per zona: se i layer ne hanno di diverse, la differenza va nell'intonazione
      for (Voice &q : v)
        if (q.root < 0)
        {
          q.root = tagOf(s.samples[q.sample].file).root;
          if (q.root < 0) q.root = noteIn(s.samples[q.sample].name);
          if (q.root < 0) q.root = 60;
        }
      p.v[KeyRoot] = v[0].root;
    }
    bool rev = true;
    for (size_t i = 0; i < v.size(); i++)
    {
      const Voice &q = v[i];
      Layer &l = p.layer[i];
      l.put(q.sample, q.slice, std::max(0, q.start), q.end > q.start ? q.end : -1);
      l.v[LLevel] = fader(q.gain), l.v[LPan] = limit(q.pan, -1, 1);
      tune(l.v, LTune, LFine, q.semis + (keys ? v[0].root - q.root : 0));
      l.v[LVelFrom] = pick == ByVelocity && v.size() > 1 ? limit(q.low, 0, 127) : 0;
      if (q.loop && q.end != 0)
      {
        l.v[LLoop] = q.loop, l.loopAt = std::max(q.loopAt, l.start);
        if (q.fade > 0 && q.end > l.loopAt)
          l.v[LFade] = limit(q.fade / (0.95f * (q.end - l.loopAt)), 0, 1);
      }
      rev &= q.reverse;
      if (q.reverse != v[0].reverse) odd.insert("SOME LAYERS REVERSED");
      if (q.fixed && keys && p.v[KeyLow] != p.v[KeyHigh]) odd.insert("SOUNDS THAT DO NOT FOLLOW THE KEYS");
    }
    p.v[Reverse] = rev;
    if (keys && v[0].fixed && p.v[KeyLow] == p.v[KeyHigh])
      p.v[KeyRoot] = p.v[KeyLow];
  }

  // ------------------------------------------------------------ .xpm: MPC 2 (XML) e MPC 3 (JSON)

  // Gli stessi valori con due grammatiche
  struct Ramp { float a = 0, h = 0, d = 0, s = 1, r = 0, ca = .375f, cd = .375f, cr = .375f; bool ad = false, fromEnd = true; };
  static float envTime(float v) { return v <= 0 ? 0 : 0.001f * powf(100000, limit(v, 0, 1)); }   // da 1 ms a 100 s
  static float curve(float c, float def) { return fabsf(c - .375f) < .005f ? def : limit(c * 2, 0, 2); }
  static void putEnv(float *v, const Ramp &e, int A, int D, int S, int R, int CA, int CD, int CR)
  {
    v[A] = slider(envTime(e.a)), v[S] = limit(e.s, 0, 1), v[R] = std::max(slider(envTime(e.r)), 0.08f), v[D] = slider(envTime(e.d) + envTime(e.h));
    if (e.ad)                                        // solo attacco e discesa: contata dalla fine, il suono passa intero
      v[S] = e.fromEnd ? 1 : 0;
    v[CA] = curve(e.ca, Linear), v[CD] = curve(e.cd, Expo), v[CR] = curve(e.cr, Expo);
  }
  static float pitchAmount(float v)                  // da 0 a 1 con lo zero in mezzo, preso come +-36 semitoni
  {
    const float x = limit(v * 2 - 1, -1, 1);
    return fabsf(x) < .002f ? 0 : (x < 0 ? -1 : 1) * sqrtf(fabsf(x) * 36 / 48);
  }
  static int mpcFilter(int t, std::set<std::string> &odd)
  {
    if (t <= 0) return NoFilter;
    if (t <= 5 || t == 29) return LowPass;
    if (t <= 10) return HighPass;
    if (t <= 14) return BandPass;
    odd.insert(t <= 18 ? "BAND STOP FILTERS" : "SPECIAL FILTER TYPES");
    return t <= 18 ? NoFilter : LowPass;
  }
  static float mpcRate(float v)                      // letti dallo schermo della macchina
  {
    static const float x[] = {0, .28f, .5f, .75f, 1}, y[] = {.02f, .26f, 1.82f, 26.37f, 200};
    v = limit(v, 0, 1);
    int i = 0;
    while (i < 3 && v > x[i + 1]) i++;
    return y[i] * powf(y[i + 1] / y[i], (v - x[i]) / (x[i + 1] - x[i]));
  }
  static void putLfo(float *v, int shape, float rate, bool reset, float pitch, float cut, float level, float pan)
  {
    if (!(pitch || cut || level || pan))
      return;
    v[LfoShapeP] = shape, v[LfoRate] = speed(mpcRate(rate)), v[LfoStart] = !reset;
    v[LfoPitch] = bend(pitch * 127 / 6), v[LfoFilter] = limit(cut, -1, 1), v[LfoLevel] = limit(level, -1, 1), v[LfoPan] = limit(pan, -1, 1);
  }
  static int waveNamed(std::string n)
  {
    n = Shelf::low(n);
    auto has = [&](const char *w) { return n.find(w) != std::string::npos; };
    return has("tri") ? Triangle : has("sq") || has("pulse") ? Square : has("saw") || has("ramp") ? (has("down") ? SawDown : SawUp) : has("s&h") || has("sample") || has("random") || has("noise") ? Stepped : Sine;
  }
  static float half(float v) { return 2 * v * v; }   // 0,7079 = 0 dB, 1 = +6 dB, 0,353 = -12 dB

  struct Sums { std::set<std::string> odd; int pads = 0; };

  static bool xpm2(const Tree &root, Shelf &shelf, State &s, std::string &error, Sums &sum)
  {
    const Tree &g = root["MPCVObject"]["Program"];
    const std::string type = Shelf::low(g["@type"].text);
    const bool keys = type == "keygroup";
    if (!keys && type != "drum") { error = "THIS PROGRAM HAS NO SAMPLES"; return false; }
    Program &p = s.programs[keys ? (int)Drums : 0];
    p.name = g["ProgramName"].text;
    const int groups = keys ? (int)g["KeygroupNumKeygroups"].num(128) : 128;
    // Da 0 a 1 con lo zero in mezzo
    if (keys && fabsf(g["KeygroupMasterTranspose"].num(.5f) - .5f) > .001f) sum.odd.insert("MASTER TRANSPOSE");
    if (keys)
      p.glide = slider(envTime(g["PortamentoTime"].num())), p.glideWhen = g["PortamentoLegato"].yes() ? GlideLegato : GlideAlways, p.glideSteps = g["PortamentoQuantized"].yes();
    int at = 0;
    for (const Tree &q : g["Instruments"].kids)
    {
      const int number = (int)q["@number"].num();
      if (q.name != "Instrument" || number > groups)
        continue;
      std::vector<Voice> v;
      const int trigger = q["TriggerMode"] ? (int)q["TriggerMode"].num() : q["OneShot"].yes(!keys) ? 0 : 2;
      const bool ignore = q["IgnoreBaseNote"].yes();
      for (const Tree &y : q["Layers"].kids)
      {
        if (y.name != "Layer" || y["SampleName"].text.empty() || !y["Active"].yes(true))
          continue;
        Voice o;
        o.sample = shelf.get(y["SampleFile"].text.empty() ? y["SampleName"].text : y["SampleFile"].text);
        o.gain = y["Volume"].num(1) * y["Volume"].num(1), o.pan = y["Pan"].num(.5f) * 2 - 1;
        o.semis = y["Pitch"].num() ? y["Pitch"].num() : y["TuneCoarse"].num() + y["TuneFine"].num() / 100;
        o.low = (int)y["VelStart"].num(0), o.high = (int)y["VelEnd"].num(127);
        o.start = (int)y["SliceStart"].num() + std::max(0, (int)y["Offset"].num()), o.end = (int)y["SliceEnd"].num();
        if (!o.end) o.start = (int)y["SampleStart"].num(), o.end = (int)y["SampleEnd"].num();
        if (o.end <= o.start) o.end = -1;
        const int loop = (int)y["SliceLoop"].num();
        if (loop > 0 && trigger && o.end > 0)
          o.loop = loop == 1 ? Forward : PingPong, o.loopAt = (int)y["SliceLoopStart"].num(), o.fade = (int)y["SliceLoopCrossFadeLength"].num();
        if (y["SliceIndex"] && !y["Offset"].num()) o.cut(shelf, (int)y["SliceIndex"].num(), trigger != 0);   // 128 e 129 = tutto o un pezzo suo
        o.reverse = y["Direction"].num() > 0;
        o.root = (int)y["RootNote"].num() - 1;       // scritta di uno piu' alta; 0 = quella del sample
        o.fixed = ignore;                            // KeyTrack nei file veri e' sempre False, anche dove i tasti si seguono
        v.push_back(o);
      }
      if (v.empty())
        continue;
      const int k = keys ? at++ : number - 1;
      if (k < 0 || k >= Pads) { sum.odd.insert(keys ? "MORE THAN 64 KEYGROUPS" : "PADS AFTER D16"); continue; }
      Pad &d = p.pad[k];
      float *w = d.v;
      if (keys) w[KeyLow] = limit(q["LowNote"].num(0), 0, 127), w[KeyHigh] = limit(q["HighNote"].num(127), w[KeyLow], 127);
      const int zone = (int)q["ZonePlay"].num(1);
      lay(d, v, zone == 0 ? RoundRobin : zone == 2 ? Random : -1, keys, s, sum.odd);
      sum.pads++;
      w[Level] = fader(half(q["Volume"].num(.707946f))), w[Pan] = limit(q["Pan"].num(.5f) * 2 - 1, -1, 1);
      tune(w, Tune, Fine, q["TuneCoarse"].num() + q["TuneFine"].num() / 100);
      w[Velocity] = limit(q["VelocitySensitivity"].num(1), 0, 1);
      w[Mode] = trigger != 0, w[MuteGroup] = limit(q["MuteGroup"].num(), 0, 32);
      if (trigger == 1) w[Mode] = 0, sum.odd.insert("SOUNDS STARTED BY NOTE OFF");
      const int poly = q["Mono"].yes() ? 1 : (int)limit(q["Polyphony"].num(0), 0, 32);
      w[VoiceCount] = std::min(poly, 8);
      if (keys && sum.pads == 1) p.poly = poly;
      Ramp e[3];
      const char *pre[] = {"Volume", "Filter", "Pitch"};
      for (int i = 0; i < 3; i++)
      {
        auto of = [&](const char *n) -> const Tree & { return q[(std::string(pre[i]) + n).c_str()]; };
        e[i].a = of("Attack").num(), e[i].h = of("Hold").num(), e[i].d = of("Decay").num(), e[i].s = of("Sustain").num(1), e[i].r = of("Release").num();
        e[i].ca = of("AttackCurve").num(.375f), e[i].cd = of("DecayCurve").num(.375f), e[i].cr = of("ReleaseCurve").num(.375f);
        e[i].ad = of("ADEnvelope").yes() && !keys, e[i].fromEnd = of("DecayType").yes(true);
      }
      putEnv(w, e[0], Attack, Decay, Sustain, Release, CurveA, CurveD, CurveR);
      putEnv(w, e[1], FAttack, FDecay, FSustain, FRelease, FCurveA, FCurveD, FCurveR);
      if (const float x = pitchAmount(q["PitchEnvAmount"].num(.5f)))
        w[PitchAmount] = x, e[2].fromEnd = false, putEnv(w, e[2], PAttack, PDecay, PSustain, PRelease, PCurveA, PCurveD, PCurveR);
      w[Filter] = mpcFilter((int)q["FilterType"].num(), sum.odd), w[Cutoff] = limit(q["Cutoff"].num(1), 0, 1), w[Reso] = limit(q["Resonance"].num(), 0, 1);
      if (w[Filter] == LowPass && w[Cutoff] > .995f && !q["Resonance"].num() ) w[Filter] = NoFilter;   // aperto del tutto: una voce che costa meno
      w[EnvAmount] = limit(q["FilterEnvAmt"].num(), -1, 1), w[VelCutoff] = limit(q["VelocityToFilter"].num(), -1, 1), w[KeyCutoff] = limit(q["FilterKeytrack"].num(), 0, 1);
      const Tree &f = q["LFO"];
      if (f["Sync"].num() && (f["LfoPitch"].num() || f["LfoCutoff"].num() || f["LfoVolume"].num() || f["LfoPan"].num())) sum.odd.insert("LFO SYNC");
      putLfo(w, waveNamed(f["Type"].text), f["Rate"].num(.5f), f["Reset"].yes(), f["LfoPitch"].num(), f["LfoCutoff"].num(), f["LfoVolume"].num(), f["LfoPan"].num());
      if (fabsf(q["PitchEnvAmount"].num(.5f) - .5f) > .001f) sum.odd.insert("PITCH ENVELOPES");
    }
    return true;
  }

  static bool xpm3(const Tree &root, Shelf &shelf, State &s, std::string &error, Sums &sum)
  {
    const Tree &data = root["data"];
    const Tree *g = 0;
    // Program da solo, traccia o progetto: il primo program con dei sample
    std::vector<const Tree *> all;
    if (data["drum"]) all.push_back(&data);
    if (data["program"]) all.push_back(&data["program"]);
    if (data["track"]["program"]) all.push_back(&data["track"]["program"]);
    for (const Tree &t : data["tracks"].kids)
      if (t["program"]) all.push_back(&t["program"]);
    for (const Tree *t : all)
      if (!g && (*t)["drum"]["instruments"]) g = t;
    if (!g) { error = "THIS PROGRAM HAS NO SAMPLES"; return false; }
    const Tree &kg = (*g)["keygroup"];
    const bool keys = (*g)["type"].text.empty() ? (bool)kg : (*g)["type"].num() == 1 || (*g)["type"].text == "Keygroup";
    std::map<std::string, float> roots, tunes;       // l'elenco dei sample ha la nota di ognuno
    for (const Tree *list : {&(*g)["samples"], &data["samples"]})
      for (const Tree &q : list->kids)
        for (const char *n : {"path", "name"})
          if (!q[n].text.empty())
          {
            std::string w = Shelf::low(q[n].text);
            if (w.find_last_of("/\\") != std::string::npos) w = w.substr(w.find_last_of("/\\") + 1);
            const Tree &r = q["rootNote"] ? q["rootNote"] : q["metadata"]["value0"]["rootNote"];
            if (r && !roots.count(w)) roots[w] = r.num(-1);
          }
    Program &p = s.programs[keys ? (int)Drums : 0];
    p.name = (*g)["name"].text;
    const int groups = keys ? (int)kg["numKeygroups"].num(128) : 128;
    if (keys)
    {
      const Tree *q = holder(*g, "portamentoTime");  // il posto cambia da una versione all'altra
      if (q)
        p.glide = slider(envTime((*q)["portamentoTime"].num())), p.glideWhen = (*q)["portamentoLegato"].yes() ? GlideLegato : GlideAlways, p.glideSteps = (*q)["portamentoQuantized"].yes();
    }
    const float master = (*g)["transpose"].num() + (keys && kg["transpose"].num() == roundf(kg["transpose"].num()) ? kg["transpose"].num() : 0);
    int at = 0, number = 0;
    for (const Tree &q : (*g)["drum"]["instruments"].kids)
    {
      if (++number > groups)
        break;
      const int trigger = q["triggerMode"] ? (int)q["triggerMode"].num() : q["oneShot"].yes(!keys) ? 0 : 2;
      const bool ignore = q["ignoreBaseNote"].yes();
      std::vector<Voice> v;
      const Tree &list = q["layersv"] ? q["layersv"] : q["layers"];
      for (const Tree &y : list.kids)
      {
        if (y["sampleName"].text.empty())
          continue;
        const std::string file = y["sampleFile"].text.empty() ? y["sampleName"].text : y["sampleFile"].text;
        if (file.empty() || !y["active"].yes(true))
          continue;
        Voice o;
        o.sample = shelf.get(file);
        const Tree &vol = y["volume"];
        const float plainVol = vol.num(1);
        o.gain = vol["gainCoefficient"] ? vol["gainCoefficient"].num(1) : plainVol * plainVol;
        o.pan = y["pan"].num(.5f) * 2 - 1, o.semis = y["coarseTune"].num() + y["fineTune"].num() / 100;
        o.low = (int)y["velocityStart"].num(0), o.high = (int)y["velocityEnd"].num(127);
        const Tree &c = y["sliceInfo"];
        const bool cut = c["End"].num() > 0;
        o.start = std::max(0, (int)y["offset"].num()) + (int)(cut ? c["Start"] : y["sampleStart"]).num(), o.end = (int)(cut ? c["End"] : y["sampleEnd"]).num();
        const bool own = y["layerLoopModeOverridesSliceLoopMode"].yes();
        const int loop = (int)(own ? y["loopMode"] : c["LoopMode"]).num(), stop = (int)(own ? y["loopEnd"] : c["End"]).num();
        if (loop > 0 && stop > 0 && trigger)
          o.loop = loop == 1 ? Forward : PingPong, o.loopAt = (int)(own ? y["loopStart"] : c["LoopStart"]).num(), o.end = stop, o.fade = (int)(own ? y["loopCrossfadeLength"] : c["LoopCrossfadeLength"]).num();
        if (o.end <= o.start) o.end = -1;
        if (y["sliceIndex"] && !y["offset"].num()) o.cut(shelf, (int)y["sliceIndex"].num(), trigger != 0);
        o.reverse = y["direction"].num() > 0;
        o.root = (int)y["rootNote"].num() - 1;
        std::string w = Shelf::low(file);
        if (o.root < 0 && roots.count(w)) o.root = (int)roots[w];
        w = Shelf::low(y["sampleName"].text);
        if (o.root < 0 && roots.count(w)) o.root = (int)roots[w];
        o.fixed = ignore;
        v.push_back(o);
      }
      if (v.empty())
        continue;
      const int k = keys ? at++ : number - 1;
      if (k >= Pads) { sum.odd.insert(keys ? "MORE THAN 64 KEYGROUPS" : "PADS AFTER D16"); continue; }
      Pad &d = p.pad[k];
      float *w = d.v;
      if (keys) w[KeyLow] = limit(q["lowNote"].num(0), 0, 127), w[KeyHigh] = limit(q["highNote"].num(127), w[KeyLow], 127);
      const int zone = (int)q["zonePlayTime"].num(1);
      lay(d, v, zone == 0 ? RoundRobin : zone == 2 ? Random : -1, keys, s, sum.odd);
      sum.pads++;
      tune(w, Tune, Fine, q["coarseTune"].num() + q["fineTune"].num() / 100 + master);
      w[Mode] = trigger != 0 && trigger != 1, w[MuteGroup] = limit(q["whichMuteGroup"].num(), 0, 32);
      const int poly = q["mono"].yes() ? 1 : (int)limit(q["polyphony"].num(0), 0, 32);
      w[VoiceCount] = std::min(poly, 8);
      if (keys && sum.pads == 1) p.poly = poly;
      const Tree &y = q["synthSection"], &all = kg["synthSection"];
      auto env = [&](const char *n, const char *global) {
        const Tree &t = keys && all[global]["value0"].yes(all[global].yes()) ? all[n] : y[n];
        auto of = [&](const char *w, float def) { const Tree &x = t[w]; return x["value0"] ? x["value0"].num(def) : x.num(def); };
        Ramp e;
        e.a = of("Attack", 0), e.h = of("Hold", 0), e.d = of("Decay", 0), e.s = of("Sustain", 1), e.r = of("Release", 0);
        e.ca = of("AttackCurve", .375f), e.cd = of("DecayCurve", .375f), e.cr = of("ReleaseCurve", .375f);
        e.ad = of("AD", 0) > 0 && !keys, e.fromEnd = of("DecayType", 1) > 0;
        return e;
      };
      putEnv(w, env("ampEnvelope", "ampEnvelopeGlobal"), Attack, Decay, Sustain, Release, CurveA, CurveD, CurveR);
      putEnv(w, env("filterEnvelope", "filterEnvelopeGlobal"), FAttack, FDecay, FSustain, FRelease, FCurveA, FCurveD, FCurveR);
      if (const Tree *a = holder(q, "pitchEnvelopeAmount"))
        if (const float x = pitchAmount((*a)["pitchEnvelopeAmount"].num(.5f)))
          w[PitchAmount] = x, putEnv(w, env("pitchEnvelope", "pitchEnvelopeGlobal"), PAttack, PDecay, PSustain, PRelease, PCurveA, PCurveD, PCurveR);
      const Tree &f = (keys && all["filterEnvelopeGlobal"]["value0"].yes(all["filterEnvelopeGlobal"].yes()) ? all : y)["filterData"]["value0"];
      if (f)
      {
        w[Filter] = mpcFilter((int)f["filterType"].num(), sum.odd), w[Cutoff] = limit(f["filterCutoff"].num(1), 0, 1), w[Reso] = limit(f["filterResonance"].num(), 0, 1);
        w[EnvAmount] = limit(f["filterEnvelopeAmount"].num(), -1, 1), w[VelCutoff] = limit(f["filterVelocity"].num(), -1, 1), w[KeyCutoff] = limit(f["filterKeytrack"].num(), 0, 1);
        if (w[Filter] == LowPass && w[Cutoff] > .995f && !w[Reso]) w[Filter] = NoFilter;
      }
      const Tree &l = y["lfoData"]["value0"];
      static const int waves[] = {Sine, Triangle, Stepped, SawUp, SawDown, Square, Stepped};
      putLfo(w, waves[std::min(std::max((int)l["lfoWaveformType"].num(), 0), 6)], l["lfoRate"].num(.5f), l["lfoReset"].yes(true), l["lfoPitch"].num(), l["lfoFilterCutOff"]["value0"].num(), l["lfoAmpLevel"].num(), l["lfoPan"].num());
    }
    return true;
  }

  // ------------------------------------------------------------ .pgm: MPC1000 / 2500 / 500, JJOS

  static std::string cname(const uint8_t *p, int n) { std::string o; for (int i = 0; i < n && p[i]; i++) o += (char)p[i]; while (!o.empty() && o[o.size() - 1] == ' ') o.erase(o.size() - 1); return o; }

  static bool pgm(const std::string &b, Shelf &shelf, State &s, std::string &error, Sums &sum, const std::string &title)
  {
    const uint8_t *f = (const uint8_t *)b.data();
    if (b.size() < 0x2918 || memcmp(f + 4, "MPC1000 PGM", 11)) { error = "THIS KIND OF PGM IS NOT SUPPORTED (ONLY MPC1000, 2500, 500 AND JJOS)"; return false; }
    // JJOS2XL scrive lo stesso scheletro (versione 6.00) ma con inviluppi ADSR; gli INST hanno una zona per riga
    const bool xl = f[16] >= '6' && f[16] <= '9', inst = xl && f[0x17] == 1;
    Program &p = s.programs[inst ? (int)Drums : 0];
    p.name = title;
    if (inst) p.poly = 0;
    int zones = 0;
    for (int k = 0; k < Pads; k++)
    {
      const uint8_t *q = f + 0x18 + k * 0xA4;
      std::vector<Voice> v;
      int held = 0;
      for (int i = 0; i < 4; i++)
      {
        const uint8_t *y = q + i * 0x18;
        const std::string n = cname(y, 16);
        if (n.empty())
          continue;
        Voice o;
        o.sample = shelf.get(n), o.gain = y[0x11] / 100.f, o.low = y[0x12], o.high = y[0x13], o.semis = (int16_t)le(y + 0x14, 2) / 100.f;
        if (v.empty()) held = xl ? y[0x16] : y[0x16] == 1;
        const Tag t = xl && held ? tagOf(s.samples[o.sample].file) : Tag();
        if (t.kind) o.loop = t.kind, o.loopAt = t.from, o.end = t.to;
        else if (held == 2) o.loop = Forward;                          // LOOP & HOLD: gira tutto il sample
        if (xl && y[0x17] && !shelf.cuts[o.sample].empty())
        {
          if (y[0x17] > shelf.cuts[o.sample].size()) continue;         // NEW PGM riempie sempre 32 pad, anche con i resti
          o.cut(shelf, y[0x17] - 1, false);
        }
        v.push_back(o);
      }
      if (v.empty())
        continue;
      Pad &d = p.pad[inst ? zones++ : k];
      float *w = d.v;
      if (inst)
      {
        // Di ogni riga c'e' solo la nota piu' bassa: la zona arriva fino alla riga dopo. I parametri sono quelli della prima
        w[KeyLow] = limit(q[0x49], 0, 127);
        const int next = k + 1 < Pads ? q[0xA4 + 0x49] : 128;
        w[KeyHigh] = next > w[KeyLow] ? std::min(next - 1, 127) : 127;
      }
      lay(d, v, -1, inst, s, sum.odd);
      if (inst) q = f + 0x18;
      sum.pads++;
      if (held == 2) sum.odd.insert("LOOP & HOLD (IT PLAYS WHILE HELD)");
      w[Mode] = held != 0, w[VoiceCount] = q[0x62] ? 1 : 0, w[MuteGroup] = limit(q[0x63], 0, 32);
      // La scala dei tempi non e' documentata: si assume fino a 3 secondi
      auto secs = [](int x) { const float t = limit(x / 100.f, 0, 1); return t * t * 3; };
      w[Attack] = slider(secs(q[0x66]));
      if (xl) w[Decay] = slider(secs(q[0x67])), w[Sustain] = limit(q[0x69] / 100.f, 0, 1), w[Release] = std::max(slider(secs(q[0x6A])), 0.08f);
      else if (q[0x68]) w[Decay] = slider(secs(q[0x67])), w[Sustain] = 0;   // START: il suono scende subito
      else w[Release] = std::max(slider(secs(q[0x67])), 0.08f);        // END: scende alla fine
      w[Velocity] = limit((xl ? 100 - q[0x6B] : q[0x6B]) / 100.f, 0, 1);   // JJOS: 100 = la velocity non conta
      const uint8_t *c = q + (q[0x71] ? 0x71 : 0x79);
      static const int types[] = {NoFilter, LowPass, BandPass, HighPass, LowPass};
      if (xl)
      {
        // Tipi: LPF BPF HPF EQL EQH. VELO > DEPTH e' il byte 0x78, DEPTH lo 0x8D (visto su un program con 10 e 80)
        if (q[0x71] >= 1 && q[0x71] <= 3)
          w[Filter] = types[q[0x71]], w[Cutoff] = limit(q[0x72] / 100.f, 0, 1), w[Reso] = limit(q[0x73] / 100.f, 0, 1),
          w[FAttack] = slider(secs(q[0x74])), w[FDecay] = slider(secs(q[0x75])), w[FSustain] = limit(q[0x76] / 100.f, 0, 1), w[FRelease] = std::max(slider(secs(q[0x77])), 0.08f),
          w[EnvAmount] = limit((int8_t)q[0x8D] / 100.f, -1, 1), w[VelCutoff] = limit((int8_t)q[0x78] / 100.f, -1, 1);
        else if (q[0x71]) sum.odd.insert("THE EQ FILTERS");
        if (q[0x79]) sum.odd.insert("THE SECOND FILTER");
      }
      else if (c[0] >= 1 && c[0] <= 4 && (c == q + 0x71 || c[0] < 4))
      {
        w[Filter] = types[c[0]], w[Cutoff] = limit(c[1] / 100.f, 0, 1), w[Reso] = limit(c[2] / 100.f, 0, 1);
        w[FDecay] = slider(secs(c[3])), w[FSustain] = 0, w[EnvAmount] = limit((int8_t)c[4] / 50.f, -1, 1), w[VelCutoff] = limit(c[7] / 100.f, 0, 1);
        if (c == q + 0x71 && q[0x79]) sum.odd.insert("THE SECOND FILTER");
      }
      const int rate = (int16_t)le(q + 0x82, 2);
      if (rate > 0 && (q[0x87] || q[0x88] || q[0x8A]))
      {
        static const int waves[] = {Triangle, Sine, Square, SawUp, SawDown, Stepped};
        int best = 1;
        for (int i = 1; i < LfoSyncs; i++)
          if (fabsf(logf(lfoBeats[i] * 96 / rate)) < fabsf(logf(lfoBeats[best] * 96 / rate))) best = i;
        w[LfoShapeP] = waves[std::min<int>(q[0x86], 5)], w[LfoSync] = best, w[LfoPitch] = limit(q[0x87] / 100.f, 0, 1), w[LfoFilter] = limit(q[0x88] / 100.f, 0, 1), w[LfoLevel] = limit(q[0x8A] / 100.f, 0, 1);
      }
      w[Level] = fader(q[0x8F] / 100.f), w[Pan] = limit((q[0x90] - 50) / 50.f, -1, 1);
    }
    return true;
  }

  // ------------------------------------------------------------ .akp: S5000 / S6000 / Z4 / Z8

  static bool akp(const std::string &b, Shelf &shelf, State &s, std::string &error, Sums &sum, const std::string &title)
  {
    const uint8_t *f = (const uint8_t *)b.data(), *e = f + b.size();
    if (b.size() < 32 || memcmp(f, "RIFF", 4) || memcmp(f + 8, "APRG", 4)) { error = "THIS IS NOT AN AKAI PROGRAM"; return false; }
    Program &p = s.programs[Drums];
    p.name = title;
    p.poly = 0;
    float loud = 1, vel = .25f, semis = 0;
    int zones = 0;
    // Nei file di S5000 e S6000 la lunghezza totale e' 0: si va avanti fino in fondo
    for (const uint8_t *c = f + 12; c + 8 <= e;)
    {
      const uint32_t len = le(c + 4, 4);
      const uint8_t *d = c + 8;
      if (len > (uint32_t)(e - d))
        break;
      if (!memcmp(c, "out ", 4) && len >= 8) loud = limit(d[1] / 85.f, 0, 1.2f), vel = limit((int8_t)d[7] / 100.f, 0, 1);
      if (!memcmp(c, "tune", 4) && len >= 3) semis = (int8_t)d[1] + (int8_t)d[2] / 100.f;
      if (!memcmp(c, "kgrp", 4))
      {
        const uint8_t *loc = 0, *env[3] = {0}, *filt = 0;
        std::vector<Voice> v;
        int envs = 0, mode = 6;
        for (const uint8_t *k = d; k + 8 <= d + len;)
        {
          const uint32_t n = le(k + 4, 4);
          const uint8_t *q = k + 8;
          if (n > (uint32_t)(d + len - q))
            break;
          if (!memcmp(k, "kloc", 4) && n >= 16) loc = q;
          else if (!memcmp(k, "env ", 4) && n >= 16 && envs < 3) env[envs++] = q;
          else if (!memcmp(k, "filt", 4) && n >= 9) filt = q;
          else if (!memcmp(k, "zone", 4) && n >= 46 && q[1])
          {
            Voice o;
            o.sample = shelf.get(cname(q + 2, std::min<int>(q[1], 20)));
            const Tag t = tagOf(s.samples[o.sample].file);
            o.low = q[0x22], o.high = q[0x23], o.semis = (int8_t)q[0x25] + (int8_t)q[0x24] / 100.f, o.pan = (int8_t)q[0x27] / 50.f;
            o.gain = powf(10, limit((int8_t)q[0x2A], -100, 100) * .24f / 20), o.fixed = !q[0x2B], o.root = t.root;   // +-100 = +-24 dB circa
            const int play = q[0x28];
            const bool own = play == 6 || (q[0] < 2 && play == 4);   // come dice il sample
            if (t.kind && (own || play == 2 || play == 3))
              o.loop = t.kind, o.loopAt = t.from, o.end = t.to;
            if (v.empty() || play != 6) mode = play;
            v.push_back(o);
          }
          k = q + n + (n & 1);
        }
        if (loc && !v.empty())
        {
          if (zones >= Pads) sum.odd.insert("MORE THAN 64 KEYGROUPS");
          else
          {
            Pad &g = p.pad[zones++];
            float *w = g.v;
            w[KeyLow] = limit(std::min(loc[4], loc[5]), 0, 127), w[KeyHigh] = limit(std::max(loc[4], loc[5]), 0, 127);
            lay(g, v, -1, true, s, sum.odd);
            sum.pads++;
            tune(w, Tune, Fine, (int8_t)loc[6] + (int8_t)loc[7] / 100.f + semis);
            w[Level] = fader(loud), w[Velocity] = std::max(vel, 0.f), w[LoopOut] = mode == 3, w[Mode] = mode != 1;
            // Tempi da 0 a 100: la scala non e' documentata, si assume fino a 10 secondi
            auto secs = [](int x) { const float t = limit(x / 100.f, 0, 1); return t * t * t * 10; };
            if (env[0]) w[Attack] = slider(secs(env[0][1])), w[Decay] = slider(secs(env[0][3])), w[Release] = std::max(slider(secs(env[0][4])), 0.08f), w[Sustain] = limit(env[0][7] / 100.f, 0, 1);
            if (env[1]) w[FAttack] = slider(secs(env[1][1])), w[FDecay] = slider(secs(env[1][3])), w[FRelease] = std::max(slider(secs(env[1][4])), 0.08f), w[FSustain] = limit(env[1][7] / 100.f, 0, 1), w[EnvAmount] = limit((int8_t)env[1][9] / 100.f, -1, 1);
            if (filt)
            {
              const int t = filt[1];
              w[Cutoff] = limit(filt[2] / 100.f, 0, 1), w[Reso] = limit(filt[3] / 12.f, 0, 1), w[KeyCutoff] = limit((int8_t)filt[4] / 12.f, 0, 1), w[VelCutoff] = limit((int8_t)filt[5] / 100.f, -1, 1);
              w[Filter] = t <= 2 ? LowPass : t <= 5 ? BandPass : t <= 8 ? HighPass : NoFilter;
              if (t > 8) sum.odd.insert("SPECIAL FILTER TYPES");
              if (w[Filter] == LowPass && w[Cutoff] > .995f && !w[Reso] && w[EnvAmount] >= 0 && w[VelCutoff] >= 0) w[Filter] = NoFilter;
            }
          }
        }
      }
      c = d + len + (len & 1);
    }
    return true;
  }

  // ------------------------------------------------------------

  bool importProgram(const std::string &path, State &s, std::string &error, std::string &note)
  {
    std::string b;
    if (!slurp(path, b)) { error = "THIS PROGRAM CANNOT BE READ"; return false; }
    Shelf shelf(s, path);
    Sums sum;
    std::string title = path.substr(path.rfind('/') + 1);
    title = title.substr(0, title.rfind('.'));
    const char *e = ext(path);
    bool ok = false;
    if (!strcasecmp(e, "pgm")) ok = pgm(b, shelf, s, error, sum, title);
    else if (!strcasecmp(e, "akp")) ok = akp(b, shelf, s, error, sum, title);
    else
    {
      Tree t;
      const char *p = b.data(), *z = p + b.size();
      if (!b.compare(0, 4, "ACVS"))
      {
        for (int i = 0; i < 5 && p < z; i++) { const char *n = (const char *)memchr(p, '\n', z - p); p = n ? n + 1 : z; }
        ok = json(p, z, t, 0);
        if (ok) ok = xpm3(t, shelf, s, error, sum);
        else error = "THIS PROGRAM IS DAMAGED";
      }
      else
      {
        ok = xml(p, z, t, 0);
        if (ok) ok = xpm2(t, shelf, s, error, sum);
        else error = "THIS PROGRAM IS DAMAGED";
      }
    }
    if (!ok)
      return false;
    if (!sum.pads) { error = "THIS PROGRAM IS EMPTY"; return false; }
    for (int g : {0, (int)Drums})
    {
      Program &p = s.programs[g];
      if (p.name.empty()) p.name = title;
      if (p.name.size() > 24) p.name = p.name.substr(0, 24);
      p.map = false;                                 // i tasti sono quelli del file
    }
    if (shelf.lost)
      note = std::to_string(shelf.lost) + " OF " + std::to_string(s.samples.size()) + " SAMPLES MISSING";
    else if (!sum.odd.empty())
    {
      note = "LOADED WITHOUT: ";
      for (const std::string &o : sum.odd) note += (o == *sum.odd.begin() ? "" : ", ") + o;
    }
    return true;
  }
}
