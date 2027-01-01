#include <od/mixer/Mixer.h>
#include <od/mixer/Crew.h>
#include <od/mixer/Gauge.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace mix
{
  const float Mixer::Unity = 0.8f;
  const float Mixer::ErScale = 0.5f;

  Mixer::Mixer()
  {
    memset(out_, 0, sizeof out_);
    memset(send_, 0, sizeof send_);
    memset(sub_, 0, sizeof sub_);
    memset(master_, 0, sizeof master_);
    memset(was_, 0, sizeof was_);
    memset(wasSend_, 0, sizeof wasSend_);
    memset(drumOn_, 0, sizeof drumOn_);
    memset(tap_, 0, sizeof tap_);
    memset(key_, 0, sizeof key_);
    memset(racked_, 0, sizeof racked_);
    for (int i = 0; i < Strips; i++) seen_[i] = -1, moves[i] = 0, jump[i] = 0;
    tap = tapNow_ = -1;
    for (int i = 0; i < Strips; i++)
    {
      strip[i].peakL = strip[i].peakR = 0;
      for (auto &o : strip[i].over) o = Strip::Free;
    }
    reset();
    dirty = false;
  }

  // Punto di partenza: le quattro uscite dell'ER-301 in stereo su 1/2, ingressi pronti ma muti
  void Mixer::reset()
  {
    for (int i = 0; i < Strips; i++)
    {
      Strip &s = strip[i];
      s.input = NoInput;
      s.output = i == Master ? Out12 : ToMaster;
      s.level = Unity;
      s.pan = 0;
      s.mute = s.solo = false;
      for (int k = 0; k < Sends; k++)
        s.send[k] = 0, s.pre[k] = false;
      rack[i].clear();
    }
    for (int i = 0; i < 4; i++)
    {
      strip[i].input = Er1 + i;
      strip[i].pan = i & 1 ? 1.0f : -1.0f;
    }
    strip[4].input = InLR;
    strip[4].mute = true;
    dirty = true;
  }

  float Mixer::dB(float p)
  {
    static const float pos[] = {0, 0.05f, 0.2f, 0.45f, 0.6f, 0.8f, 1}, val[] = {-100, -60, -40, -20, -10, 0, 6};
    if (!(p > 0))
      return -100;
    if (p >= 1)
      return 6;
    int i = 1;
    while (p > pos[i])
      i++;
    return val[i - 1] + (val[i] - val[i - 1]) * (p - pos[i - 1]) / (pos[i] - pos[i - 1]);
  }
  float Mixer::gain(float p)
  {
    float d = dB(p);
    return d < -90 ? 0 : p == Unity ? 1.0f : powf(10, d / 20);
  }

  bool Mixer::allowed(int s, int o)
  {
    if (o < 0 || o >= NOutputs)
      return false;
    if (s == Master)
      return o == NoOutput || o >= Out12;
    return s < FirstSub || o < ToSub1 || o > ToSub4;
  }

  float *Mixer::target(int o, int side)
  {
    if (o == ToMaster)
      return master_[side];
    if (o >= ToSub1 && o <= ToSub4)
      return sub_[o - ToSub1][side];
    if (o >= Out12 && o <= Out78)
      return out_[(o - Out12) * 2 + side];
    return 0;
  }

  // Il guadagno passa dal vecchio al nuovo valore lungo il blocco: nessuno scatto udibile
  static void add(float *__restrict__ d, const float *__restrict__ s, float a, float b, int n)
  {
    if (!d || (a == 0 && b == 0))
      return;
    if (a == b)
    {
      for (int i = 0; i < n; i++)
        d[i] += s[i] * a;
      return;
    }
    const float step = (b - a) / n;
    for (int i = 0; i < n; i++)
      d[i] += s[i] * (a + step * i);
  }
  static void raise(std::atomic<float> &p, float v)
  {
    if (v > p.load(std::memory_order_relaxed))
      p.store(v, std::memory_order_relaxed);
  }

  void Mixer::automate(int i, int k, float v)
  {
    if (i >= 0 && i < Strips && k >= 0 && k < Strip::NOver)
      strip[i].over[k] = v < 0 ? Strip::Free : k == 1 ? v * 2 - 1 : v;
  }

  void Mixer::automateFx(int i, int k, int p, float v)
  {
    if (i >= 0 && i < Strips && k >= 0 && k < fx::Slots && p >= 0 && p < fx::MaxParams)
      rack[i].slot[k].over[p] = v < 0 ? -1 : v;
  }

  void Mixer::run(int i, const float *l, const float *r, bool mono, bool audible, int n, int memory, bool fresh)
  {
    const int at = memory < 0 ? i : memory;          // fresh: il suono comincia ora, il guadagno non deve salire da zero
    Strip &s = strip[i];
    float p = s.now(1), side[2], level = gain(s.now(0));
    if (mono)
    {
      // potenza costante; tutto a un lato = guadagno intero
      side[0] = p <= -1 ? 1 : p >= 1 ? 0 : cosf((p + 1) * 0.78539816f);
      side[1] = p >= 1 ? 1 : p <= -1 ? 0 : sinf((p + 1) * 0.78539816f);
    }
    else
    {
      side[0] = p > 0 ? 1 - p : 1;
      side[1] = p < 0 ? 1 + p : 1;
    }
    Eased &e = ease_[at];
    // A mano 12 ms per passo: il dito e i fader MIDI arrivano a scatti, uno ogni 30 ms, e su un basso tenuto la scaletta si sentiva.
    // Un'automazione puo' cadere su un colpo e deve lasciargli l'attacco: 2 ms
    const float slow = 1 - expf(-n / (0.012f * 48000)), fast = 1 - expf(-n / (0.002f * 48000));
    auto pace = [&](int k) { return s.over[k].load(std::memory_order_relaxed) > Strip::Free ? fast : slow; };
    const float kl = std::max(pace(0), pace(1)), kp = pace(1);
    float send[Sends];
    if (i < Channels)
      for (int k = 0; k < Sends; k++)
      {
        const float v = s.now(2 + k);
        send[k] = e.send[k].go(v > 0 ? gain(v) : 0, pace(2 + k), fresh);
      }
    const float to = s.now(0);
    if (to != seen_[i])                              // per il log: quanto si muovono i fader, e a che scatti
    {
      if (seen_[i] >= 0)
        moves[i]++, raise(jump[i], fabsf(to - seen_[i]));
      seen_[i] = to;
    }
    const float *src[2] = {l, r};
    const int o = s.output;
    std::atomic<float> *peak[2] = {&s.peakL, &s.peakR};
    for (int c = 0; c < 2; c++)
    {
      const float whole = e.level[c].go(side[c] * level, kl, fresh), aside = e.side[c].go(side[c], kp, fresh);
      float dry = audible ? aside : 0, g = audible ? whole : 0, w = fresh ? g : was_[at][c];
      was_[at][c] = g;
      add(target(o, c), src[c], w, g, n);
      if (i == tapNow_)
        add(tap_[c], src[c], w, g, n);
      if (i == looking)
        add(look_[c], src[c], w, g, n);
      if (i == Master && printing)
        add(print_[c], src[c], w, g, n);
      if (i < Channels)
        for (int k = 0; k < Sends; k++)
        {
          float q = send[k] * (s.pre[k] ? dry : g);
          add(send_[k][c], src[c], fresh ? q : wasSend_[at][k][c], q, n);
          wasSend_[at][k][c] = q;
        }
      if (g > 0)
      {
        float m = 0;
        for (int j = 0; j < n; j++)
          m = fmaxf(m, fabsf(src[c][j]));
        raise(*peak[c], m * g);
      }
    }
  }

  // L'ingresso di un canale: due lati, o nulla
  void Mixer::source(int i, const float *&l, const float *&r) const
  {
    const int in = input_[i];
    l = r = 0;
    if (in >= Er1 && in <= Er4)
      l = r = er_[in - Er1];
    else if (in == Er12 || in == Er34)
      l = er_[(in - Er12) * 2], r = l + MaxFrames;
    else if (in == InL)
      l = r = inL_;
    else if (in == InR)
      l = r = inR_;
    else if (in == InLR)
      l = inL_, r = inR_;
    if (!l || !r)
      l = r = 0;
  }

  // Un canale con degli effetti, o che fa da sidechain: campionatore e ingresso si sommano e passano insieme. Da qualsiasi thread, uno per canale
  void Mixer::prepare(int i)
  {
    Lane &x = lane_[i];
    const int n = n_;
    if (i >= Channels)                               // ritorno, submix: il segnale c'e' gia'
    {
      rack[i].process(x.s[0], x.s[1], key_, n);
      return;
    }
    const float *l, *r, *const *drum = drum_[i];
    source(i, l, r);
    const bool played = drum[0], wide = stereo(input_[i]);
    x.mono = l && !played && !wide;
    if (!l && !played)
      memset(x.s, 0, sizeof x.s);
    else if (!played)
      memcpy(x.s[0], l, sizeof(float) * n), memcpy(x.s[1], r, sizeof(float) * n);
    else
    {
      // Un ingresso mono accanto al campionatore: il suo pan non e' quello dello stereo, si corregge prima
      const float p = strip[i].now(1);
      const float a = !l || wide ? 1 : p >= 1 ? 0 : p <= -1 ? 1 : cosf((p + 1) * 0.78539816f) / (p > 0 ? 1 - p : 1), b = !l || wide ? 1 : p <= -1 ? 0 : p >= 1 ? 1 : sinf((p + 1) * 0.78539816f) / (p < 0 ? 1 + p : 1);
      for (int k = 0; k < n; k++)
      {
        x.s[0][k] = drum[0][k] * ErScale + (l ? l[k] * a : 0);
        x.s[1][k] = drum[1][k] * ErScale + (r ? r[k] * b : 0);
      }
    }
    x.awake = rack[i].any() ? rack[i].process(x.s[0], x.s[1], key_, n) : l || played;
    if (keyed_[i])
      memcpy(key_[i], x.s, sizeof x.s);
  }

  // Le somme: solo il thread audio, sempre nello stesso ordine
  void Mixer::channel(int i)
  {
    const int n = n_;
    const bool audible = !strip[i].muted() && (!soloing_ || strip[i].solo);
    if (active_[i])
    {
      const Lane &x = lane_[i];
      if (x.awake)
        run(i, x.s[0], x.s[1], x.mono, audible, n, i, !racked_[i]);
      racked_[i] = x.awake;                          // dopo un silenzio il guadagno riparte gia' al suo posto
      drumOn_[i] = false;
      return;
    }
    const float *l, *r, *const *drum = drum_[i];
    source(i, l, r);
    const bool played = drum[0];
    if (racked_[i])
      racked_[i] = false, drumOn_[i] = false, memcpy(was_[Strips + i], was_[i], sizeof was_[i]), ease_[Strips + i] = ease_[i];
    if (played)
    {
      for (int c = 0; c < 2; c++)
        for (int k = 0; k < n; k++)
          drumIn_[c][k] = drum[c][k] * ErScale;
      run(i, drumIn_[0], drumIn_[1], false, audible, n, Strips + i, !drumOn_[i]);
    }
    drumOn_[i] = played;
    if (l)
      run(i, l, r, !stereo(input_[i]), audible, n);
    else
    {
      was_[i][0] = was_[i][1] = 0;
      memset(wasSend_[i], 0, sizeof wasSend_[i]);
    }
  }

  // Chi legge un punto come sidechain e chi lo scrive non lavorano insieme: chi viene dopo nell'ordine di sempre aspetta l'altro
  void Mixer::depend(int first, int count)
  {
    int at[Strips];
    for (int k = 0; k < count; k++)
    {
      const int i = first < Channels ? order_[k] : first + k;
      at[i] = k, memset(before_[i], 0, sizeof before_[i]);
      claimed_[i].store(!active_[i], std::memory_order_relaxed), done_[i].store(false, std::memory_order_relaxed);
    }
    todos_ = 0;
    for (int k = 0; k < count; k++)
    {
      const int i = first < Channels ? order_[k] : first + k;
      if (!active_[i]) continue;
      todo_[todos_++] = i;
      if (late_[i])
        for (int q = 0; q < fx::Slots; q++)
        {
          const int from = rack[i].key(q);
          if (from < first || from >= first + count || from == i || !active_[from]) continue;
          const int a = at[from] < at[i] ? from : i, b = a == i ? from : i;       // a prima di b
          before_[b][a / 32] |= 1u << a % 32;
        }
    }
  }
  bool Mixer::ready(int i) const
  {
    if (i < Channels && input_[i] >= Er1 && input_[i] <= Er34 && !erReady_.load(std::memory_order_acquire))
      return false;
    for (int w = 0; w < 3; w++)
      for (uint32_t m = before_[i][w]; m; m &= m - 1)
        if (!done_[w * 32 + __builtin_ctz(m)].load(std::memory_order_acquire))
          return false;
    return true;
  }
  void Mixer::serve()
  {
    int64_t spent = 0;
    for (int turns = 0;;)
    {
      bool left = false, moved = false;
      for (int k = 0; k < todos_; k++)
      {
        const int i = todo_[k];
        if (claimed_[i].load(std::memory_order_relaxed)) continue;
        if (!ready(i)) { left = true; continue; }
        if (claimed_[i].exchange(true, std::memory_order_acq_rel)) continue;
        const int64_t t0 = gauge::ns();
        prepare(i);
        spent += gauge::ns() - t0;
        done_[i].store(true, std::memory_order_release);
        moved = true;
      }
      if (!left) break;
      if (moved) turns = 0;
      else crew::rest(turns);
    }
    if (spent) gauge::now[gauge::Effects] += (int)(spent / 100);
  }

  // Ritorni o submix: gli effetti insieme, poi le somme in ordine
  void Mixer::groups(int first, int count, float (*bus)[2][MaxFrames])
  {
    const int n = n_;
    int racks = 0;
    for (int k = 0; k < count; k++)
      if ((active_[first + k] = rack[first + k].any()))        // l'ER-301 riceve le mandate come sono: gli effetti lavorano su una copia
        racks++, memcpy(lane_[first + k].s[0], bus[k][0], sizeof(float) * n), memcpy(lane_[first + k].s[1], bus[k][1], sizeof(float) * n);
    // Il punto preso come sidechain si scrive dopo, qui sotto: chi lo legge nello stesso giro deve farlo nell'ordine giusto, uno alla volta
    bool tied = false;
    for (int k = 0; k < count; k++)
      for (int q = 0; late_[first + k] && q < fx::Slots; q++)
      {
        const int from = rack[first + k].key(q);
        tied |= from >= first && from < first + count;
      }
    if (racks > 1 && !tied)
    {
      depend(first, count);
      crew::call(help, this);
      serve();
      crew::dismiss();
    }
    for (int k = 0; k < count; k++)
    {
      const int i = first + k;
      if (active_[i] && (racks < 2 || tied)) { gauge::Span t(gauge::Effects); prepare(i); }
      float *l = active_[i] ? lane_[i].s[0] : bus[k][0], *r = active_[i] ? lane_[i].s[1] : bus[k][1];
      if (keyed_[i])
        memcpy(key_[i][0], l, sizeof(float) * n), memcpy(key_[i][1], r, sizeof(float) * n);
      run(i, l, r, false, !strip[i].muted(), n);
    }
  }

  void Mixer::begin(const float *inL, const float *inR, int n, const float *(*drum)[2])
  {
    n_ = n = std::min(n, (int)MaxFrames);
    inL_ = inL, inR_ = inR;
    drums_ = drum != 0;
    for (int b = 0; b < Channels + 1 + Subs + 3; b++)
      drum_[b][0] = drum ? drum[b][0] : 0, drum_[b][1] = drum ? drum[b][1] : 0;
    erReady_.store(false, std::memory_order_relaxed);
    memset(out_, 0, sizeof out_);
    memset(send_, 0, sizeof send_);
    memset(sub_, 0, sizeof sub_);
    memset(master_, 0, sizeof master_);
    tapNow_ = tap;
    if (tapNow_ >= 0)
      memset(tap_, 0, sizeof tap_);

    if (looking >= 0)
      memset(look_, 0, sizeof look_);
    if (printing)
      memset(print_, 0, sizeof print_);

    soloing_ = false;
    for (int i = 0; i < Channels; i++)
      soloing_ |= strip[i].solo, input_[i] = strip[i].input;
    // Chi fa da sidechain a un altro canale passa prima: cosi' la compressione non arriva un blocco dopo
    for (int i = 0; i < Strips; i++)
      keyed_[i] = late_[i] = false;
    for (int i = 0; i < Strips; i++)
      if (rack[i].any())
        for (int k = 0; k < fx::Slots; k++)
        {
          const int from = rack[i].key(k);
          if (from >= 0 && from < Strips)
            keyed_[from] = true, late_[i] = true;
        }
    int m = 0;
    for (int pass = 0; pass < 2; pass++)
      for (int i = 0; i < Channels; i++)
        if (pass == (keyed_[i] && !late_[i] ? 0 : 1))
          order_[m++] = i;
    for (int i = 0; i < Channels; i++)
      active_[i] = rack[i].any() || keyed_[i];
    depend(0, Channels);
  }

  void Mixer::end(const float *er, const float *click)
  {
    const int n = n_;
    for (int c = 0; c < 4; c++)
      for (int i = 0; i < n; i++)
        er_[c][i] = fminf(fmaxf(er[i * 4 + c], -1), 1) * ErScale;
    erReady_.store(true, std::memory_order_release);
    serve();
    {
      gauge::Span t(gauge::Waiting);
      crew::dismiss();                               // chi aveva preso un canale lo finisce
    }
    for (int k = 0; k < Channels; k++)
      channel(order_[k]);
    // Campionatore diretto a master, submix e uscite: non passa dai canali
    if (drums_ && !soloing_)
      for (int b = Channels; b < Channels + 1 + Subs + 3; b++)
        for (int c = 0; c < 2; c++)
          if (drum_[b][c])
            add(b == Channels ? master_[c] : b <= Channels + Subs ? sub_[b - Channels - 1][c] : out_[(b - Channels - 1 - Subs) * 2 + c], drum_[b][c], ErScale, ErScale, n);
    // I ritorni dopo tutti i canali: il bus e' completo e non c'e' ritardo
    groups(FirstReturn, Sends, send_);
    groups(FirstSub, Subs, sub_);
    if (mon_[0] && (monAt_ > 0 || monTo_ > 0))
      for (int c = 0; c < 2; c++)
        add(master_[c], mon_[c], monAt_, monTo_, n);
    monAt_ = monTo_;
    groups(Master, 1, &master_);
    {
      bool loud = false;
      for (int c = 0; c < Outs; c++)
        for (int i = 0; i < n; i += 4)
          loud |= fabsf(out_[c][i]) > 3e-4f;
      still.store(loud ? 0 : std::min(still.load(std::memory_order_relaxed) + 1, 1 << 24), std::memory_order_relaxed);
    }
    int m = strip[Master].output;
    if (click)
      for (int c = 0; c < 2; c++)
        add(target(m >= Out12 ? m : (int)Out12, c), click, ErScale, ErScale, n);
  }

  // ------------------------------------------------------------------ file

  // Nei file i primi 16 canali, i ritorni, i submix e il master hanno i numeri di sempre (0-24); gli altri canali vengono dopo
  static int toFile(int i) { return i < 16 ? i : i >= Channels ? i - Channels + 16 : i - 16 + 25; }
  static int fromFile(int i) { return i < 0 || i >= Strips ? -1 : i < 16 ? i : i < 25 ? i - 16 + Channels : i - 25 + 16; }

  bool Mixer::save(const char *path)
  {
    dirty = false;
    std::string o = "MIXER 1\n";
    char b[200];
    for (int i = 0; i < Strips; i++)
    {
      Strip &s = strip[i];
      snprintf(b, sizeof b, "strip %d %d %d %.4f %.4f %d %d %.4f %.4f %.4f %.4f\n", toFile(i), (int)s.input, (int)s.output, (float)s.level, (float)s.pan, (int)s.mute, (int)s.solo,
               (float)s.send[0], (float)s.send[1], (float)s.send[2], (float)s.send[3]);
      o += b;
    }
    for (int i = 0; i < Channels; i++)
    {
      Strip &s = strip[i];
      snprintf(b, sizeof b, "pre %d %d %d %d %d\n", toFile(i), (int)s.pre[0], (int)s.pre[1], (int)s.pre[2], (int)s.pre[3]);
      o += b;
    }
    for (int i = 0; i < Strips; i++)
      for (int k = 0; k < fx::Slots; k++)
      {
        const std::string q = rack[i].write(k);
        if (!q.empty())
          o += "fx " + std::to_string(toFile(i)) + " " + std::to_string(k) + " " + q + "\n";
      }
    o += "end\n";
    std::string tmp = std::string(path) + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    bool ok = f && fwrite(o.data(), 1, o.size(), f) == o.size();
    if (f)
      ok = !fclose(f) && ok;
    ok = ok && !rename(tmp.c_str(), path);
    if (!ok)
      dirty = true;
    return ok;
  }

  static float inside(float v, float lo, float hi)   // anche i NaN diventano lo; con -ffast-math vanno riconosciuti dai bit
  {
    uint32_t i;
    memcpy(&i, &v, 4);
    return (i & 0x7F800000) != 0x7F800000 && v > lo ? (v < hi ? v : hi) : lo;
  }

  bool Mixer::load(const char *path)
  {
    FILE *f = fopen(path, "rb");
    if (!f)
      return false;
    struct Row { bool set; int in, out, mute, solo; float level, pan, send[4]; int pre[4]; } rows[Strips];
    memset(rows, 0, sizeof rows);
    int pre[4], i, a, b;
    bool head = false, end = false;
    char line[1024];
    std::string chain[Strips][fx::Slots];
    while (fgets(line, sizeof line, f))
    {
      Row r;
      if (!strncmp(line, "MIXER 1", 7))
        head = true;
      else if (!strncmp(line, "end", 3))
        end = true;
      else if (sscanf(line, "strip %d %d %d %f %f %d %d %f %f %f %f", &i, &r.in, &r.out, &r.level, &r.pan, &r.mute, &r.solo, &r.send[0], &r.send[1], &r.send[2], &r.send[3]) == 11 && (i = fromFile(i)) >= 0)
        r.set = true, memset(r.pre, 0, sizeof r.pre), rows[i] = r;
      else if (sscanf(line, "pre %d %d %d %d %d", &i, pre, pre + 1, pre + 2, pre + 3) == 5 && (i = fromFile(i)) >= 0 && i < Channels)
        memcpy(rows[i].pre, pre, sizeof pre);
      else if (sscanf(line, "fx %d %d %n", &i, &a, &b) == 2 && (i = fromFile(i)) >= 0 && a >= 0 && a < fx::Slots)
        chain[i][a] = line + b;
      else if (sscanf(line, "bus %d %d %d", &i, &a, &b) == 3 && i >= 0 && i < Sends)
      {
        // Versione 9: pre/post valeva per tutto il bus, e l'uscita diretta della mandata ora e' quella del ritorno
        for (int c = 0; c < Channels; c++)
          rows[c].pre[i] = a;
        if (b >= Out12 && b <= Out78)
          rows[FirstReturn + i].out = b;
      }
    }
    fclose(f);
    if (!head || !end)
      return false;
    for (i = 0; i < Strips; i++)
    {
      const Row &r = rows[i];
      if (!r.set)
        continue;
      Strip &s = strip[i];
      s.input = i < Channels && r.in >= 0 && r.in < NInputs ? r.in : (int)NoInput;
      s.output = allowed(i, r.out) ? r.out : i == Master ? (int)Out12 : (int)ToMaster;
      s.level = inside(r.level, 0, 1);
      s.pan = inside(r.pan, -1, 1);
      s.mute = r.mute != 0;
      s.solo = i < Channels && r.solo;
      for (int k = 0; k < Sends; k++)
        s.send[k] = i < Channels ? inside(r.send[k], 0, 1) : 0, s.pre[k] = i < Channels && r.pre[k];
    }
    for (i = 0; i < Strips; i++)
      for (a = 0; a < fx::Slots; a++)
      {
        rack[i].read(a, chain[i][a].c_str());
        if (!fx::allowed(rack[i].slot[a].type, i))
          rack[i].put(a, fx::None);
      }
    dirty = false;
    return true;
  }
}
