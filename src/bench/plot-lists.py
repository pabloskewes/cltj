#!/usr/bin/env python3
"""pgfplots figure from the CSV(s) of bench-lists.

Usage: plot-lists.py <csv> [<csv> ...] [--out fig-lists.tex] [--ms 4,8,12,16]
                     [--rows random:search,triples:leap] [--cost warm|cold]

A grid of small panels: one row per (source, mode) in --rows, one column per m = 2^k in --ms.
Each panel has x = log2(n), y = ns per element of the short list (log scale), one curve per
format.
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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("csv", nargs="+")
    ap.add_argument("--out", default="fig-lists.tex")
    ap.add_argument("--ms", default="4,8,12,16")
    ap.add_argument("--rows", default="random:search,triples:leap")
    ap.add_argument("--cost", default="warm", choices=["warm", "cold"])
    a = ap.parse_args()
    ms = [int(x) for x in a.ms.split(",")]
    rows = [tuple(r.split(":")) for r in a.rows.split(",")]
    D = defaultdict(list)  # (source, mode, fmt, km) -> [(kn, y)]
    for fn in a.csv:
        for r in csv.DictReader(open(fn)):
            km, kn = int(r["km"]), int(r["kn"])
            if km in ms and kn > km:
                D[(r["source"], r["mode"], r["format"], km)].append((kn, float(r[a.cost + "_ns_per_elem"])))
    common = ("width=0.27\\textwidth, height=3.9cm, ymode=log, tick label style={font=\\tiny},"
              " label style={font=\\scriptsize}, title style={font=\\scriptsize}, grid=major,"
              " grid style={gray!20}, xmin=9.5, xmax=24.5, xtick={10,14,18,22}, log ticks with fixed point")
    out = ["\\begin{figure*}[t]", "\\centering"]
    for ri, (src, mode) in enumerate(rows):
        for ci, km in enumerate(ms):
            opts = [common, f"title={{{SRC.get(src, src)}, {MODE.get(mode, mode)}, $m=2^{{{km}}}$}}"]
            if ri == len(rows) - 1:
                opts.append("xlabel={$\\log_2 n$}")
            if ci == 0:
                opts.append("ylabel={ns per element}")
            if ri == 0 and ci == 0:
                opts.append("legend to name=listslegend, legend columns=4, legend style={font=\\scriptsize, draw=none}")
            out.append("\\begin{tikzpicture}\\begin{axis}[" + ", ".join(opts) + "]")
            for f, name, col, mk in FMT:
                pts = sorted(D.get((src, mode, f, km), []))
                if pts:
                    out.append(f"\\addplot[{col}, mark={mk}, mark size=1pt] coordinates {{"
                               + " ".join(f"({kn},{y:.2f})" for kn, y in pts) + "};")
                    if ri == 0 and ci == 0:
                        out.append(f"\\addlegendentry{{{name}}}")
            out.append("\\end{axis}\\end{tikzpicture}" + ("\\hfill" if ci < len(ms) - 1 else "\\\\[1mm]"))
    out.append("\\ref{listslegend}")
    out.append("\\caption{Time per element of the short list to intersect a list of length $m$ with a list of "
               "length $n \\ge t$, in the list formats of each index (" + a.cost + " caches). "
               "Lists with fewer than $t=1024$ elements are plain arrays with galloping in \\efcltj{} and \\hcltj{}.}")
    out.append("\\label{fig:lists}\n\\end{figure*}")
    open(a.out, "w").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
