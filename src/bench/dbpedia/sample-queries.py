import random, sys
out, spec = sys.argv[1], sys.argv[2]; seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1
qs = open(out + "/queries.txt").read().splitlines()
src = open(out + "/queries-src.txt", encoding="utf-8", errors="surrogateescape").read().splitlines()
rnd = random.Random(seed); take = []
for item in spec.split(","):
    k, n = item.split(":")
    lo, hi = (int(k[:-1]), 10**9) if k.endswith("+") else (int(k), int(k))
    g = [i for i, q in enumerate(qs) if lo <= q.count(" . ") + 1 <= hi]; rnd.shuffle(g)
    sel = g if n == "all" else g[:int(n)]; print(k, len(g), "available,", len(sel), "taken"); take += sel
rnd.shuffle(take)
open(out + "/queries-sample.txt", "w").writelines(qs[i] + "\n" for i in take)
open(out + "/queries-sample-src.txt", "w", encoding="utf-8", errors="surrogateescape").writelines(src[i] + "\n" for i in take)
print(len(take), "queries")
