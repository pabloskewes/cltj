"""Summarize peel_real.csv: peeling per mode and quotient space against premix32.

Usage: python3 -I analyze_real.py <peel_real.csv>
Quotient bits of a mode that did not build are the analytic width bits(floor((2^w - 1) / p0)), p0 as in
mphf_bdz.hpp compute_target_segment; for built nodes the measured q_bits is used (they match, see the check).
Space rows replace only the quotients: G, B, rank and the rest of the MPHF do not depend on w.
"""
import csv
import math
import sys
from collections import defaultdict

C3, T = 15227262479, 767075331  # EXP-020 C3 bytes, triples


def isp(n):
    if n < 2:
        return False
    for q in (2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37):
        if n % q == 0:
            return n == q
    d, s = n - 1, 0
    while d % 2 == 0:
        d //= 2
        s += 1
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


rows = list(csv.DictReader(open(sys.argv[1])))
modes = list(dict.fromkeys(r['mode'] for r in rows))
by = defaultdict(dict)
for r in rows:
    by[(r['fam'], r['idx'])][r['mode']] = r
# peel_real skips a mode whose build equals another one's; fill it in with that row (w = 29: w29, w >= 32: p32).
for v in by.values():
    r0 = v['p32']
    n, mn, mx = int(r0['n']), int(r0['min']), int(r0['max'])
    wr, lp8 = max(1, (mx - mn).bit_length()), (p0(n) - 1).bit_length() + 8
    for m in modes:
        if m not in v:
            wm = {'paper': max(29, lp8), 'range': wr, 'paperrange': max(wr, lp8)}[m]
            src = 'w29' if wm == 29 else 'p32'
            v[m] = dict(v[src], mode=m, filled=src)
K = sum(int(v[modes[0]]['n']) for v in by.values())
print(f'nodes {len(by)} keys {K}')

check = 0
qbits = defaultdict(float)
for key, ms in by.items():
    for m, r in ms.items():
        if 'filled' in r:
            qbits[m] += float(r['q_bits']) * int(r['n']) if r['ok'] == '1' else max(1, (((1 << int(r['w'])) - 1) // p0(int(r['n']))).bit_length()) * int(r['n'])
            continue
        n, w = int(r['n']), int(r['w'])
        an = max(1, (((1 << w) - 1) // p0(n)).bit_length())
        if r['ok'] == '1':
            meas = round(float(r['q_bits']) * n / 8)  # q_bits includes sdsl's int_vector header; see note
            qbits[m] += float(r['q_bits']) * n
            check += abs(float(r['q_bits']) - an) > 0.5
        else:
            qbits[m] += an * n
print(f'built nodes whose measured quotient width differs from the analytic one by > 0.5 bit: {check}')

print()
print('per mode over all nodes; "own" = rows this mode built itself, the rest are filled from w29 or p32;'
      ' lin3 full counts nodes with a lin3 peel (none when filled from p32)')
print(f'{"mode":11}{"own":>6}{"built":>7}{"failed":>7}{"fail keys":>12}{"retry>0":>8}{"fallback":>9}{"resid keys":>11}'
      f'{"try0 full":>10}{"lin3 full":>12}{"fn":>4}{"fp":>4}{"fp tested":>12}{"recon":>6}')
for m in modes:
    rs = [v[m] for v in by.values() if m in v]
    ok = [r for r in rs if r['ok'] == '1']
    bad = [r for r in rs if r['ok'] != '1']
    full0 = sum(int(r['peeled_try0']) == int(r['n']) for r in rs)
    l3 = [r for r in rs if r.get('filled') != 'p32']
    lin3 = f"{sum(int(r['lin3_try0']) == int(r['n']) for r in l3)}/{len(l3)}" if m != 'p32' else '-'
    own = sum('filled' not in r for r in rs)
    print(f'{m:11}{own:6}{len(ok):7}{len(bad):7}{sum(int(r["n"]) for r in bad):12}{sum(r["retry"] != "0" for r in ok):8}'
          f'{sum(r["residual"] != "0" for r in ok):9}{sum(int(r["residual"]) for r in ok):11}{full0:10}{lin3:>12}'
          f'{sum(int(r["fn"]) for r in ok):4}{sum(int(r["fp"]) for r in ok):4}{sum(int(r["fp_tested"]) for r in ok):12}'
          f'{sum(int(r["recon_bad"]) for r in ok):6}')

print()
print('nodes that failed or needed the fallback, per mode (n, Q = 2^w / p0, retry, residual, lin try0 left, lin3 try0 left):')
for m in modes:
    for v in sorted(by.values(), key=lambda v: -int(v[m]['n'])):
        r = v[m]
        if 'filled' in r:
            continue
        if r['ok'] != '1' or r['residual'] != '0' or (m != 'p32' and r['lin3_try0'] != r['n']):
            n = int(r['n'])
            left_lin = n - int(r['lin_try0']) if m != 'p32' else n - int(r['peeled_try0'])
            left3 = n - int(r['lin3_try0']) if m != 'p32' else -1
            print(f'  {m:11}{r["fam"]:7} n={n:>10} w={r["w"]} Q={float(r["Q"]):9.2f} ok={r["ok"]} retry={r["retry"]:>2} '
                  f'residual={r["residual"]:>6} lin_left={left_lin:>8} lin3_left={left3:>6} range=[{r["min"]},{r["max"]}]')

print()
base = qbits['p32']
print(f'mean quotient bits per hashed key and C3 projection (quotients only replaced; failed nodes at analytic width):')
print(f'{"mode":11}{"q bits/key":>11}{"delta MB":>10}{"C3 MB":>10}{"B/triple":>9}')
for m in modes:
    d = (qbits[m] - base) / 8
    print(f'{m:11}{qbits[m] / K:11.3f}{d / 1e6:10.1f}{(C3 + d) / 1e6:10.1f}{(C3 + d) / T:9.3f}')
