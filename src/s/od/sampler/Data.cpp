#include <od/sampler/Data.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

namespace smp
{
  static const int MaxSeconds = 1200;

  void Data::measure()
  {
    const int bins = (frames + Bin - 1) / Bin;
    peaks.assign(bins * 2, 0.0f);
    for (int b = 0; b < bins; b++)
    {
      float lo = 1e9f, hi = -1e9f;
      const int end = std::min(frames, (b + 1) * Bin);
      for (const float *p = at(b * Bin), *e = at(end); p < e; p++)
        lo = std::min(lo, *p), hi = std::max(hi, *p);
      peaks[b * 2] = lo;
      peaks[b * 2 + 1] = hi;
    }
  }
  void Data::range(int from, int to, float &lo, float &hi) const
  {
    lo = 1e9f, hi = -1e9f;
    from = std::max(from, 0);
    to = std::min(std::max(to, from + 1), frames);
    if (to - from < Bin * 4 || peaks.empty())
      for (const float *p = at(from), *e = from < to ? at(to) : p; p < e; p++)
        lo = std::min(lo, *p), hi = std::max(hi, *p);
    else
      for (int b = from / Bin; b < (to + Bin - 1) / Bin; b++)
        lo = std::min(lo, peaks[b * 2]), hi = std::max(hi, peaks[b * 2 + 1]);
    if (lo > hi)
      lo = hi = 0;
  }

  static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; for (int i = n; i--;) v = v << 8 | p[i]; return v; }
  static uint32_t be(const uint8_t *p, int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v = v << 8 | p[i]; return v; }

  bool isAudio(const std::string &n)
  {
    size_t k = n.rfind('.');
    if (k == std::string::npos || n[0] == '.')
      return false;
    const char *e = n.c_str() + k + 1;
    return !strcasecmp(e, "wav") || !strcasecmp(e, "aif") || !strcasecmp(e, "aiff");
  }

  AudioFile::~AudioFile() { if (f_) fclose((FILE *)f_); }
  bool AudioFile::open(const std::string &path, std::string &error)
  {
    const bool none = false;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) { error = "CANNOT OPEN THE FILE"; return none; }
    f_ = f;
    uint8_t h[64];
    if (fread(h, 1, 12, f) != 12) { error = "NOT AN AUDIO FILE"; return none; }
    const bool wav = !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4), aif = !memcmp(h, "FORM", 4) && (!memcmp(h + 8, "AIFF", 4) || !memcmp(h + 8, "AIFC", 4));
    if (!wav && !aif) { error = "NOT AN AUDIO FILE"; return none; }
    fseeko(f, 0, SEEK_END);
    const int64_t size = ftello(f);
    int ch = 0, bits = 0, rate = 0;
    bool fl = false, little = wav, bad = false;
    int64_t at = 12, from = -1, bytes = 0;
    int mark[2] = {-1, -1};
    std::vector<std::pair<int, int>> marks;
    while (at + 8 <= size)
    {
      fseeko(f, at, SEEK_SET);
      if (fread(h, 1, 8, f) != 8)
        break;
      const uint32_t len = wav ? le(h + 4, 4) : be(h + 4, 4);
      if (wav && !memcmp(h, "fmt ", 4))
      {
        size_t n = fread(h, 1, std::min<uint32_t>(len, 40), f);
        if (n < 16) break;
        int kind = le(h, 2);
        if (kind == 0xFFFE && n >= 26) kind = le(h + 24, 2);
        ch = le(h + 2, 2), rate = le(h + 4, 4), bits = le(h + 14, 2);
        fl = kind == 3;
        bad = kind != 1 && kind != 3;
      }
      else if (wav && !memcmp(h, "data", 4) && from < 0)
        from = at + 8, bytes = std::min<int64_t>(len, size - from);
      else if (aif && !memcmp(h, "COMM", 4))
      {
        size_t n = fread(h, 1, std::min<uint32_t>(len, 22), f);
        if (n < 18) break;
        ch = be(h, 2), bits = be(h + 6, 2);
        rate = (int)(ldexp((double)be(h + 10, 4), (int)(be(h + 8, 2) & 0x7FFF) - 16383 - 31) + 0.5);
        if (n >= 22)
        {
          little = !memcmp(h + 18, "sowt", 4);
          fl = !strncasecmp((char *)h + 18, "fl32", 4) || !strncasecmp((char *)h + 18, "fl64", 4);
          bad = !little && !fl && memcmp(h + 18, "NONE", 4) && memcmp(h + 18, "twos", 4);
        }
      }
      else if (wav && !memcmp(h, "smpl", 4) && len >= 36)
      {
        if (fread(h, 1, 36, f) != 36) break;
        const uint32_t note = le(h + 12, 4), loops = le(h + 28, 4);
        root = note < 128 ? (int)note : -1;
        if (loops && len >= 60 && fread(h, 1, 24, f) == 24 && le(h + 12, 4) < 0x7FFFFFFF)
          loopKind = le(h + 4, 4) == 1 ? 2 : 1, loop[0] = (int)le(h + 8, 4), loop[1] = (int)le(h + 12, 4) + 1;
      }
      else if (aif && !memcmp(h, "INST", 4) && len >= 20)
      {
        if (fread(h, 1, 20, f) != 20) break;
        root = h[0] < 128 ? h[0] : -1;
        loopKind = be(h + 8, 2) == 1 ? 1 : be(h + 8, 2) == 2 ? 2 : 0, mark[0] = be(h + 10, 2), mark[1] = be(h + 12, 2);
      }
      else if (aif && !memcmp(h, "MARK", 4) && len >= 2)
      {
        std::vector<uint8_t> m(std::min<uint32_t>(len, 65536));
        const size_t n = fread(m.data(), 1, m.size(), f);
        for (size_t k = 2; k + 7 <= n; k += 7 + (m[k + 6] | 1))
          marks.push_back({(int)be(&m[k], 2), (int)std::min<uint32_t>(be(&m[k + 2], 4), 0x7FFFFFFF)});
      }
      else if (aif && !memcmp(h, "SSND", 4) && from < 0)
      {
        if (fread(h, 1, 8, f) != 8) break;
        from = at + 16 + be(h, 4), bytes = std::min<int64_t>((int64_t)len - 8, size - from);
      }
      at += 8 + (int64_t)len + (len & 1);
    }
    const int width = (bits + 7) / 8;
    if (bad || (fl ? bits != 32 && bits != 64 : width < 1 || width > 4)) { error = "THIS AUDIO FORMAT IS NOT SUPPORTED"; return none; }
    if (ch < 1 || ch > 32 || rate < 1000 || rate > 400000 || from < 0) { error = "THE AUDIO FILE IS DAMAGED"; return none; }
    const int64_t n = bytes / (width * ch);
    if (n < 1) { error = "THE FILE IS EMPTY"; return none; }
    if (aif && loopKind)
      for (auto &m : marks)
        for (int k = 0; k < 2; k++)
          if (m.first == mark[k]) loop[k] = m.second;
    channels = ch > 1 ? 2 : 1, frames = n, this->rate = rate, all_ = ch, width_ = width, real_ = fl, little_ = little, wav_ = wav, at_ = 0;
    fseeko(f, from, SEEK_SET);
    return true;
  }
  bool AudioFile::skip(int64_t n)
  {
    if (n < 0 || at_ + n > frames || fseeko((FILE *)f_, (off_t)(n * width_ * all_), SEEK_CUR)) return false;
    at_ += n;
    return true;
  }
  int AudioFile::read(float *o, int n)
  {
    const int width = width_, step = width * all_;
    const bool fl = real_, little = little_, wav = wav_;
    n = (int)std::min<int64_t>(n, frames - at_);
    if (n < 1) return 0;
    buf_.resize((size_t)step * n);
    const uint8_t *buf = buf_.data();
    const int got = (int)fread(buf_.data(), step, n, (FILE *)f_);
      for (int k = 0; k < got; k++)
        for (int c = 0; c < channels; c++)
        {
          const uint8_t *p = &buf[k * step + c * width];
          float v;
          if (fl)
          {
            uint64_t u = 0;
            for (int b = 0; b < width; b++)
              u |= (uint64_t)p[little ? b : width - 1 - b] << (8 * b);
            if (width == 4) { uint32_t w = (uint32_t)u; memcpy(&v, &w, 4); }
            else { double x; memcpy(&x, &u, 8); v = (float)x; }
            uint32_t w; memcpy(&w, &v, 4);          // NaN e infiniti diventano silenzio (vale anche con -ffast-math)
            if ((w >> 23 & 255) == 255) v = 0;
          }
          else if (width == 1 && wav)
            v = (p[0] - 128) / 128.0f;
          else
          {
            uint32_t u = little ? le(p, width) : be(p, width);
            v = (float)((int32_t)(u << (32 - 8 * width)) / 2147483648.0);
          }
          *o++ = v;
        }
    at_ += got;
    return got;
  }

  std::shared_ptr<Data> readAudio(const std::string &path, std::string &error)
  {
    std::shared_ptr<Data> none, d;
    AudioFile f;
    if (!f.open(path, error)) return none;
    if (f.frames > (int64_t)MaxSeconds * f.rate) { error = "TOO LONG: 20 MINUTES IS THE LIMIT"; return none; }
    try { d.reset(new Data(f.channels, f.rate, (int)f.frames)); }
    catch (const std::bad_alloc &) { error = "NOT ENOUGH MEMORY"; return none; }
    for (int i = 0; i < d->frames;)
    {
      const int got = f.read(d->at(i), 4096);
      if (got < 1) { error = "THE DISK DID NOT ANSWER"; return none; }
      i += got;
    }
    d->root = f.root;
    if (f.loopKind && f.loop[0] >= 0 && f.loop[1] > f.loop[0] + 1 && f.loop[1] <= d->frames)
      d->loopKind = f.loopKind, d->loopFrom = f.loop[0], d->loopTo = f.loop[1];
    d->measure();
    return d;
  }

  std::shared_ptr<Data> readPart(const std::string &path, int64_t from, int64_t to, int in, int out, float gain, std::string &error)
  {
    std::shared_ptr<Data> none, d;
    AudioFile f;
    if (!f.open(path, error)) return none;
    from = std::max<int64_t>(from, 0), to = std::min(to, f.frames);
    const int64_t n = to - from;
    if (n < 1) { error = "THERE IS NO SOUND HERE"; return none; }
    if (n > (int64_t)MaxSeconds * f.rate) { error = "TOO LONG: 20 MINUTES IS THE LIMIT"; return none; }
    if (!f.skip(from)) { error = "THE DISK DID NOT ANSWER"; return none; }
    try { d.reset(new Data(f.channels, f.rate, (int)n)); }
    catch (const std::bad_alloc &) { error = "NOT ENOUGH MEMORY"; return none; }
    for (int i = 0; i < n;)
    {
      const int got = f.read(d->at(i), (int)std::min<int64_t>(4096, n - i));
      if (got < 1) { error = "THE DISK DID NOT ANSWER"; return none; }
      for (int k = i; k < i + got; k++)
      {
        float g = gain;
        if (k < in) { const float t = (float)k / in; g *= t * t * (3 - 2 * t); }              // come Reel::play
        if (n - k < out) { const float t = (float)(n - k) / out; g *= t * t * (3 - 2 * t); }
        for (int c = 0; c < f.channels; c++) d->at(k)[c] *= g;
      }
      i += got;
    }
    d->measure();
    return d;
  }

  bool writeWav(const std::string &path, const Data &d)
  {
    const std::string tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f)
      return false;
    float top = 0;
    for (const float *p = d.at(0), *e = d.at(d.frames); p < e; p++)
      top = std::max(top, fabsf(*p));
    const bool fl = top > 1.0f;                      // oltre lo zero: virgola mobile, cosi' non si taglia niente
    const int width = fl ? 4 : 3;
    const uint32_t step = d.channels * width, len = (uint32_t)d.frames * step;
    uint8_t h[44];
    auto put = [&](int at, uint32_t v, int n) { for (int i = 0; i < n; i++) h[at + i] = v >> (8 * i); };
    memcpy(h, "RIFF", 4), put(4, 36 + len + (len & 1), 4), memcpy(h + 8, "WAVEfmt ", 8), put(16, 16, 4), put(20, fl ? 3 : 1, 2), put(22, d.channels, 2);
    put(24, d.rate, 4), put(28, d.rate * step, 4), put(32, step, 2), put(34, width * 8, 2), memcpy(h + 36, "data", 4), put(40, len, 4);
    bool ok = fwrite(h, 1, 44, f) == 44;
    std::vector<uint8_t> buf(4096 * step);
    for (int i = 0; i < d.frames && ok; i += 4096)
    {
      const int n = std::min(4096, d.frames - i);
      const float *s = d.at(i);
      if (fl)
        memcpy(buf.data(), s, (size_t)n * step);
      for (int k = 0; k < n * d.channels && !fl; k++)
      {
        int v = (int)lrintf(std::min(std::max(s[k], -1.0f), 8388607 / 8388608.0f) * 8388608.0f);
        buf[k * 3] = v, buf[k * 3 + 1] = v >> 8, buf[k * 3 + 2] = v >> 16;
      }
      ok = fwrite(buf.data(), step, n, f) == (size_t)n;
    }
    if (len & 1)
      ok = fputc(0, f) != EOF && ok;
    ok = !fflush(f) && !fsync(fileno(f)) && ok;
    ok = !fclose(f) && ok;
    ok = ok && !rename(tmp.c_str(), path.c_str());
    if (!ok)
      remove(tmp.c_str());
    return ok;
  }
}
