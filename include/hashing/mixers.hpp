#pragma once

#include <cstdint>

namespace cltj {
namespace hashing {

/**
 * @brief SplitMix64 hash mixer for seed diversification.
 *
 * Ensures that numerically close seeds produce completely different outputs
 * when initializing PRNGs.
 *
 * Written in 2015 by Sebastiano Vigna (vigna@acm.org), public domain.
 * Reference: https://github.com/svaarala/duktape/blob/master/misc/splitmix64.c
 */
inline constexpr uint64_t splitmix64(uint64_t x) noexcept {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

/**
 * @brief Bijective 32-bit integer mixer used before the MPHF's linear hashes.
 *
 * Reversible 32-bit integer hash by Thomas Mueller.
 * Reference: https://stackoverflow.com/a/12996028
 */
inline constexpr uint32_t premix32(uint32_t x) noexcept {
    x = ((x >> 16) ^ x) * 0x45d9f3bU;
    x = ((x >> 16) ^ x) * 0x45d9f3bU;
    x = (x >> 16) ^ x;
    return x;
}

/**
 * @brief Inverse of premix32.
 *
 * Uses the modular inverse of 0x45d9f3b modulo 2^32.
 */
inline constexpr uint32_t unpremix32(uint32_t x) noexcept {
    x = (x >> 16) ^ x;
    x *= 0x119de1f3U;
    x = (x >> 16) ^ x;
    x *= 0x119de1f3U;
    x = (x >> 16) ^ x;
    return x;
}

/**
 * @brief Bijective mixer on w-bit integers (1 <= w <= 32); premix_w(x, 32) == premix32(x).
 *
 * Same steps as premix32, modulo 2^w and with shift s = ceil(w/2): multiplying by an odd
 * constant is a bijection modulo 2^w, and x ^ (x >> s) is its own inverse when 2s >= w.
 * Keys below 2^w stay below 2^w, so the quotient of a mixed key by p needs only about
 * w - log2(p) bits instead of 32 - log2(p).
 */
inline constexpr uint32_t premix_w(uint32_t x, uint32_t w) noexcept {
    const uint64_t m = (w >= 32) ? 0xFFFFFFFFULL : ((uint64_t(1) << w) - 1);
    const uint32_t s = (w + 1) / 2;
    uint64_t y = x;
    y ^= y >> s;
    y = (y * 0x45d9f3bULL) & m;
    y ^= y >> s;
    y = (y * 0x45d9f3bULL) & m;
    y ^= y >> s;
    return static_cast<uint32_t>(y);
}

//! Inverse of premix_w (0x119de1f3 is the inverse of 0x45d9f3b modulo 2^32, so also modulo 2^w).
inline constexpr uint32_t unpremix_w(uint32_t x, uint32_t w) noexcept {
    const uint64_t m = (w >= 32) ? 0xFFFFFFFFULL : ((uint64_t(1) << w) - 1);
    const uint32_t s = (w + 1) / 2;
    uint64_t y = x;
    y ^= y >> s;
    y = (y * 0x119de1f3ULL) & m;
    y ^= y >> s;
    y = (y * 0x119de1f3ULL) & m;
    y ^= y >> s;
    return static_cast<uint32_t>(y);
}

}  // namespace hashing
}  // namespace cltj
