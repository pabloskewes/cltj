#pragma once
// Real MPHF<GlGhStorage, QuotientKey> under a w-bit mixer, through the premix32 bypass:
// each label y is fed as k = unpremix32(mu_w(y - f)), so the class hashes and quotients x = mu_w(y - f).
// Modes: p32 (premix32, the current H), w29, range (w = bits(max - min), f = min),
//        paper (max(29, ceil(log2 p) + 8)), paperrange (max(bits(max - min), ceil(log2 p) + 8), f = min).
//        w is capped at 32 because the class takes 32-bit keys.
#include <hashing/mphf_bdz.hpp>
#include <hashing/storage/glgh.hpp>
#include "mixer_w.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

using namespace cltj::hashing;
using Mphf = MPHF<GlGhStorage, policies::QuotientKey>;

struct TryTracer {
    static constexpr bool is_enabled = false;
    std::vector<uint32_t> peeled;
    void on_try_start(int) {}
    void on_try_result(int, uint32_t, uint32_t, uint32_t p, bool) { peeled.push_back(p); }
};

inline uint64_t local_next_prime(uint64_t x) {
    auto isp = [](uint64_t v) {
        if (v < 2) return false;
        if (v % 2 == 0) return v == 2;
        for (uint64_t i = 3; i * i <= v; i += 2)
            if (v % i == 0) return false;
        return true;
    };
    while (!isp(x)) ++x;
    return x;
}

inline uint64_t p_min_for(uint64_t n) {  // retry-0 p0 of mphf_bdz.hpp compute_target_segment
    uint64_t tm = (uint64_t)std::ceil(1.25 * (double)n);
    return local_next_prime(std::max<uint64_t>(3, (tm + 2) / 3));
}

inline unsigned ceil_log2(uint64_t v) {
    unsigned b = 0;
    while ((1ULL << b) < v) ++b;
    return b;
}

struct Result {
    bool ok;
    int retry;
    std::vector<uint32_t> peeled;
    uint32_t residual;
    unsigned w;
    double q_bits, total_bits;
    uint64_t fp, fn, recon_bad;
    double build_s;
    uint64_t fp_tested = 0;
};

inline Result run(const std::vector<uint32_t>& ys, const std::string& mode, std::mt19937_64& rng, uint64_t fp_samples = 2000000) {
    uint32_t mn = *std::min_element(ys.begin(), ys.end());
    uint32_t mx = *std::max_element(ys.begin(), ys.end());
    uint64_t p = p_min_for(ys.size());
    unsigned w;
    uint32_t f = 0;
    bool use32 = false;
    if (mode == "p32") { w = 32; use32 = true; }
    else if (mode == "w29") w = 29;
    else if (mode == "range") { f = mn; w = bits_for(mx - mn); }
    else if (mode == "paper") w = std::max(29u, ceil_log2(p) + 8);
    else if (mode == "paperrange") { f = mn; w = std::max(bits_for(mx - mn), ceil_log2(p) + 8); }
    else { fprintf(stderr, "bad mode\n"); exit(1); }
    if (w > 32) w = 32;  // the class takes 32-bit keys
    MixerW mu(w);
    auto enc = [&](uint32_t y) -> uint32_t {
        if (use32) return y;
        return unpremix32((uint32_t)mu.mix((uint64_t)(y - f)));
    };
    auto dec = [&](uint32_t k) -> uint32_t {
        if (use32) return k;
        return (uint32_t)mu.unmix(premix32(k)) + f;
    };
    auto in_window = [&](uint32_t y) {  // range modes must reject labels outside [f, f + 2^w)
        if (use32) return true;
        return y >= f && (uint64_t)(y - f) <= mu.mask;
    };
    if (!use32 && (uint64_t)(mx - f) > mu.mask) { fprintf(stderr, "keys do not fit w=%u\n", w); exit(1); }

    std::vector<uint32_t> keys(ys.size());
    for (size_t i = 0; i < ys.size(); ++i) keys[i] = enc(ys[i]);

    Mphf m;
    TryTracer tr;
    auto t0 = std::chrono::steady_clock::now();
    bool ok = m.build(keys, tr);
    double bs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    Result r{ok, m.retry_count(), tr.peeled, ok ? m.n_residual() : 0, w, 0, 0, 0, 0, 0, bs};
    if (!ok) return r;
    auto br = m.get_size_breakdown();
    r.q_bits = 8.0 * br.q_bytes / ys.size();
    r.total_bits = 8.0 * br.total_bytes() / ys.size();

    for (uint32_t y : ys)
        if (!m.contains(enc(y))) ++r.fn;
    std::unordered_set<uint32_t> set(ys.begin(), ys.end());
    std::uniform_int_distribution<uint64_t> near(mn, mx), any(0, 0xffffffffULL);
    for (uint64_t i = 0; i < fp_samples; ++i) {
        uint32_t y = (i & 1) ? (uint32_t)near(rng) : (uint32_t)any(rng);
        if (set.count(y)) continue;
        ++r.fp_tested;
        if (in_window(y) && m.contains(enc(y))) ++r.fp;
    }
    std::vector<uint32_t> back;
    back.reserve(ys.size());
    auto cur = m.keys();
    while (cur.next()) back.push_back(dec(cur.key()));
    std::vector<uint32_t> a(ys), b(back);
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    if (a.size() != b.size()) r.recon_bad = std::max(a.size(), b.size());
    else for (size_t i = 0; i < a.size(); ++i) r.recon_bad += a[i] != b[i];
    return r;
}

