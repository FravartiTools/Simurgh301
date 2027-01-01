#include "Scnet.h"
#include <algorithm>
#include <atomic>
#include <complex>
#include <math.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

namespace stems
{
  const char *const names[Parts] = {"drums", "bass", "other", "vocals"};
  static double seconds() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

  // Su MPC OS i core 2 e 3 sono isolati: il sistema non ci porta nessuno da solo. Ogni lavoratore va messo sul suo core, uno per uno
  std::atomic<bool> gentle(false);
  std::atomic<int> allowed(99);                      // quanti lavoratori possono andare avanti adesso
  static std::vector<int> places;                    // vuoto = decide il sistema
  void onCores(const std::vector<int> &v) { places = v; }
  static void place(int who)
  {
    if (places.empty()) return;
    cpu_set_t s; CPU_ZERO(&s); CPU_SET(places[who % places.size()], &s);
    sched_setaffinity(0, sizeof s, &s);
  }

  template <class Fn> static void share(int threads, int n, Fn fn)
  {
    std::atomic<int> next(0);
    auto work = [&](int who) {
      place(who);
      while (next < n)
      {
        if (who >= allowed) { usleep(20000); continue; }     // c'e' musica: questo core serve a lei
        const int i = next++;
        if (i < n) fn(i);
      }
    };
    std::vector<std::thread> t;
    for (int i = 1; i < threads; i++) t.emplace_back(work, i);
    work(0);
    for (auto &x : t) x.join();
  }

  // ------------------------------------------------------------------ C += A * B
  // B a strisce di 8 colonne, A a strisce di 4 righe. Una striscia di B (256 x 8 = 8 KB) resta nella cache vicina e serve a tutte le righe:
  // cosi' la memoria lenta si legge una volta ogni tante righe, non ogni quattro, e i core non se la contendono
  enum { MR = 4, NR = 8, KC = 256 };
  struct Mat
  {
    int k, n, wide; Vec b;
    Mat(const float *p, int K, int N) : k(K), n(N), wide((N + NR - 1) / NR * NR), b((size_t)K * wide)
    {
      float *o = b.data();
      for (int c = 0; c < N; c += NR)
        for (int i = 0; i < K; i++, o += NR)
          for (int j = 0; j < NR; j++) o[j] = c + j < N ? p[(size_t)i * N + c + j] : 0;
    }
  };
  // Tre modi di fare lo stesso conto: quale sia il piu' svelto lo dice il processore, all'avvio
#if defined(__arm__) && defined(__ARM_NEON__)
  #define ROWS4(X) X X X X
  static void kernel1(int K, const float *a, const float *b, float *c, int ldc)       // a mano: letture in anticipo e incastrate fra i prodotti
  {
    float *r1 = c + ldc, *r2 = r1 + ldc, *r3 = r2 + ldc;
    int four = K >> 2, one = K & 3;
    __asm__ volatile(
      "vld1.32 {q8,q9}, [%[c]]\n vld1.32 {q10,q11}, [%[r1]]\n vld1.32 {q12,q13}, [%[r2]]\n vld1.32 {q14,q15}, [%[r3]]\n"
      "cmp %[four], #0\n beq 2f\n"
      "1:\n pld [%[a], #256]\n pld [%[b], #320]\n pld [%[b], #384]\n"
#define STEP "vld1.32 {d0,d1}, [%[a]:64]!\n vld1.32 {d4,d5,d6,d7}, [%[b]:64]!\n" \
      "vmla.f32 q8, q2, d0[0]\n vmla.f32 q10, q2, d0[1]\n vmla.f32 q12, q2, d1[0]\n vmla.f32 q14, q2, d1[1]\n" \
      "vmla.f32 q9, q3, d0[0]\n vmla.f32 q11, q3, d0[1]\n vmla.f32 q13, q3, d1[0]\n vmla.f32 q15, q3, d1[1]\n"
      STEP STEP STEP STEP
      "subs %[four], #1\n bne 1b\n"
      "2: cmp %[one], #0\n beq 4f\n"
      "3:\n" STEP "subs %[one], #1\n bne 3b\n"
      "4: vst1.32 {q8,q9}, [%[c]]\n vst1.32 {q10,q11}, [%[r1]]\n vst1.32 {q12,q13}, [%[r2]]\n vst1.32 {q14,q15}, [%[r3]]\n"
      : [a] "+r"(a), [b] "+r"(b), [four] "+r"(four), [one] "+r"(one) : [c] "r"(c), [r1] "r"(r1), [r2] "r"(r2), [r3] "r"(r3)
      : "cc", "memory", "q0", "q2", "q3", "q8", "q9", "q10", "q11", "q12", "q13", "q14", "q15");
  }
  static void kernel2(int K, const float *a, const float *b, float *c, int ldc)       // con il prodotto fuso, che vuole il fattore ripetuto
  {
    float *r1 = c + ldc, *r2 = r1 + ldc, *r3 = r2 + ldc;
    __asm__ volatile(
      "vld1.32 {q8,q9}, [%[c]]\n vld1.32 {q10,q11}, [%[r1]]\n vld1.32 {q12,q13}, [%[r2]]\n vld1.32 {q14,q15}, [%[r3]]\n"
      "1:\n pld [%[a], #256]\n pld [%[b], #320]\n"
      "vld1.32 {d4,d5,d6,d7}, [%[b]:64]!\n vld1.32 {d0[],d1[]}, [%[a]]!\n vld1.32 {d2[],d3[]}, [%[a]]!\n"
      "vfma.f32 q8, q2, q0\n vfma.f32 q9, q3, q0\n vld1.32 {d0[],d1[]}, [%[a]]!\n vfma.f32 q10, q2, q1\n vfma.f32 q11, q3, q1\n vld1.32 {d2[],d3[]}, [%[a]]!\n"
      "subs %[k], #1\n"
      "vfma.f32 q12, q2, q0\n vfma.f32 q13, q3, q0\n vfma.f32 q14, q2, q1\n vfma.f32 q15, q3, q1\n bne 1b\n"
      "vst1.32 {q8,q9}, [%[c]]\n vst1.32 {q10,q11}, [%[r1]]\n vst1.32 {q12,q13}, [%[r2]]\n vst1.32 {q14,q15}, [%[r3]]\n"
      : [a] "+r"(a), [b] "+r"(b), [k] "+r"(K) : [c] "r"(c), [r1] "r"(r1), [r2] "r"(r2), [r3] "r"(r3)
      : "cc", "memory", "q0", "q1", "q2", "q3", "q8", "q9", "q10", "q11", "q12", "q13", "q14", "q15");
  }
#endif
  static void kernel0(int K, const float *a, const float *b, float *c, int ldc)
  {
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    float *r1 = c + ldc, *r2 = c + 2 * ldc, *r3 = c + 3 * ldc;
    float32x4_t c0 = vld1q_f32(c), c1 = vld1q_f32(c + 4), d0 = vld1q_f32(r1), d1 = vld1q_f32(r1 + 4);
    float32x4_t e0 = vld1q_f32(r2), e1 = vld1q_f32(r2 + 4), f0 = vld1q_f32(r3), f1 = vld1q_f32(r3 + 4);
    for (; K > 0; K--, a += 4, b += 8)
    {
      __builtin_prefetch(a + 32);
      const float32x4_t x = vld1q_f32(a), p = vld1q_f32(b), q = vld1q_f32(b + 4);
      const float32x2_t l = vget_low_f32(x), h = vget_high_f32(x);
      c0 = vmlaq_lane_f32(c0, p, l, 0), c1 = vmlaq_lane_f32(c1, q, l, 0), d0 = vmlaq_lane_f32(d0, p, l, 1), d1 = vmlaq_lane_f32(d1, q, l, 1);
      e0 = vmlaq_lane_f32(e0, p, h, 0), e1 = vmlaq_lane_f32(e1, q, h, 0), f0 = vmlaq_lane_f32(f0, p, h, 1), f1 = vmlaq_lane_f32(f1, q, h, 1);
    }
    vst1q_f32(c, c0), vst1q_f32(c + 4, c1), vst1q_f32(r1, d0), vst1q_f32(r1 + 4, d1), vst1q_f32(r2, e0), vst1q_f32(r2 + 4, e1), vst1q_f32(r3, f0), vst1q_f32(r3 + 4, f1);
#else
    for (; K > 0; K--, a += MR, b += NR)
      for (int i = 0; i < MR; i++)
        for (int j = 0; j < NR; j++) c[i * ldc + j] += a[i] * b[j];
#endif
  }
#if defined(__arm__) && defined(__ARM_NEON__)
  static void (*const kernels[])(int, const float *, const float *, float *, int) = {kernel0, kernel1, kernel2};
#else
  static void (*const kernels[])(int, const float *, const float *, float *, int) = {kernel0};
#endif
  static auto kernel = kernels[0];
  int ways() { return sizeof kernels / sizeof *kernels; }
  void use(int way) { kernel = kernels[way]; }
  // Chi apre un programma puo' lasciargli meno core di quanti ce ne sono: qui si vede quanti, e si chiedono tutti
  int cores() { cpu_set_t s; CPU_ZERO(&s); return sched_getaffinity(0, sizeof s, &s) ? 0 : CPU_COUNT(&s); }
  bool allCores() { cpu_set_t s; CPU_ZERO(&s); for (int i = 0; i < 4; i++) CPU_SET(i, &s); return !sched_setaffinity(0, sizeof s, &s); }

  // rows multiplo di 4; a: una striscia dopo l'altra, ognuna K x 4; c: rows x wide
  // Leggendo i pesi si svuota la memoria veloce, che e' la stessa della musica: un blocco audio da 2,7 ms ne esce piu' lento.
  // Riposando ogni millesimo, almeno non capita a tanti blocchi di fila
  static inline void rest()
  {
    static thread_local double since = 0;
    if (!gentle.load(std::memory_order_relaxed)) return;
    const double t = seconds();
    if (t - since < 0.001) return;
    if (t - since < 0.01) usleep(1300);
    since = seconds();
  }
  static void product(int rows, const Mat &m, const float *a, float *c)
  {
    for (int k = 0; k < m.k; k += KC)
    {
      const int len = std::min((int)KC, m.k - k);
      for (int n = 0; n < m.n; n += NR)
      {
        rest();
        for (int r = 0; r < rows; r += MR)
          kernel(len, a + (size_t)r * m.k + k * MR, &m.b[(size_t)n * m.k + k * NR], c + (size_t)r * m.wide + n, m.wide);
      }
    }
  }
  // Per ogni riga chi chiama copia K valori; qui si dispongono a strisce
  static inline void lay(float *a, int K, int row, const float *src, int at, int n)
  {
    float *p = a + (size_t)(row & ~3) * K + at * MR + (row & 3);
    for (int i = 0; i < n; i++) p[i * MR] = src[i];
  }

  // ------------------------------------------------------------------ funzioni curve, che il compilatore fa a quattro a quattro
  static inline float expo(float x)
  {
    x = x < -87.0f ? -87.0f : x > 87.0f ? 87.0f : x;
    const float z = x * 1.44269504f;
    const int n = (int)(z + (z < 0 ? -0.5f : 0.5f));
    const float r = x - n * 0.693145752f - n * 1.42860677e-6f;
    const float p = 1 + r * (1 + r * (0.5f + r * (0.166666672f + r * (0.0416664854f + r * (0.00833336077f + r * 0.00138925374f)))));
    union { int i; float f; } u;
    u.i = (n + 127) << 23;
    return p * u.f;
  }
  static inline float sigmoid(float x) { return 1 / (1 + expo(-x)); }
  static inline float gelu(float x)
  {
    const float y = fabsf(x) * 0.707106781f, t = 1 / (1 + 0.3275911f * y);
    const float e = 1 - t * (0.254829592f + t * (-0.284496736f + t * (1.421413741f + t * (-1.453152027f + t * 1.061405429f)))) * expo(-y * y);
    return 0.5f * x * (1 + (x < 0 ? -e : e));
  }

  static float half(uint16_t h)
  {
    const int e = h >> 10 & 31, m = h & 1023;
    const float v = e ? ldexpf(1024 + m, e - 25) : ldexpf(m, -24);
    return h & 0x8000 ? -v : v;
  }
  bool Net::load(const std::string &file)
  {
    FILE *f = fopen(file.c_str(), "rb");
    if (!f) return false;
    char id[8];
    uint32_t n = 0;
    bool ok = fread(id, 1, 8, f) == 8 && !memcmp(id, "SCNET001", 8) && fread(&n, 4, 1, f) == 1 && n > 1000000 && n < 20000000;
    if (ok)
    {
      w.resize(n);
      std::vector<uint16_t> h(65536);
      for (size_t at = 0; ok && at < n;)
      {
        const size_t k = std::min(h.size(), n - at);
        ok = fread(h.data(), 2, k, f) == k;
        for (size_t i = 0; ok && i < k; i++) w[at + i] = half(h[i]);
        at += k;
      }
    }
    fclose(f);
    return ok;
  }
  bool Net::tick(double units) { done += units; if (job && job->go && !job->go(std::min(done / all, 1.0))) stop = true; return !stop; }

  enum { Rows = 48 };                                // righe per volta: ogni giro rilegge tutti i pesi, e con piu' righe la memoria, che e' di tutti, lavora meno
  // Una convoluzione 3 x 3 (frequenza x tempo), stessa misura
  static Map conv33(const Map &x, const float *w, const float *bias, int C, int threads)
  {
    Map o(x.f, x.t, C);
    const int K = 9 * x.c;
    const Mat m(w, K, C);
    share(threads, x.f, [&](int f) {
      Vec a((size_t)K * Rows), c((size_t)Rows * m.wide);
      for (int t = 0; t < x.t; t += Rows)
      {
        const int n = std::min((int)Rows, x.t - t), up = (n + 3) & ~3;
        std::fill(a.begin(), a.end(), 0.0f), std::fill(c.begin(), c.end(), 0.0f);
        for (int i = 0; i < n; i++)
          for (int u = 0; u < 3; u++)
            for (int v = 0; v < 3; v++)
            {
              const int ff = f + u - 1, tt = t + i + v - 1;
              if (ff >= 0 && ff < x.f && tt >= 0 && tt < x.t) lay(a.data(), K, i, x.at(ff, tt), (u * 3 + v) * x.c, x.c);
            }
        product(up, m, a.data(), c.data());
        for (int i = 0; i < n; i++) { float *q = o.at(f, t + i); const float *s = &c[(size_t)i * m.wide]; for (int k = 0; k < C; k++) q[k] = s[k] + bias[k]; }
      }
    });
    return o;
  }
  // Norma di gruppo (uno solo) su una riga di frequenza: n valori di c canali
  static void norm(float *x, int n, int c, const float *g, const float *b)
  {
    double s = 0, q = 0;
    const int all = n * c;
    for (int i = 0; i < all; i += 256) { float a = 0, d = 0; for (int k = i; k < std::min(i + 256, all); k++) a += x[k], d += x[k] * x[k]; s += a, q += d; }
    const double mean = s / all, var = std::max(q / all - mean * mean, 0.0);
    const float m = (float)mean, k = (float)(1 / sqrt(var + 1e-5));
    for (int i = 0; i < n; i++, x += c) for (int j = 0; j < c; j++) x[j] = (x[j] - m) * k * g[j] + b[j];
  }

  Map Net::encode(const Map &x, Map &skip, int len[3], int was[3])
  {
    static const int kernelOf[] = {3, 4, 16}, strideOf[] = {1, 4, 16}, depth[] = {3, 2, 1};
    const int T = x.t, in = x.c, C = in == 4 ? 32 : in * 2, threads = job->threads, H = C / 4;
    const int cut[4] = {0, (int)ceil(x.f * 0.175), (int)ceil(x.f * (0.175 + 0.392)), x.f};
    const float *sw[3], *sb[3];
    for (int b = 0; b < 3; b++) sw[b] = take((size_t)kernelOf[b] * in * C), sb[b] = take(C);
    int total = 0, before[3];
    for (int b = 0; b < 3; b++)
    {
      was[b] = cut[b + 1] - cut[b];
      const int pad = b ? (strideOf[b] - was[b] % strideOf[b]) % strideOf[b] : 2;
      before[b] = pad / 2, len[b] = (was[b] + pad - kernelOf[b]) / strideOf[b] + 1, total += len[b];
    }
    skip = Map(total, T, C);
    for (int b = 0, base = 0; b < 3; base += len[b], b++)
    {
      const int K = kernelOf[b] * in;
      const Mat m(sw[b], K, C);
      struct Step { const float *g1, *b1, *w1, *c1, *dw, *db, *g2, *b2, *w2, *c2; };
      std::vector<Step> st(depth[b]);
      std::vector<Mat> wide, narrow;
      for (Step &s : st)
      {
        s.g1 = take(C), s.b1 = take(C), s.w1 = take((size_t)3 * C * 2 * H), s.c1 = take(2 * H), s.dw = take(3 * H), s.db = take(H), s.g2 = take(H), s.b2 = take(H), s.w2 = take((size_t)H * C), s.c2 = take(C);
        wide.emplace_back(s.w1, 3 * C, 2 * H), narrow.emplace_back(s.w2, H, C);
      }
      share(threads, len[b], [&](int f) {
        float *row = skip.at(base + f, 0);
        {
          Vec a((size_t)K * Rows), c((size_t)Rows * m.wide);
          for (int t = 0; t < T; t += Rows)
          {
            const int n = std::min((int)Rows, T - t), up = (n + 3) & ~3;
            std::fill(a.begin(), a.end(), 0.0f), std::fill(c.begin(), c.end(), 0.0f);
            for (int u = 0; u < kernelOf[b]; u++)
            {
              const int ff = f * strideOf[b] + u - before[b];
              if (ff >= 0 && ff < was[b]) for (int i = 0; i < n; i++) lay(a.data(), K, i, x.at(cut[b] + ff, t + i), u * in, in);
            }
            product(up, m, a.data(), c.data());
            for (int i = 0; i < n; i++) { float *q = row + (size_t)(t + i) * C; for (int k = 0; k < C; k++) q[k] = c[(size_t)i * m.wide + k] + sb[b][k]; }
          }
        }
        Vec y((size_t)T * C), g((size_t)T * H), d((size_t)T * H);
        for (size_t s = 0; s < st.size(); s++)
        {
          const Step &q = st[s];
          memcpy(y.data(), row, sizeof(float) * T * C);
          norm(y.data(), T, C, q.g1, q.b1);
          {
            const Mat &w = wide[s];
            Vec a((size_t)w.k * Rows), c((size_t)Rows * w.wide);
            for (int t = 0; t < T; t += Rows)
            {
              const int n = std::min((int)Rows, T - t), up = (n + 3) & ~3;
              std::fill(a.begin(), a.end(), 0.0f), std::fill(c.begin(), c.end(), 0.0f);
              for (int i = 0; i < n; i++) for (int v = 0; v < 3; v++) { const int tt = t + i + v - 1; if (tt >= 0 && tt < T) lay(a.data(), w.k, i, &y[(size_t)tt * C], v * C, C); }
              product(up, w, a.data(), c.data());
              for (int i = 0; i < n; i++) { const float *p = &c[(size_t)i * w.wide]; float *o = &g[(size_t)(t + i) * H]; for (int k = 0; k < H; k++) o[k] = (p[k] + q.c1[k]) * sigmoid(p[H + k] + q.c1[H + k]); }
            }
          }
          for (int t = 0; t < T; t++)
            for (int k = 0; k < H; k++)
              d[(size_t)t * H + k] = q.db[k] + (t ? g[(size_t)(t - 1) * H + k] * q.dw[k] : 0) + g[(size_t)t * H + k] * q.dw[H + k] + (t + 1 < T ? g[(size_t)(t + 1) * H + k] * q.dw[2 * H + k] : 0);
          norm(d.data(), T, H, q.g2, q.b2);
          for (float &v : d) v *= sigmoid(v);
          {
            const Mat &w = narrow[s];
            Vec a((size_t)w.k * Rows), c((size_t)Rows * w.wide);
            for (int t = 0; t < T; t += Rows)
            {
              const int n = std::min((int)Rows, T - t), up = (n + 3) & ~3;
              std::fill(a.begin(), a.end(), 0.0f), std::fill(c.begin(), c.end(), 0.0f);
              for (int i = 0; i < n; i++) lay(a.data(), w.k, i, &d[(size_t)(t + i) * H], 0, H);
              product(up, w, a.data(), c.data());
              for (int i = 0; i < n; i++) { const float *p = &c[(size_t)i * w.wide]; float *o = row + (size_t)(t + i) * C; for (int k = 0; k < C; k++) o[k] += p[k] + q.c2[k]; }
            }
          }
        }
        for (int i = 0; i < T * C; i++) row[i] = gelu(row[i]);
      });
    }
    const float *gw = take((size_t)9 * C * C), *gb = take(C);
    return conv33(skip, gw, gb, C, threads);
  }

  // Un LSTM in un verso su Rows sequenze insieme. x(i, s) = ingresso al passo s della sequenza i; le uscite si sommano in y (Rows x passi x H)
  struct Lstm { Mat m; const float *bias; int c, h; Lstm(const float *w, const float *b, int C, int H) : m(w, C + H, 4 * H), bias(b), c(C), h(H) {} };
  template <class In> static void lstm(const Lstm &l, int n, int steps, bool back, In in, float *y, int stride)
  {
    const int H = l.h, K = l.c + H, up = (n + 3) & ~3;
    Vec a((size_t)K * Rows, 0.0f), g((size_t)Rows * l.m.wide), cell((size_t)Rows * H, 0.0f), hid(H);
    for (int q = 0; q < steps; q++)
    {
      const int s = back ? steps - 1 - q : q;
      for (int i = 0; i < n; i++) lay(a.data(), K, i, in(i, s), 0, l.c);
      std::fill(g.begin(), g.end(), 0.0f);
      product(up, l.m, a.data(), g.data());
      for (int i = 0; i < n; i++)
      {
        const float *p = &g[(size_t)i * l.m.wide], *b = l.bias;
        float *c = &cell[(size_t)i * H], *o = y + ((size_t)i * steps + s) * stride, *h = hid.data();
        for (int k = 0; k < H; k++)
        {
          const float ii = sigmoid(p[k] + b[k]), ff = sigmoid(p[H + k] + b[H + k]), gg = 2 * sigmoid(2 * (p[2 * H + k] + b[2 * H + k])) - 1, oo = sigmoid(p[3 * H + k] + b[3 * H + k]);
          const float v = ff * c[k] + ii * gg;
          c[k] = v, h[k] = oo * (2 * sigmoid(2 * v) - 1);
        }
        memcpy(o, h, sizeof(float) * H);
        lay(a.data(), K, i, h, l.c, H);
      }
    }
  }

  void Net::paths(Map &x)
  {
    const int threads = job->threads;
    for (int i = 0; i < 6 && !stop; i++)
    {
      const int C = x.c, F = x.f, T = x.t, H = C;
      for (int j = 0; j < 2 && !stop; j++)
      {
        const double began = seconds();
        const float *g = take(C), *b = take(C);
        const float *w0 = take((size_t)(C + H) * 4 * H), *b0 = take(4 * H), *w1 = take((size_t)(C + H) * 4 * H), *b1 = take(4 * H), *lw = take((size_t)2 * H * C), *lb = take(C);
        const Lstm fore(w0, b0, C, H), rear(w1, b1, C, H);
        const Mat mix(lw, 2 * H, C);
        Map y = x;
        {                                            // la norma e' su tutto
          double s = 0, q = 0;
          const size_t all = y.x.size();
          for (size_t k = 0; k < all; k += 256) { float a = 0, d = 0; for (size_t e = k; e < std::min(k + 256, all); e++) a += y.x[e], d += y.x[e] * y.x[e]; s += a, q += d; }
          const double mean = s / all, var = std::max(q / all - mean * mean, 0.0);
          const float m = (float)mean, k = (float)(1 / sqrt(var + 1e-5));
          share(threads, F, [&](int f) { float *p = y.at(f, 0); for (int t = 0; t < T; t++, p += C) for (int c = 0; c < C; c++) p[c] = (p[c] - m) * k * g[c] + b[c]; });
        }
        // Nel tempo le righe sono solo 57: a gruppi di 24 un core su quattro starebbe a guardare
        const int lines = j ? F : T, steps = j ? T : F, each = std::min((int)Rows, std::max(4, (lines + 4 * threads - 1) / (4 * threads) * 4)), lots = (lines + each - 1) / each;
        share(threads, lots, [&](int lot) {
          const int from = lot * each, n = std::min(each, lines - from);
          Vec o((size_t)Rows * steps * 2 * H);
          auto in = [&](int k, int s) -> const float * { return j ? y.at(from + k, s) : y.at(s, from + k); };
          lstm(fore, n, steps, false, in, o.data(), 2 * H);
          lstm(rear, n, steps, true, in, o.data() + H, 2 * H);
          Vec a((size_t)2 * H * Rows, 0.0f), c((size_t)Rows * mix.wide);
          for (int k = 0; k < n; k++)
            for (int s = 0; s < steps; s += Rows)
            {
              const int m = std::min((int)Rows, steps - s);
              for (int e = 0; e < m; e++) lay(a.data(), 2 * H, e, &o[((size_t)k * steps + s + e) * 2 * H], 0, 2 * H);
              std::fill(c.begin(), c.end(), 0.0f);
              product((m + 3) & ~3, mix, a.data(), c.data());
              for (int e = 0; e < m; e++) { float *q = j ? x.at(from + k, s + e) : x.at(s + e, from + k); const float *p = &c[(size_t)e * mix.wide]; for (int v = 0; v < C; v++) q[v] += p[v] + lb[v]; }
            }
        });
        if (job) job->part[1 + j] += seconds() - began;
        tick((double)F * T * C * C * 20e-9);
      }
      // Lungo il tempo: dalle durate alle frequenze lente e ritorno. Come prodotto di matrici, cosi' va bene qualunque lunghezza
      if (stop) return;
      const bool back = i & 1;
      const int To = back ? 2 * (T - 1) : T / 2 + 1, Co = back ? C / 2 : 2 * C, Tt = back ? To : T, W = back ? 2 * T : 2 * To;
      Vec m;
      if (!back)
      {
        m.resize((size_t)T * W);
        for (int t = 0; t < T; t++) for (int k = 0; k < To; k++) { const double p = 2 * M_PI * (((int64_t)t * k) % T) / T; m[(size_t)t * W + k] = (float)(cos(p) / sqrt(T)), m[(size_t)t * W + To + k] = (float)(-sin(p) / sqrt(T)); }
      }
      else
      {
        m.resize((size_t)W * To);
        for (int k = 0; k < T; k++)
        {
          const double g = (k == 0 || k == T - 1 ? 1 : 2) / sqrt(Tt);
          for (int t = 0; t < To; t++) { const double p = 2 * M_PI * (((int64_t)t * k) % Tt) / Tt; m[(size_t)k * To + t] = (float)(g * cos(p)), m[(size_t)(T + k) * To + t] = k == 0 || k == T - 1 ? 0 : (float)(-g * sin(p)); }
        }
      }
      const Mat turn(m.data(), back ? W : T, back ? To : W);
      Map o(F, To, Co);
      share(threads, F, [&](int f) {
        const int R = back ? Co : C;
        Vec a((size_t)turn.k * Rows), c((size_t)Rows * turn.wide);
        for (int r = 0; r < R; r += Rows)
        {
          const int n = std::min((int)Rows, R - r);
          std::fill(a.begin(), a.end(), 0.0f), std::fill(c.begin(), c.end(), 0.0f);
          for (int e = 0; e < n; e++)
          {
            float *p = a.data() + (size_t)(e & ~3) * turn.k + (e & 3);
            if (!back) for (int t = 0; t < T; t++) p[t * MR] = x.at(f, t)[r + e];
            else for (int t = 0; t < T; t++) p[t * MR] = x.at(f, t)[r + e], p[(T + t) * MR] = x.at(f, t)[Co + r + e];
          }
          product((n + 3) & ~3, turn, a.data(), c.data());
          for (int e = 0; e < n; e++)
          {
            const float *p = &c[(size_t)e * turn.wide];
            if (!back) for (int k = 0; k < To; k++) o.at(f, k)[r + e] = p[k], o.at(f, k)[C + r + e] = p[To + k];
            else for (int t = 0; t < To; t++) o.at(f, t)[r + e] = p[t];
          }
        }
      });
      x = std::move(o);
    }
  }

  Map Net::decode(const Map &in, const Map &skip, const int len[3], const int was[3])
  {
    static const int kernelOf[] = {3, 4, 16}, strideOf[] = {1, 4, 16};
    const int C = in.c, T = in.t, threads = job->threads, Co = C == 32 ? 16 : C / 2;
    Map s = in;
    for (size_t i = 0; i < s.x.size(); i++) s.x[i] += skip.x[i];
    const float *fw = take((size_t)9 * C * 2 * C), *fb = take(2 * C);
    Map y = conv33(s, fw, fb, 2 * C, threads);
    Map o(was[0] + was[1] + was[2], T, Co);
    for (int b = 0, base = 0, to = 0; b < 3; base += len[b], to += was[b], b++)
    {
      const int k = kernelOf[b], st = strideOf[b], full = (len[b] - 1) * st + k, cut = abs(was[b] - full) / 2;
      const float *w = take((size_t)C * k * Co), *bias = take(Co);
      const Mat m(w, C, k * Co);
      const int laps = b ? 1 : 3;                    // dove le uscite si sovrappongono, una riga ogni tre per volta
      for (int lap = 0; lap < laps; lap++)
        share(threads, (len[b] - lap + laps - 1) / laps, [&](int e) {
          const int f = e * laps + lap;
          Vec a((size_t)C * Rows), c((size_t)Rows * m.wide), v(C);
          for (int t = 0; t < T; t += Rows)
          {
            const int n = std::min((int)Rows, T - t);
            std::fill(c.begin(), c.end(), 0.0f);
            for (int i = 0; i < n; i++) { const float *p = y.at(base + f, t + i); for (int q = 0; q < C; q++) v[q] = p[q] * sigmoid(p[C + q]); lay(a.data(), C, i, v.data(), 0, C); }
            product((n + 3) & ~3, m, a.data(), c.data());
            for (int i = 0; i < n; i++)
              for (int u = 0; u < k; u++)
              {
                const int ff = f * st + u - cut;
                if (ff < 0 || ff >= was[b]) continue;
                float *q = o.at(to + ff, t + i);
                const float *p = &c[(size_t)i * m.wide + u * Co];
                for (int z = 0; z < Co; z++) q[z] += p[z];
              }
          }
        });
      share(threads, was[b], [&](int f) { float *q = o.at(to + f, 0); for (int t = 0; t < T; t++, q += Co) for (int z = 0; z < Co; z++) q[z] += bias[z]; });
    }
    return o;
  }

  double speed(int threads)
  {
    const int K = 256, N2 = 512, laps = 60;
    const Vec w((size_t)K * N2, 0.001f);
    const Mat m(w.data(), K, N2);
    const double t = seconds();
    share(threads, threads, [&](int) { Vec a((size_t)K * Rows, 0.001f), c((size_t)Rows * m.wide, 0.0f); for (int i = 0; i < laps; i++) product(Rows, m, a.data(), c.data()); });
    return (double)K * N2 * Rows * laps * threads / (seconds() - t) * 1e-9;
  }

  Map Net::run(Map x)
  {
    pos = 0;
    Map skip[3];
    int len[3][3], was[3][3];
    double t = seconds();
    for (int i = 0; i < 3; i++)
    {
      x = encode(x, skip[i], len[i], was[i]);
      if (!tick((double)x.f * x.t * x.c * x.c * 12e-9)) return Map();
    }
    job->part[0] += seconds() - t;
    if (keep) encoded = x;
    paths(x);
    if (stop) return Map();
    if (keep) separated = x;
    t = seconds();
    for (int i = 2; i >= 0; i--)
    {
      const double units = (double)x.f * x.t * x.c * x.c * 20e-9;
      x = decode(x, skip[i], len[i], was[i]);
      skip[i] = Map();
      if (!tick(units)) return Map();
    }
    job->part[3] += seconds() - t;
    return x;
  }

  // ------------------------------------------------------------------ dal suono allo spettro e ritorno
  enum { N = 4096, Hop = 1024, Bins = N / 2 + 1 };
  typedef std::complex<float> Cx;
  struct Fft
  {
    std::vector<Cx> turn; std::vector<uint16_t> swap;
    Fft() : turn(N / 2), swap(N)
    {
      for (int i = 0; i < N / 2; i++) turn[i] = Cx((float)cos(2 * M_PI * i / N), (float)-sin(2 * M_PI * i / N));
      for (int i = 0; i < N; i++) { int r = 0; for (int b = 0; b < 12; b++) r |= (i >> b & 1) << (11 - b); swap[i] = r; }
    }
    void run(Cx *x) const
    {
      for (int i = 0; i < N; i++) if (swap[i] > i) std::swap(x[i], x[swap[i]]);
      for (int len = 2; len <= N; len *= 2)
      {
        const int h = len / 2, step = N / len;
        for (int i = 0; i < N; i += len)
          for (int k = 0; k < h; k++)
          {
            const float a = x[i + k + h].real(), b = x[i + k + h].imag(), c = turn[k * step].real(), d = turn[k * step].imag();
            const float r = a * c - b * d, m = a * d + b * c, pr = x[i + k].real(), pm = x[i + k].imag();
            x[i + k] = Cx(pr + r, pm + m), x[i + k + h] = Cx(pr - r, pm - m);
          }
      }
    }
  };
  static const Fft &fft() { static const Fft f; return f; }

  // Lettura in giro a un'altra velocita', 32 punti presi da una tabella di 1024 posizioni
  struct Reader
  {
    enum { Taps = 32, Steps = 1024 };
    const float *x; int ch, L; bool plain; Vec table;
    Reader(const float *p, int c, int n, double ratio) : x(p), ch(c), L(n), plain(ratio == 1)
    {
      if (plain) return;
      const double cut = std::min(1.0, 1 / ratio);
      table.resize((Steps + 1) * Taps);
      for (int s = 0; s <= Steps; s++)
        for (int k = 0; k < Taps; k++)
        {
          const double d = (double)s / Steps - (k - 15), u = M_PI * d, w = 0.5 + 0.5 * cos(u / 16.5);
          table[s * Taps + k] = (float)((fabs(d) < 1e-9 ? cut : sin(u * cut) / u) * w);
        }
    }
    void at(double pos, float *o) const              // o: due canali
    {
      // Alla stessa velocita' il punto e' un campione intero: si arrotonda, che i * L / L puo' dare 2,9999999 e il campione prima
      int64_t i = (int64_t)floor(plain ? pos + 0.5 : pos);
      if (plain) { i %= L; if (i < 0) i += L; o[0] = x[(size_t)i * ch], o[1] = x[(size_t)i * ch + ch - 1]; return; }
      const float f = (float)(pos - i) * Steps;
      const int s = (int)f;
      const float g = f - s, *p = &table[s * Taps], *q = p + Taps;
      float near[2 * Taps];
      int64_t j = (i - 15) % L;
      if (j < 0) j += L;
      const float *v = x + j * ch;
      if (j + Taps > L)
      {
        for (int k = 0; k < Taps; k++, j = j + 1 < L ? j + 1 : 0) for (int c = 0; c < ch; c++) near[k * ch + c] = x[j * ch + c];
        v = near;
      }
      float l = 0, r = 0;
      if (ch == 1) { for (int k = 0; k < Taps; k++) l += v[k] * (p[k] + g * (q[k] - p[k])); r = l; }
      else for (int k = 0; k < Taps; k++) { const float w = p[k] + g * (q[k] - p[k]); l += v[2 * k] * w, r += v[2 * k + 1] * w; }
      o[0] = l, o[1] = r;
    }
  };

  bool split(const Audio &in, Audio out[Parts], Job &job)
  {
    const int L = in.frames, ch = in.channels;
    if (L < 1 || ch < 1 || ch > 2) { job.error = "NO SOUND"; return false; }
    double began = seconds();
    // Tutto a 44100, la misura della rete. Il loop, in giro, sta in mezzo alla finestra; i lunghi si dividono, con un po' di contorno da buttare
    const double rate = 44100, sec = (double)L / in.rate;
    const int turn = (int)lrint(sec * rate), edge = (int)(0.75 * rate), least = 475 * Hop, most = 22 * 44100;
    const int lots = std::max(1, (int)ceil((double)turn / (most - 2 * edge))), each = (turn + lots - 1) / lots;
    Net net;
    if (!net.load(job.model)) { job.error = "CANNOT READ THE MODEL"; return false; }
    net.job = &job;
    const Reader read(in.x.data(), ch, L, (double)in.rate / rate);
    Vec mine[Parts];                                 // a 44100, intrecciati
    for (Vec &v : mine) v.assign((size_t)turn * 2, 0.0f);
    for (int lot = 0; lot < lots; lot++)
    {
      const int from = lot * each, n = std::min(each, turn - from);
      int hops = (std::max(n + 2 * edge, (int)least) + Hop - 1) / Hop;
      if (!(hops & 1)) hops++;                       // un numero pari di colonne: hops + 1
      const int T = hops + 1, before = (hops * Hop - n) / 2;
      Map x(Bins, T, 4);
      const double step = (double)L / turn;          // arrotondando a campioni interi il giro resta chiuso
      share(job.threads, T, [&](int t) {
        std::vector<Cx> z(N);
        for (int i = 0; i < N; i++) { const double p = (from - before + (double)(t - 2) * Hop + i) * step; float v[2]; read.at(p, v); z[i] = Cx(v[0], v[1]); }
        fft().run(z.data());
        for (int k = 0; k < Bins; k++)
        {
          const Cx a = z[k], b = std::conj(z[(N - k) & (N - 1)]), l = (a + b) * 0.5f, r = (a - b) * Cx(0, -0.5f);
          float *o = x.at(k, t);
          o[0] = l.real() / 64, o[1] = l.imag() / 64, o[2] = r.real() / 64, o[3] = r.imag() / 64;
        }
      });
      job.rest += seconds() - began, began = seconds();
      // quanto lavoro in tutto, per la percentuale
      net.all = lots * (616.0 * T * 32 * 32 * 32e-9 + 186.0 * T * 64 * 64 * 32e-9 + 57.0 * T * 128 * 128 * 32e-9 + 57.0 * T * 128 * 128 * 120e-9 + 57.0 * T * 0.5 * 256 * 256 * 120e-9);
      Map y = net.run(std::move(x));
      if (net.stop) { job.error = "STOPPED"; return false; }
      job.net += seconds() - began, began = seconds();
      // Ritorno: la finestra e' piatta, quattro colonne si sommano in ogni punto
      share(std::min(job.threads, (int)Parts), Parts, [&](int p) {
        std::vector<Cx> z(N);
        Vec sum((size_t)((T + 4) * Hop) * 2, 0.0f), times((size_t)(T + 4), 0.0f);
        for (int t = 0; t < T; t++)
        {
          for (int k = 0; k < Bins; k++)
          {
            const float *q = y.at(k, t) + p * 4;
            Cx l(q[0], q[1]), r(q[2], q[3]);
            if (!k || k == N / 2) l = Cx(l.real(), 0), r = Cx(r.real(), 0);
            z[k] = std::conj(l + Cx(0, 1) * r);
            if (k && k < N / 2) z[N - k] = std::conj(std::conj(l) + Cx(0, 1) * std::conj(r));
          }
          fft().run(z.data());
          float *o = &sum[(size_t)t * Hop * 2];
          for (int i = 0; i < N; i++) o[i * 2] += z[i].real() * (1 / 64.0f), o[i * 2 + 1] -= z[i].imag() * (1 / 64.0f);
          for (int i = 0; i < 4; i++) times[t + i]++;
        }
        for (int i = 0; i < n; i++)
        {
          const int at = i + before + 2 * Hop;
          const float k = 1 / times[at / Hop];
          mine[p][(size_t)(from + i) * 2] = sum[(size_t)at * 2] * k, mine[p][(size_t)(from + i) * 2 + 1] = sum[(size_t)at * 2 + 1] * k;
        }
      });
      job.rest += seconds() - began, began = seconds();
    }
    // Di nuovo alla velocita' di partenza; quello che manca alla somma si divide in quattro
    for (int p = 0; p < Parts; p++) out[p].channels = ch, out[p].rate = in.rate, out[p].frames = L, out[p].x.assign((size_t)L * ch, 0.0f);
    const int piece = 4096;
    std::vector<Reader> back;
    for (int p = 0; p < Parts; p++) back.emplace_back(mine[p].data(), 2, turn, (double)turn / L);
    share(job.threads, (L + piece - 1) / piece, [&](int q) {
      for (int i = q * piece; i < std::min(L, (q + 1) * piece); i++)
      {
        float v[Parts][2];
        for (int p = 0; p < Parts; p++)
        {
          back[p].at((double)i * turn / L, v[p]);
          if (ch == 1) v[p][0] = 0.5f * (v[p][0] + v[p][1]);
        }
        for (int c = 0; c < ch; c++)
        {
          const float left = in.x[(size_t)i * ch + c] - v[0][c] - v[1][c] - v[2][c] - v[3][c];
          for (int p = 0; p < Parts; p++) out[p].x[(size_t)i * ch + c] = v[p][c] + 0.25f * left;
        }
      }
    });
    job.rest += seconds() - began;
    if (job.go) job.go(1);
    return true;
  }
}
