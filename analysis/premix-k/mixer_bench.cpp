// ns per call of premix32 / unpremix32 against the w-bit mixer (runtime w), with and without the node offset f.
// latency: dependent chain x = g(x ^ i); throughput: independent inputs, summed (vectorization disabled).
// Usage: mixer_bench [w=29] [reps=7]
#include <hashing/mixers.hpp>
#include "mixer_w.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using cltj::hashing::premix32;
using cltj::hashing::unpremix32;

static const size_t N = 1 << 24;

template <class F>
double lat(F g, int reps) {
    std::vector<double> t;
    uint64_t sink = 0;
    for (int r = 0; r < reps; ++r) {
        uint64_t x = 12345 + r;
        auto t0 = std::chrono::steady_clock::now();
#pragma clang loop vectorize(disable) unroll(disable)
        for (size_t i = 0; i < N; ++i) x = g(x ^ i);
        t.push_back(std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / N);
        sink += x;
    }
    if (sink == 42) printf(" ");
    std::sort(t.begin(), t.end());
    return t[t.size() / 2];
}

template <class F>
double thr(F g, const std::vector<uint32_t>& in, int reps) {
    std::vector<double> t;
    uint64_t sink = 0;
    for (int r = 0; r < reps; ++r) {
        uint64_t s = 0;
        auto t0 = std::chrono::steady_clock::now();
#pragma clang loop vectorize(disable)
        for (size_t i = 0; i < N; ++i) s += g(in[i]);
        t.push_back(std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / N);
        sink += s;
    }
    if (sink == 42) printf(" ");
    std::sort(t.begin(), t.end());
    return t[t.size() / 2];
}

int main(int argc, char** argv) {
    unsigned w = argc > 1 ? atoi(argv[1]) : 29;
    int reps = argc > 2 ? atoi(argv[2]) : 7;
    volatile unsigned wv = w;  // keep w a runtime value, as it would be per node
    MixerW mu(wv);
    MixerW mus[3] = {MixerW(wv), MixerW(wv), MixerW(wv)};
    mus[1].c = (0x2c1b3c6dULL & mus[1].mask) | 1;
    mus[2].c = (0x297a2d39ULL & mus[2].mask) | 1;
    volatile uint32_t fv = 1000;
    uint32_t f = fv;
    std::mt19937_64 rng(7);
    std::vector<uint32_t> in(N);
    for (auto& v : in) v = (uint32_t)(rng() & mu.mask) + f;
    uint64_t mask = mu.mask;

    auto p32 = [](uint64_t x) -> uint64_t { return premix32((uint32_t)x); };
    auto up32 = [](uint64_t x) -> uint64_t { return unpremix32((uint32_t)x); };
    auto mw = [&](uint64_t x) -> uint64_t { return mu.mix(x & mask); };
    auto umw = [&](uint64_t x) -> uint64_t { return mu.unmix(x & mask); };
    auto mwf = [&](uint64_t x) -> uint64_t {  // window check + offset, as a range-mode lookup would do
        uint64_t d = (uint32_t)((uint32_t)x - f);
        return d <= mask ? mu.mix(d) : 0;
    };
    auto umwf = [&](uint64_t x) -> uint64_t { return mu.unmix(x & mask) + f; };
    auto m3 = [&](uint64_t x) -> uint64_t {  // one mixer per segment: the three are independent (ILP)
        uint64_t d = x & mask;
        return mus[0].mix(d) ^ mus[1].mix(d) ^ mus[2].mix(d);
    };

    printf("w=%u reps=%d N=%zu (median ns per call)\n", w, reps, N);
    printf("%-28s %8s %8s\n", "function", "latency", "thrput");
    printf("%-28s %8.3f %8.3f\n", "premix32", lat(p32, reps), thr(p32, in, reps));
    printf("%-28s %8.3f %8.3f\n", "unpremix32", lat(up32, reps), thr(up32, in, reps));
    printf("%-28s %8.3f %8.3f\n", "mu_w", lat(mw, reps), thr(mw, in, reps));
    printf("%-28s %8.3f %8.3f\n", "mu_w^-1", lat(umw, reps), thr(umw, in, reps));
    printf("%-28s %8.3f %8.3f\n", "mu_w(y - f) + window check", lat(mwf, reps), thr(mwf, in, reps));
    printf("%-28s %8.3f %8.3f\n", "mu_w^-1(x) + f", lat(umwf, reps), thr(umwf, in, reps));
    printf("%-28s %8.3f %8.3f\n", "3 x mu_w (lin3)", lat(m3, reps), thr(m3, in, reps));
}
