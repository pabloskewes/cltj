// Single-thread cost of each variant of variants.hpp at w = W (29 or 32), three measurements:
//  hash     compute only: cells, winner j = (v0 + v1 + v2) mod 3 instead of reading G, quotient of the winner
//  contains a built node (G as one byte per cell, quotients as uint32 per cell): read G at the three cells, check
//           that the winner cell is used, compare its quotient. Not GlGh: no rank, no packing; the memory part is the
//           same for every variant, so only the compute part differs between rows.
//  recon    rebuild the label from (segment, offset, quotient) of a used cell
// Latency = dependent chain (the next input depends on the last output); throughput = independent inputs.
// Per-node parameters are read through volatile, so they stay runtime values; the mixer constant of the
// single-mixer kinds and P of the traditional kinds are compile-time constants.
// Every fast path is checked against Fam::hash and Fam::recon before timing.
//
// Usage: hv_bench <W: 29|32> <n per node> <reps> [kinds]
#include "variants.hpp"

#include <chrono>

template <unsigned W>
struct Cst {
    static constexpr uint32_t mask = W == 32 ? 0xffffffffu : ((1u << W) - 1);
    static constexpr unsigned sh = (W + 1) / 2;
    static constexpr uint64_t P = W == 29 ? 536870923ULL : 4294967311ULL;  // nextprime(2^W)
    static constexpr uint32_t c0 = 0x45d9f3bu & mask;
};

struct Np {  // per-node parameters as the query sees them
    uint64_t p[3], d[3], a[3], b[3], ainv[3];
    uint32_t K[3], Kinv[3], c[3], cinv[3], c0inv, s, kr;
};

template <unsigned W>
static inline uint32_t mixc(uint32_t x, uint32_t c) {
    constexpr uint32_t M = Cst<W>::mask;
    constexpr unsigned S = Cst<W>::sh;
    x = ((x >> S) ^ x) & M;
    x = (x * c) & M;
    x = ((x >> S) ^ x) & M;
    x = (x * c) & M;
    return (x >> S) ^ x;
}
template <unsigned W>
static inline uint32_t unmixc(uint32_t x, uint32_t ci) {
    constexpr uint32_t M = Cst<W>::mask;
    constexpr unsigned S = Cst<W>::sh;
    x = (x >> S) ^ x;
    x = (x * ci) & M;
    x = (x >> S) ^ x;
    x = (x * ci) & M;
    return (x >> S) ^ x;
}

// cells() fills v[3] and a per-segment state st[3]; quot() gives the quotient of segment j from st; recon() inverts.
#define CELLS static inline void cells(const Np& N, uint32_t k, uint32_t v[3], uint64_t st[3])
#define QUOT static inline uint64_t quot(const Np& N, int j, const uint64_t st[3])
#define RECON static inline uint32_t recon(const Np& N, int j, uint64_t r, uint64_t q)

template <unsigned W>
struct VH {  // H today: (a_j y mod p_j) + b_j, 64-bit; q = y / p_j* is a fourth division
    CELLS {
        uint64_t y = mixc<W>(k, Cst<W>::c0);
        for (int j = 0; j < 3; ++j) {
            uint64_t t = (N.a[j] * y) % N.p[j] + N.b[j];
            if (t >= N.p[j]) t -= N.p[j];
            v[j] = (uint32_t)(N.d[j] + t);
        }
        st[0] = y;
    }
    QUOT { return st[0] / N.p[j]; }
    RECON {
        uint64_t rb = r >= N.b[j] ? r - N.b[j] : r + N.p[j] - N.b[j];
        uint64_t x = q * N.p[j] + (N.ainv[j] * rb) % N.p[j];
        return unmixc<W>((uint32_t)x, N.c0inv);
    }
};
template <unsigned W>
struct VHn64 {  // H without a_j, b_j, 64-bit division (as qtrad_bench h_noab)
    CELLS {
        uint64_t y = mixc<W>(k, Cst<W>::c0);
        for (int j = 0; j < 3; ++j) {
            st[j] = y / N.p[j];
            v[j] = (uint32_t)(N.d[j] + (y - st[j] * N.p[j]));
        }
    }
    QUOT { return st[j]; }
    RECON { return unmixc<W>((uint32_t)(q * N.p[j] + r), N.c0inv); }
};
template <unsigned W>
struct VHn {  // H without a_j, b_j, 32-bit division
    CELLS {
        uint32_t y = mixc<W>(k, Cst<W>::c0);
        for (int j = 0; j < 3; ++j) {
            uint32_t p = (uint32_t)N.p[j], q = y / p;
            st[j] = q;
            v[j] = (uint32_t)N.d[j] + (y - q * p);
        }
    }
    QUOT { return st[j]; }
    RECON { return unmixc<W>((uint32_t)(q * N.p[j] + r), N.c0inv); }
};
template <unsigned W>
struct VM3 {
    CELLS {
        uint32_t y = mixc<W>(k, Cst<W>::c0);
        for (int j = 0; j < 3; ++j) {
            uint32_t x = (N.K[j] * y) & Cst<W>::mask, p = (uint32_t)N.p[j], q = x / p;
            st[j] = q;
            v[j] = (uint32_t)N.d[j] + (x - q * p);
        }
    }
    QUOT { return st[j]; }
    RECON {
        uint32_t x = (uint32_t)(q * N.p[j] + r);
        return unmixc<W>((N.Kinv[j] * x) & Cst<W>::mask, N.c0inv);
    }
};
template <unsigned W>
struct VS3 {
    CELLS {
        uint32_t y = mixc<W>(k, Cst<W>::c0);
        for (int j = 0; j < 3; ++j) {
            uint32_t z = (N.K[j] * y) & Cst<W>::mask, x = z ^ (z >> Cst<W>::sh), p = (uint32_t)N.p[j], q = x / p;
            st[j] = q;
            v[j] = (uint32_t)N.d[j] + (x - q * p);
        }
    }
    QUOT { return st[j]; }
    RECON {
        uint32_t x = (uint32_t)(q * N.p[j] + r);
        x ^= x >> Cst<W>::sh;
        return unmixc<W>((N.Kinv[j] * x) & Cst<W>::mask, N.c0inv);
    }
};
template <unsigned W>
struct VL3 {  // lin3 with a_j, b_j (64-bit as H)
    CELLS {
        for (int j = 0; j < 3; ++j) {
            uint64_t x = mixc<W>(k, N.c[j]);
            uint64_t t = (N.a[j] * x) % N.p[j] + N.b[j];
            if (t >= N.p[j]) t -= N.p[j];
            v[j] = (uint32_t)(N.d[j] + t);
            st[j] = x;
        }
    }
    QUOT { return st[j] / N.p[j]; }
    RECON {
        uint64_t rb = r >= N.b[j] ? r - N.b[j] : r + N.p[j] - N.b[j];
        uint64_t x = q * N.p[j] + (N.ainv[j] * rb) % N.p[j];
        return unmixc<W>((uint32_t)x, N.cinv[j]);
    }
};
template <unsigned W>
struct VL3n {  // lin3 without a_j, b_j, 32-bit division; also L3s (equal segments s, same code)
    CELLS {
        for (int j = 0; j < 3; ++j) {
            uint32_t x = mixc<W>(k, N.c[j]), p = (uint32_t)N.p[j], q = x / p;
            st[j] = q;
            v[j] = (uint32_t)N.d[j] + (x - q * p);
        }
    }
    QUOT { return st[j]; }
    RECON { return unmixc<W>((uint32_t)(q * N.p[j] + r), N.cinv[j]); }
};
template <unsigned W>
struct VL3r {  // lin3 with a multiply-shift cell: no division in locate
    CELLS {
        for (int j = 0; j < 3; ++j) {
            uint64_t t = (uint64_t)mixc<W>(k, N.c[j]) * N.s;
            v[j] = (uint32_t)(N.d[j] + (t >> W));
            st[j] = ((uint32_t)t & Cst<W>::mask) >> N.kr;
        }
    }
    QUOT { return st[j]; }
    RECON {
        uint64_t num = (r << W) + (q << N.kr);
        return unmixc<W>((uint32_t)((num + N.s - 1) / N.s), N.cinv[j]);
    }
};
template <unsigned W, bool PER_SEG>
struct VT {  // traditional: (a_j x mod P) + b_j with P constant, then mod s and div s
    CELLS {
        constexpr uint64_t P = Cst<W>::P;
        uint64_t y = PER_SEG ? 0 : mixc<W>(k, Cst<W>::c0);
        for (int j = 0; j < 3; ++j) {
            uint64_t x = PER_SEG ? mixc<W>(k, N.c[j]) : y;
            uint64_t H = (N.a[j] * x) % P + N.b[j];
            if (H >= P) H -= P;
            uint64_t q = H / N.s;
            st[j] = q;
            v[j] = (uint32_t)(N.d[j] + (H - q * N.s));
        }
    }
    QUOT { return st[j]; }
    RECON {
        constexpr uint64_t P = Cst<W>::P;
        uint64_t Hv = q * N.s + r, t = Hv >= N.b[j] ? Hv - N.b[j] : Hv + P - N.b[j];
        uint64_t x = W <= 31 ? (N.ainv[j] * t) % P : (uint64_t)((u128)N.ainv[j] * t % P);
        return unmixc<W>((uint32_t)x, PER_SEG ? N.cinv[j] : N.c0inv);
    }
};

static inline int sel(const uint32_t v[3]) { return (int)((v[0] + v[1] + v[2]) % 3); }

template <class V>
static inline uint64_t hash_only(const Np& N, uint32_t k) {
    uint32_t v[3];
    uint64_t st[3];
    V::cells(N, k, v, st);
    int j = sel(v);
    return v[j] ^ (V::quot(N, j, st) << 40);
}
template <class V>
static inline uint64_t contains(const Np& N, const uint8_t* G, const uint32_t* qc, uint32_t k) {
    uint32_t v[3];
    uint64_t st[3];
    V::cells(N, k, v, st);
    int j = (G[v[0]] + G[v[1]] + G[v[2]]) % 3;
    if (G[v[j]] == 3) return 0;
    return (uint64_t)(qc[v[j]] == V::quot(N, j, st)) + v[j];
}

struct Cell {
    uint32_t j, r, q;
};

// f(i, prev) takes the i-th input and the previous output; inputs are read in order (prefetched) and made dependent
// on the previous output through prev >> 63 (a runtime shift), which is always 0 here but not provably so.
static volatile unsigned SHIFT = 63;
template <class F>
static double lat(uint32_t calls, F f) {
    const unsigned sh = SHIFT;
    uint64_t o = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (uint32_t i = 0; i < calls; ++i) o = f(i, (uint32_t)(o >> sh));
    auto t1 = std::chrono::steady_clock::now();
    static volatile uint64_t sink;
    sink = o;
    return std::chrono::duration<double, std::nano>(t1 - t0).count() / calls;
}
template <class F>
static double thr(const std::vector<uint32_t>& in, F f) {
    uint64_t acc = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (uint32_t k : in) acc += f(k);
    auto t1 = std::chrono::steady_clock::now();
    static volatile uint64_t sink;
    sink = acc;
    return std::chrono::duration<double, std::nano>(t1 - t0).count() / in.size();
}
static double med(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

template <unsigned W, class V>
static void run(const char* name, int kind, const std::vector<uint32_t>& ys, int reps) {
    Fam f0;
    f0.init(kind, W, ys.size(), is_trad(kind) ? Cst<W>::P : 0);
    if (is_trad(kind) && nextprime(1ULL << W) != Cst<W>::P) { fprintf(stderr, "P mismatch\n"); exit(1); }
    Tables T;
    Built b = build_check(ys, f0, 0, 1, &T);
    if (!b.ok) { printf("%-6s build failed\n", name); return; }
    const Fam& f = T.f;
    volatile uint64_t vv;
    Np N;
    for (int j = 0; j < 3; ++j) {
        N.p[j] = vv = f.seg[j];
        N.d[j] = vv = f.d[j];
        N.a[j] = vv = f.a[j];
        N.b[j] = vv = f.b[j];
        N.ainv[j] = vv = f.ainv[j];
        N.K[j] = (uint32_t)(vv = f.K[j]);
        N.Kinv[j] = (uint32_t)(vv = f.Kinv[j]);
        N.c[j] = (uint32_t)(vv = f.c[j]);
        N.cinv[j] = (uint32_t)(vv = f.cinv[j]);
    }
    N.c0inv = (uint32_t)(vv = f.cinv[0]);
    N.s = (uint32_t)(vv = f.seg[0]);
    N.kr = (uint32_t)(vv = f.kr);
    // fast path against Fam
    std::mt19937 rg(3);
    for (int i = 0; i < 1000000; ++i) {
        uint32_t k = rg() & Cst<W>::mask, v[3], fv[3];
        uint64_t st[3], fq[3];
        V::cells(N, k, v, st);
        f.hash(k, fv, fq);
        for (int j = 0; j < 3; ++j)
            if (v[j] != fv[j] || V::quot(N, j, st) != fq[j] ||
                V::recon(N, j, fv[j] - f.d[j], fq[j]) != k) {
                fprintf(stderr, "%s fast path mismatch at k=%u j=%d\n", name, k, j);
                exit(1);
            }
    }
    const uint32_t C = 16000000;
    std::vector<uint32_t> in(C), keys(C);
    for (auto& k : in) k = rg() & Cst<W>::mask;
    for (auto& k : keys) k = ys[rg() % ys.size()];  // members: contains walks the full path
    std::vector<Cell> cells;
    for (uint64_t u = 0; u < f.m; ++u)
        if (T.G[u] != 3) {
            int j = u >= f.d[2] ? 2 : (u >= f.d[1] ? 1 : 0);
            cells.push_back({(uint32_t)j, (uint32_t)(u - f.d[j]), T.qcell[u]});
        }
    std::vector<Cell> cs(C);
    for (auto& c : cs) c = cells[rg() % cells.size()];
    const uint8_t* G = T.G.data();
    const uint32_t* qc = T.qcell.data();
    std::vector<uint32_t> ci_idx(C);
    for (uint32_t i = 0; i < C; ++i) ci_idx[i] = i;
    std::vector<double> L[3], Th[3];
    for (int r = 0; r < reps; ++r) {
        L[0].push_back(lat(C, [&](uint32_t i, uint32_t z) { return hash_only<V>(N, in[i] ^ z); }));
        Th[0].push_back(thr(in, [&](uint32_t k) { return hash_only<V>(N, k); }));
        L[1].push_back(lat(C, [&](uint32_t i, uint32_t z) { return contains<V>(N, G, qc, keys[i] ^ z); }));
        Th[1].push_back(thr(keys, [&](uint32_t k) { return contains<V>(N, G, qc, k); }));
        L[2].push_back(lat(C, [&](uint32_t i, uint32_t z) {
            const Cell& c = cs[i];
            return (uint64_t)V::recon(N, (int)c.j, c.r ^ z, c.q);
        }));
        Th[2].push_back(thr(ci_idx, [&](uint32_t i) {
            const Cell& c = cs[i];
            return (uint64_t)V::recon(N, (int)c.j, c.r, c.q);
        }));
    }
    printf("%-6s %8.3f %8.3f   %8.3f %8.3f   %8.3f %8.3f\n", name, med(L[0]), med(Th[0]), med(L[1]), med(Th[1]),
           med(L[2]), med(Th[2]));
    fflush(stdout);
}

template <unsigned W>
static void all(const std::vector<uint32_t>& ys, int reps, const std::string& only) {
    auto want = [&](const char* n) { return only.empty() || ("," + only + ",").find(std::string(",") + n + ",") != std::string::npos; };
    if (want("H")) run<W, VH<W>>("H", K_H, ys, reps);
    if (want("Hn64")) run<W, VHn64<W>>("Hn64", K_HN, ys, reps);
    if (want("Hn")) run<W, VHn<W>>("Hn", K_HN, ys, reps);
    if (want("M3")) run<W, VM3<W>>("M3", K_M3, ys, reps);
    if (want("S3")) run<W, VS3<W>>("S3", K_S3, ys, reps);
    if (want("L3")) run<W, VL3<W>>("L3", K_L3, ys, reps);
    if (want("L3n")) run<W, VL3n<W>>("L3n", K_L3N, ys, reps);
    if (want("L3s")) run<W, VL3n<W>>("L3s", K_L3S, ys, reps);
    if (want("L3r")) run<W, VL3r<W>>("L3r", K_L3R, ys, reps);
    if (W <= 31 && want("T")) run<W, VT<W, false>>("T", K_T, ys, reps);
    if (W <= 31 && want("T3")) run<W, VT<W, true>>("T3", K_T3, ys, reps);
}

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: hv_bench W n reps [kinds]\n"); return 1; }
    unsigned W = atoi(argv[1]);
    uint64_t n = strtoull(argv[2], 0, 10);
    int reps = atoi(argv[3]);
    std::string only = argc > 4 ? argv[4] : "";
    std::mt19937_64 g(11);
    std::vector<uint32_t> ys;
    ys.reserve(n + n / 8);
    for (uint64_t i = 0; i < n + n / 8; ++i) ys.push_back((uint32_t)(g() % 296008192));  // labels as in C3
    std::sort(ys.begin(), ys.end());
    ys.erase(std::unique(ys.begin(), ys.end()), ys.end());
    ys.resize(std::min<size_t>(ys.size(), n));
    printf("W=%u n=%zu reps=%d calls=16000000 (median ns per call)\n", W, ys.size(), reps);
    printf("%-6s %8s %8s   %8s %8s   %8s %8s\n", "kind", "hash_lat", "hash_thr", "cont_lat", "cont_thr", "rec_lat",
           "rec_thr");
    if (W == 29) all<29>(ys, reps, only);
    else if (W == 32) all<32>(ys, reps, only);
    else { fprintf(stderr, "W must be 29 or 32\n"); return 1; }
}
