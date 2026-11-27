# One random query per template (constant subjects/objects abstracted, predicates kept), fixed seed.
# Usage: python3 sample-templates.py <outdir-of-lsq2bgps> [seed=1]  ->  queries-tmpl.txt, queries-tmpl-src.txt
import random, sys
from collections import defaultdict
out = sys.argv[1]; seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1
qs = open(out + "/queries.txt").read().splitlines()
src = open(out + "/queries-src.txt", encoding="utf-8", errors="surrogateescape").read().splitlines()
def tmpl(q):  # subjects and objects that are constants -> C; predicates kept
    return " . ".join(" ".join(x if (x[0] == "?" or i == 1) else "C" for i, x in enumerate(p.split()))
                      for p in q.split(" . "))
g = defaultdict(list)
for i, q in enumerate(qs):
    if q.strip() != "?v0 ?v1 ?v2": g[tmpl(q)].append(i)
rnd = random.Random(seed)
take = [rnd.choice(g[t]) for t in sorted(g)]; rnd.shuffle(take)
open(out + "/queries-tmpl.txt", "w").writelines(qs[i] + "\n" for i in take)
open(out + "/queries-tmpl-src.txt", "w", encoding="utf-8", errors="surrogateescape").writelines(src[i] + "\n" for i in take)
print(len(take), "queries,", len(g), "templates")
