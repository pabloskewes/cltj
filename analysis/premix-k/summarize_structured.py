"""Table of results/structured.txt (peel_synth through the real MPHF).

Usage: python3 -I summarize_structured.py results/structured.txt
Rows whose key range ends at 4294967272 are arith with step 1024 and n = 10M: the generator wrapped around 2^32
(duplicate keys), so they are not a valid case and are dropped; synth_runs.sh now skips them.
"""
import math, sys

print(f'{"family":8}{"n":>9}{"param":>10} {"mode":11}{"w":>3}{"rho":>8}{"Q":>8} {"ok":>2}{"retry":>6}{"resid":>6}'
      f'  {"left at each try":28}{"q bits":>7}{"total":>7}  fn fp recon')
for line in open(sys.argv[1]):
    t = line.split()
    if not t or '=' not in t[1]:
        continue
    v = dict(x.split('=', 1) for x in t[1:])
    if v['range'].endswith(',4294967272]'):
        continue
    n, w = int(v['n']), int(v['w'])
    p0 = (math.ceil(1.25 * n) + 2) // 3
    left = ','.join(str(n - int(x)) for x in v['peeled_per_try'].split(','))
    if len(left) > 28:
        left = left[:25] + '...'
    print(f'{t[0]:8}{n:9}{v["param"]:>10} {v["mode"]:11}{w:3}{float(v["rho"]):8.4f}{2 ** w / p0:8.1f} {v["ok"]:>2}'
          f'{v["retry"]:>6}{v["residual"]:>6}  {left:28}{v["q_bits"]:>7}{v["total_bits"]:>7}  {v["fn"]} {v["fp"]} {v["recon_bad"]}')
