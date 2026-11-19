#!/usr/bin/env python3
"""Summarize the results of hcltj-compare.sh.

Usage: hcltj-compare.py <work> [--timeout 600] [--base xcltj] [--csv out.csv]

For every limit: the best of the repetitions per query and variant; totals, mean and median
over the queries that finished (did not time out) in every variant; timeouts per variant;
geometric mean of the per-query ratio against the base variant; and the same split by query
shape (single pattern, star, path, cycle, other), computed from the query text.
Result counts must agree across variants (with a limit, each variant may return a different
subset of the answers, but the count is min(limit, total)); mismatches are listed.
"""
import argparse
import glob
import math
import os
import re
import statistics
from collections import defaultdict

ORDER = ["hc", "hc-nohash", "hc-orig", "cltj", "xcltj", "cltj-ef", "xcltj-ef"]


def qtype(q):
    """Types of the CompactLTJ paper: I = one triple pattern, II = one join variable
    (a variable in more than one pattern), III = the rest."""
    pats = [p.split() for p in q.strip().rstrip(".").split(" . ") if p.strip()]
    if len(pats) == 1:
        return "I"
    occ = defaultdict(int)
    for p in pats:
        for t in set(p):
            if t.startswith("?"):
                occ[t] += 1
    return "II" if sum(1 for c in occ.values() if c > 1) <= 1 else "III"


def shape(q):
    pats = [p.split() for p in q.strip().rstrip(".").split(" . ") if p.strip()]
    n = len(pats)
    if n == 1:
        return "single"
    vars_of = [set(t for t in p if t.startswith("?")) for p in pats]
    common = set.intersection(*vars_of)
    if common:
        return "star"
    # join graph: nodes are the variables, one edge per pattern between its subject and object
    edges, nodes = [], set()
    for p in pats:
        s, o = p[0], p[2]
        if s.startswith("?") and o.startswith("?"):
            edges.append((s, o))
            nodes |= {s, o}
        else:
            for t in (s, o):
                if t.startswith("?"):
                    nodes.add(t)
    deg = defaultdict(int)
    for a, b in edges:
        deg[a] += 1
        deg[b] += 1
    parent = {v: v for v in nodes}

    def find(v):
        while parent[v] != v:
            parent[v] = parent[parent[v]]
            v = parent[v]
        return v

    cyc = False
    for a, b in edges:
        ra, rb = find(a), find(b)
        if ra == rb:
            cyc = True
        else:
            parent[ra] = rb
    if cyc:
        if len(edges) == len(nodes) and all(d == 2 for d in deg.values()):
            return "cycle"
        return "cyclic-other"
    if all(d <= 2 for d in deg.values()):
        return "path"
    return "tree"


def load(fn):
    d = {}
    for line in open(fn):
        p = line.strip().split(";")
        if len(p) == 3 and p[0].isdigit():
            d[int(p[0])] = (int(p[1]), int(p[2]))
    return d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("work")
    ap.add_argument("--timeout", type=float, default=600)
    ap.add_argument("--base", default="xcltj")
    ap.add_argument("--csv")
    a = ap.parse_args()
    res = os.path.join(a.work, "res")
    queries = open(os.path.join(a.work, "queries.txt")).read().splitlines()
    sizes = {}
    if os.path.exists(os.path.join(res, "sizes.txt")):
        for line in open(os.path.join(res, "sizes.txt")):
            v, s = line.split()
            sizes[v] = int(s)
    runs = defaultdict(lambda: defaultdict(dict))  # limit -> variant -> q -> (count, best ns)
    for fn in glob.glob(os.path.join(res, "*.L*.r*.txt")):
        m = re.match(r"(.+)\.L(\d+)\.r(\d+)\.txt$", os.path.basename(fn))
        if not m:
            continue
        v, lim = m.group(1), int(m.group(2))
        for q, (c, t) in load(fn).items():
            old = runs[lim][v].get(q)
            runs[lim][v][q] = (c, t) if old is None else (old[0], min(old[1], t))
    tmo = a.timeout * 1e9 * 0.99
    csv = open(a.csv, "w") if a.csv else None
    if csv:
        csv.write("limit;query;shape;variant;results;ns\n")
    for lim in sorted(runs, key=lambda x: (x == 0, x)):
        R = runs[lim]
        def thr(v):
            m = re.match(r"(hc|cltj-ef|xcltj-ef)-t(\d+)$", v)
            return (m.group(1), int(m.group(2))) if m else (v, 0)
        vs = [v for v in ORDER if v in R] + sorted((v for v in R if v not in ORDER), key=thr)
        qs = sorted(set.intersection(*[set(R[v]) for v in vs]))
        print(f"\n## limit {lim if lim else 'none'} ({len(qs)} queries in all variants)\n")
        fin = [q for q in qs if all(R[v][q][1] < tmo for v in vs)]
        mism = [q for q in fin if len({R[v][q][0] for v in vs}) > 1]
        base = a.base if a.base in vs else vs[0]
        print(f"finished in every variant: {len(fin)}; count mismatches: {len(mism)} {mism[:10]}\n")
        print("| variant | index MB | total s | mean ms | median ms | timeouts | geomean vs " + base + " | faster than " + base + " |")
        print("|---|---|---|---|---|---|---|---|")
        for v in vs:
            ts = [R[v][q][1] for q in fin]
            r = [R[v][q][1] / max(R[base][q][1], 1) for q in fin]
            g = math.exp(sum(math.log(max(x, 1e-9)) for x in r) / len(r)) if r else float("nan")
            to = sum(1 for q in R[v] if R[v][q][1] >= tmo)
            mb = f"{sizes[v] / 2**20:.1f}" if v in sizes else "-"
            print(f"| {v} | {mb} | {sum(ts) / 1e9:.2f} | {sum(ts) / len(ts) / 1e6:.3f} | {statistics.median(ts) / 1e6:.3f} "
                  f"| {to} | {g:.3f} | {sum(x < 1 for x in r)}/{len(r)} |")
        for label, cls in (("type (I, II, III)", qtype), ("shape", shape)):
            by = defaultdict(list)
            for q in fin:
                by[cls(queries[q]) if q < len(queries) else "?"].append(q)
            print(f"\nBy {label}: geometric mean of time / {base}; median ms; total s\n")
            print("| class | n | " + " | ".join(vs) + " |")
            print("|---|---|" + "---|" * len(vs))
            for s in sorted(by):
                cells = []
                for v in vs:
                    r = [R[v][q][1] / max(R[base][q][1], 1) for q in by[s]]
                    g = math.exp(sum(math.log(max(x, 1e-9)) for x in r) / len(r))
                    med = statistics.median(R[v][q][1] for q in by[s]) / 1e6
                    tot = sum(R[v][q][1] for q in by[s]) / 1e9
                    cells.append(f"{g:.2f}; {med:.2f}; {tot:.2f}")
                print(f"| {s} | {len(by[s])} | " + " | ".join(cells) + " |")
        if csv:
            for q in qs:
                for v in vs:
                    csv.write(f"{lim};{q};{shape(queries[q]) if q < len(queries) else '?'};{v};{R[v][q][0]};{R[v][q][1]}\n")


if __name__ == "__main__":
    main()
