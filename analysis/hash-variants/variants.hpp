#pragma once
// Hash and quotienting variants for the BDZ MPHF of H-CLTJ, all over a w-bit Mueller mixer mu_w (premix32 when
// w = 32 and the constant is 0x45d9f3b). For a label y and segment j each variant gives a cell v_j = d_j + r_j and a
// quotient q_j such that (j, r_j, q_j) determines y.
//
//  H    x = mu(y);   r = (a_j x + b_j) mod p_j;      q = x div p_j       (H today; p_j three consecutive primes)
//  Hn   x = mu(y);   r = x mod p_j;                  q = x div p_j       (H without a_j, b_j)
//  M3   x = mu(y);   x_j = K_j x mod 2^w;  r = x_j mod p_j; q = x_j div p_j
//  S3   x = mu(y);   x_j = xs(K_j x mod 2^w); r = x_j mod p_j; q = x_j div p_j   (xs = xorshift by ceil(w/2))
//  L3   x_j = mu_j(y) (own constant per segment); r = (a_j x_j + b_j) mod p_j; q = x_j div p_j   (lin3)
//  L3n  x_j = mu_j(y); r = x_j mod p_j; q = x_j div p_j
//  L3s  x_j = mu_j(y); r = x_j mod s; q = x_j div s            (three equal segments of size s, s not prime)
//  L3r  x_j = mu_j(y); t = x_j s; r = t >> w; q = (t mod 2^w) >> k, k = floor(log2 s)   (no division in locate)
//  T    x = mu(y);   H_j = (a_j x + b_j) mod P, P = nextprime(2^w); r = H_j mod s; q = H_j div s   (traditional)
//  T3   T over x_j = mu_j(y)
//
// Retries: kinds with prime segments change one prime per retry as mphf_bdz.hpp does; per-segment mixers draw new
// constants; a_j, b_j, K_j are redrawn every retry.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

typedef unsigned __int128 u128;

enum Kind { K_H, K_HN, K_M3, K_S3, K_L3, K_L3N, K_L3S, K_L3R, K_T, K_T3, K_N };
static const char* KNAME[K_N] = {"H", "Hn", "M3", "S3", "L3", "L3n", "L3s", "L3r", "T", "T3"};

inline int kind_of(const std::string& s) {
    for (int k = 0; k < K_N; ++k)
        if (s == KNAME[k]) return k;
    return -1;
}
inline bool per_seg_mixer(int k) { return k == K_L3 || k == K_L3N || k == K_L3S || k == K_L3R || k == K_T3; }
inline bool prime_segs(int k) { return k == K_H || k == K_HN || k == K_M3 || k == K_S3 || k == K_L3 || k == K_L3N; }
inline bool is_trad(int k) { return k == K_T || k == K_T3; }

inline bool isprime(uint64_t v) {
    if (v < 2) return false;
    if (v % 2 == 0) return v == 2;
    for (uint64_t i = 3; i * i <= v; i += 2)
        if (v % i == 0) return false;
    return true;
}
inline uint64_t nextprime(uint64_t x) {
    while (!isprime(x)) ++x;
    return x;
}
inline uint64_t splitmix(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}
inline uint64_t modinv(uint64_t a, uint64_t m) {  // gcd(a, m) = 1
    int64_t t = 0, nt = 1;
    uint64_t r = m, nr = a % m;
    while (nr) {
        uint64_t q = r / nr;
        int64_t tt = t - (int64_t)q * nt;
        t = nt;
        nt = tt;
        uint64_t rr = r - q * nr;
        r = nr;
        nr = rr;
    }
    return t < 0 ? (uint64_t)(t + (int64_t)m) : (uint64_t)t;
}
inline uint64_t oddinv(uint64_t c) {  // inverse of an odd c mod 2^64
    uint64_t x = c;
    for (int i = 0; i < 6; ++i) x *= 2 - c * x;
    return x;
}
inline unsigned bitsfor(uint64_t v) {  // bits to write values in [0, v]
    unsigned b = 0;
    while (v) {
        ++b;
        v >>= 1;
    }
    return b ? b : 1;
}
inline unsigned flog2(uint64_t v) { return 63 - __builtin_clzll(v); }

static const uint64_t LIN3_C[3] = {0x45d9f3bULL, 0x2c1b3c6dULL, 0x297a2d39ULL};  // as peel_real.cpp (EXP-028/01)

struct Fam {
    int k = K_H;
    unsigned w = 32, sh = 16;
    uint64_t mask = 0xffffffffULL;
    uint64_t seg[3] = {0, 0, 0}, d[3] = {0, 0, 0}, m = 0;
    uint64_t a[3] = {1, 1, 1}, b[3] = {0, 0, 0}, ainv[3] = {1, 1, 1}, P = 0;
    uint64_t c[3], cinv[3], K[3] = {1, 1, 1}, Kinv[3] = {1, 1, 1};
    unsigned kr = 0;
    int retry = 0;

    void init(int kind, unsigned w_, uint64_t n, uint64_t P_) {
        k = kind;
        w = w_;
        sh = (w + 1) / 2;
        mask = w == 64 ? ~0ULL : ((1ULL << w) - 1);
        uint64_t tm = (uint64_t)std::ceil(1.25 * (double)n);
        uint64_t target = std::max<uint64_t>(3, (tm + 2) / 3);
        if (prime_segs(k)) {
            seg[0] = nextprime(target);
            seg[1] = nextprime(seg[0] + 1);
            seg[2] = nextprime(seg[1] + 1);
        } else if (getenv("HV_EQUAL_M_AS_PRIMES")) {  // control: same m as three consecutive primes
            uint64_t p0 = nextprime(target), p1 = nextprime(p0 + 1), p2 = nextprime(p1 + 1);
            seg[0] = seg[1] = seg[2] = (p0 + p1 + p2 + 2) / 3;
        } else {
            seg[0] = seg[1] = seg[2] = target;
        }
        P = P_;
        retry = 0;
        draw();
    }
    void next_retry() {
        ++retry;
        if (prime_segs(k)) {
            static const int order[3] = {2, 1, 0};
            int i = order[(retry - 1) % 3];
            seg[i] = nextprime(seg[i] + 1);
        }
        draw();
    }
    void draw() {
        d[0] = 0;
        d[1] = seg[0];
        d[2] = seg[0] + seg[1];
        m = seg[0] + seg[1] + seg[2];
        kr = flog2(seg[0]);
        std::mt19937_64 g(splitmix(0x5eed ^ (uint64_t)retry));
        for (int j = 0; j < 3; ++j) {
            uint64_t mod = is_trad(k) ? P : seg[j];
            a[j] = std::uniform_int_distribution<uint64_t>(1, mod - 1)(g);
            b[j] = std::uniform_int_distribution<uint64_t>(0, mod - 1)(g);
            ainv[j] = is_trad(k) || prime_segs(k) ? modinv(a[j], mod) : 1;
            K[j] = (g() & mask) | 1;
            Kinv[j] = oddinv(K[j]) & mask;
            uint64_t cj = per_seg_mixer(k) ? (retry == 0 ? LIN3_C[j] : splitmix(0xc0de ^ (uint64_t)(3 * retry + j)))
                                           : 0x45d9f3bULL;
            c[j] = (cj & mask) | 1;
            cinv[j] = oddinv(c[j]) & mask;
        }
    }

    inline uint64_t mix(uint64_t x, int j) const {
        x = ((x >> sh) ^ x) & mask;
        x = (x * c[j]) & mask;
        x = ((x >> sh) ^ x) & mask;
        x = (x * c[j]) & mask;
        return (x >> sh) ^ x;
    }
    inline uint64_t unmix(uint64_t x, int j) const {
        x = (x >> sh) ^ x;
        x = (x * cinv[j]) & mask;
        x = (x >> sh) ^ x;
        x = (x * cinv[j]) & mask;
        return (x >> sh) ^ x;
    }
    inline uint64_t mulmod(uint64_t x, uint64_t y, uint64_t mod) const {
        return w <= 32 && !is_trad(k) ? (x * y) % mod : (uint64_t)((u128)x * y % mod);
    }

    inline void hash(uint64_t y, uint32_t v[3], uint64_t q[3]) const {
        uint64_t x = per_seg_mixer(k) ? 0 : mix(y, 0);
        for (int j = 0; j < 3; ++j) {
            uint64_t r, xj = per_seg_mixer(k) ? mix(y, j) : x;
            switch (k) {
                case K_H:
                case K_L3:
                    r = (mulmod(a[j], xj, seg[j]) + b[j]) % seg[j];
                    q[j] = xj / seg[j];
                    break;
                case K_M3:
                case K_S3:
                    xj = (K[j] * x) & mask;
                    if (k == K_S3) xj ^= xj >> sh;
                    r = xj % seg[j];
                    q[j] = xj / seg[j];
                    break;
                case K_L3R: {
                    u128 t = (u128)xj * seg[j];
                    r = (uint64_t)(t >> w);
                    q[j] = ((uint64_t)t & mask) >> kr;
                    break;
                }
                case K_T:
                case K_T3: {
                    uint64_t Hj = (uint64_t)(((u128)a[j] * xj + b[j]) % P);
                    r = Hj % seg[j];
                    q[j] = Hj / seg[j];
                    break;
                }
                default:  // Hn, L3n, L3s
                    r = xj % seg[j];
                    q[j] = xj / seg[j];
            }
            v[j] = (uint32_t)(d[j] + r);
        }
    }

    inline uint64_t recon(int j, uint64_t r, uint64_t q) const {
        switch (k) {
            case K_H:
            case K_L3: {
                uint64_t t = mulmod(ainv[j], (r + seg[j] - b[j] % seg[j]) % seg[j], seg[j]);
                return unmix(q * seg[j] + t, k == K_H ? 0 : j);
            }
            case K_M3:
            case K_S3: {
                uint64_t xj = q * seg[j] + r;
                if (k == K_S3) xj ^= xj >> sh;
                return unmix((Kinv[j] * xj) & mask, 0);
            }
            case K_L3R: {
                u128 num = ((u128)r << w) + ((u128)q << kr);
                return unmix((uint64_t)((num + seg[j] - 1) / seg[j]), j);
            }
            case K_T:
            case K_T3: {
                uint64_t Hv = q * seg[j] + r;
                uint64_t x = (uint64_t)((u128)ainv[j] * ((Hv + P - b[j]) % P) % P);
                return unmix(x, k == K_T ? 0 : j);
            }
            default:
                return unmix(q * seg[j] + r, k == K_HN ? 0 : j);
        }
    }

    uint64_t qmax() const {
        if (k == K_L3R) return (1ULL << (w - kr)) - 1;
        if (is_trad(k)) return (P - 1) / seg[0];
        return mask / seg[0];
    }
    double Q() const { return is_trad(k) ? (double)P / seg[0] : std::ldexp(1.0, (int)w) / (double)seg[0]; }
    // serialized metadata per node: n, n_peeled (4 + 4), retry (1), prime deltas (3), a_j and b_j (48)
    unsigned meta_bytes() const {
        return 9 + (prime_segs(k) ? 3 : 0) + ((k == K_H || k == K_L3 || is_trad(k)) ? 48 : 0);
    }
};

struct Tables {  // what a built node keeps, for benchmarks
    Fam f;
    std::vector<uint8_t> G;
    std::vector<uint32_t> qcell;
};

struct Built {
    bool ok = false;
    int retry = 0;
    uint64_t residual = 0, dup0 = 0, fn = 0, fp = 0, fp_tested = 0, recon_bad = 0;
    std::vector<uint64_t> left;  // keys left unpeeled at each try
};

struct Edge3 {
    uint32_t v[3];
};

static uint64_t count_dups(std::vector<Edge3>& e) {
    std::sort(e.begin(), e.end(), [](const Edge3& a, const Edge3& b) {
        return std::lexicographical_compare(a.v, a.v + 3, b.v, b.v + 3);
    });
    uint64_t dups = 0;
    for (size_t i = 1; i < e.size(); ++i)
        if (std::equal(e[i].v, e[i].v + 3, e[i - 1].v)) ++dups;
    return dups;
}

// Build like mphf_bdz.hpp (10 tries; a 2-core of <= 10000 keys goes to a sorted fallback from try 2 on), then check
// contains() on every key and on fp_max non-keys drawn in [0, 2^min(w, 32)), and rebuild every key from its cell.
// ys: sorted, distinct, all < 2^w.
static Built build_check(const std::vector<uint32_t>& ys, Fam f, uint64_t fp_max, uint64_t seed, Tables* keep = nullptr) {
    const int MAX_RETRIES = 10, MIN_RETRIES_BEFORE_FALLBACK = 2;
    const uint64_t MAX_FALLBACK = 10000;
    const size_t n = ys.size();
    Built out;
    std::vector<uint32_t> e(3 * n), order, st;
    std::vector<uint32_t> deg, xr;
    for (int t = 0; t < MAX_RETRIES; ++t) {
        if (t > 0) f.next_retry();
        deg.assign(f.m, 0);
        xr.assign(f.m, 0);
        uint32_t v[3];
        uint64_t q[3];
        for (size_t i = 0; i < n; ++i) {
            f.hash(ys[i], v, q);
            for (int j = 0; j < 3; ++j) {
                e[3 * i + j] = v[j];
                ++deg[v[j]];
                xr[v[j]] ^= (uint32_t)i;
            }
        }
        if (t == 0) {
            std::vector<Edge3> cp(n);
            for (size_t i = 0; i < n; ++i)
                for (int j = 0; j < 3; ++j) cp[i].v[j] = e[3 * i + j];
            out.dup0 = count_dups(cp);
        }
        order.clear();
        st.clear();
        for (uint64_t u = 0; u < f.m; ++u)
            if (deg[u] == 1) st.push_back((uint32_t)u);
        while (!st.empty()) {
            uint32_t u = st.back();
            st.pop_back();
            if (deg[u] != 1) continue;
            uint32_t i = xr[u];
            order.push_back(i);
            order.push_back(u);
            for (int j = 0; j < 3; ++j) {
                uint32_t z = e[3 * i + j];
                --deg[z];
                xr[z] ^= i;
                if (deg[z] == 1) st.push_back(z);
            }
        }
        uint64_t peeled = order.size() / 2, left = n - peeled;
        out.left.push_back(left);
        out.retry = t;
        if (left == 0 || (left <= MAX_FALLBACK && t >= MIN_RETRIES_BEFORE_FALLBACK)) {
            out.ok = true;
            out.residual = left;
            break;
        }
    }
    std::vector<uint32_t>().swap(deg);
    std::vector<uint32_t>().swap(xr);
    std::vector<uint32_t>().swap(st);
    if (!out.ok) return out;

    // assign G (3 = unused) and the quotient of each peeled key at its free vertex
    std::vector<uint8_t> G(f.m, 3), peeled_flag(n, 0);
    std::vector<uint32_t> qcell(f.m, 0);
    for (size_t o = order.size(); o >= 2; o -= 2) {
        uint32_t i = order[o - 2], u = order[o - 1];
        int jf = u >= f.d[2] ? 2 : (u >= f.d[1] ? 1 : 0);
        int s = 0;
        for (int j = 0; j < 3; ++j)
            if (j != jf) s += G[e[3 * i + j]] % 3;
        G[u] = (uint8_t)(((jf - s) % 3 + 3) % 3);
        uint32_t v[3];
        uint64_t q[3];
        f.hash(ys[i], v, q);
        qcell[u] = (uint32_t)q[jf];
        peeled_flag[i] = 1;
    }
    std::vector<uint32_t>().swap(e);
    std::vector<uint32_t> resid;
    for (size_t i = 0; i < n; ++i)
        if (!peeled_flag[i]) resid.push_back(ys[i]);  // ys sorted, so resid sorted

    auto contains = [&](uint64_t y) {
        if (std::binary_search(resid.begin(), resid.end(), (uint32_t)y)) return true;
        uint32_t v[3];
        uint64_t q[3];
        f.hash(y, v, q);
        int j = (G[v[0]] + G[v[1]] + G[v[2]]) % 3;
        if (G[v[j]] == 3) return false;
        return qcell[v[j]] == q[j];
    };
    for (size_t i = 0; i < n; ++i)
        if (!contains(ys[i])) ++out.fn;
    std::mt19937_64 g(seed);
    uint64_t U = f.w >= 32 ? (1ULL << 32) : (1ULL << f.w);
    uint64_t lo = ys.front(), hi = ys.back();
    for (uint64_t t = 0; t < fp_max; ++t) {
        uint64_t y = (t & 1) ? std::uniform_int_distribution<uint64_t>(lo, hi)(g)
                             : std::uniform_int_distribution<uint64_t>(0, U - 1)(g);
        if (std::binary_search(ys.begin(), ys.end(), (uint32_t)y)) continue;
        ++out.fp_tested;
        if (contains(y)) ++out.fp;
    }
    // rebuild every peeled key from (segment of its cell, offset, quotient)
    std::vector<uint32_t> rec;
    rec.reserve(n);
    for (uint64_t u = 0; u < f.m; ++u)
        if (G[u] != 3) {
            int j = u >= f.d[2] ? 2 : (u >= f.d[1] ? 1 : 0);
            rec.push_back((uint32_t)f.recon(j, u - f.d[j], qcell[u]));
        }
    std::sort(rec.begin(), rec.end());
    std::vector<uint32_t> pk;
    pk.reserve(n);
    for (size_t i = 0; i < n; ++i)
        if (peeled_flag[i]) pk.push_back(ys[i]);
    if (rec.size() != pk.size())
        out.recon_bad = rec.size() > pk.size() ? rec.size() - pk.size() : pk.size() - rec.size();
    else
        for (size_t i = 0; i < rec.size(); ++i)
            if (rec[i] != pk[i]) ++out.recon_bad;
    if (keep) {
        keep->f = f;
        keep->G.swap(G);
        keep->qcell.swap(qcell);
    }
    return out;
}
