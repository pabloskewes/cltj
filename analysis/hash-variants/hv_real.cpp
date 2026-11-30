// Every node of keys_*.bin files ([u32 n][n x u32] per node, from premix-k/extract_nodes or gen_keys) through every
// variant of variants.hpp and every width: peeling with retries and fallback, contains() on keys and non-keys,
// reconstruction, duplicated triples at the first try.
//
// Usage: hv_real <out.csv> <threads> <max in-flight keys> <kinds, e.g. H,Hn,L3> <widths, e.g. 32,29,paper> <fp max>
//                <keys_*.bin>...
// "paper" is w = max(29, ceil(log2 p_0) + 8); it only runs for single-mixer kinds and when it differs from 29 and 32.
#include "variants.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

struct Node {
    std::string fam;
    size_t idx;
    std::vector<uint32_t> ys;
};
struct Task {
    const Node* nd;
    int kind;
    std::string wmode;
    unsigned w;
};

static std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> v;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(',', a);
        if (b == std::string::npos) b = s.size();
        v.push_back(s.substr(a, b - a));
        a = b + 1;
    }
    return v;
}

int main(int argc, char** argv) {
    if (argc < 8) {
        fprintf(stderr, "usage: hv_real out.csv threads budget kinds widths fp_max keys_*.bin...\n");
        return 1;
    }
    FILE* out = fopen(argv[1], "w");
    int threads = atoi(argv[2]);
    uint64_t budget = strtoull(argv[3], 0, 10);
    std::vector<int> kinds;
    for (auto& s : split(argv[4])) {
        int k = kind_of(s);
        if (k < 0) { fprintf(stderr, "unknown kind %s\n", s.c_str()); return 1; }
        kinds.push_back(k);
    }
    std::vector<std::string> wmodes = split(argv[5]);
    uint64_t fp_max = strtoull(argv[6], 0, 10);

    std::vector<Node> nodes;
    for (int i = 7; i < argc; ++i) {
        std::string path = argv[i];
        std::string fam = path.substr(path.rfind('/') + 1);
        if (fam.rfind("keys_", 0) == 0) fam = fam.substr(5);
        if (fam.size() > 4 && fam.substr(fam.size() - 4) == ".bin") fam = fam.substr(0, fam.size() - 4);
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) { perror(path.c_str()); return 1; }
        uint32_t n;
        size_t k = 0;
        while (fread(&n, 4, 1, f) == 1) {
            Node nd{fam, k++, std::vector<uint32_t>(n)};
            if (fread(nd.ys.data(), 4, n, f) != n) { fprintf(stderr, "short read\n"); return 1; }
            std::sort(nd.ys.begin(), nd.ys.end());
            nodes.push_back(std::move(nd));
        }
        fclose(f);
    }

    std::vector<Task> tasks;
    for (const Node& nd : nodes) {
        uint64_t n = nd.ys.size(), mx = nd.ys.back();
        Fam h;
        h.init(K_H, 32, n, 0);
        unsigned lp = flog2(h.seg[0]) + ((h.seg[0] & (h.seg[0] - 1)) ? 1 : 0);
        unsigned wpaper = std::max(29u, lp + 8);
        for (int k : kinds)
            for (const std::string& wm : wmodes) {
                unsigned w = wm == "paper" ? wpaper : (unsigned)atoi(wm.c_str());
                if (wm == "paper" && (per_seg_mixer(k) || w == 29 || w == 32)) continue;
                if (w < 64 && (mx >> w)) continue;
                tasks.push_back({&nd, k, wm, w});
            }
    }
    std::stable_sort(tasks.begin(), tasks.end(),
                     [](const Task& a, const Task& b) { return a.nd->ys.size() > b.nd->ys.size(); });
    fprintf(stderr, "nodes %zu tasks %zu\n", nodes.size(), tasks.size());

    fprintf(out,
            "fam,idx,n,min,max,kind,wmode,w,Q,qbits,meta_bytes,ok,retry,residual,left0,lefts,dup0,exp_dup,fn,fp,"
            "fp_tested,recon_bad,secs\n");
    std::mutex mu;
    std::condition_variable cv;
    uint64_t inflight = 0;
    std::atomic<size_t> next{0}, done{0};
    auto worker = [&]() {
        for (;;) {
            size_t ti = next++;
            if (ti >= tasks.size()) return;
            const Task& t = tasks[ti];
            uint64_t n = t.nd->ys.size();
            {
                std::unique_lock<std::mutex> lk(mu);
                cv.wait(lk, [&] { return inflight == 0 || inflight + n <= budget; });
                inflight += n;
            }
            auto t0 = std::chrono::steady_clock::now();
            Fam f;
            f.init(t.kind, t.w, n, is_trad(t.kind) ? nextprime(1ULL << t.w) : 0);
            Built b = build_check(t.nd->ys, f, std::min<uint64_t>(fp_max, 2 * n), 1234 + ti);
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            double expd = (double)n * n / (2.0 * (double)f.seg[0] * f.seg[1] * f.seg[2]);
            std::string lefts;
            for (size_t i = 0; i < b.left.size(); ++i) lefts += (i ? ";" : "") + std::to_string(b.left[i]);
            {
                std::lock_guard<std::mutex> lk(mu);
                fprintf(out, "%s,%zu,%llu,%u,%u,%s,%s,%u,%.3f,%u,%u,%d,%d,%llu,%llu,%s,%llu,%.6g,%llu,%llu,%llu,%llu,%.2f\n",
                        t.nd->fam.c_str(), t.nd->idx, (unsigned long long)n, t.nd->ys.front(), t.nd->ys.back(),
                        KNAME[t.kind], t.wmode.c_str(), t.w, f.Q(), bitsfor(f.qmax()), f.meta_bytes(), b.ok ? 1 : 0,
                        b.retry, (unsigned long long)b.residual, (unsigned long long)b.left[0], lefts.c_str(),
                        (unsigned long long)b.dup0, expd, (unsigned long long)b.fn, (unsigned long long)b.fp,
                        (unsigned long long)b.fp_tested, (unsigned long long)b.recon_bad, secs);
                fflush(out);
                inflight -= n;
                size_t dn = ++done;
                if (n >= 10000000 || dn % 5000 == 0)
                    fprintf(stderr, "done %zu/%zu (n=%llu %s w=%u %.1fs)\n", dn, tasks.size(), (unsigned long long)n,
                            KNAME[t.kind], t.w, secs);
            }
            cv.notify_all();
        }
    };
    std::vector<std::thread> th;
    for (int i = 0; i < threads; ++i) th.emplace_back(worker);
    for (auto& x : th) x.join();
    fclose(out);
}
