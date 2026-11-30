// mu_w is a bijection on [0, 2^w) with inverse unmix, and mu_32 is premix32.
#include <hashing/mixers.hpp>
#include "mixer_w.hpp"
#include <cstdio>
#include <random>
#include <vector>

int main() {
    int bad = 0;
    for (unsigned w = 2; w <= 32; ++w) {
        MixerW mu(w);
        uint64_t U = 1ULL << w, inv_bad = 0, range_bad = 0, dup = 0;
        std::mt19937_64 rng(w);
        if (w <= 24) {
            std::vector<uint8_t> seen(U, 0);
            for (uint64_t x = 0; x < U; ++x) {
                uint64_t y = mu.mix(x);
                if (y >= U) { ++range_bad; continue; }
                dup += seen[y]++;
                inv_bad += mu.unmix(y) != x;
            }
        } else {
            for (int i = 0; i < 10000000; ++i) {
                uint64_t x = rng() & mu.mask, y = mu.mix(x);
                range_bad += y >= U;
                inv_bad += mu.unmix(y) != x;
            }
        }
        uint64_t p32_bad = 0;
        if (w == 32)
            for (int i = 0; i < 10000000; ++i) {
                uint32_t x = (uint32_t)rng();
                p32_bad += mu.mix(x) != cltj::hashing::premix32(x);
            }
        printf("w=%2u s=%2u c=0x%llx c_inv=0x%llx %s dup=%llu inverse_bad=%llu out_of_range=%llu%s\n", w, mu.s,
               (unsigned long long)mu.c, (unsigned long long)mu.c_inv, w <= 24 ? "exhaustive" : "10M samples",
               (unsigned long long)dup, (unsigned long long)inv_bad, (unsigned long long)range_bad,
               w == 32 ? (p32_bad ? " DIFFERS from premix32" : " equals premix32 on 10M samples") : "");
        bad += dup + inv_bad + range_bad + p32_bad != 0;
    }
    printf("%s\n", bad ? "FAIL" : "OK");
    return bad;
}
