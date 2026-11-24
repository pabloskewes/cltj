#!/usr/bin/env python3
"""pgfplots figure from the CSV(s) of bench-lists.

Usage: plot-lists.py <csv> [<csv> ...] [--out fig-lists.tex] [--ms 4,8,12,16]
                     [--rows random:search,triples:search+leap] [--cost warm|cold]

A grid of small panels: one row per (source, mode) in --rows, one column per m = 2^k in --ms.
Each panel has x = log2(n/m), y = ns per element of the short list (log scale), one curve per
format. A mode "search+leap" puts both modes in the same panel (leap dashed; hashing, which works
in the same way in both modes, only once).
"""
import argparse
import csv
from collections import defaultdict

FMT = [("plain-bin", "\\cltj{} (binary search)", "gray", "*"),
       ("plain-gal", "\\cltj{} (galloping)", "orange!90!black", "square*"),
       ("ef", "\\efcltj{}", "teal", "diamond*"),
       ("hash", "\\hcltj{}", "red", "triangle*")]
SRC = {"random": "random lists", "triples": "Wikidata lists"}
MODE = {"search": "search", "leap": "leapfrog"}


def yticks(lo, hi):
    """At least three readable ticks inside [lo, hi] (log axis): 1-2-5 or 1-1.5-2-3-5-7 series."""
    for mant in ([1, 2, 5], [1, 1.5, 2, 3, 5, 7], [1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 7, 8, 9]):
        t = [m * 10 ** e for e in range(-1, 4) for m in mant]
        t = [v for v in t if lo * 0.97 <= v <= hi * 1.03]
        if len(t) >= 3:
            return t
    return t


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("csv", nargs="+")
    ap.add_argument("--out", default="fig-lists.tex")
    ap.add_argument("--ms", default="4,8,12,16")
    ap.add_argument("--rows", default="random:search,triples:search+leap")
    ap.add_argument("--cost", default="warm", choices=["warm", "cold"])
    a = ap.parse_args()
    ms = [int(x) for x in a.ms.split(",")]
    rows = [tuple(r.split(":")) for r in a.rows.split(",")]
    D = defaultdict(list)  # (source, mode, fmt, km) -> [(log2(n/m), y)]
    for fn in a.csv:
        for r in csv.DictReader(open(fn)):
            km, kn = int(r["km"]), int(r["kn"])
            if km in ms and kn > km:
                D[(r["source"], r["mode"], r["format"], km)].append((kn - km, float(r[a.cost + "_ns_per_elem"])))
    common = ("width=0.27\\textwidth, height=3.5cm, ymode=log, tick label style={font=\\tiny},"
              " label style={font=\\scriptsize}, title style={font=\\scriptsize}, grid=major,"
              " grid style={gray!20}, minor ytick={}")
    out = ["\\begin{figure*}[t]", "\\centering"]
    for ri, (src, mode) in enumerate(rows):
        modes = mode.split("+")
        for ci, km in enumerate(ms):
            ys = [y for md in modes for f, *_ in FMT for _, y in D.get((src, md, f, km), [])]
            ticks = yticks(min(ys), max(ys)) if ys else [1, 10, 100]
            tk = ",".join(f"{v:g}" for v in ticks)
            xs = [x for md in modes for f, *_ in FMT for x, _ in D.get((src, md, f, km), [])] or [1, 18]
            x0, x1 = min(xs), max(xs)
            st = max(1, round((x1 - x0) / 4))
            xt = list(range(x0, x1 + 1, st))
            opts = [common, f"xmin={x0 - 0.4}, xmax={x1 + 0.4}, xtick={{{','.join(map(str, xt))}}}",
                    f"ytick={{{tk}}}, yticklabels={{{tk}}}",
                    f"title={{{SRC.get(src, src)}, {' and '.join(MODE.get(md, md) for md in modes)}, $m=2^{{{km}}}$}}"]
            if ri == len(rows) - 1:
                opts.append("xlabel={$\\log_2 (n/m)$}")
            if ci == 0:
                opts.append("ylabel={ns per element}")
            if ri == 0 and ci == 0:
                opts.append("legend to name=listslegend, legend columns=6, legend style={font=\\scriptsize, draw=none}")
            out.append("\\begin{tikzpicture}\\begin{axis}[" + ", ".join(opts) + "]")
            for mi, md in enumerate(modes):
                for f, name, col, mk in FMT:
                    if mi > 0 and f == "hash":
                        continue  # hashing scans and probes in both modes: one curve is enough
                    pts = sorted(D.get((src, md, f, km), []))
                    if pts:
                        style = ", dashed, mark options={solid}" if mi > 0 else ""
                        out.append(f"\\addplot[{col}, mark={mk}, mark size=1pt{style}] coordinates {{"
                                   + " ".join(f"({kn},{y:.2f})" for kn, y in pts) + "};")
                        if ri == 0 and ci == 0:
                            out.append(f"\\addlegendentry{{{name}}}")
            if ri == 0 and ci == 0 and any("+" in m for _, m in rows):
                out.append("\\addlegendimage{black}\\addlegendentry{search}")
                out.append("\\addlegendimage{black, dashed}\\addlegendentry{leapfrog}")
            out.append("\\end{axis}\\end{tikzpicture}" + ("\\hfill" if ci < len(ms) - 1 else "\\\\[1mm]"))
    out.append("\\ref{listslegend}")
    out.append(r"""\caption{Time per element of the short list (ns, log scale) to intersect a list of length $m$ with a list of length $n \ge t=2^{10}$, as a function of $\log_2(n/m)$, in the list formats of each index, with warm caches. Top: random lists, searching each value of the short list in the long one. Bottom: lists of subjects and of objects of Wikidata predicates, searching (solid lines) and leaping (dashed lines); \hcltj{} works in the same way in both cases. Lists with fewer than $t$ elements are plain arrays using galloping in \efcltj{} and \hcltj{}.}""")
    out.append("\\label{fig:lists}\n\\end{figure*}")
    open(a.out, "w").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
