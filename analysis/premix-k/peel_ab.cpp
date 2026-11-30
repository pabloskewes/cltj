// Standalone 3-hypergraph peeling, to compare the BDZ linear family against fully random hashing.
// Keys: n distinct values x drawn uniformly from [0, 2^w) (what a good bijective mixer should produce).
// Segments: three consecutive primes p_j >= ceil(c n / 3), as mphf_bdz.hpp does with c = 1.25.
// hash = lin:  h_j(x) = (a_j x + b_j) mod p_j, with (a_j, b_j) drawn from seed s (several seeds per key set)
// hash = lin3: h_j(x) = (a_j mu_j(x) + b_j) mod p_j, mu_j = w-bit Mueller mixer with its own constant
// hash = rnd:  h_j(x) = splitmix64(x ^ salt_j) mod p_j (independent, "fully random" stand-in)
//
// Usage: peel_ab <n> <w> <c> <hash> <key reps> <ab seeds> [eps]
// eps > 0: segments of sizes ~(1 - eps, 1, 1 + eps) * c n / 3 instead of three consecutive primes
// Prints, per key set and seed, the number of edges peeled.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>
#include "mixer_w.hpp"

static bool isp(uint64_t v) {
    if (v < 2) return false;
    if (v % 2 == 0) return v == 2;
    for (uint64_t i = 3; i * i <= v; i += 2)
        if (v % i == 0) return false;
    return true;
}
static uint64_t nextp(uint64_t x) {
    while (!isp(x)) ++x;
    return x;
}
static uint64_t sm64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

static unsigned W = 32;
static int MODE = 0;  // 0 lin, 1 rnd, 2 lin3
uint64_t peel(const std::vector<uint64_t>& xs, const uint64_t p[3], const uint64_t a[3], const uint64_t b[3], bool rnd) {
    static const uint64_t cs[3] = {0x45d9f3bULL, 0x2c1b3c6dULL, 0x297a2d39ULL};
    MixerW mus[3];
    for (int j = 0; j < 3; ++j) { mus[j] = MixerW(W); mus[j].c = (cs[j] & mus[j].mask) | 1; }
    uint64_t m = p[0] + p[1] + p[2];
    size_t n = xs.size();
    std::vector<uint32_t> e(3 * n);
    std::vector<uint32_t> deg(m, 0), xr(m, 0);
    uint64_t d[3] = {0, p[0], p[0] + p[1]};
    for (size_t i = 0; i < n; ++i)
        for (int j = 0; j < 3; ++j) {
            uint64_t xj = MODE == 2 ? mus[j].mix(xs[i]) : xs[i];
            uint64_t h = rnd ? sm64(xs[i] ^ (0x1234567ULL * (j + 1) + a[j])) % p[j] : (a[j] * xj + b[j]) % p[j];
            uint32_t v = (uint32_t)(d[j] + h);
            e[3 * i + j] = v;
            ++deg[v];
            xr[v] ^= (uint32_t)i;
        }
    std::vector<uint32_t> st;
    for (uint64_t v = 0; v < m; ++v)
        if (deg[v] == 1) st.push_back((uint32_t)v);
    uint64_t peeled = 0;
    while (!st.empty()) {
        uint32_t v = st.back();
        st.pop_back();
        if (deg[v] != 1) continue;
        uint32_t i = xr[v];
        ++peeled;
        for (int j = 0; j < 3; ++j) {
            uint32_t u = e[3 * i + j];
            --deg[u];
            xr[u] ^= i;
            if (deg[u] == 1) st.push_back(u);
        }
    }
    return peeled;
}

int main(int argc, char** argv) {
    if (argc < 7) { fprintf(stderr, "usage: peel_ab n w c lin|lin3|rnd key_reps ab_seeds\n"); return 1; }
    uint64_t n = strtoull(argv[1], 0, 10);
    unsigned w = atoi(argv[2]);
    double c = atof(argv[3]);
    bool rnd = std::string(argv[4]) == "rnd";
    MODE = rnd ? 1 : (std::string(argv[4]) == "lin3" ? 2 : 0);
    W = w;
    int kr = atoi(argv[5]), ab = atoi(argv[6]);
    uint64_t tm = (uint64_t)std::ceil(c * n);
    uint64_t p[3];
    double eps = argc > 7 ? atof(argv[7]) : 0;
    if (eps > 0) {
        p[0] = nextp((uint64_t)((1 - eps) * tm / 3));
        p[1] = nextp((uint64_t)((double)tm / 3));
        p[2] = nextp((uint64_t)((1 + eps) * tm / 3));
    } else {
        p[0] = nextp((tm + 2) / 3);
        p[1] = nextp(p[0] + 1);
        p[2] = nextp(p[1] + 1);
    }
    uint64_t U = 1ULL << w;
    for (int r = 0; r < kr; ++r) {
        std::mt19937_64 rng(777 + r);
        std::vector<uint64_t> xs;
        xs.reserve(n);
        if (n * 2 > U) {
            std::vector<uint32_t> all(U);
            for (uint64_t i = 0; i < U; ++i) all[i] = (uint32_t)i;
            std::shuffle(all.begin(), all.end(), rng);
            xs.assign(all.begin(), all.begin() + n);
        } else {
            std::unordered_set<uint64_t> s;
            s.reserve(2 * n);
            std::uniform_int_distribution<uint64_t> d(0, U - 1);
            while (xs.size() < n) {
                uint64_t v = d(rng);
                if (s.insert(v).second) xs.push_back(v);
            }
        }
        printf("n=%llu w=%u Q=%.2f c=%.3f %s eps=%g d1=%lld d2=%lld keyrep=%d peeled:", (unsigned long long)n, w, (double)U / p[0], c,
               argv[4], eps, (long long)(p[1] - p[0]), (long long)(p[2] - p[0]), r);
        for (int s = 0; s < ab; ++s) {
            std::mt19937_64 g(99 + s);
            uint64_t a[3], b[3];
            for (int j = 0; j < 3; ++j) {
                a[j] = std::uniform_int_distribution<uint64_t>(1, p[j] - 1)(g);
                b[j] = std::uniform_int_distribution<uint64_t>(0, p[j] - 1)(g);
            }
            printf(" %llu", (unsigned long long)peel(xs, p, a, b, rnd));
        }
        printf("\n");
        fflush(stdout);
    }
}
