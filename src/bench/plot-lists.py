#!/usr/bin/env python3
"""pgfplots figure(s) from the CSV of bench-lists.

Usage: plot-lists.py <csv> [<csv> ...] [--out fig-lists.tex] [--ms 4,10,16] [--cost warm|cold]

One panel per (source, mode): x = log2(n), y = ns per element of the short list (log scale);
one color per format and one line style per m = 2^k (only the k given in --ms).
"""
import argparse
import csv
from collections import defaultdict

FMT = [("plain-bin", "\\cltj{} (binary)", "gray"), ("plain-gal", "\\cltj{}", "orange!90!black"),
       ("ef", "\\efcltj{}", "teal"), ("hash", "\\hcltj{}", "red")]
STY = ["solid", "dashed", "dotted", "dashdotted"]
MARK = ["*", "square*", "triangle*", "diamond*"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("csv", nargs="+")
    ap.add_argument("--out", default="fig-lists.tex")
    ap.add_argument("--ms", default="4,10,16")
    ap.add_argument("--cost", default="cold", choices=["warm", "cold"])
    a = ap.parse_args()
    ms = [int(x) for x in a.ms.split(",")]
    D = defaultdict(dict)  # (source, mode) -> (fmt, km) -> [(kn, y)]
    for fn in a.csv:
        for r in csv.DictReader(open(fn)):
            km, kn = int(r["km"]), int(r["kn"])
            if km not in ms or kn <= km:
                continue
            y = float(r[a.cost + "_ns_per_elem"])
            D[(r["source"], r["mode"])].setdefault((r["format"], km), []).append((kn, y))
    panels = sorted(D, key=lambda k: (k[1] != "search", k[0] != "random"))
    out = ["\\begin{figure*}[t]", "\\centering"]
    for pi, key in enumerate(panels):
        src, mode = key
        title = f"{'Random lists' if src == 'random' else 'Wikidata lists'}, {'search' if mode == 'search' else 'leapfrog'}"
        out.append("\\begin{tikzpicture}\n\\begin{semilogyaxis}[width=0.5\\textwidth, height=5cm,"
                   f" title={{{title}}}, title style={{font=\\small}},\n"
                   "  xlabel={$\\log_2 n$}, ylabel={ns per element of the short list},"
                   " tick label style={font=\\scriptsize}, label style={font=\\small}, grid=major, grid style={gray!20}"
                   + (", legend style={font=\\tiny, at={(0.02,0.98)}, anchor=north west}, legend columns=2" if pi == 0 else "")
                   + "]")
        for fi, (f, name, col) in enumerate(FMT):
            for mi, km in enumerate(ms):
                pts = sorted(D[key].get((f, km), []))
                if not pts:
                    continue
                coords = " ".join(f"({kn},{y:.2f})" for kn, y in pts)
                out.append(f"\\addplot[{col}, {STY[mi % len(STY)]}, mark={MARK[fi]}, mark size=1.1pt] coordinates {{{coords}}};")
                if pi == 0:
                    out.append(f"\\addlegendentry{{{name}, $m=2^{{{km}}}$}}")
        out.append("\\end{semilogyaxis}\n\\end{tikzpicture}" + ("\\hfill" if pi % 2 == 0 else "\\\\[2mm]"))
    out.append("\\caption{Time per element of the short list to intersect a list of length $m$ with one "
               "of length $n \\ge t$, for several $m$, in the formats of each index ("
               + a.cost + " caches).}")
    out.append("\\label{fig:lists}\n\\end{figure*}")
    open(a.out, "w").write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
