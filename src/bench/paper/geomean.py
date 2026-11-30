#!/usr/bin/env python3
"""Geometric means of the time ratios against a reference variant, as in the paper.

Usage: geomean.py <work> [--n TRIPLES] [--ref xcltj] [--min-ms 0.1] [--limit 1000|0 ...]

Reads <work>/queries.txt and <work>/res/<variant>.L<limit>.r<rep>.txt (lines "query;results;ns",
then DONE), as written by hcltj-compare.sh, and <work>/res/sizes.txt ("variant bytes").
For each variant and limit:
  - the time of a query is the best of its repetitions (partial files are ignored);
  - queries that time out (>= 594 s) in any variant of that limit are excluded;
  - per pair (variant, reference), a query counts only if at least one of the two takes
    >= --min-ms (default 0.1 ms): shorter times are dominated by per-process noise;
  - reports the geometric mean of time(variant)/time(reference), overall and by query type
    (I: one pattern; II: several patterns sharing at most one variable; III: the rest),
    the number of queries used, timeouts, and the average time over the finished queries.
It also checks that all the variants report the same number of results per query.
"""
import argparse, glob, math, re, statistics
from collections import Counter, defaultdict

TO = 594e9


def qtype(q):
    pats = [t.split() for t in q.strip().split(' . ') if t.strip()]
    if len(pats) == 1:
        return 'I'
    c = Counter(x for t in pats for x in set(t) if x.startswith('?'))
    return 'II' if sum(1 for v, k in c.items() if k >= 2) <= 1 else 'III'


def load(fn):
    d = {}
    for line in open(fn):
        line = line.strip()
        if line == 'DONE' or line.count(';') != 2:
            continue
        q, c, t = line.split(';')
        d[int(q)] = (int(c), int(t))
    return d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('work'); ap.add_argument('--n', type=int, default=0)
    ap.add_argument('--ref', default='xcltj'); ap.add_argument('--min-ms', type=float, default=0.1)
    ap.add_argument('--limit', nargs='*', default=['1000', '0'])
    a = ap.parse_args()
    Q = open(a.work + '/queries.txt').read().splitlines(); NQ = len(Q); TY = [qtype(q) for q in Q]
    size = defaultdict(int)
    try:
        size.update({l.split()[0]: int(l.split()[1]) for l in open(a.work + '/res/sizes.txt')})
    except FileNotFoundError:
        pass
    best, cnt = defaultdict(dict), defaultdict(dict)
    for f in glob.glob(a.work + '/res/*.L*.r*.txt'):
        v, L = re.match(r'(.+)\.L(\d+)\.r\d+\.txt$', f.split('/')[-1]).groups()
        d = load(f)
        if len(d) < NQ:
            continue
        for q, (c, t) in d.items():
            best[(v, L)][q] = min(t, best[(v, L)].get(q, 1 << 62)); cnt[(v, L)][q] = c
    MINT = a.min_ms * 1e6
    for L in a.limit:
        if (a.ref, L) not in best:
            continue
        V = sorted(v for (v, l) in best if l == L); base = best[(a.ref, L)]
        fin = [q for q in range(NQ) if all(best[(v, L)][q] < TO for v in V)]
        bad = sum(1 for v in V for q in fin if cnt[(v, L)][q] != cnt[(a.ref, L)][q])
        print(f'limit {L}: {len(fin)} of {NQ} queries finish in all variants; result-count mismatches: {bad}')
        print(f'  {"variant":18s} {"bpt":>6s} {"all":>6s} {"I":>6s} {"II":>6s} {"III":>6s} {"n":>5s} {"TO":>3s} {"avg ms":>9s}')
        for v in V:
            b = best[(v, L)]
            f2 = [q for q in fin if max(b[q], base[q]) >= MINT]
            g = {}
            for ty in ('all', 'I', 'II', 'III'):
                xs = [math.log(max(b[q], 1) / max(base[q], 1)) for q in f2 if ty == 'all' or TY[q] == ty]
                g[ty] = math.exp(statistics.mean(xs)) if xs else float('nan')
            to = sum(1 for q in range(NQ) if b[q] >= TO)
            bpt = size[v] / a.n if a.n and size[v] else float('nan')
            avg = statistics.mean(b[q] for q in fin) / 1e6
            print(f'  {v:18s} {bpt:6.2f} {g["all"]:6.3f} {g["I"]:6.2f} {g["II"]:6.2f} {g["III"]:6.2f} {len(f2):5d} {to:3d} {avg:9.2f}')


if __name__ == '__main__':
    main()
