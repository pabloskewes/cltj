// Every real hashed node (keys_*.bin from extract_nodes) through the real MPHF under each mixer mode
// (mphf_w.hpp), plus a standalone retry-0 peel with one mixer (lin) and with one mixer per segment (lin3).
// lin must match the class's retry-0 peeled count (oracle for the standalone peeler).
//
// Usage: peel_real <out.csv> <threads> <max in-flight keys> <modes, e.g. p32,w29,range,paperrange> <keys_*.bin>...
// Output: one row per node and mode.
#include "mphf_w.hpp"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

struct Node {
    std::string fam;
    size_t idx;
    std::vector<uint32_t> ys;
};

static uint64_t peel_once(const std::vector<uint32_t>& ys, unsigned w, uint32_t f, bool three) {
    uint64_t n = ys.size();
    uint64_t tm = (uint64_t)std::ceil(1.25 * (double)n);
    uint64_t p[3];
    p[0] = local_next_prime(std::max<uint64_t>(3, (tm + 2) / 3));
    p[1] = local_next_prime(p[0] + 1);
    p[2] = local_next_prime(p[1] + 1);
    static const uint64_t cs[3] = {0x45d9f3bULL, 0x2c1b3c6dULL, 0x297a2d39ULL};
    MixerW mu[3];
    for (int j = 0; j < 3; ++j) {
        mu[j] = MixerW(w);
        if (three) mu[j].c = (cs[j] & mu[j].mask) | 1;
    }
    uint64_t d[3] = {0, p[0], p[0] + p[1]}, m = p[0] + p[1] + p[2];
    std::vector<uint32_t> e(3 * n), deg(m, 0), xr(m, 0);
    for (size_t i = 0; i < n; ++i)
        for (int j = 0; j < 3; ++j) {
            uint64_t x = mu[three ? j : 0].mix((uint64_t)(ys[i] - f));
            uint32_t v = (uint32_t)(d[j] + x % p[j]);  // a_j, b_j only relabel vertices inside a segment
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
    if (argc < 6) { fprintf(stderr, "usage\n"); return 1; }
    FILE* out = fopen(argv[1], "w");
    int threads = atoi(argv[2]);
    uint64_t budget = strtoull(argv[3], 0, 10);
    std::vector<std::string> modes;
    {
        std::string s = argv[4];
        size_t a = 0;
        while (a <= s.size()) {
            size_t b = s.find(',', a);
            if (b == std::string::npos) b = s.size();
            modes.push_back(s.substr(a, b - a));
            a = b + 1;
        }
    }
    std::vector<Node> nodes;
    for (int i = 5; i < argc; ++i) {
        std::string path = argv[i];
        std::string fam = path.substr(path.rfind('/') + 1);
        fam = fam.substr(5, fam.size() - 9);  // keys_<FAM>.bin
        FILE* f = fopen(path.c_str(), "rb");
        uint32_t n;
        size_t k = 0;
        while (fread(&n, 4, 1, f) == 1) {
            Node nd{fam, k++, std::vector<uint32_t>(n)};
            if (fread(nd.ys.data(), 4, n, f) != n) { fprintf(stderr, "short read\n"); return 1; }
            nodes.push_back(std::move(nd));
        }
        fclose(f);
    }
    std::sort(nodes.begin(), nodes.end(), [](const Node& a, const Node& b) { return a.ys.size() > b.ys.size(); });
    uint64_t total = 0;
    for (auto& nd : nodes) total += nd.ys.size();
    fprintf(stderr, "nodes %zu keys %llu\n", nodes.size(), (unsigned long long)total);
    fprintf(out,
            "fam,idx,n,min,max,mode,w,Q,ok,retry,residual,peeled_try0,lin_try0,lin3_try0,q_bits,total_bits,fn,fp,fp_tested,"
            "recon_bad,build_s\n");

    std::mutex mtx;
    std::condition_variable cv;
    uint64_t inflight = 0;
    std::atomic<size_t> next{0}, done{0};
    auto worker = [&](int tid) {
        std::mt19937_64 rng(4242 + tid);
        for (;;) {
            size_t i = next.fetch_add(1);
            if (i >= nodes.size()) return;
            Node& nd = nodes[i];
            uint64_t sz = nd.ys.size();
            {
                std::unique_lock<std::mutex> lk(mtx);
                cv.wait(lk, [&] { return inflight == 0 || inflight + sz <= budget; });
                inflight += sz;
            }
            uint32_t mn = nd.ys.front(), mx = nd.ys.back();  // children are sorted
            uint64_t p = p_min_for(sz);
            std::string rows;
            unsigned wr = bits_for(mx - mn), lp8 = ceil_log2(p) + 8;
            for (auto& mode : modes) {
                // Skip modes that are the same build as another one: paper with w = 29 is w29 and with w >= 32 is
                // p32 (mu_32 = premix32); range-type modes whose width is 29 only differ from w29 by the offset f.
                unsigned wm = mode == "paper" ? std::max(29u, lp8) : mode == "range" ? wr : mode == "paperrange" ? std::max(wr, lp8) : 0;
                if (mode == "paper" && (wm == 29 || wm >= 32)) continue;
                if ((mode == "range" || mode == "paperrange") && wm == 29) continue;
                if (mode == "paperrange" && wm >= 32) continue;
                Result r = run(nd.ys, mode, rng, std::min<uint64_t>(200000, 4 * sz));
                uint64_t lin = 0, lin3 = 0;
                if (mode != "p32") {
                    uint32_t f = (mode == "range" || mode == "paperrange") ? mn : 0;
                    lin = peel_once(nd.ys, r.w, f, false);
                    lin3 = peel_once(nd.ys, r.w, f, true);
                }
                char buf[512];
                snprintf(buf, sizeof buf, "%s,%zu,%llu,%u,%u,%s,%u,%.3f,%d,%d,%u,%u,%llu,%llu,%.4f,%.4f,%llu,%llu,%llu,%llu,%.3f\n",
                         nd.fam.c_str(), nd.idx, (unsigned long long)sz, mn, mx, mode.c_str(), r.w,
                         std::ldexp(1.0, r.w) / (double)p, r.ok, r.retry, r.residual, r.peeled.empty() ? 0 : r.peeled[0],
                         (unsigned long long)lin, (unsigned long long)lin3, r.q_bits, r.total_bits,
                         (unsigned long long)r.fn, (unsigned long long)r.fp, (unsigned long long)r.fp_tested,
                         (unsigned long long)r.recon_bad, r.build_s);
                rows += buf;
            }
            {
                std::lock_guard<std::mutex> lk(mtx);
                fputs(rows.c_str(), out);
                fflush(out);
                inflight -= sz;
                std::vector<uint32_t>().swap(nd.ys);
            }
            cv.notify_all();
            size_t d = ++done;
            if (d % 500 == 0 || sz > 10000000) fprintf(stderr, "done %zu/%zu (last n=%llu)\n", d, nodes.size(), (unsigned long long)sz);
        }
    };
    std::vector<std::thread> th;
    for (int t = 0; t < threads; ++t) th.emplace_back(worker, t);
    for (auto& t : th) t.join();
    fclose(out);
}
