#pragma once

#include <cstdint>

// w-bit version of the Mueller 32-bit integer hash used by premix32:
// xorshift(s), mul(c), xorshift(s), mul(c), xorshift(s), with s = ceil(w/2), c = 0x45d9f3b mod 2^w.
// Each step is a bijection on [0, 2^w); xorshift is its own inverse because 2s >= w.
// For w = 32 it is premix32 exactly.
struct MixerW {
    unsigned w = 32;
    unsigned s = 16;
    uint64_t mask = 0xffffffffULL;
    uint64_t c = 0x45d9f3bULL;
    uint64_t c_inv = 0x119de1f3ULL;

    MixerW() = default;
    explicit MixerW(unsigned w_) : w(w_), s((w_ + 1) / 2) {
        mask = (w == 64) ? ~0ULL : ((1ULL << w) - 1);
        c = (0x45d9f3bULL & mask) | 1ULL;
        uint64_t x = c;  // Newton: x <- x(2 - c x), doubles correct bits each step
        for (int i = 0; i < 6; ++i)
            x *= 2 - c * x;
        c_inv = x & mask;
    }

    uint64_t mix(uint64_t x) const {
        x = ((x >> s) ^ x) & mask;
        x = (x * c) & mask;
        x = ((x >> s) ^ x) & mask;
        x = (x * c) & mask;
        x = (x >> s) ^ x;
        return x;
    }

    uint64_t unmix(uint64_t x) const {
        x = (x >> s) ^ x;
        x = (x * c_inv) & mask;
        x = (x >> s) ^ x;
        x = (x * c_inv) & mask;
        x = (x >> s) ^ x;
        return x;
    }
};

inline unsigned bits_for(uint64_t v) {  // number of bits to write values in [0, v]
    unsigned b = 0;
    while (v) {
        ++b;
        v >>= 1;
    }
    return b == 0 ? 1 : b;
}
