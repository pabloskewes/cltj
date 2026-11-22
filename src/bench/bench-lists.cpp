/**
 * Ablation: the cost of intersecting two lists of children, isolated from the join.
 *
 * For lists of lengths m <= n (n >= t, so the long list is always "long"), it measures the
 * time per element of the short list of
 *   search: each value of the short list is searched in the long one (cursor kept, since
 *           values come sorted), and
 *   leap:   the leapfrog intersection of the two lists (both lists leap),
 * for four representations of the lists, as in the indices of the paper:
 *   plain-bin  bit-compressed array, binary search on the rest of the list (original CLTJ)
 *   plain-gal  bit-compressed array, galloping from the cursor (improved CLTJ)
 *   ef         lists with >= t elements in Elias-Fano (sdsl::sd_vector, relative to the first
 *              value; up to 8 sequential decodes, then select0, as in CLTJ-EF); shorter lists
 *              as in plain-gal
 *   hash       lists with >= t elements in the BDZ MPHF with quotients of H-CLTJ; shorter lists
 *              as in plain-gal. Hashed lists cannot leap: the short list is scanned (in slot
 *              order if it is hashed too) and each value is probed in the long one, in both modes.
 *
 * Lists come from
 *   random:   uniform random sets of exactly 2^k values in [0, 2^26), 8 lists per k;
 *   triples:  the subjects of each predicate and the objects of each predicate of a triples file
 *             "s p o" (the children of the second level of the tries pso and pos), bucketed by
 *             floor(log2(length)).
 *
 * Usage: bench-lists random|<triples-file> [out.csv] [pairs=20] [kmax=22] [t=1024]
 * Output: one CSV line per (source, k_m, k_n, format, mode) with the mean m and n of the pairs,
 * the mean intersection size, and the mean time per short-list element in ns, warm (the pair
 * repeated until 2 ms have passed) and cold (median of 5 single runs, each after reading a
 * 64 MB buffer to evict the caches).
 */
#include <hashing/storage/glgh.hpp>
#include <hashing/mod_policies.hpp>
#include <cds/succ_support_v.hpp>
#include <hashing/mphf_bdz.hpp>
#include <hashing/key_policies.hpp>
#include <sdsl/int_vector.hpp>
#include <sdsl/sd_vector.hpp>
#include <sdsl/bits.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

using namespace cltj;
using mphf_t = hashing::MPHF<hashing::GlGhStorage, hashing::policies::QuotientKey, hashing::policies::FastMod>;

static uint64_t T_LONG = 1024;

// ---------------------------------------------------------------- plain arrays
struct Plain {
    sdsl::int_vector<> v;
    explicit Plain(const std::vector<uint32_t>& a) : v(a.size(), 0, 32) {
        for (size_t i = 0; i < a.size(); ++i) v[i] = a[i];
        sdsl::util::bit_compress(v);
    }
    size_t size() const { return v.size(); }
    uint32_t at(size_t i) const { return v[i]; }
    // first position >= i with value >= val (size() if none): binary search on [i, size)
    size_t seek_bin(uint32_t val, size_t i) const {
        size_t lo = i, hi = v.size();
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            if (v[mid] < val) lo = mid + 1; else hi = mid;
        }
        return lo;
    }
    // same, galloping from i
    size_t seek_gal(uint32_t val, size_t i) const {
        const size_t f = v.size();
        if (i >= f || v[i] >= val) return i;
        size_t lo = i, step = 1, hi;
        while (true) {
            hi = lo + step;
            if (hi >= f) { hi = f; break; }
            if (v[hi] >= val) break;
            lo = hi;
            step <<= 1;
        }
        ++lo;
        while (lo < hi) {
            size_t mid = (lo + hi) / 2;
            if (v[mid] < val) lo = mid + 1; else hi = mid;
        }
        return lo;
    }
};

// ---------------------------------------------------------------- Elias-Fano
struct EF {
    sdsl::sd_vector<> sd;
    uint64_t first = 0, last = 0, n = 0;
    explicit EF(const std::vector<uint32_t>& a) : first(a.front()), last(a.back()), n(a.size()) {
        sdsl::sd_vector_builder b(last - first + 1, n);
        for (uint32_t x : a) b.set(x - first);
        sd = sdsl::sd_vector<>(b);
    }
    // cursor: index a (0-based) and its position hp in H
    struct Cur { uint64_t a, hp; };
    Cur begin() const { return {0, sdsl::bits::next(sd.high.data(), 0)}; }
    uint64_t value(const Cur& c) const { return (((c.hp - c.a) << sd.wl) | sd.low[c.a]) + first; }
    void next(Cur& c) const { ++c.a; if (c.a < n) c.hp = sdsl::bits::next(sd.high.data(), c.hp + 1); }
    // move c to the first element >= val (c.a == n if none)
    void seek(Cur& c, uint64_t val) const {
        if (c.a >= n) return;
        if (val > last) { c.a = n; return; }
        if (value(c) >= val) return;
        for (int g = 0; g < 8; ++g) {
            next(c);
            if (c.a >= n) return;
            if (value(c) >= val) return;
        }
        const uint64_t target = val - first;
        const uint64_t high_val = target >> sd.wl;
        const uint64_t val_low = target & sdsl::bits::lo_set[sd.wl];
        uint64_t hp = high_val ? sd.high_0_select(high_val) + 1 : 0;
        uint64_t r = hp - high_val;  // 0-based index of the next one
        const uint64_t* data = sd.high.data();
        while (true) {
            if ((data[hp >> 6] >> (hp & 63)) & 1ULL) {
                if (sd.low[r] >= val_low) break;
                ++hp; ++r;
            } else { hp = sdsl::bits::next(data, hp + 1); break; }
        }
        c.a = r; c.hp = hp;
    }
};

// ---------------------------------------------------------------- one list in all formats
struct List {
    std::vector<uint32_t> raw;
    std::unique_ptr<Plain> plain;
    std::unique_ptr<EF> ef;        // only if long
    std::unique_ptr<mphf_t> hash;  // only if long
    bool is_long() const { return raw.size() >= T_LONG; }
    explicit List(std::vector<uint32_t> a) : raw(std::move(a)) {
        plain = std::make_unique<Plain>(raw);
        if (is_long()) {
            ef = std::make_unique<EF>(raw);
            hash = std::make_unique<mphf_t>();
            if (!hash->build(raw)) { std::cerr << "MPHF build failed\n"; std::exit(1); }
        }
    }
};

// ---------------------------------------------------------------- the operations
// Each returns the number of common values; S is the short list, L the long one.
static uint64_t op_plain(const List& S, const List& L, bool gal, bool leap) {
    const Plain& s = *S.plain; const Plain& l = *L.plain;
    auto sk = [&](const Plain& p, uint32_t v, size_t i) { return gal ? p.seek_gal(v, i) : p.seek_bin(v, i); };
    uint64_t cnt = 0;
    size_t i = 0, j = 0;
    const size_t m = s.size(), n = l.size();
    if (!leap) {
        for (; i < m; ++i) {
            j = sk(l, s.at(i), j);
            if (j >= n) break;
            cnt += (l.at(j) == s.at(i));
        }
        return cnt;
    }
    while (i < m && j < n) {
        uint32_t a = s.at(i), b = l.at(j);
        if (a == b) { ++cnt; ++i; ++j; }
        else if (a < b) i = sk(s, b, i);
        else j = sk(l, a, j);
    }
    return cnt;
}

static uint64_t op_ef(const List& S, const List& L, bool leap) {
    const EF& l = *L.ef;
    EF::Cur cl = l.begin();
    uint64_t cnt = 0;
    if (!S.is_long()) {  // short list as plain-gal
        const Plain& s = *S.plain;
        size_t i = 0;
        const size_t m = s.size();
        while (i < m && cl.a < l.n) {
            uint64_t a = s.at(i);
            l.seek(cl, a);
            if (cl.a >= l.n) break;
            uint64_t b = l.value(cl);
            if (a == b) { ++cnt; ++i; l.next(cl); }
            else if (leap) i = s.seek_gal((uint32_t)b, i);
            else ++i;
        }
        return cnt;
    }
    const EF& s = *S.ef;
    EF::Cur cs = s.begin();
    while (cs.a < s.n && cl.a < l.n) {
        uint64_t a = s.value(cs);
        l.seek(cl, a);
        if (cl.a >= l.n) break;
        uint64_t b = l.value(cl);
        if (a == b) { ++cnt; s.next(cs); l.next(cl); }
        else if (leap) s.seek(cs, b);
        else s.next(cs);
    }
    return cnt;
}

static uint64_t op_hash(const List& S, const List& L) {
    const mphf_t& h = *L.hash;
    uint64_t cnt = 0;
    if (!S.is_long()) {
        const Plain& s = *S.plain;
        for (size_t i = 0; i < s.size(); ++i) cnt += h.contains(s.at(i));
        return cnt;
    }
    auto cur = S.hash->keys();
    while (cur.next()) cnt += h.contains(cur.key());
    return cnt;
}

// ---------------------------------------------------------------- timing
static std::vector<uint8_t> g_flush(64u << 20, 1);
static volatile uint64_t g_sink = 0;
static void flush_caches() {
    uint64_t s = 0;
    for (size_t i = 0; i < g_flush.size(); i += 64) s += g_flush[i]++;
    g_sink += s;
}
using clk = std::chrono::steady_clock;

template <class F>
static void time_op(F f, double& warm_ns, double& cold_ns, uint64_t& result) {
    // cold: median of 5 single runs, each after evicting the caches
    double cold[5];
    for (int k = 0; k < 5; ++k) {
        flush_caches();
        auto t0 = clk::now();
        result = f();
        cold[k] = std::chrono::duration<double, std::nano>(clk::now() - t0).count();
    }
    std::sort(cold, cold + 5);
    cold_ns = cold[2];
    uint64_t reps = 0;
    auto t1 = clk::now();
    double el = 0;
    do {
        g_sink += f();
        ++reps;
        el = std::chrono::duration<double, std::nano>(clk::now() - t1).count();
    } while (el < 2e6);
    warm_ns = el / reps;
}

// ---------------------------------------------------------------- list sources
static std::map<int, std::vector<std::unique_ptr<List>>> random_pool(int kmax, uint64_t seed) {
    std::map<int, std::vector<std::unique_ptr<List>>> pool;
    std::mt19937_64 rng(seed);
    const uint32_t U = 1u << 26;
    for (int k = 4; k <= kmax; ++k)
        for (int r = 0; r < 8; ++r) {
            const size_t len = size_t(1) << k;
            std::vector<uint32_t> a;
            a.reserve(len + len / 8);
            while (a.size() < len) {
                while (a.size() < len + len / 16 + 8) a.push_back(uint32_t(rng() % U));
                std::sort(a.begin(), a.end());
                a.erase(std::unique(a.begin(), a.end()), a.end());
            }
            std::shuffle(a.begin(), a.end(), rng);
            a.resize(len);
            std::sort(a.begin(), a.end());
            pool[k].push_back(std::make_unique<List>(std::move(a)));
        }
    return pool;
}

static std::map<int, std::vector<std::unique_ptr<List>>> triples_pool(const std::string& file, int kmax) {
    std::vector<std::pair<uint32_t, uint32_t>> ps, po;  // (p, s) and (p, o)
    {
        std::ifstream in(file);
        if (!in) { std::cerr << "cannot read " << file << "\n"; std::exit(1); }
        uint64_t s, p, o;
        while (in >> s >> p >> o) { ps.emplace_back(p, s); po.emplace_back(p, o); }
    }
    std::map<int, std::vector<std::unique_ptr<List>>> pool;
    for (auto* v : {&ps, &po}) {
        std::sort(v->begin(), v->end());
        v->erase(std::unique(v->begin(), v->end()), v->end());
        for (size_t i = 0; i < v->size();) {
            size_t j = i;
            while (j < v->size() && (*v)[j].first == (*v)[i].first) ++j;
            const size_t len = j - i;
            int k = 63 - __builtin_clzll(len);
            if (k >= 4 && k <= kmax) {
                std::vector<uint32_t> a;
                a.reserve(len);
                for (size_t x = i; x < j; ++x) a.push_back((*v)[x].second);
                pool[k].push_back(std::make_unique<List>(std::move(a)));
            }
            i = j;
        }
        std::vector<std::pair<uint32_t, uint32_t>>().swap(*v);
    }
    return pool;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::cerr << "usage: " << argv[0] << " random|<triples> [out.csv] [pairs=20] [kmax=22] [t=1024]\n"; return 1; }
    const std::string src = argv[1];
    const std::string out = argc > 2 ? argv[2] : "lists.csv";
    const int pairs = argc > 3 ? std::stoi(argv[3]) : 20;
    const int kmax = argc > 4 ? std::stoi(argv[4]) : 22;
    if (argc > 5) T_LONG = std::stoull(argv[5]);
    const int kn_min = 64 - __builtin_clzll(T_LONG - 1) + 0;  // smallest k with 2^k >= t
    std::cerr << "building lists...\n";
    auto pool = src == "random" ? random_pool(kmax, 12345) : triples_pool(src, kmax);
    for (auto& [k, v] : pool) std::cerr << "  2^" << k << ": " << v.size() << " lists\n";
    std::ofstream os(out);
    os << "source,km,kn,format,mode,m,n,pairs,common,warm_ns_per_elem,cold_ns_per_elem\n";
    const std::string source = src == "random" ? "random" : "triples";
    std::mt19937_64 rng(777);
    const char* FMT[] = {"plain-bin", "plain-gal", "ef", "hash"};
    for (int kn = kn_min; kn <= kmax; ++kn) {
        if (!pool.count(kn)) continue;
        for (int km = 4; km <= kn; ++km) {
            if (!pool.count(km)) continue;
            auto& A = pool[km]; auto& B = pool[kn];
            // distinct pairs (short, long)
            std::vector<std::pair<size_t, size_t>> cand;
            for (size_t i = 0; i < A.size(); ++i)
                for (size_t j = 0; j < B.size(); ++j)
                    if (A[i].get() != B[j].get() && A[i]->raw.size() <= B[j]->raw.size()) cand.emplace_back(i, j);
            if (cand.empty()) continue;
            std::shuffle(cand.begin(), cand.end(), rng);
            if ((int)cand.size() > pairs) cand.resize(pairs);
            for (int mode = 0; mode < 2; ++mode) {
                const bool leap = mode == 1;
                double sw[4] = {0}, sc[4] = {0}, sm = 0, sn = 0, scom = 0;
                for (auto [i, j] : cand) {
                    const List& S = *A[i]; const List& L = *B[j];
                    const double m = S.raw.size();
                    uint64_t res[4];
                    for (int f = 0; f < 4; ++f) {
                        double w, c;
                        switch (f) {
                            case 0: time_op([&] { return op_plain(S, L, false, leap); }, w, c, res[f]); break;
                            case 1: time_op([&] { return op_plain(S, L, true, leap); }, w, c, res[f]); break;
                            case 2: time_op([&] { return op_ef(S, L, leap); }, w, c, res[f]); break;
                            default: time_op([&] { return op_hash(S, L); }, w, c, res[f]); break;
                        }
                        sw[f] += w / m; sc[f] += c / m;
                    }
                    for (int f = 1; f < 4; ++f)
                        if (res[f] != res[0]) {
                            std::cerr << "MISMATCH km=" << km << " kn=" << kn << " fmt=" << FMT[f] << " " << res[f] << " vs " << res[0] << "\n";
                            return 2;
                        }
                    sm += m; sn += L.raw.size(); scom += res[0];
                }
                const double np = cand.size();
                for (int f = 0; f < 4; ++f)
                    os << source << "," << km << "," << kn << "," << FMT[f] << "," << (leap ? "leap" : "search") << ","
                       << sm / np << "," << sn / np << "," << cand.size() << "," << scom / np << ","
                       << sw[f] / np << "," << sc[f] / np << "\n";
            }
            os.flush();
        }
        std::cerr << "kn=" << kn << " done\n";
    }
    return 0;
}
