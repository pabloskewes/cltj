"""Mean fraction of keys left unpeeled at retry 0, per (n, Q, hash), from results/q_sweep.txt.

Usage: python3 -I summarize_q_sweep.py results/q_sweep.txt
"""
import re, sys
from collections import defaultdict

acc = defaultdict(list)
for line in open(sys.argv[1]):
    m = re.match(r'n=(\d+) w=(\d+) Q=([\d.]+) c=([\d.]+) (\w+) (?:eps=\S+ d1=\d+ d2=\d+ )?keyrep=\d+ peeled: (.*)', line)
    if not m:
        continue
    n, w, Q, c, h, peeled = int(m[1]), int(m[2]), float(m[3]), m[4], m[5], [int(x) for x in m[6].split()]
    acc[(n, w, Q, h)].append(peeled[0])
print(f'{"n":>9}{"w":>4}{"Q":>9}  {"lin left":>22}{"lin3 left":>12}{"rnd left":>12}')
for n, w, Q in sorted({(k[0], k[1], k[2]) for k in acc}):
    cells = []
    for h in ('lin', 'lin3', 'rnd'):
        v = acc.get((n, w, Q, h))
        if not v:
            cells.append('')
            continue
        left = [n - p for p in v]
        cells.append(f'{sum(left) / len(left) / n:.2e} ({min(left)}-{max(left)})' if h == 'lin' else f'{max(left)}')
    print(f'{n:9}{w:4}{Q:9.2f}  {cells[0]:>22}{cells[1]:>12}{cells[2]:>12}')
