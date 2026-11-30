// Children count, min and max of every trie node with >= T children, for the 6 orders of a triple file.
// Level 0 = root (distinct first component), level 1 = node a (distinct b), level 2 = node (a, b) (distinct c).
// Duplicate triples count once (children are distinct values).
//
// Usage: extract_nodes <triples.dat> <out dir> [T=4000] [dump families, e.g. POS1,POS2]
// Writes <out>/nodes_<ORDER>_L<level>.csv (a,b,n,min,max) and, for each dump family,
// <out>/keys_<ORDER>_L<level>.bin: per node uint32 n followed by its n sorted children.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <queue>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

struct Tri {
    uint32_t v[3];
};
static inline bool lt(const Tri& x, const Tri& y) {
    if (x.v[0] != y.v[0]) return x.v[0] < y.v[0];
    if (x.v[1] != y.v[1]) return x.v[1] < y.v[1];
    return x.v[2] < y.v[2];
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage\n"); return 1; }
    const char* path = argv[1];
    std::string out = argv[2];
    uint64_t T = argc > 3 ? strtoull(argv[3], 0, 10) : 4000;
    std::string dumps = argc > 4 ? argv[4] : "";
    const int NT = std::max(1u, std::thread::hardware_concurrency());

    int fd = open(path, O_RDONLY);
    struct stat st;
    fstat(fd, &st);
    size_t sz = st.st_size;
    const char* buf = (const char*)mmap(nullptr, sz, PROT_READ, MAP_PRIVATE, fd, 0);
    std::vector<size_t> cut(NT + 1);
    cut[0] = 0;
    cut[NT] = sz;
    for (int t = 1; t < NT; ++t) {
        size_t c = sz * t / NT;
        while (c < sz && buf[c - 1] != '\n') ++c;
        cut[t] = c;
    }
    std::vector<size_t> lines(NT + 1, 0);
    {
        std::vector<std::thread> th;
        for (int t = 0; t < NT; ++t)
            th.emplace_back([&, t] {
                size_t c = 0;
                for (size_t i = cut[t]; i < cut[t + 1]; ++i) c += buf[i] == '\n';
                lines[t + 1] = c;
            });
        for (auto& x : th) x.join();
    }
    for (int t = 0; t < NT; ++t) lines[t + 1] += lines[t];
    size_t N = lines[NT];
    std::vector<Tri> a(N);
    {
        std::vector<std::thread> th;
        for (int t = 0; t < NT; ++t)
            th.emplace_back([&, t] {
                size_t k = lines[t];
                const char* p = buf + cut[t];
                const char* e = buf + cut[t + 1];
                while (p < e) {
                    for (int j = 0; j < 3; ++j) {
                        while (*p == ' ') ++p;
                        uint64_t v = 0;
                        while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
                        a[k].v[j] = (uint32_t)v;
                    }
                    while (p < e && *p != '\n') ++p;
                    ++p;
                    ++k;
                }
            });
        for (auto& x : th) x.join();
    }
    munmap((void*)buf, sz);
    close(fd);
    fprintf(stderr, "triples %zu\n", N);

    const char* names[6] = {"SPO", "SOP", "POS", "PSO", "OSP", "OPS"};
    const int perms[6][3] = {{0, 1, 2}, {0, 2, 1}, {1, 2, 0}, {1, 0, 2}, {2, 0, 1}, {2, 1, 0}};
    int cur[3] = {0, 1, 2};  // a[i].v[k] holds original component cur[k]
    for (int o = 0; o < 6; ++o) {
        // permute in place to order o
        {
            int idx[3];
            for (int k = 0; k < 3; ++k)
                for (int j = 0; j < 3; ++j)
                    if (cur[j] == perms[o][k]) idx[k] = j;
            std::vector<std::thread> th;
            for (int t = 0; t < NT; ++t)
                th.emplace_back([&, t] {
                    for (size_t i = N * t / NT; i < N * (t + 1) / NT; ++i) {
                        Tri x = a[i];
                        for (int k = 0; k < 3; ++k) a[i].v[k] = x.v[idx[k]];
                    }
                });
            for (auto& x : th) x.join();
            for (int k = 0; k < 3; ++k) cur[k] = perms[o][k];
        }
        {
            std::vector<std::thread> th;
            for (int t = 0; t < NT; ++t)
                th.emplace_back([&, t] { std::sort(a.begin() + N * t / NT, a.begin() + N * (t + 1) / NT, lt); });
            for (auto& x : th) x.join();
        }
        bool dump1 = dumps.find(std::string(names[o]) + "1") != std::string::npos;
        bool dump2 = dumps.find(std::string(names[o]) + "2") != std::string::npos;
        std::string base = out + "/nodes_" + names[o];
        FILE* f1 = fopen((base + "_L1.csv").c_str(), "w");
        FILE* f2 = fopen((base + "_L2.csv").c_str(), "w");
        fprintf(f1, "a,b,n,min,max\n");
        fprintf(f2, "a,b,n,min,max\n");
        FILE* k1 = dump1 ? fopen((out + "/keys_" + names[o] + "_L1.bin").c_str(), "wb") : nullptr;
        FILE* k2 = dump2 ? fopen((out + "/keys_" + names[o] + "_L2.bin").c_str(), "wb") : nullptr;

        // k-way merge of the sorted chunks
        using It = std::pair<size_t, int>;
        std::vector<size_t> pos(NT), end(NT);
        for (int t = 0; t < NT; ++t) { pos[t] = N * t / NT; end[t] = N * (t + 1) / NT; }
        auto cmp = [&](const It& x, const It& y) { return lt(a[y.first], a[x.first]); };
        std::priority_queue<It, std::vector<It>, decltype(cmp)> pq(cmp);
        for (int t = 0; t < NT; ++t)
            if (pos[t] < end[t]) pq.push({pos[t], t});

        uint64_t roots = 0, n1 = 0, k1n = 0, n2 = 0, k2n = 0;
        std::vector<uint32_t> ch1, ch2;  // distinct children of the current L1 and L2 node
        bool have = false;
        Tri prev{};
        auto flush2 = [&]() {
            if (ch2.size() >= T) {
                fprintf(f2, "%u,%u,%zu,%u,%u\n", prev.v[0], prev.v[1], ch2.size(), ch2.front(), ch2.back());
                ++n2;
                k2n += ch2.size();
                if (k2) { uint32_t n = ch2.size(); fwrite(&n, 4, 1, k2); fwrite(ch2.data(), 4, n, k2); }
            }
            ch2.clear();
        };
        auto flush1 = [&]() {
            if (ch1.size() >= T) {
                fprintf(f1, "%u,,%zu,%u,%u\n", prev.v[0], ch1.size(), ch1.front(), ch1.back());
                ++n1;
                k1n += ch1.size();
                if (k1) { uint32_t n = ch1.size(); fwrite(&n, 4, 1, k1); fwrite(ch1.data(), 4, n, k1); }
            }
            ch1.clear();
        };
        while (!pq.empty()) {
            It it = pq.top();
            pq.pop();
            Tri x = a[it.first];
            if (++pos[it.second] < end[it.second]) pq.push({pos[it.second], it.second});
            if (!have || x.v[0] != prev.v[0]) {
                if (have) { flush2(); flush1(); }
                ++roots;
                ch1.push_back(x.v[1]);
                ch2.push_back(x.v[2]);
            } else if (x.v[1] != prev.v[1]) {
                flush2();
                ch1.push_back(x.v[1]);
                ch2.push_back(x.v[2]);
            } else if (x.v[2] != prev.v[2]) {
                ch2.push_back(x.v[2]);
            }
            prev = x;
            have = true;
        }
        flush2();
        flush1();
        fclose(f1);
        fclose(f2);
        if (k1) fclose(k1);
        if (k2) fclose(k2);
        printf("%s root_children=%llu L1>=T: nodes=%llu keys=%llu  L2>=T: nodes=%llu keys=%llu\n", names[o],
               (unsigned long long)roots, (unsigned long long)n1, (unsigned long long)k1n, (unsigned long long)n2,
               (unsigned long long)k2n);
        fflush(stdout);
    }
}
