#!/usr/bin/env python3
"""SPARQL queries of an LSQ dump -> BGP queries over the integer ids of nt2ids.

Usage:
  lbzip2 -dc <lsq-dbpedia-dump> | python3 lsq2bgps.py extract > queries.sparql
  python3 lsq2bgps.py convert <outdir-of-nt2ids> queries.sparql [procs=16] [seed=1] [max=0]

extract: reads N-Triples/N-Quads lines and prints the text of every lsqv:text literal, one query
         per line (newlines escaped as \\n). If it finds none, the dump is in another syntax: send
         the first lines of it.
convert: keeps the SELECT queries whose algebra is just a BGP (possibly under DISTINCT, REDUCED,
         ORDER BY, LIMIT/OFFSET, or a projection), with at least one variable and every constant
         present in the dictionaries; removes duplicates (up to renaming variables), and writes
           <outdir>/queries.txt     one query per line, "?v0 12 ?v1 . ?v1 3 45" (CLTJ format)
           <outdir>/queries-src.txt the original SPARQL of each kept query (same order)
           <outdir>/queries.log     why the other queries were discarded
         With max > 0, a random sample (fixed seed) of max queries is kept.
"""
import random
import re
import sys
from collections import Counter
from multiprocessing import Pool

TEXT = "<http://lsq.aksw.org/vocab#text>"
SKIP = re.compile(r"\b(OPTIONAL|FILTER|UNION|MINUS|SERVICE|GRAPH|VALUES|BIND|GROUP|HAVING|EXISTS)\b", re.I)


def unescape(lit):
    out, i = [], 0
    while i < len(lit):
        c = lit[i]
        if c == "\\" and i + 1 < len(lit):
            n = lit[i + 1]
            if n in "tbnrf\"'\\":
                out.append({"t": "\t", "b": "\b", "n": "\n", "r": "\r", "f": "\f"}.get(n, n)); i += 2; continue
            if n == "u":
                out.append(chr(int(lit[i + 2:i + 6], 16))); i += 6; continue
            if n == "U":
                out.append(chr(int(lit[i + 2:i + 10], 16))); i += 10; continue
        out.append(c); i += 1
    return "".join(out)


def extract():
    n = 0
    for line in sys.stdin:
        k = line.find(TEXT)
        if k < 0:
            continue
        rest = line[k + len(TEXT):].strip()
        if not rest.startswith('"'):
            continue
        j = 1
        while j < len(rest) and not (rest[j] == '"' and rest[j - 1] != "\\"):
            j += 2 if rest[j] == "\\" else 1
        q = unescape(rest[1:j])
        print(q.replace("\\", "\\\\").replace("\n", "\\n"))
        n += 1
    print(f"{n} queries", file=sys.stderr)
    if n == 0:
        print("no lsqv:text found in N-Triples/N-Quads form: send me the first lines of the dump", file=sys.stderr)


def term(t):
    """Term as written by nt2ids (N-Triples syntax), or None if it is a variable."""
    from rdflib import BNode, Literal, URIRef, Variable
    if isinstance(t, Variable):
        return None
    if isinstance(t, BNode):          # a blank node in a query is a variable
        return None
    return t.n3()


def parse(line):
    """-> ('ok', [(s,p,o)...]) with variables as '?name' and constants as N-Triples terms, or
    ('why', None)."""
    from rdflib.plugins.sparql import prepareQuery
    from rdflib import Variable, BNode
    q = line.replace("\\n", "\n").replace("\\\\", "\\")
    if not re.search(r"\bSELECT\b", q, re.I):
        return ("not SELECT", None)
    if SKIP.search(q):
        return ("not a BGP", None)
    try:
        alg = prepareQuery(q).algebra
    except Exception:
        return ("parse error", None)
    node = alg
    while node.name in ("SelectQuery", "Project", "Distinct", "Reduced", "Slice", "OrderBy", "ToMultiSet"):
        node = node.p
    if node.name != "BGP":
        return ("not a BGP", None)
    out = []
    for s, p, o in node.triples:
        tt = []
        for x in (s, p, o):
            if isinstance(x, (Variable, BNode)):
                tt.append("?" + ("b_" if isinstance(x, BNode) else "") + str(x))
            else:
                tt.append(x.n3())
        out.append(tuple(tt))
    if not out:
        return ("empty BGP", None)
    if not any(x.startswith("?") for t in out for x in t):
        return ("no variables", None)
    return ("ok", out)


def load_dict(fn, wanted):
    d = {}
    with open(fn, encoding="utf-8", errors="surrogateescape") as f:
        for line in f:
            i, t = line.rstrip("\n").split("\t", 1)
            if t in wanted:
                d[t] = i
    return d


def convert(outdir, qfile, procs=16, seed=1, mx=0):
    lines = [l.rstrip("\n") for l in open(qfile, encoding="utf-8", errors="surrogateescape")]
    why = Counter()
    with Pool(procs) as pool:
        res = pool.map(parse, lines, chunksize=500)
    bgps = []
    for l, (w, b) in zip(lines, res):
        why[w] += 1
        if b:
            bgps.append((l, b))
    nodes = {x for _, b in bgps for (s, p, o) in b for x in (s, o) if not x.startswith("?")}
    preds = {p for _, b in bgps for (s, p, o) in b if not p.startswith("?")}
    dn = load_dict(outdir + "/nodes.dict", nodes)
    dp = load_dict(outdir + "/preds.dict", preds)
    seen, kept = set(), []
    for l, b in bgps:
        if any(not x.startswith("?") and x not in dn for t in b for x in (t[0], t[2])) or \
           any(not t[1].startswith("?") and t[1] not in dp for t in b):
            why["constant not in the data"] += 1
            continue
        ren = {}
        def m(x, d):
            if x.startswith("?"):
                return ren.setdefault(x, f"?v{len(ren)}")
            return d[x]
        q = " . ".join(f"{m(s, dn)} {m(p, dp)} {m(o, dn)}" for s, p, o in b)
        if q in seen:
            why["duplicate"] += 1
            continue
        seen.add(q)
        kept.append((q, l))
    if mx and len(kept) > mx:
        random.Random(seed).shuffle(kept)
        kept = kept[:mx]
    with open(outdir + "/queries.txt", "w") as f:
        f.writelines(q + "\n" for q, _ in kept)
    with open(outdir + "/queries-src.txt", "w", encoding="utf-8", errors="surrogateescape") as f:
        f.writelines(l + "\n" for _, l in kept)
    with open(outdir + "/queries.log", "w") as f:
        for w, c in why.most_common():
            f.write(f"{c}\t{w}\n")
        f.write(f"{len(kept)}\tkept\n")
        f.write("patterns per kept query: " + str(sorted(Counter(q.count(" . ") + 1 for q, _ in kept).items())) + "\n")
    print(open(outdir + "/queries.log").read())


if __name__ == "__main__":
    if len(sys.argv) >= 2 and sys.argv[1] == "extract":
        extract()
    elif len(sys.argv) >= 4 and sys.argv[1] == "convert":
        a = sys.argv[2:] + [None] * 5
        convert(a[0], a[1], int(a[2] or 16), int(a[3] or 1), int(a[4] or 0))
    else:
        print(__doc__)
        sys.exit(1)
