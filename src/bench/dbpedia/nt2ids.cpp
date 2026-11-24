// N-Triples (one triple per line, as in the DBpedia .ttl.bz2 dumps) -> integer triples "s p o".
//
// Usage: lbzip2 -dc *.ttl.bz2 | nt2ids <outdir> [--no-literals]
//
// Writes, in <outdir>:
//   triples.txt   "s p o" per line, sorted and without duplicates
//   nodes.dict    "id<TAB>term" for subjects and objects (one shared space), ids 1..n
//   preds.dict    "id<TAB>term" for predicates, ids 1..m
// Ids follow the lexicographic order of the terms (as written in N-Triples, e.g. <http://...>,
// "text"@en, "1"^^<...#integer>, _:b0). With --no-literals, triples whose object is a literal
// are skipped. One pass over the input: provisional ids in order of appearance, then remapped.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

using u32 = uint32_t;
struct T { u32 s, p, o; };

struct Dict {
    std::unordered_map<std::string, u32> id;  // term -> provisional id
    std::vector<const std::string*> term;      // provisional id -> term
    u32 get(std::string_view t) {
        auto it = id.find(std::string(t));
        if (it != id.end()) return it->second;
        u32 k = term.size();
        auto r = id.emplace(std::string(t), k);
        term.push_back(&r.first->first);
        return k;
    }
    // final ids (1-based, lexicographic) indexed by provisional id; writes the dictionary
    std::vector<u32> finish(const std::string& fn) {
        std::vector<u32> ord(term.size());
        for (u32 i = 0; i < ord.size(); i++) ord[i] = i;
        std::sort(ord.begin(), ord.end(), [&](u32 a, u32 b) { return *term[a] < *term[b]; });
        std::vector<u32> fin(term.size());
        FILE* f = fopen(fn.c_str(), "w");
        for (u32 r = 0; r < ord.size(); r++) {
            fin[ord[r]] = r + 1;
            fprintf(f, "%u\t%s\n", r + 1, term[ord[r]]->c_str());
        }
        fclose(f);
        return fin;
    }
};

static std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    return s;
}

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: ... | %s <outdir> [--no-literals]\n", argv[0]); return 1; }
    std::string out = argv[1];
    bool lits = !(argc > 2 && !strcmp(argv[2], "--no-literals"));
    std::ios::sync_with_stdio(false);
    Dict nodes, preds;
    std::vector<T> tr;
    std::string line;
    uint64_t nl = 0, bad = 0, skipped = 0;
    while (std::getline(std::cin, line)) {
        if (++nl % 100000000 == 0) fprintf(stderr, "%llu lines, %zu triples, %zu nodes\n",
                                            (unsigned long long)nl, tr.size(), nodes.term.size());
        std::string_view v = trim(line);
        if (v.empty() || v[0] == '#') continue;
        if (v.back() != '.') { bad++; continue; }
        v = trim(v.substr(0, v.size() - 1));
        size_t a = v.find(' ');
        if (a == std::string_view::npos) { bad++; continue; }
        std::string_view s = v.substr(0, a), r = trim(v.substr(a + 1));
        size_t b = r.find(' ');
        if (b == std::string_view::npos) { bad++; continue; }
        std::string_view p = r.substr(0, b), o = trim(r.substr(b + 1));
        if (o.empty()) { bad++; continue; }
        if (!lits && o[0] == '"') { skipped++; continue; }
        tr.push_back({nodes.get(s), preds.get(p), nodes.get(o)});
    }
    fprintf(stderr, "read %llu lines: %zu triples, %llu malformed, %llu literal objects skipped\n",
            (unsigned long long)nl, tr.size(), (unsigned long long)bad, (unsigned long long)skipped);
    auto fn = nodes.finish(out + "/nodes.dict");
    auto fp = preds.finish(out + "/preds.dict");
    { std::unordered_map<std::string, u32>().swap(nodes.id); std::unordered_map<std::string, u32>().swap(preds.id); }
    for (auto& t : tr) t = {fn[t.s], fp[t.p], fn[t.o]};
    std::sort(tr.begin(), tr.end(), [](const T& x, const T& y) {
        return x.s != y.s ? x.s < y.s : x.p != y.p ? x.p < y.p : x.o < y.o; });
    tr.erase(std::unique(tr.begin(), tr.end(), [](const T& x, const T& y) {
        return x.s == y.s && x.p == y.p && x.o == y.o; }), tr.end());
    FILE* f = fopen((out + "/triples.txt").c_str(), "w");
    for (auto& t : tr) fprintf(f, "%u %u %u\n", t.s, t.p, t.o);
    fclose(f);
    fprintf(stderr, "%zu distinct triples, %zu nodes, %zu predicates\n", tr.size(), fn.size(), fp.size());
}
