"""Summary of hv_real output: per variant and width, peeling, exactness and space; oracles.

Usage: python3 -I hv_analyze.py <hv_real.csv> [EXP-028/01 peel_real.csv]

Oracles:
  - H against the real class (peel_real.csv): same primes and retries, and a_j, b_j do not change the peeling, so
    ok, retries, fallback and keys left at the first try must match node by node (p32 rows for w = 32, w29 rows for 29).
  - L3 at w = 29 against lin3_try0 of peel_real.csv (same constants per segment).
  - Hn = H and L3n = L3 node by node (a_j, b_j only relabel cells inside a segment).
"paper" rows exist only where w = max(29, ceil(log2 p_0) + 8) is neither 29 nor 32; elsewhere they are taken from
the 29 or 32 row. Space: quotient bits only (G, ranks and fallback are the same for all variants); B/triple adds the
delta to the C3 base of 19.851 B/triple (767,075,332 triples).
"""
import csv
import math
import sys
from collections import defaultdict

TRIPLES = 767075332
BASE_BT = 19.851
PER_SEG = {"L3", "L3n", "L3s", "L3r", "T3"}  # one mixer per segment: the paper rule does not apply


def isprime(v):
    if v < 2:
        return False
    if v % 2 == 0:
        return v == 2
    i = 3
    while i * i <= v:
        if v % i == 0:
            return False
        i += 2
    return True


def wpaper(n):
    t = max(3, (math.ceil(1.25 * n) + 2) // 3)
    p = t
    while not isprime(p):
        p += 1
    lp = p.bit_length() - 1 + (1 if p & (p - 1) else 0)
    return max(29, lp + 8)


def main():
    rows = list(csv.DictReader(open(sys.argv[1])))
    for r in rows:
        for k in ("n", "w", "qbits", "meta_bytes", "ok", "retry", "residual", "left0", "dup0", "fn", "fp",
                  "fp_tested", "recon_bad"):
            r[k] = int(r[k])
        r["Q"] = float(r["Q"])
        r["exp_dup"] = float(r["exp_dup"])
        r["secs"] = float(r["secs"])
    by = {}
    nodes = {}
    for r in rows:
        key = (r["fam"], r["idx"])
        nodes[key] = r["n"]
        by[(key, r["kind"], r["wmode"])] = r
    kinds = list(dict.fromkeys(r["kind"] for r in rows))
    wmodes = list(dict.fromkeys(r["wmode"] for r in rows))
    print(f"nodes {len(nodes)} keys {sum(nodes.values())} rows {len(rows)}")

    # fill paper rows from the 29 / 32 rows
    if "paper" in wmodes:
        for key, n in nodes.items():
            wp = wpaper(n)
            for k in kinds:
                if k in PER_SEG:
                    continue
                if (key, k, "paper") in by:
                    continue
                src = "29" if wp == 29 else ("32" if wp == 32 else None)
                if src and (key, k, src) in by:
                    by[(key, k, "paper")] = dict(by[(key, k, src)], wmode="paper", own=0)
    for r in rows:
        r.setdefault("own", 1)

    base = {key: by[(key, "H", "32")]["qbits"] for key in nodes if (key, "H", "32") in by}

    print("\n## per variant and width (fallback = keys in the sorted fallback of built nodes; dup = nodes with a")
    print("## duplicated triple at try 0, against the sum of n^2 / (2 s0 s1 s2); q bits weighted by keys)")
    hdr = (f"{'kind':5} {'w':>5} {'own':>6} {'built':>6} {'fail':>4} {'fail keys':>10} {'retry>0':>7} {'fb nodes':>8} "
           f"{'fb keys':>8} {'try0 full':>9} {'try0 left':>10} {'dup':>4} {'E dup':>6} {'fn':>3} {'fp':>3} "
           f"{'fp tested':>10} {'recon':>5} {'q b/key':>7} {'dMB':>7} {'B/triple':>8} {'meta KB':>7} {'cpu h':>6}")
    print(hdr)
    for w in wmodes:
        for k in kinds:
            rs = [by[(key, k, w)] for key in nodes if (key, k, w) in by]
            if not rs:
                continue
            own = sum(r.get("own", 1) for r in rs)
            built = [r for r in rs if r["ok"]]
            fail = [r for r in rs if not r["ok"]]
            keys = sum(r["n"] for r in rs)
            qb = sum(r["n"] * r["qbits"] for r in rs) / keys
            dmb = sum(r["n"] * (r["qbits"] - base[(r["fam"], r["idx"])]) for r in rs if (r["fam"], r["idx"]) in base) / 8e6
            print(f"{k:5} {w:>5} {own:6d} {len(built):6d} {len(fail):4d} {sum(r['n'] for r in fail):10d} "
                  f"{sum(1 for r in built if r['retry'] > 0):7d} {sum(1 for r in built if r['residual'] > 0):8d} "
                  f"{sum(r['residual'] for r in built):8d} {sum(1 for r in rs if r['left0'] == 0):9d} "
                  f"{sum(r['left0'] for r in rs):10d} {sum(1 for r in rs if r['dup0'] > 0):4d} "
                  f"{sum(r['exp_dup'] for r in rs):6.2f} {sum(r['fn'] for r in built):3d} {sum(r['fp'] for r in built):3d} "
                  f"{sum(r['fp_tested'] for r in built):10d} {sum(r['recon_bad'] for r in built):5d} {qb:7.3f} "
                  f"{dmb:7.1f} {BASE_BT + dmb * 1e6 / TRIPLES:8.3f} {sum(r['meta_bytes'] for r in rs) / 1e3:7.1f} "
                  f"{sum(r['secs'] for r in rs if r.get('own', 1)) / 3600:6.2f}")

    print("\n## oracles inside the run")
    for a, b in (("H", "Hn"), ("L3", "L3n")):
        for w in wmodes:
            pairs = [(by[(key, a, w)], by[(key, b, w)]) for key in nodes if (key, a, w) in by and (key, b, w) in by]
            if not pairs:
                continue
            bad = sum(1 for x, y in pairs if (x["lefts"], x["ok"], x["residual"]) != (y["lefts"], y["ok"], y["residual"]))
            print(f"{a} = {b} at w={w}: {len(pairs) - bad}/{len(pairs)} nodes with the same keys left at every try")

    if len(sys.argv) > 2:
        print("\n## oracle against EXP-028/01 (real class, peel_real.csv)")
        ref = {}
        for r in csv.DictReader(open(sys.argv[2])):
            ref[((r["fam"], r["idx"]), r["mode"])] = r
        for w, mode in (("32", "p32"), ("29", "w29")):
            tot = ok = 0
            bad = []
            for key in nodes:
                x = by.get((key, "H", w))
                y = ref.get((key, mode))
                if not x or not y:
                    continue
                tot += 1
                yok = int(y["ok"])
                same = x["ok"] == yok and x["left0"] == int(y["n"]) - int(y["peeled_try0"])
                if same and yok:
                    same = x["retry"] == int(y["retry"]) and x["residual"] == int(y["residual"])
                ok += same
                if not same and len(bad) < 5:
                    bad.append((key, x["ok"], x["retry"], x["residual"], x["left0"], y["ok"], y["retry"], y["residual"],
                                int(y["n"]) - int(y["peeled_try0"])))
            print(f"H w={w} vs class {mode}: {ok}/{tot} nodes match (ok, retries, fallback, left at try 0)")
            for b in bad:
                print("   mismatch", b)
        tot = ok = 0
        for key in nodes:
            x = by.get((key, "L3", "29"))
            y = ref.get((key, "w29"))
            if not x or not y or y["lin3_try0"] in ("", None):
                continue
            tot += 1
            ok += x["left0"] == int(y["n"]) - int(y["lin3_try0"])
        print(f"L3 w=29 vs lin3_try0 of w29 rows: {ok}/{tot} nodes match (left at try 0)")

    big = sorted((key for key in nodes if nodes[key] >= 11000000), key=lambda k: -nodes[k])
    if big:
        print("\n## nodes with >= 11M keys at w = 29: keys left at try 0 / fallback keys (F = does not build)")
        print(f"{'node':14} {'n':>10} " + " ".join(f"{k:>14}" for k in kinds))
        for key in big:
            cells = []
            for k in kinds:
                r = by.get((key, k, "29"))
                if not r:
                    cells.append(f"{'-':>14}")
                    continue
                cells.append(f"{(str(r['left0']) + '/' + (str(r['residual']) if r['ok'] else 'F')):>14}")
            print(f"{key[0] + ':' + key[1]:14} {nodes[key]:10d} " + " ".join(cells))

    if len(nodes) <= 60:
        print("\n## per key set: keys left at try 0 (fraction of n), F = does not build")
        for w in wmodes:
            print(f"w = {w}")
            print(f"{'keys':16} {'n':>9} {'Q':>8} " + " ".join(f"{k:>9}" for k in kinds))
            for key in nodes:
                q = next((by[(key, k, w)]["Q"] for k in kinds if (key, k, w) in by), None)
                if q is None:
                    continue
                cells = []
                for k in kinds:
                    r = by.get((key, k, w))
                    if not r:
                        cells.append(f"{'-':>9}")
                    else:
                        cells.append(f"{r['left0'] / r['n']:9.2e}" + ("" if r["ok"] else "F"))
                print(f"{key[0] + ':' + key[1]:16} {nodes[key]:9d} {q:8.2f} " + " ".join(cells))


main()
