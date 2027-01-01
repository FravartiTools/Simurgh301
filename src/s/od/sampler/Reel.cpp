#include <od/sampler/Home.h>
#include <od/sampler/Reel.h>
#include <od/sampler/Data.h>
#include <algorithm>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace smp
{
  struct Hold { pthread_mutex_t &m; explicit Hold(pthread_mutex_t &x) : m(x) { pthread_mutex_lock(&m); } ~Hold() { pthread_mutex_unlock(&m); } };
  static uint64_t keyOf(int id, int64_t piece) { return (uint64_t)id << 32 | (uint32_t)(piece + 1); }
  static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; for (int i = n; i--;) v = v << 8 | p[i]; return v; }

  Reel::Reel(int rate) : rate_(rate)
  {
    pthread_mutex_init(&mutex_, 0);
    level[0] = level[1] = 0;
    memset(bus_, 0, sizeof bus_);
    changed(), dirty = false;
  }
  Reel::~Reel()
  {
    stop_ = true;
    if (running_)
      pthread_join(reader_, 0), pthread_join(writer_, 0), pthread_join(importer_, 0);
    for (auto &f : files_)
      if (f.second.fd >= 0) ::close(f.second.fd);
    pthread_mutex_destroy(&mutex_);
  }
  void Reel::start()
  {
    if (running_) return;
    running_ = true;
    pthread_create(&reader_, 0, readRun, this);
    pthread_create(&writer_, 0, writeRun, this);
    pthread_create(&importer_, 0, importRun, this);
  }
  void *Reel::readRun(void *p) { ((Reel *)p)->reading(); return 0; }
  void *Reel::importRun(void *p) { ((Reel *)p)->importLoop(); return 0; }
  void *Reel::writeRun(void *p) { ((Reel *)p)->writing(); return 0; }
  void Reel::changed() { for (int i = 0; i < Slots; i++) stereo_[i] = strip[i].stereo, outs[i] = strip[i].out, sources[i] = strip[i].source, gains[i] = strip[i].gain; dirty = true; }
  void Reel::rename(int s, const std::string &n) { Hold h(mutex_); strip[s].name = n; dirty = true; }
  void Reel::fail(const std::string &e) { Hold h(mutex_); error_ = e; }
  std::string Reel::error() { Hold h(mutex_); std::string e; e.swap(error_); return e; }

  // ------------------------------------------------------------------ elenco

  bool Reel::take(int id, Take &t)
  {
    Hold h(mutex_);
    auto i = items_.find(id);
    if (i == items_.end()) return false;
    t = i->second;
    if (t.live && i->second.made < 0) t.frames = recFrames_;
    return true;
  }
  void Reel::prepare(const std::string &dir)
  {
    if (state_ != Idle && state_ != Ready) return;
    Hold h(mutex_);
    recDir_ = dir;
    if (state_ == Ready) return;
    if (!ringed_)
      ring_.assign((size_t)Ring * 2, 0.0f), ringed_ = true;       // le pagine si toccano qui, non nel thread audio
    in_ = outAt_ = 0, recFrames_ = 0, written_ = 0, tail_ = 0, tooSlow_ = false;
    recId_ = next_++;
    state_ = Ready;
  }

  bool Reel::header(int fd, int channels, int rate, int64_t frames)
  {
    uint8_t b[44];
    const uint32_t len = (uint32_t)std::min<int64_t>(frames * 3 * channels, 0xFFFFFF00u);
    auto put = [&](int at, uint32_t v, int n) { for (int i = 0; i < n; i++) b[at + i] = v >> (8 * i); };
    memcpy(b, "RIFF", 4), put(4, 36 + len, 4), memcpy(b + 8, "WAVEfmt ", 8), put(16, 16, 4), put(20, 1, 2), put(22, channels, 2);
    put(24, rate, 4), put(28, rate * 3 * channels, 4), put(32, 3 * channels, 2), put(34, 24, 2), memcpy(b + 36, "data", 4), put(40, len, 4);
    return pwrite(fd, b, 44, 0) == 44;
  }
  // Legge l'intestazione: canali, formato, dove comincia l'audio e quanto e' lungo
  static bool probe(const std::string &path, int &fd, int &channels, int &rate, int &bytes, bool &real, int64_t &data, int64_t &frames)
  {
    fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    uint8_t b[64];
    struct stat st;
    if (fstat(fd, &st) || pread(fd, b, 12, 0) != 12 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return false;
    int kind = 0, bits = 0;
    channels = rate = 0;
    for (int64_t at = 12; pread(fd, b, 8, at) == 8;)
    {
      const uint32_t n = le(b + 4, 4);
      if (!memcmp(b, "fmt ", 4))
      {
        if (pread(fd, b, 26, at + 8) < 16) return false;
        kind = le(b, 2), channels = le(b + 2, 2), rate = le(b + 4, 4), bits = le(b + 14, 2);
        if (kind == 0xFFFE) kind = le(b + 24, 2);
      }
      else if (!memcmp(b, "data", 4))
      {
        data = at + 8, bytes = bits / 8, real = kind == 3;
        if (channels < 1 || channels > 2 || !(kind == 1 ? bits == 16 || bits == 24 || bits == 32 : kind == 3 && bits == 32)) return false;
        const int64_t left = st.st_size - data;
        frames = (n && n <= left ? n : left) / (bytes * channels);       // spento a meta' registrazione: vale la lunghezza del file
        return true;
      }
      at += 8 + (int64_t)n + (n & 1);
    }
    return false;
  }
  int Reel::add(const std::string &path, std::string &error)
  {
    int fd = -1, channels, rate, bytes; bool real; int64_t data, frames;
    const bool ok = probe(path, fd, channels, rate, bytes, real, data, frames);
    if (fd >= 0) ::close(fd);
    if (!ok || rate != rate_ || frames < 1)
    {
      AudioFile a;
      if (!a.open(path, error)) return 0;
      Hold h(mutex_);
      for (auto &i : items_) if (i.second.source == path && !i.second.missing) return i.first;
      const std::string dir = recordDir();
      const size_t k = path.rfind('/') + 1, dot = path.rfind('.');
      const std::string stem = path.substr(k, dot != std::string::npos && dot > k ? dot - k : std::string::npos);
      mkdir(dir.c_str(), 0755);
      std::string to = dir + "/" + stem + ".wav";
      for (int n = 2; (fd = ::open(to.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644)) < 0 && errno == EEXIST && n < 10000; n++) to = dir + "/" + stem + " " + std::to_string(n) + ".wav";
      if (fd < 0 || !header(fd, a.channels, rate_, 0)) { if (fd >= 0) ::close(fd); error = "CANNOT WRITE THE AUDIO FILE"; return 0; }
      ::close(fd);
      Item &t = items_[next_];
      t.path = to, t.source = path, t.channels = a.channels, t.frames = (a.frames * rate_ + a.rate - 1) / a.rate, t.live = true, t.made = 0;
      imports_.push_back({path, next_});
      jobs_++;
      dirty = true;
      return next_++;
    }
    Hold h(mutex_);
    for (auto &i : items_) if (i.second.path == path && !i.second.missing) return i.first;
    Item &t = items_[next_];
    t.path = path, t.channels = channels, t.frames = frames;
    dirty = true;
    return next_++;
  }

  int Reel::importing()
  {
    Hold h(mutex_);
    if (imports_.empty()) return -1;
    auto i = items_.find(imports_[0].id);
    return i == items_.end() ? 0 : (int)(std::max<int64_t>(i->second.made, 0) * 100 / std::max<int64_t>(i->second.frames, 1));
  }
  void Reel::importLoop()
  {
    while (!stop_)
    {
      Import j; bool any = false;
      { Hold h(mutex_); if (!imports_.empty()) j = imports_[0], any = true; }
      if (!any) { usleep(20000); continue; }
      convert(j);
      { Hold h(mutex_); imports_.erase(imports_.begin()); }
      jobs_--;
    }
  }
  // Ricampiona con un filtro sinc a fasi (finestra di Kaiser, 64 punti, di piu' se la frequenza scende) e scrive a 24 bit
  void Reel::convert(const Import &j)
  {
    static const int Block = 8192;
    AudioFile a;
    std::string path, why;
    int64_t frames = 0;
    { Hold h(mutex_); auto i = items_.find(j.id); if (i != items_.end()) path = i->second.path, frames = i->second.frames; }
    int fd = -1;
    bool ok = !drop_ && !path.empty() && a.open(j.from, why) && (fd = ::open(path.c_str(), O_WRONLY | O_CLOEXEC)) >= 0;
    if (!ok && why.empty()) why = "CANNOT WRITE THE AUDIO FILE";
    if (ok)
    {
      const int ch = a.channels, src = a.rate, dst = rate_;
      int g = src, q = dst;
      while (q) { const int t = g % q; g = q, q = t; }
      const int phases = std::min(dst / g, 2048);
      const double low = src > dst ? (double)dst / src : 1, cut = src == dst ? 1 : low * .96;
      const int half = src == dst ? 0 : (int)ceil(32 / low), taps = 2 * half;
      std::vector<float> table((size_t)(phases + 1) * taps);
      auto bessel = [](double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) t *= x / (2 * k) * x / (2 * k), s += t; return s; };
      for (int p = 0; p <= phases && half; p++)
      {
        double sum = 0;
        for (int k = 0; k < taps; k++)
        {
          const double x = k - half + 1 - p / (double)phases, w = x / half, y = M_PI * x * cut;
          const double v = (fabs(y) < 1e-9 ? 1 : sin(y) / y) * (fabs(w) < 1 ? bessel(9 * sqrt(1 - w * w)) / bessel(9) : 0);
          table[(size_t)p * taps + k] = v, sum += v;
        }
        for (int k = 0; k < taps; k++) table[(size_t)p * taps + k] /= sum;      // il continuo passa uguale in ogni fase
      }
      std::vector<float> in((size_t)half * ch, 0.0f), x((size_t)Block * 2);      // in: comincia half campioni prima dell'inizio del file
      int64_t base = -half;                          // a quale campione del file corrisponde in[0]
      std::vector<uint8_t> buf((size_t)Block * 3 * ch);
      bool over = false;
      for (int64_t at = 0; ok && at < frames;)
      {
        if (drop_ || stop_) { ok = false; break; }
        const int n = (int)std::min<int64_t>(Block, frames - at);
        const int64_t first = at * src / dst - half, last = (at + n - 1) * src / dst + half + 2;
        if (first > base) in.erase(in.begin(), in.begin() + (size_t)std::min<int64_t>((first - base) * ch, in.size())), base = first;
        while (base + (int64_t)(in.size() / ch) < last)
        {
          const size_t had = in.size();
          in.resize(had + (size_t)Block * ch, 0.0f);
          const int got = over ? 0 : a.read(&in[had], Block);
          if (got < Block) { over = true; std::fill(in.begin() + had + (size_t)got * ch, in.end(), 0.0f); }
        }
        for (int i = 0; i < n; i++)
        {
          const int64_t pos = (at + i) * src, whole = pos / dst;
          float v[2] = {0, 0};
          if (!half) for (int c = 0; c < ch; c++) v[c] = in[(size_t)(whole - base) * ch + c];
          else
          {
            const float *w = &table[(size_t)((pos % dst) * phases / dst) * taps], *s = &in[(size_t)(whole - half + 1 - base) * ch];
            float l = 0, r = 0;
            if (ch == 2) for (int k = 0; k < taps; k++) l += w[k] * s[k * 2], r += w[k] * s[k * 2 + 1];
            else for (int k = 0; k < taps; k++) l += w[k] * s[k];
            v[0] = l, v[1] = r;
          }
          x[i * 2] = v[0], x[i * 2 + 1] = ch > 1 ? v[1] : v[0];
          for (int c = 0; c < ch; c++)
          {
            const int d = (int)lrintf(std::min(std::max(v[c], -1.0f), 8388607 / 8388608.0f) * 8388608.0f);
            uint8_t *p = &buf[(size_t)(i * ch + c) * 3];
            p[0] = d, p[1] = d >> 8, p[2] = d >> 16;
          }
        }
        const size_t bytes = (size_t)n * 3 * ch;
        for (size_t done = 0; done < bytes;)
        {
          const ssize_t w = pwrite(fd, &buf[done], bytes - done, 44 + at * 3 * ch + (int64_t)done);
          if (w < 0 && errno == EINTR) continue;
          if (w <= 0) { ok = false, why = "IMPORT STOPPED: IS THE DISK FULL?"; break; }
          done += w;
        }
        if (!ok) break;
        Hold h(mutex_);
        auto i = items_.find(j.id);
        if (i == items_.end()) { ok = false; break; }
        peak(i->second, at, x.data(), n);
        i->second.made = at += n;
      }
      ok = ok && header(fd, ch, dst, frames) && !fdatasync(fd);
      ::close(fd);
    }
    Hold h(mutex_);
    auto i = items_.find(j.id);
    if (i != items_.end()) i->second.live = false, i->second.made = -1, i->second.scanned = true, i->second.missing = !ok;
    if (!ok && !path.empty()) remove(path.c_str());
    if (!ok && !drop_ && !stop_) error_ = why;
    dirty = true, clean_ = true;
  }

  void Reel::peak(Item &t, int64_t at, const float *x, int n)
  {
    const size_t need = (size_t)((at + n + Bin - 1) / Bin) * 2;
    if (t.peaks.size() < need) t.peaks.resize(need, 0);
    for (int i = 0; i < n; i++)
    {
      const float v = (x[i * 2] + x[i * 2 + 1]) * .5f;
      const int q = (int)(std::min(std::max(v, -1.0f), 1.0f) * 127);
      int8_t *p = &t.peaks[(size_t)((at + i) / Bin) * 2];
      if (q < p[0]) p[0] = q;
      if (q > p[1]) p[1] = q;
    }
  }
  bool Reel::shape(int id, int64_t from, int64_t to, float &lo, float &hi)
  {
    Hold h(mutex_);
    auto i = items_.find(id);
    if (i == items_.end()) return false;
    const std::vector<int8_t> &p = i->second.peaks;
    const int64_t a = std::max<int64_t>(from, 0) / Bin, b = std::max(a + 1, (to + Bin - 1) / Bin);
    if ((size_t)a * 2 >= p.size()) return false;
    int l = 127, u = -127;
    for (int64_t k = a; k < b && (size_t)k * 2 < p.size(); k++) l = std::min<int>(l, p[k * 2]), u = std::max<int>(u, p[k * 2 + 1]);
    lo = l / 127.0f, hi = u / 127.0f;
    return true;
  }

  // ------------------------------------------------------------------ lettura

  bool Reel::open(int id, File &f)
  {
    if (f.fd >= 0) return true;
    int channels, rate; int64_t frames;
    std::string path;
    bool live;
    {
      Hold h(mutex_);
      auto i = items_.find(id);
      if (i == items_.end() || i->second.path.empty()) return false;
      path = i->second.path, live = i->second.live, channels = i->second.channels;
    }
    if (live)                                        // si sta ancora scrivendo: l'intestazione e' provvisoria, ma il formato e' il nostro
    {
      f.fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
      f.data = 44, f.bytes = 3, f.real = false;
      return f.fd >= 0;
    }
    const bool ok = probe(path, f.fd, channels, rate, f.bytes, f.real, f.data, frames) && rate == rate_;
    if (!ok && f.fd >= 0) ::close(f.fd), f.fd = -1;
    Hold h(mutex_);
    auto i = items_.find(id);
    if (i != items_.end())
    {
      i->second.missing = !ok;
      if (ok) i->second.frames = frames, i->second.channels = channels;
    }
    return ok;
  }

  // Un pezzo, sempre in stereo. whole = falso: il file si sta scrivendo e non ci arriva ancora
  bool Reel::fetch(int id, int piece, float *to, bool &whole)
  {
    File &f = files_[id];
    f.used = clock_;
    whole = true;
    if (!open(id, f)) return false;
    int channels; int64_t frames;
    {
      Hold h(mutex_);
      auto i = items_.find(id);
      if (i == items_.end()) return false;
      channels = i->second.channels;
      frames = !i->second.live ? i->second.frames : i->second.made >= 0 ? i->second.made : written_.load();
      whole = !i->second.live || (int64_t)(piece + 1) * Piece <= frames;
    }
    if (!whole) return false;
    const int64_t at = (int64_t)piece * Piece;
    const int n = (int)std::min<int64_t>(Piece, std::max<int64_t>(frames - at, 0)), size = f.bytes * channels;
    static thread_local std::vector<uint8_t> raw;
    raw.resize((size_t)Piece * size);
    ssize_t got = 0;
    while (got < (ssize_t)n * size)
    {
      const ssize_t r = pread(f.fd, &raw[got], (size_t)n * size - got, f.data + at * size + got);
      if (r < 0 && errno == EINTR) continue;
      if (r <= 0) break;
      got += r;
    }
    if (got < (ssize_t)n * size)                     // disco staccato: si riprova, magari torna
    {
      ::close(f.fd), f.fd = -1;
      return false;
    }
    for (int i = 0; i < n; i++)
      for (int c = 0; c < 2; c++)
      {
        const uint8_t *p = &raw[(size_t)i * size + (channels > 1 ? c * f.bytes : 0)];
        float v;
        if (f.real) { uint32_t u = le(p, 4); memcpy(&v, &u, 4); }
        else v = f.bytes == 2 ? (int16_t)le(p, 2) / 32768.0f : f.bytes == 3 ? (int32_t)(le(p, 3) << 8) / 2147483648.0f : (int32_t)le(p, 4) / 2147483648.0f;
        to[i * 2 + c] = v;
      }
    std::fill(to + n * 2, to + Piece * 2, 0.0f);
    return true;
  }

  bool Reel::scan()
  {
    int id = 0; int64_t at = 0, end = 0;
    {
      Hold h(mutex_);
      for (auto &i : items_)
        if (!i.second.live && !i.second.scanned && !i.second.missing) { id = i.first, at = i.second.seen, end = i.second.frames; break; }
    }
    if (!id) return false;
    std::vector<float> x((size_t)Piece * 2);
    bool whole;
    const bool ok = at >= end || fetch(id, (int)(at / Piece), x.data(), whole);
    Hold h(mutex_);
    auto i = items_.find(id);
    if (i == items_.end()) return true;
    if (!ok) { i->second.scanned = true; return true; }
    if (at < end) peak(i->second, at, x.data(), (int)std::min<int64_t>(Piece, end - at)), i->second.seen = at + Piece;
    if (i->second.seen >= i->second.frames) i->second.scanned = true;
    return true;
  }

  void Reel::reading()
  {
    static const int MaxWants = 512;
    std::vector<seq::AudioWant> want(MaxWants);
    std::map<uint64_t, uint32_t> sick;               // pezzi che non si leggono: non ci si incaponisce
    while (!stop_)
    {
      clock_++;
      const int n = ahead ? ahead(who, want.data(), MaxWants) : 0;
      if (n && !pooled_)
      {
        pool_.assign((size_t)Cache * Piece * 2, 0.0f);
        for (int i = 0; i < Cache; i++) box_[i].data = &pool_[(size_t)i * Piece * 2];
        pooled_ = true;
      }
      if (purge_.exchange(false))                    // un altro progetto: gli stessi numeri sono altri file
        for (Box &b : box_) { b.key = 0; while (b.readers) usleep(100); }
      if (clean_.exchange(false))
      {
        for (auto &f : files_) if (f.second.fd >= 0) ::close(f.second.fd);
        files_.clear(), sick.clear();
      }
      // Prima si segna tutto cio' che serve ed e' gia' qui, poi si legge il primo che manca; e si ricomincia, che intanto la musica va avanti
      uint64_t missing = 0;
      int count = 0;
      for (int i = 0; i < n; i++)
        for (int64_t p = std::max<int64_t>(want[i].from, 0) / Piece; p * Piece < want[i].to; p++)
        {
          if (++count > Cache - 24) break;
          const uint64_t key = keyOf(want[i].take, p);
          const int at = find(key, 0);
          if (at >= 0) { box_[at].age = clock_; continue; }
          if (missing) continue;
          auto s = sick.find(key);
          if (s != sick.end() && clock_ - s->second < 40) continue;
          missing = key;
        }
      if (missing)
      {
        int victim = 0;
        for (int i = 0; i < Cache; i++)
        {
          if (!box_[i].key.load(std::memory_order_relaxed)) { victim = i; break; }
          if (clock_ - box_[i].age > clock_ - box_[victim].age) victim = i;
        }
        Box &b = box_[victim];
        b.key = 0;
        while (b.readers) usleep(100);               // il thread audio sta finendo di leggerlo
        bool whole = true;
        if (fetch((int)(missing >> 32), (int)(uint32_t)missing - 1, b.data, whole))
          b.age = clock_, b.key = missing, sick.erase(missing);
        else
          sick[missing] = whole ? clock_ : clock_ - 38;
        if (sick.size() > 2000) sick.clear();
        continue;
      }
      // Pochi file aperti: gli altri si riaprono quando servono
      if (files_.size() > 48)
      {
        for (auto f = files_.begin(); f != files_.end();)
        {
          if (clock_ - f->second.used <= 200) { ++f; continue; }
          if (f->second.fd >= 0) ::close(f->second.fd);
          f = files_.erase(f);
        }
      }
      if (!scan()) usleep(15000);
    }
  }

  // ------------------------------------------------------------------ scrittura

  void Reel::writing()
  {
    int fd = -1, id = 0, channels = 2;
    std::vector<uint8_t> buf;
    std::vector<float> x(8192 * 2);
    bool broken = false;
    while (true)
    {
      const int st = state_;                         // prima lo stato, poi la coda: niente resta indietro
      if (st == Rolling || st == Closing)
      {
        if (fd < 0 && !broken)
        {
          id = recId_;
          std::string dir, path;
          Hold h(mutex_);
          dir = recDir_;
          channels = recStereo_ ? 2 : 1;
          mkdir(dir.c_str(), 0755);
          for (int k = 1; k < 10000; k++)
          {
            char name[96];
            snprintf(name, sizeof name, "/%s %03d.wav", label(slot_).c_str(), k);
            for (char *c = name + 1; *c; c++) if (*c == '/' || *c == ':' || *c == '*' || *c == '?' || *c == '"' || *c == '\\' || *c == '|' || *c == '<' || *c == '>') *c = '-';
            path = dir + name;
            fd = ::open(path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
            if (fd >= 0 || errno != EEXIST) break;
          }
          Item &t = items_[id];
          t.path = path, t.channels = channels, t.live = true;
          if (fd < 0 || !header(fd, channels, rate_, 0)) broken = true, error_ = "CANNOT WRITE THE AUDIO FILE";
        }
        const uint32_t r = outAt_.load(std::memory_order_relaxed), have = in_.load(std::memory_order_acquire) - r;
        const int n = (int)std::min<uint32_t>(have, 8192);
        if (n && (n == 8192 || st == Closing))
        {
          for (int i = 0; i < n; i++)
          {
            const float *s = &ring_[(size_t)((r + i) & (Ring - 1)) * 2];
            x[i * 2] = s[0], x[i * 2 + 1] = s[1];
          }
          outAt_.store(r + n, std::memory_order_release);
          buf.resize((size_t)n * 3 * channels);
          for (int i = 0; i < n * channels; i++)
          {
            const float s = channels > 1 ? x[i] : (x[i * 2] + x[i * 2 + 1]) * .5f;
            const int v = (int)lrintf(std::min(std::max(s, -1.0f), 8388607 / 8388608.0f) * 8388608.0f);
            buf[i * 3] = v, buf[i * 3 + 1] = v >> 8, buf[i * 3 + 2] = v >> 16;
          }
          const int64_t at = written_;
          for (size_t done = 0; !broken && done < buf.size();)
          {
            const ssize_t w = pwrite(fd, &buf[done], buf.size() - done, 44 + at * 3 * channels + (int64_t)done);
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) { broken = true; fail("RECORDING STOPPED: IS THE DISK FULL?"); break; }
            done += w;
          }
          if (!broken)
          {
            Hold h(mutex_);
            peak(items_[id], at, x.data(), n);
            written_ = at + n;
          }
          if (!broken && (at + n) / 8192 % 32 == 0) header(fd, channels, rate_, at + n);     // se va via la corrente si perdono solo gli ultimi secondi
          continue;
        }
        if (st == Closing && !n)
        {
          if (fd >= 0) header(fd, channels, rate_, written_), fdatasync(fd), ::close(fd), fd = -1;
          if (tooSlow_) fail("THE DISK IS TOO SLOW: SOME AUDIO WAS LOST");
          {
            Hold h(mutex_);
            Item &t = items_[id];
            t.live = false, t.frames = written_, t.scanned = true, t.seen = t.frames, t.missing = t.frames == 0;
            recId_ = 0;
          }
          clean_ = true;                             // chi legge riapre il file, ora completo
          broken = false, dirty = true;
          state_ = Idle;
          continue;
        }
      }
      // Spostamenti e copie verso la cartella del progetto
      Job j; bool any = false;
      {
        Hold h(mutex_);
        if (!todo_.empty()) j = todo_.front(), todo_.erase(todo_.begin()), any = true;
      }
      if (any)
      {
        bool ok = j.move && !::rename(j.from.c_str(), j.to.c_str());
        if (!ok)
        {
          const std::string tmp = j.to + ".tmp";
          const int a = ::open(j.from.c_str(), O_RDONLY | O_CLOEXEC), b = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
          ok = a >= 0 && b >= 0;
          buf.resize(1 << 18);
          for (ssize_t n; ok && (n = ::read(a, buf.data(), buf.size())) != 0;) ok = n > 0 && ::write(b, buf.data(), n) == n;
          if (b >= 0) ok = !fdatasync(b) && ok, ok = !::close(b) && ok;
          if (a >= 0) ::close(a);
          ok = ok && !::rename(tmp.c_str(), j.to.c_str());
          if (!ok) remove(tmp.c_str());
          else if (j.move) remove(j.from.c_str());
        }
        Hold h(mutex_);
        if (ok) { auto i = items_.find(j.id); if (i != items_.end()) i->second.path = j.to; }
        else error_ = "AUDIO FILES NOT SAVED: IS THE DISK FULL?";
        if (todo_.empty())
        {
          for (const Late &q : rewrite_) if (!write(q.file, q.home)) error_ = "AUDIO TRACKS NOT SAVED: IS THE DISK FULL?";
          rewrite_.clear();
          dirty = true;
        }
        jobs_--;
        clean_ = true;
        continue;
      }
      if (stop_) break;
      usleep(st == Rolling ? 10000 : 20000);
    }
  }

  // ------------------------------------------------------------------ progetto

  // Con il mutex preso
  std::string Reel::text(const std::string &base)
  {
    std::string o = "AUDIO 1\n";
    char b[160];
    for (int i = 0; i < Slots; i++)
    {
      const Strip &q = strip[i];
      snprintf(b, sizeof b, "slot %d %d %d %d %d %d ", i, q.out, q.source, (int)q.stereo, q.monitor, q.gain);
      o += b + q.name + "\n";
    }
    snprintf(b, sizeof b, "offset %d\n", offset), o += b;
    for (auto &i : items_)
    {
      const Item &t = i.second;
      if ((t.live && t.made < 0) || t.path.empty()) continue;
      const bool in = !base.empty() && t.path.compare(0, base.size() + 1, base + "/") == 0;
      snprintf(b, sizeof b, "take %d %d %lld ", i.first, t.channels, (long long)t.frames);
      o += b + (in ? t.path.substr(base.size() + 1) : t.path) + "\n";
    }
    return o + "end\n";
  }
  bool Reel::write(const std::string &file, const std::string &base)
  {
    const std::string o = text(base), tmp = file + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    bool ok = f && fwrite(o.data(), 1, o.size(), f) == o.size();
    if (f) ok = !fclose(f) && ok;
    return ok && !::rename(tmp.c_str(), file.c_str());
  }
  bool Reel::save(const std::string &file, const std::string &home, const std::string &work, bool collect, const std::vector<int> *used)
  {
    for (bool again = !home.empty(); again;)         // una conversione che scrive fuori dal progetto: si aspetta, poi si sposta
    {
      again = false;
      { Hold h(mutex_); for (const Import &j : imports_) { auto i = items_.find(j.id); if (i != items_.end() && i->second.path.compare(0, home.size() + 7, home + "/audio/")) again = running_; } }
      if (again) usleep(10000);
    }
    Hold h(mutex_);
    if (home.empty())
    {
      dirty = false;
      const bool ok = write(file, folder);
      if (!ok) dirty = true;
      return ok;
    }
    const std::string dir = home + "/audio";
    for (auto &i : items_)
    {
      const Item &t = i.second;
      if (t.live || t.path.empty() || t.missing || (used && !std::binary_search(used->begin(), used->end(), i.first))) continue;
      const bool mine = !work.empty() && t.path.compare(0, work.size() + 1, work + "/") == 0, here = t.path.compare(0, dir.size() + 1, dir + "/") == 0;
      if (here || (!mine && !collect)) continue;
      mkdir(dir.c_str(), 0755);
      const size_t k = t.path.rfind('/') + 1, dot = t.path.rfind('.');
      const std::string stem = t.path.substr(k, dot > k && dot != std::string::npos ? dot - k : std::string::npos);
      std::string to = dir + "/" + stem + ".wav";
      auto busy = [&](const std::string &p) { for (const Job &j : todo_) if (j.to == p) return true; return access(p.c_str(), F_OK) == 0; };
      for (int n = 2; busy(to); n++) to = dir + "/" + stem + " " + std::to_string(n) + ".wav";
      todo_.push_back({t.path, to, i.first, mine});
      jobs_++;
    }
    if (todo_.empty()) return write(file, home);
    rewrite_.push_back({file, home});
    return write(file, home);                        // subito, con i nomi di adesso; di nuovo alla fine
  }
  void Reel::clear()
  {
    drop_ = true;
    wait();
    drop_ = false;
    for (int i = 0; i < 1000 && running_ && (state_ == Rolling || state_ == Closing); i++) usleep(5000);      // una registrazione appena fermata finisce di scriversi
    Hold h(mutex_);
    if (state_ == Ready) recId_ = 0, state_ = Idle;
    for (Strip &q : strip) q = Strip();
    items_.clear();
    changed();
    purge_ = clean_ = true;
  }
  bool Reel::load(const std::string &file)
  {
    clear();
    FILE *f = fopen(file.c_str(), "rb");
    if (!f) return false;
    const std::string base = file.substr(0, file.rfind('/'));
    char line[2048];
    bool head = false;
    Hold h(mutex_);
    while (fgets(line, sizeof line, f))
    {
      line[strcspn(line, "\r\n")] = 0;
      int a, b, c, d, e, g, at = 0; long long n;
      if (!strncmp(line, "AUDIO ", 6)) head = true;
      else if (!head) break;
      else if (sscanf(line, "slot %d %d %d %d %d %d%n", &a, &b, &c, &d, &e, &g, &at) == 6 && a >= 0 && a < Slots)
      {
        Strip &q = strip[a];
        q.out = std::max(b, 0), q.source = std::max(c, 0), q.stereo = d != 0, q.monitor = std::min(std::max(e, 0), 2), q.gain = std::min(std::max(g, -24), 24);
        q.name = line[at] ? line + at + 1 : "";
      }
      else if (sscanf(line, "offset %d", &a) == 1) offset = std::min(std::max(a, -4800), 4800);
      else if (sscanf(line, "take %d %d %lld %n", &a, &b, &n, &at) == 3 && a > 0 && at && line[at])
      {
        Item &t = items_[a];
        t.path = found(line[at] == '/' ? line + at : base + "/" + (line + at));
        t.channels = b, t.frames = n;
        t.missing = access(t.path.c_str(), R_OK) != 0;
        next_ = std::max(next_, a + 1);
      }
    }
    fclose(f);
    changed();
    clean_ = true;
    return head;
  }
  void Reel::wait() { while (jobs_ > 0 && running_) usleep(5000); }

  // ------------------------------------------------------------------ thread audio

  void Reel::hit(const seq::AudioHit &h)
  {
    if (h.slot < 0 || h.slot >= Slots) return;
    Voice &now = voice_[h.slot][0], &old = voice_[h.slot][1];
    if (!h.clip.take)
    {
      if (now.on && now.tail < 0) now.tail = Ramp;
      return;
    }
    // Lo stesso suono che va avanti (due pezzi tagliati e lasciati vicini, o una modifica in corsa): si continua senza stacchi
    const int64_t at = h.clip.from + h.skip;
    if (now.on && now.c.take == h.clip.take && (now.c.beat > 0) == (h.clip.beat > 0) && llabs(now.pos - at) <= (h.clip.beat > 0 ? 512 : 64))
    {
      now.c = h.clip, now.tail = -1;
      return;
    }
    if (now.on) { old = now; if (old.tail < 0) old.tail = Ramp; }
    now = Voice();
    now.on = true, now.c = h.clip, now.pos = at;
  }

  // Da from a to nel blocco. Se il disco non ha fatto in tempo c'e' silenzio, e si rientra sfumando
  // n campioni del file dalla cache, anche a cavallo di due parti; quelli che mancano valgono zero. Falso = ne mancava qualcuno
  bool Reel::copy(Voice &v, int64_t from, int n, float *to)
  {
    bool all = true;
    for (int i = 0; i < n;)
    {
      const int64_t at = from + i;
      if (at < 0) { to[i * 2] = to[i * 2 + 1] = 0, i++; continue; }
      const int64_t piece = at / Piece;
      const uint64_t key = keyOf(v.c.take, piece);
      const int in = (int)(at - piece * Piece), m = std::min(n - i, (int)Piece - in), k = pooled_.load(std::memory_order_acquire) ? find(key, v.box) : -1;
      bool got = false;
      if (k >= 0)
      {
        Box &b = box_[k];
        b.readers++;
        if (b.key == key) memcpy(to + i * 2, b.data + in * 2, sizeof(float) * 2 * m), v.box = k, got = true;
        b.readers--;
      }
      if (!got) memset(to + i * 2, 0, sizeof(float) * 2 * m), all = false;
      i += m;
    }
    return all;
  }
  // TEMPO LOCK: la velocita' e' tempo di adesso / BPM del pezzo, e l'altezza la segue
  void Reel::bend(Voice &v, float *l, float *r, int from, int to)
  {
    const double speed = std::min(std::max(bpm_ / v.c.beat, 0.02), 8.0);
    float src[2 * (64 * 8 + 8)];
    for (int i = from; i < to && v.on;)
    {
      if (v.tail < 0 && v.pos >= v.c.to) v.tail = Ramp;
      const int64_t len = v.c.length();
      const int m = std::min(to - i, v.tail >= 0 ? std::min(64, std::max(v.tail, 1)) : 64), need = (int)(m * speed + v.part) + 4;
      // Oltre la fine del pezzo il file puo' essere finito: li' basta che ci sia la parte prima
      const int sure = v.tail >= 0 ? need : (int)std::min<int64_t>(need, v.c.to - v.pos + 1);
      const bool x = copy(v, v.pos - 1, sure, src);
      if (sure < need) copy(v, v.pos - 1 + sure, need - sure, src + sure * 2);
      if (!x && v.tail < 0) late_++;
      double at = v.part;
      int k = 0;
      for (; k < m && v.on; k++, at += speed)
      {
        const int n = (int)at;
        const int64_t p = v.pos + n - v.c.from;
        if (v.tail < 0 && p >= len) v.tail = Ramp;
        const float t = (float)(at - n), *q = src + (n + 1) * 2;
        float o[2];
        for (int c = 0; c < 2; c++)
        {
          const float a = q[c - 2], f = q[c], h = q[c + 2], z = q[c + 4], c1 = 0.5f * (h - a), c2 = a - 2.5f * f + 2 * h - 0.5f * z, c3 = 0.5f * (z - a) + 1.5f * (f - h);
          o[c] = x ? v.last[c] = ((c3 * t + c2) * t + c1) * t + f : v.last[c];
        }
        float g = v.c.gain;
        if (v.c.in > 0 && p < v.c.in) { const float w = std::max<int64_t>(p, 0) / (float)v.c.in; g *= w * w * (3 - 2 * w); }
        if (v.c.out > 0 && p > len - v.c.out) { const float w = std::max<int64_t>(len - p, 0) / (float)v.c.out; g *= w * w * (3 - 2 * w); }
        if (v.tail >= 0) v.ramp -= 1.0f / Ramp, v.tail--;
        else v.ramp += x ? 1.0f / 24 : -1.0f / Ramp;
        v.ramp = std::min(std::max(v.ramp, 0.0f), 1.0f);
        l[i + k] += o[0] * g * v.ramp, r[i + k] += o[1] * g * v.ramp;
        if (v.tail == 0 || (v.tail > 0 && v.ramp <= 0)) v.on = false;
      }
      v.pos += (int64_t)at, v.part = at - (int64_t)at, i += k;
    }
  }
  void Reel::play(Voice &v, float *l, float *r, int from, int to)
  {
    if (v.c.beat > 0) { bend(v, l, r, from, to); return; }
    for (int i = from; i < to && v.on;)
    {
      if (v.tail < 0 && v.pos >= v.c.to) v.tail = Ramp;
      const int64_t piece = v.pos / Piece;
      const int in = (int)(v.pos - piece * Piece);
      int m = std::min(to - i, (int)Piece - in);
      m = v.tail >= 0 ? std::min(m, std::max(v.tail, 1)) : (int)std::min<int64_t>(m, v.c.to - v.pos);
      const uint64_t key = keyOf(v.c.take, piece);
      const float *x = 0;
      Box *b = 0;
      if (pooled_.load(std::memory_order_acquire) && v.pos >= 0)
      {
        const int k = find(key, v.box);
        if (k >= 0)
        {
          b = &box_[k];
          b->readers++;
          if (b->key == key) x = b->data + in * 2, v.box = k;
          else b->readers--, b = 0;
        }
      }
      if (!x && v.tail < 0) late_++;
      const int64_t p0 = v.pos - v.c.from, len = v.c.length();
      for (int k = 0; k < m; k++)
      {
        float a = 0, c = 0;
        if (x) a = x[k * 2], c = x[k * 2 + 1], v.last[0] = a, v.last[1] = c;
        else a = v.last[0], c = v.last[1];
        float g = v.c.gain;
        const int64_t p = p0 + k;
        if (v.c.in > 0 && p < v.c.in) { const float t = std::max<int64_t>(p, 0) / (float)v.c.in; g *= t * t * (3 - 2 * t); }
        if (v.c.out > 0 && p > len - v.c.out) { const float t = std::max<int64_t>(len - p, 0) / (float)v.c.out; g *= t * t * (3 - 2 * t); }
        if (v.tail >= 0) v.ramp -= 1.0f / Ramp, v.tail--;
        else v.ramp += x ? 1.0f / 24 : -1.0f / Ramp;        // l'attacco resta intatto: mezzo millesimo
        v.ramp = std::min(std::max(v.ramp, 0.0f), 1.0f);
        l[i + k] += a * g * v.ramp, r[i + k] += c * g * v.ramp;
      }
      if (b) b->readers--;
      v.pos += m, i += m;
      if (v.tail == 0 || (v.tail > 0 && v.ramp <= 0)) v.on = false;
    }
  }

  void Reel::put(const float *l, const float *r, int a, int b)
  {
    uint32_t w = in_.load(std::memory_order_relaxed);
    if (w - outAt_.load(std::memory_order_acquire) + (b - a) > Ring) { tooSlow_ = true; return; }
    for (int i = a; i < b; i++, w++)
    {
      float *d = &ring_[(size_t)(w & (Ring - 1)) * 2];
      d[0] = l[i], d[1] = r[i];
    }
    in_.store(w, std::memory_order_release);
    recFrames_ = recFrames_ + (b - a);
  }

  void Reel::record(const seq::Taping &tape, const float *l, const float *r, int n)
  {
    if (l && r)
      for (int c = 0; c < 2; c++)
      {
        const float *s = c ? r : l;
        float m = 0;
        for (int i = 0; i < n; i++) m = std::max(m, fabsf(s[i]));
        if (m > level[c]) level[c] = m;
      }
    if (tape.from >= 0 && state_ == Ready && tape.take == recId_)
    {
      slot_ = tape.slot, recStereo_ = stereo_[tape.slot], tail_ = -1;
      state_ = Rolling;
      if (l && r) put(l, r, tape.from, n);
    }
    else if (state_ == Rolling)
    {
      int end = n;
      if (tail_ < 0 && (tape.to >= 0 || !tape.on))   // il suono suonato fino alla fine arriva ancora per un po': ritardo della scheda
        tail_ = 9600, end = n;
      if (l && r) put(l, r, 0, end);
      if (tail_ > 0 && (tail_ = tail_ - n) <= 0) state_ = Closing;
    }

  }
  void Reel::read(const seq::AudioHit *hits, int count, unsigned mask, const float *l, const float *r, int watch, int n)
  {
    bool busy[Slots];
    for (int s = 0; s < Slots; s++)
      busy[s] = voice_[s][0].on || voice_[s][1].on;
    for (int i = 0; i < count; i++) if (hits[i].slot >= 0 && hits[i].slot < Slots) busy[hits[i].slot] |= hits[i].clip.take != 0;
    for (int s = 0; s < Slots; s++)
    {
      const float open = mask >> s & 1 ? 1.0f : 0.0f, ear = s == watch && l && r ? 1.0f : 0.0f;
      used_[s] = busy[s] || ear > 0 || watch_[s] > 0;
      if (!used_[s]) { gate_[s] = open; continue; }
      float *a = bus_[s][0], *b = bus_[s][1];
      memset(a, 0, sizeof(float) * n), memset(b, 0, sizeof(float) * n);
      int at = 0;
      for (int i = 0; i < count; i++)
      {
        if (hits[i].slot != s) continue;
        const int f = std::min(std::max(hits[i].frame, at), n);
        play(voice_[s][0], a, b, at, f), play(voice_[s][1], a, b, at, f);
        hit(hits[i]);
        at = f;
      }
      play(voice_[s][0], a, b, at, n), play(voice_[s][1], a, b, at, n);
      const float dg = (open - gate_[s]) / n, dw = (ear - watch_[s]) / n;
      const bool mono = !stereo_[s];
      for (int i = 0; i < n; i++)
      {
        const float g = gate_[s] + dg * (i + 1), w = watch_[s] + dw * (i + 1);
        a[i] *= g, b[i] *= g;
        if (w > 0 && l && r)
        {
          const float x = mono ? (l[i] + r[i]) * .5f : l[i], y = mono ? x : r[i];
          a[i] += x * w, b[i] += y * w;
        }
      }
      gate_[s] = open, watch_[s] = ear;
    }
  }
}
