"""Quotient width and Q = 2^w / p0 of every C3 hashed node under each mixer mode, from extract_nodes CSVs.

Usage: python3 -I range_widths.py <dir with nodes_*.csv>
Analytic width bits(floor((2^w - 1) / p0)), p0 as in mphf_bdz.hpp compute_target_segment.
"""
import csv, math, os, sys

C3, T = 15227262479, 767075331
FAMS = ['SPO_L2', 'SOP_L1', 'POS_L1', 'POS_L2', 'PSO_L1', 'OSP_L1']


def isp(n):
    if n < 2:
        return False
    for q in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if n % q == 0:
            return n == q
    d, s = n - 1, 0
    while d % 2 == 0:
        d //= 2; s += 1
    for a in (2, 3, 5, 7, 11, 13, 17):
        x = pow(a, d, n)
        if x in (1, n - 1):
            continue
        for _ in range(s - 1):
            x = x * x % n
            if x == n - 1:
                break
        else:
            return False
    return True


def p0(n):
    x = max(3, (math.ceil(1.25 * n) + 2) // 3)
    while not isp(x):
        x += 1
    return x


nodes = []
for f in FAMS:
    for r in csv.DictReader(open(os.path.join(sys.argv[1], f'nodes_{f}.csv'))):
        nodes.append((f, int(r['n']), int(r['min']), int(r['max'])))
K = sum(n for _, n, _, _ in nodes)
print(f'nodes {len(nodes)} keys {K}')


def width(n, mn, mx, mode):
    p = p0(n)
    wr = (mx - mn).bit_length()
    lp8 = math.ceil(math.log2(p)) + 8
    w = {'p32': 32, 'w29': 29, 'range': wr, 'paper': max(29, lp8), 'paperrange': max(wr, lp8),
         'range+1': wr + 1, 'range+2': wr + 2}[mode]
    return w, max(1, (((1 << w) - 1) // p).bit_length()), (1 << w) / p


modes = ['p32', 'w29', 'paper', 'range', 'range+1', 'range+2', 'paperrange']
tot = {m: 0 for m in modes}
qlow = {m: [0, 0, 0, 0] for m in modes}  # keys in nodes with Q < 40, < 80, < 160, < 256
for f, n, mn, mx in nodes:
    for m in modes:
        w, qb, Q = width(n, mn, mx, m)
        tot[m] += qb * n
        for i, lim in enumerate((40, 80, 160, 256)):
            qlow[m][i] += n * (Q < lim)
print(f'{"mode":11}{"q bits/key":>11}{"delta MB":>10}{"C3 MB":>10}{"B/triple":>9}{"vs C3":>8}   keys in nodes with Q<40 / <80 / <160 / <256')
for m in modes:
    d = (tot[m] - tot['p32']) / 8
    print(f'{m:11}{tot[m] / K:11.3f}{d / 1e6:10.1f}{(C3 + d) / 1e6:10.1f}{(C3 + d) / T:9.3f}{100 * d / C3:+7.2f}%   '
          + ' / '.join(f'{v / K:.1%}' for v in qlow[m]))

print()
print('range of the hashed nodes: bits(max - min) against the level width 29, weighted by keys')
hist = {}
for f, n, mn, mx in nodes:
    b = (mx - mn).bit_length()
    hist[b] = hist.get(b, 0) + n
for b in sorted(hist):
    print(f'  bits(range)={b:2}  keys {hist[b]:>11}  {hist[b] / K:6.1%}')
print()
print('density n / (max - min + 1), weighted by keys')
bins = [0, 0.01, 0.05, 0.1, 0.2, 0.5, 1.01]
for lo, hi in zip(bins, bins[1:]):
    k = sum(n for f, n, mn, mx in nodes if lo <= n / (mx - mn + 1) < hi)
    c = sum(1 for f, n, mn, mx in nodes if lo <= n / (mx - mn + 1) < hi)
    print(f'  [{lo:.2f}, {hi:.2f})  nodes {c:>6}  keys {k:>11}  {k / K:6.1%}')
print()
print('largest nodes:')
for f, n, mn, mx in sorted(nodes, key=lambda t: -t[1])[:12]:
    print(f'  {f:7} n={n:>10} min={mn:>10} max={mx:>10} bits(range)={(mx - mn).bit_length()} '
          + ' '.join(f'{m}:w={width(n, mn, mx, m)[0]},q={width(n, mn, mx, m)[1]},Q={width(n, mn, mx, m)[2]:.0f}' for m in ('p32', 'w29', 'range')))
