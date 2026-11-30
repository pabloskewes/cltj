// Synthetic key sets through the real MPHF under each mixer mode (see mphf_w.hpp).
//
// Usage: peel_synth <family> <n> <param> <mode> [reps] [seed]
//   family: random (param = universe bits U; keys uniform in [0, 2^U))
//           consec (param = base), arith (param = step), near (param = max gap, gaps uniform in [1, param])
#include "mphf_w.hpp"
#include <unordered_set>

int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: peel_synth family n param mode [reps] [seed]\n"); return 1; }
    std::string fam = argv[1];
    uint64_t n = strtoull(argv[2], 0, 10), param = strtoull(argv[3], 0, 10);
    std::string mode = argv[4];
    int reps = argc > 5 ? atoi(argv[5]) : 1;
    uint64_t seed = argc > 6 ? strtoull(argv[6], 0, 10) : 1;
    for (int rep = 0; rep < reps; ++rep) {
        std::mt19937_64 rng(seed * 1000003 + rep);
        std::vector<uint32_t> ys;
        ys.reserve(n);
        if (fam == "random") {
            uint64_t U = 1ULL << param;
            std::unordered_set<uint32_t> s;
            s.reserve(n * 2);
            std::uniform_int_distribution<uint64_t> d(0, U - 1);
            if (n * 2 > U) {  // dense: sample by shuffling the universe
                std::vector<uint32_t> all(U);
                for (uint64_t i = 0; i < U; ++i) all[i] = (uint32_t)i;
                std::shuffle(all.begin(), all.end(), rng);
                ys.assign(all.begin(), all.begin() + n);
            } else {
                while (ys.size() < n) {
                    uint32_t v = (uint32_t)d(rng);
                    if (s.insert(v).second) ys.push_back(v);
                }
            }
        } else if (fam == "consec") {
            for (uint64_t i = 0; i < n; ++i) ys.push_back((uint32_t)(param + i));
        } else if (fam == "arith") {
            for (uint64_t i = 0; i < n; ++i) ys.push_back((uint32_t)(1000 + i * param));
        } else if (fam == "near") {
            std::uniform_int_distribution<uint64_t> g(1, param);
            uint64_t v = 5000;
            for (uint64_t i = 0; i < n; ++i) { ys.push_back((uint32_t)v); v += g(rng); }
        } else { fprintf(stderr, "bad family\n"); return 1; }
        uint32_t mn = *std::min_element(ys.begin(), ys.end()), mx = *std::max_element(ys.begin(), ys.end());
        Result r = run(ys, mode, rng);
        printf("%s n=%llu param=%llu rep=%d mode=%s w=%u rho=%.4f ok=%d retry=%d residual=%u peeled_per_try=",
               fam.c_str(), (unsigned long long)n, (unsigned long long)param, rep, mode.c_str(), r.w,
               (double)n / std::ldexp(1.0, r.w), r.ok, r.retry, r.residual);
        for (size_t i = 0; i < r.peeled.size(); ++i) printf("%s%u", i ? "," : "", r.peeled[i]);
        printf(" q_bits=%.3f total_bits=%.3f fn=%llu fp=%llu recon_bad=%llu range=[%u,%u] build_s=%.2f\n", r.q_bits,
               r.total_bits, (unsigned long long)r.fn, (unsigned long long)r.fp, (unsigned long long)r.recon_bad, mn, mx,
               r.build_s);
        fflush(stdout);
    }
}
