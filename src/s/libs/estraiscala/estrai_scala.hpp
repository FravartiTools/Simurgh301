// Motore di Estrai Scala: audio mono -> scala (.scl) e mappa (.kbm)
// C++17, solo libreria standard. Portato dalla versione Swift per macOS.
// Non è codice real-time: va eseguito in un thread di lavoro, mai nel callback audio.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace scala {

constexpr double kPi = 3.14159265358979323846;

struct PitchFrame { double time, hz; };                 // hz = 0: nessuna altezza
struct NoteEvent {
    double time, length, cents;                         // cents rispetto a 440 Hz
    double weight() const { return std::min(length, 0.5); }  // una nota lunga non sposta il grado
};
struct Degree { double cents, seconds, weight; int count; double spread; };
enum class CloseDegrees { Auto, Split, Merge };
struct Options {
    CloseDegrees closeDegrees = CloseDegrees::Auto;
    double fmin = 70, fmax = 1200;
    double sensitivity = 0.04;                          // soglia: frazione del picco più alto
    bool fixDrift = true;
};
struct Result {
    double tonicHz = 0;
    std::vector<Degree> degrees;                        // cent dalla tonica, ordinati; il primo è 0
    std::vector<NoteEvent> notes;
    std::vector<PitchFrame> frames;
};
using Progress = std::function<bool(double)>;           // 0..1; restituire false per annullare
using Weighted = std::vector<std::pair<double, double>>;

inline double pmod(double a, double m) { double r = std::fmod(a, m); return r < 0 ? r + m : r; }
inline double circDiff(double a, double b) { return pmod(a - b + 600, 1200) - 600; }
inline double hzToCents(double hz) { return 1200 * std::log2(hz / 440); }
inline double centsToHz(double c) { return 440 * std::pow(2.0, c / 1200); }
inline double median(std::vector<double> v) {
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}
inline double weightedMedian(Weighted v) {
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first < b.first; });
    double half = 0, acc = 0;
    for (auto& p : v) half += p.second;
    half /= 2;
    for (auto& p : v) { acc += p.second; if (acc >= half) return p.first; }
    return v.empty() ? 0 : v.back().first;
}

class FFT {
    int n; std::vector<double> c, s; std::vector<int> rev;
public:
    explicit FFT(int size) : n(size), c(size / 2), s(size / 2), rev(size) {
        for (int i = 0; i < n / 2; i++) { c[i] = std::cos(2 * kPi * i / n); s[i] = -std::sin(2 * kPi * i / n); }
        int bits = 0; while ((1 << bits) < n) bits++;
        for (int i = 0; i < n; i++) { int r = 0; for (int b = 0; b < bits; b++) if (i >> b & 1) r |= 1 << (bits - 1 - b); rev[i] = r; }
    }
    void forward(std::vector<double>& re, std::vector<double>& im) const {
        for (int i = 0; i < n; i++) if (rev[i] > i) { std::swap(re[i], re[rev[i]]); std::swap(im[i], im[rev[i]]); }
        for (int len = 2; len <= n; len *= 2) {
            int half = len / 2, step = n / len;
            for (int st = 0; st < n; st += len) for (int k = 0; k < half; k++) {
                int a = st + k, b = a + half;
                double tr = re[b] * c[k * step] - im[b] * s[k * step], ti = re[b] * s[k * step] + im[b] * c[k * step];
                re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
            }
        }
    }
};

inline std::vector<double> decimate(const std::vector<float>& x, double sr, double& outRate) {
    int f = std::max(1, int(sr / 20000));
    outRate = sr / f;
    if (f == 1) return std::vector<double>(x.begin(), x.end());
    double h[65], sum = 0;
    for (int i = -32; i <= 32; i++) {
        double t = 0.9 * i / f;
        h[i + 32] = (i == 0 ? 1.0 : std::sin(kPi * t) / (kPi * t)) * (0.5 + 0.5 * std::cos(kPi * i / 33));
        sum += h[i + 32];
    }
    std::vector<double> out; out.reserve(x.size() / f + 1);
    const long n = long(x.size());
    for (long i = 0; i < n; i += f) {
        double a = 0;
        for (int k = 0; k < 65; k++) { long j = i + k - 32; if (j >= 0 && j < n) a += x[j] * h[k] / sum; }
        out.push_back(a);
    }
    return out;
}

/// Altezza ogni 10 ms: autocorrelazione normalizzata (McLeod) rifinita sui multipli del periodo.
/// Restituisce false se annullata.
inline bool trackPitch(const std::vector<float>& in, double inRate, const Options& o,
                       std::vector<PitchFrame>& out, const Progress& progress = {}) {
    double sr; const auto x = decimate(in, inRate, sr);
    const int W = 2048, N = 4096; const long total = long(x.size());
    out.clear();
    if (total <= W) return true;
    const int hop = std::max(1, int(std::lround(sr * 0.01)));
    const int tmax = std::min(W / 2, int(sr / o.fmin) + 2), tmin = std::max(2, int(sr / o.fmax));
    double peak = 1e-9;
    for (long b = 0; b + W < total; b += W) { double e = 0; for (long j = b; j < b + W; j++) e += x[j] * x[j]; peak = std::max(peak, std::sqrt(e / W)); }
    FFT fft(N);
    std::vector<double> d(W), cum(W + 1), re(N), im(N);
    std::vector<int> peaks;
    long counter = 0;
    for (long pos = 0; pos < total - W; pos += hop) {
        if (++counter % 100 == 0 && progress && !progress(double(pos) / total)) return false;
        double mean = 0; for (int j = 0; j < W; j++) mean += x[pos + j]; mean /= W;
        std::fill(re.begin(), re.end(), 0.0); std::fill(im.begin(), im.end(), 0.0);
        for (int j = 0; j < W; j++) { double v = x[pos + j] - mean; re[j] = v; cum[j + 1] = cum[j] + v * v; }
        double hz = 0;
        if (std::sqrt(cum[W] / W) > peak * 0.02) {
            fft.forward(re, im);
            for (int j = 0; j < N; j++) { re[j] = re[j] * re[j] + im[j] * im[j]; im[j] = 0; }
            fft.forward(re, im);                        // spettro reale e pari: diretta = inversa * N
            for (int t = 0; t < W; t++) d[t] = 2 * (re[t] / N) / std::max(cum[W - t] + cum[W] - cum[t], 1e-12);
            int k = 1; while (k < tmax && d[k] > 0) k++;
            peaks.clear(); double best = 0;
            for (int j = std::max(k, tmin); j < tmax; j++)
                if (d[j] > 0 && d[j] > d[j - 1] && d[j] >= d[j + 1]) { peaks.push_back(j); best = std::max(best, d[j]); }
            auto it = std::find_if(peaks.begin(), peaks.end(), [&](int j) { return d[j] >= 0.9 * best; });
            if (it != peaks.end() && d[*it] >= 0.85) {
                const int j0 = *it;
                auto refine = [&](int j) { double q = d[j - 1] - 2 * d[j] + d[j + 1]; return q == 0 ? double(j) : j + 0.5 * (d[j - 1] - d[j + 1]) / q; };
                double T = refine(j0);
                for (int q = 2; q < 9; q++) {
                    int g = int(std::lround(T * q));
                    if (g + 3 >= W / 2) break;
                    int j2 = g - 2; for (int a = g - 2; a <= g + 2; a++) if (d[a] > d[j2]) j2 = a;
                    if (d[j2] < 0.8 * d[j0] || !(d[j2] > d[j2 - 1] && d[j2] >= d[j2 + 1])) break;
                    T = refine(j2) / q;
                }
                double f = sr / T; if (f >= o.fmin && f <= o.fmax) hz = f;
            }
        }
        out.push_back({(pos + W / 2.0) / sr, hz});
    }
    return true;
}

/// Gradini fra note legate vicine; il vibrato, che oscilla di continuo, non viene diviso
inline std::vector<std::pair<int, int>> splitSteps(const std::vector<double>& v) {
    const int L = int(v.size()), W = 12;
    if (L < 2 * W) return {{0, L}};
    std::vector<double> jump(L, 0.0);
    for (int k = W; k <= L - W && k < L; k++) {
        std::vector<double> x(v.begin() + k - W, v.begin() + k - 1), y(v.begin() + k + 1, v.begin() + k + W);
        double mx = median(x), my = median(y);
        if (std::abs(mx - my) < 20) continue;
        std::vector<double> ax, ay; int votes = 0;
        for (double a : x) { ax.push_back(std::abs(a - mx)); votes += std::abs(a - mx) < std::abs(a - my); }
        for (double a : y) { ay.push_back(std::abs(a - my)); votes += std::abs(a - my) < std::abs(a - mx); }
        if (median(ax) > 4 || median(ay) > 4) continue;
        jump[k] = votes + std::abs(mx - my) / 1000;
    }
    std::vector<int> cuts{0};
    for (int k = 0; k < L; k++) if (jump[k] > 0) {
        double top = *std::max_element(jump.begin() + std::max(0, k - W + 1), jump.begin() + std::min(L, k + W));
        if (jump[k] == top && k - cuts.back() >= W) cuts.push_back(k);
    }
    cuts.push_back(L);
    std::vector<std::pair<int, int>> out;
    for (size_t i = 1; i < cuts.size(); i++) out.push_back({cuts[i - 1], cuts[i]});
    return out;
}

/// Raggruppa i punti in note tenute; scarta i glissati
inline std::vector<NoteEvent> findNotes(const std::vector<PitchFrame>& tr) {
    const int n = int(tr.size());
    std::vector<std::optional<double>> s(n);
    for (int i = 0; i < n; i++) if (tr[i].hz > 0) {
        std::vector<double> w;
        for (int j = std::max(0, i - 2); j < std::min(n, i + 3); j++) if (tr[j].hz > 0) w.push_back(hzToCents(tr[j].hz));
        if (w.size() >= 3) s[i] = median(w);
    }
    std::vector<NoteEvent> out; std::vector<double> cur; int start = 0;
    auto mean = [](const std::vector<double>& v, int a, int b) { double t = 0; for (int i = a; i < b; i++) t += v[i]; return t / (b - a); };
    auto close = [&] {
        if (cur.empty()) return;
        for (auto [i0, i1] : splitSteps(cur)) {
            const int L = i1 - i0; if (L < 8) continue;                 // 80 ms
            const int k = std::max(1, L / 3);
            if (std::abs(mean(cur, i0, i0 + k) - mean(cur, i1 - k, i1)) > 35) continue;
            out.push_back({tr[start + i0].time, L * 0.01, mean(cur, i0 + L / 5, i1 - L / 5)});
        }
        cur.clear();
    };
    for (int i = 0; i < n; i++) {
        if (!s[i]) { close(); continue; }
        if (!cur.empty() && std::abs(*s[i] - median({cur.end() - std::min<long>(20, long(cur.size())), cur.end()})) > 60) close();
        if (cur.empty()) start = i;
        cur.push_back(*s[i]);
    }
    close();
    return out;
}

/// Distribuzione in un'ottava, un valore per cent: utile anche per disegnare l'istogramma
inline std::vector<double> density(const std::vector<NoteEvent>& ns, double reference = 0, double sigma = 6) {
    std::vector<double> d(1200, 0.0);
    for (auto& n : ns) for (int k = -50; k <= 50; k++)
        d[int(pmod(std::round(n.cents - reference + k), 1200)) % 1200] += n.weight() * std::exp(-0.5 * (k / sigma) * (k / sigma));
    return d;
}

namespace detail {
struct Group { double center, weight, spread; std::vector<NoteEvent> m; };
inline Group makeGroup(double ref, std::vector<NoteEvent> m) {
    Weighted v, a; double w = 0;
    for (auto& n : m) { v.push_back({circDiff(n.cents, ref), n.weight()}); w += n.weight(); }
    double o = weightedMedian(v);
    for (auto& p : v) a.push_back({std::abs(p.first - o), p.second});
    return {ref + o, w, weightedMedian(a), std::move(m)};
}
}

inline std::vector<Degree> cluster(const std::vector<NoteEvent>& ns, double sens, CloseDegrees mode) {
    using detail::Group;
    const bool fine = mode != CloseDegrees::Merge; const int win = fine ? 15 : 45;
    const auto d = density(ns, 0, fine ? 6 : 14); const double top = *std::max_element(d.begin(), d.end());
    if (top <= 0) return {};
    std::vector<int> c;
    for (int i = 0; i < 1200; i++) {
        if (d[i] < sens * top) continue;
        bool isMax = true;
        for (int k = -win; k <= win && isMax; k++) if (d[(i + k + 1200) % 1200] > d[i]) isMax = false;
        if (isMax && (c.empty() || i - c.back() > win)) c.push_back(i);
    }
    if (c.size() > 1 && c.front() + 1200 - c.back() <= win) c.pop_back();
    if (c.empty()) return {};
    std::vector<std::vector<NoteEvent>> m(c.size());
    for (auto& n : ns) {
        size_t bi = 0; double bd = 1e9;
        for (size_t i = 0; i < c.size(); i++) { double a = std::abs(circDiff(n.cents, c[i])); if (a < bd) { bd = a; bi = i; } }
        if (bd <= 50) m[bi].push_back(n);
    }
    std::vector<Group> g;
    for (size_t i = 0; i < c.size(); i++) if (!m[i].empty()) g.push_back(detail::makeGroup(c[i], m[i]));
    // In automatico due gruppi vicini restano distinti solo se l'esecuzione è abbastanza precisa
    while (mode == CloseDegrees::Auto && g.size() > 1) {
        Weighted sp; for (auto& x : g) sp.push_back({x.spread, x.weight});
        const double global = weightedMedian(sp);
        double best = 1e9; size_t bi = 0, bj = 0;
        for (size_t i = 0; i < g.size(); i++) {
            size_t j = (i + 1) % g.size();
            double dist = std::abs(circDiff(g[i].center, g[j].center));
            double limit = std::max(22.0, 8 + 4 * std::max({g[i].spread, g[j].spread, global}));
            if (std::min(g[i].m.size(), g[j].m.size()) < 2) limit = 45;
            if (dist < std::min(limit, 50.0) && dist < best) { best = dist; bi = i; bj = j; }
        }
        if (best > 1e8) break;
        double ref = g[bi].weight >= g[bj].weight ? g[bi].center : g[bj].center;
        auto all = g[bi].m; all.insert(all.end(), g[bj].m.begin(), g[bj].m.end());
        g.erase(g.begin() + std::max(bi, bj)); g.erase(g.begin() + std::min(bi, bj));
        g.push_back(detail::makeGroup(ref, std::move(all)));
        std::sort(g.begin(), g.end(), [](auto& a, auto& b) { return pmod(a.center, 1200) < pmod(b.center, 1200); });
    }
    std::vector<Degree> out;
    for (auto& x : g) { double s = 0; for (auto& n : x.m) s += n.length; out.push_back({x.center, s, x.weight, int(x.m.size()), x.spread}); }
    return out;
}

inline std::vector<double> residuals(const std::vector<NoteEvent>& ns, const std::vector<Degree>& D) {
    std::vector<double> r;
    for (auto& n : ns) { double b = 1e9; for (auto& d : D) { double v = circDiff(n.cents, d.cents); if (std::abs(v) < std::abs(b)) b = v; } r.push_back(b); }
    return r;
}

/// nullopt: nessuna nota stabile, oppure analisi annullata
inline std::optional<Result> analyze(const std::vector<float>& mono, double sr, const Options& o = {}, const Progress& progress = {}) {
    Result R;
    if (!trackPitch(mono, sr, o, R.frames, progress)) return std::nullopt;
    auto ns = findNotes(R.frames);
    if (ns.empty()) return std::nullopt;
    const auto r0 = residuals(ns, cluster(ns, o.sensitivity, o.closeDegrees));
    double cost = 0, len = 0;
    for (size_t i = 0; i < ns.size(); i++) { cost += std::min(std::abs(r0[i]), 50.0) * ns[i].weight(); len += ns[i].weight(); }
    if (o.fixDrift && cost / len > 6) for (int round = 0; round < 6; round++) {      // solo se la deriva c'è davvero
        const auto D = cluster(ns, o.sensitivity, round < 3 ? CloseDegrees::Merge : o.closeDegrees);
        if (D.empty()) break;
        const auto r = residuals(ns, D); std::vector<double> corr(ns.size(), 0.0);
        for (size_t i = 0; i < ns.size(); i++) {
            Weighted w;
            for (size_t j = 0; j < ns.size(); j++) if (std::abs(ns[j].time - ns[i].time) <= 6 && std::abs(r[j]) <= 50) w.push_back({r[j], ns[j].weight()});
            if (w.size() >= 5) corr[i] = weightedMedian(w);
        }
        for (size_t i = 0; i < ns.size(); i++) ns[i].cents -= corr[i];
    }
    auto D = cluster(ns, o.sensitivity, o.closeDegrees);
    if (D.empty()) return std::nullopt;
    double total = 0; for (auto& d : D) total += d.weight;
    auto score = [&](const Degree& d) {
        return d.weight / total + (std::abs(circDiff(ns.back().cents, d.cents)) < 20 ? 0.3 : 0) + (std::abs(circDiff(ns.front().cents, d.cents)) < 20 ? 0.1 : 0);
    };
    Degree tonic = D[0]; for (auto& d : D) if (score(d) > score(tonic)) tonic = d;
    std::vector<double> sc; for (auto& n : ns) sc.push_back(n.cents);
    std::sort(sc.begin(), sc.end());
    const size_t k5 = sc.size() / 20; const double target = (sc[k5] + sc[sc.size() - 1 - k5]) / 2 - 350;
    double oct = 0, bd = 1e9;
    for (auto& n : ns) if (std::abs(circDiff(n.cents, tonic.cents)) <= 20) {
        double k = std::round((n.cents - tonic.cents) / 1200), dist = std::abs(tonic.cents + 1200 * k - target);
        if (dist < bd) { bd = dist; oct = k; }
    }
    for (auto& d : D) { d.cents = pmod(d.cents - tonic.cents, 1200); if (d.cents > 1199.95) d.cents = 0; }
    std::sort(D.begin(), D.end(), [](auto& a, auto& b) { return a.cents < b.cents; });
    R.tonicHz = centsToHz(tonic.cents + 1200 * oct); R.degrees = D; R.notes = ns;
    return R;
}

// ---------------------------------------------------------------- rapporti

struct Ratio { int n, d; double cents; int primes; std::string text() const { return std::to_string(n) + "/" + std::to_string(d); } double height() const { return std::log2(double(n) * d); } };
struct Proposal { std::vector<Ratio> options; int choice = -1; };
constexpr double kRatioTolerance = 4.0;

namespace detail {
inline long gcd(long a, long b) { while (b) { long t = a % b; a = b; b = t; } return a; }
constexpr int P[6] = {2, 3, 5, 7, 11, 13};
inline int primeMask(int v) { int m = 0; for (int i = 0; i < 6; i++) while (v % P[i] == 0) { v /= P[i]; if (i > 1) m |= 1 << (i - 2); } return v == 1 ? m : -1; }
inline double primeCost(int m) { double s = 0; for (int i = 2; i < 6; i++) if (m >> (i - 2) & 1) s += std::log2(double(P[i])); return s; }
inline const std::vector<Ratio>& table() {
    static const std::vector<Ratio> t = [] {
        std::vector<Ratio> v;
        for (int d = 1; d <= 256; d++) { int b = primeMask(d); if (b < 0) continue;
            for (int n = d + 1; n < 2 * d && n <= 256; n++) if (gcd(n, d) == 1) { int a = primeMask(n); if (a >= 0) v.push_back({n, d, 1200 * std::log2(double(n) / d), a | b}); } }
        return v; }();
    return t;
}
inline double interval(const Ratio& a, const Ratio& b) { long n = long(b.n) * a.d, d = long(b.d) * a.n, g = gcd(n, d); return std::log2(double(n / g)) + std::log2(double(d / g)); }
}

/// Propone rapporti guardando la scala intera (gradi esclusi 0 e ottava). Sono proposte: l'utente deve poterle cambiare.
inline std::vector<Proposal> proposeRatios(const std::vector<double>& cents) {
    std::vector<Proposal> out(cents.size()); std::vector<int> used;
    auto err = [](double a, double b) { double e = (a - b) / kRatioTolerance; return 4 * e * e; };
    for (size_t i = 0; i < cents.size(); i++) {
        std::vector<std::pair<double, Ratio>> f;
        for (auto& r : detail::table()) if (std::abs(r.cents - cents[i]) <= kRatioTolerance) f.push_back({r.height() + err(r.cents, cents[i]) + detail::primeCost(r.primes), r});
        std::stable_sort(f.begin(), f.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (size_t k = 0; k < f.size() && k < 8; k++) out[i].options.push_back(f[k].second);
        if (!f.empty()) used.push_back(int(i));
    }
    const int m = int(used.size()); if (m == 0) return out;
    auto C = [&](int i) -> const std::vector<Ratio>& { return out[used[i]].options; };
    std::vector<double> own(m * 8), link(size_t(m) * m * 64);
    for (int i = 0; i < m; i++) for (size_t k = 0; k < C(i).size(); k++) {
        own[i * 8 + k] = C(i)[k].height() + err(C(i)[k].cents, cents[used[i]]);
        for (int j = i + 1; j < m; j++) for (size_t l = 0; l < C(j).size(); l++) link[(size_t(i) * m + j) * 64 + k * 8 + l] = detail::interval(C(i)[k], C(j)[l]) * 2 / m;
    }
    auto total = [&](const std::vector<int>& ix) {
        double t = 0; int mask = 0;
        for (int i = 0; i < m; i++) { t += own[i * 8 + ix[i]]; mask |= C(i)[ix[i]].primes; for (int j = i + 1; j < m; j++) t += link[(size_t(i) * m + j) * 64 + ix[i] * 8 + ix[j]]; }
        return t + 3 * detail::primeCost(mask);
    };
    std::vector<int> best; double bestCost = 1e18;
    for (int st = 0; st < 8; st++) {
        std::vector<int> ix; for (int i = 0; i < m; i++) ix.push_back(std::min(st, int(C(i).size()) - 1));
        double cur = total(ix);
        for (bool ch = true; ch;) {
            ch = false;
            for (int i = 0; i < m; i++) for (int k = 0; k < int(C(i).size()); k++) { int o = ix[i]; ix[i] = k; double t = total(ix); if (t < cur - 1e-9) { cur = t; ch = true; } else ix[i] = o; }
            for (int i = 0; i < m; i++) for (int j = i + 1; j < m; j++) for (int k = 0; k < int(C(i).size()); k++) for (int l = 0; l < int(C(j).size()); l++) {
                int a = ix[i], b = ix[j]; ix[i] = k; ix[j] = l; double t = total(ix);
                if (t < cur - 1e-9) { cur = t; ch = true; } else { ix[i] = a; ix[j] = b; }
            }
        }
        if (cur < bestCost) { bestCost = cur; best = ix; }
    }
    for (int i = 0; i < m; i++) out[used[i]].choice = best[i];
    return out;
}

// ---------------------------------------------------------------- file Scala

/// Il punto decimale è obbligatorio nei .scl, qualunque sia la lingua del sistema
inline std::string fixed(double v, int digits) { char b[64]; std::snprintf(b, sizeof b, "%.*f", digits, v); std::string s = b; std::replace(s.begin(), s.end(), ',', '.'); return s; }
inline std::string ascii(const std::string& s) { std::string o; for (unsigned char c : s) if ((c & 0xC0) != 0x80) o += (c >= 32 && c < 127) ? char(c) : '_'; return o; }
inline int midiNearest(double hz) { return std::min(127, std::max(0, int(std::lround(69 + 12 * std::log2(hz / 440))))); }

/// degrees: valori già scritti ("231.23" oppure "8/7"), senza lo 0 e senza l'ottava
inline std::string sclText(const std::string& name, const std::vector<std::string>& degrees, const std::vector<std::string>& comments = {}) {
    const std::string e = "\r\n"; std::string s = "! " + ascii(name) + ".scl" + e + "!" + e;
    for (auto& c : comments) s += "! " + ascii(c) + e;
    s += "!" + e + "Scala: " + ascii(name) + e + " " + std::to_string(degrees.size() + 1) + e + "!" + e;
    for (auto& d : degrees) s += " " + d + e;
    return s + " 2/1" + e;
}
inline std::string kbmText(const std::string& name, int midi, double hz) {
    const std::string e = "\r\n", k = std::to_string(midi);
    return "! " + ascii(name) + ".kbm" + e + "! Mappatura lineare: grado 0 sul tasto MIDI " + k + e + "! Dimensione della mappa" + e + "0" + e +
           "! Prima e ultima nota MIDI" + e + "0" + e + "127" + e + "! Tasto del grado 0" + e + k + e + "! Nota di riferimento" + e + k + e +
           "! Frequenza di riferimento (Hz)" + e + fixed(hz, 4) + e + "! Grado dell'ottava formale" + e + "0" + e;
}

struct Keys { std::vector<double> cents; std::vector<int> filler; };    // cents[k-1] = tasto k, k = 1..11
/// Dispone i gradi su 12 tasti con lo scarto minimo; i tasti liberi sono interpolati
inline std::optional<Keys> twelveKeys(std::vector<double> d) {
    std::sort(d.begin(), d.end()); const int n = int(d.size()); if (n > 11) return std::nullopt;
    std::vector<std::vector<double>> c(n + 1, std::vector<double>(12, 1e18)); std::vector<std::vector<int>> from(n + 1, std::vector<int>(12, 0));
    c[0][0] = 0;
    for (int i = 1; i <= n; i++) for (int k = 1; k < 12; k++) { double e = d[i - 1] / 100 - k; for (int p = 0; p < k; p++) if (c[i - 1][p] + e * e < c[i][k]) { c[i][k] = c[i - 1][p] + e * e; from[i][k] = p; } }
    int key = int(std::min_element(c[n].begin(), c[n].end()) - c[n].begin());
    std::vector<int> idx(n + 2, 0); idx[n + 1] = 12;
    for (int i = n; i > 0; i--) { idx[i] = key; key = from[i][key]; }
    std::vector<double> v{0}; v.insert(v.end(), d.begin(), d.end()); v.push_back(1200);
    Keys out;
    for (int s = 0; s <= n; s++) for (int k = idx[s]; k < idx[s + 1]; k++) if (k > 0) {
        out.cents.push_back(v[s] + (v[s + 1] - v[s]) * (k - idx[s]) / double(idx[s + 1] - idx[s]));
        if (k != idx[s]) out.filler.push_back(k);
    }
    return out;
}

/// Frequenza di ogni tasto MIDI senza passare da .scl/.kbm. cents: gradi compreso lo 0, senza l'ottava
inline double midiToHz(int note, int tonicMidi, double tonicHz, const std::vector<double>& cents) {
    const int n = int(cents.size()), k = note - tonicMidi; int oct = k / n, i = k % n; if (i < 0) { i += n; oct--; }
    return tonicHz * std::pow(2.0, oct + cents[i] / 1200);
}

} // namespace scala
