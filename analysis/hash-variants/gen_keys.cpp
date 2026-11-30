// Synthetic key sets in the keys_*.bin format of extract_nodes ([u32 n][n x u32] per node, sorted, distinct).
// kind: unif (uniform in [0, 2^wk)) | consec | arith:<step> | near:<g> (gaps uniform in [1, g]); runs start at a
// random offset so that the whole set stays below 2^wk.
//
// Usage: gen_keys <out.bin> <kind> <n> <wk> <reps> <seed>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <unordered_set>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 7) { fprintf(stderr, "usage: gen_keys out.bin kind n wk reps seed\n"); return 1; }
    std::string kind = argv[2];
    uint64_t n = strtoull(argv[3], 0, 10), U = 1ULL << atoi(argv[4]);
    int reps = atoi(argv[5]);
    std::mt19937_64 g(strtoull(argv[6], 0, 10));
    FILE* f = fopen(argv[1], "wb");
    for (int r = 0; r < reps; ++r) {
        std::vector<uint32_t> ys;
        ys.reserve(n);
        if (kind == "unif") {
            std::unordered_set<uint32_t> s;
            s.reserve(2 * n);
            std::uniform_int_distribution<uint64_t> d(0, U - 1);
            while (ys.size() < n) {
                uint32_t v = (uint32_t)d(g);
                if (s.insert(v).second) ys.push_back(v);
            }
            std::sort(ys.begin(), ys.end());
        } else {
            uint64_t step = 1, gap = 1;
            if (kind.rfind("arith:", 0) == 0) step = strtoull(kind.c_str() + 6, 0, 10);
            if (kind.rfind("near:", 0) == 0) gap = strtoull(kind.c_str() + 5, 0, 10);
            uint64_t span = gap > 1 ? n * gap : n * step;
            if (span >= U) { fprintf(stderr, "keys do not fit\n"); return 1; }
            uint64_t x = std::uniform_int_distribution<uint64_t>(0, U - span - 1)(g);
            std::uniform_int_distribution<uint64_t> gd(1, gap);
            for (uint64_t i = 0; i < n; ++i) {
                ys.push_back((uint32_t)x);
                x += gap > 1 ? gd(g) : step;
            }
        }
        uint32_t nn = (uint32_t)n;
        fwrite(&nn, 4, 1, f);
        fwrite(ys.data(), 4, n, f);
    }
    fclose(f);
}
