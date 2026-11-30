"""Find keys of one node that land on the same three cells under lin3 (one w-bit mixer per segment).

Usage: python3 -I lin3_dup_check.py <keys_*.bin> <node n> <w> <subtract min: 0|1>
"""
import math, struct, sys
from collections import defaultdict

path, N, w, sub = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4] == '1'
mask, s = (1 << w) - 1, (w + 1) // 2
cs = [(c & mask) | 1 for c in (0x45d9f3b, 0x2c1b3c6d, 0x297a2d39)]


def mix(x, c):
    x = ((x >> s) ^ x) & mask
    x = (x * c) & mask
    x = ((x >> s) ^ x) & mask
    x = (x * c) & mask
    return (x >> s) ^ x


def isp(n):
    return n > 1 and all(n % d for d in range(2, int(n ** 0.5) + 1))


def nextp(x):
    while not isp(x):
        x += 1
    return x


f = open(path, 'rb')
while True:
    h = f.read(4)
    if not h:
        sys.exit('node not found')
    n = struct.unpack('<I', h)[0]
    ys = struct.unpack(f'<{n}I', f.read(4 * n))
    if n == N:
        break
p0 = nextp(max(3, (math.ceil(1.25 * n) + 2) // 3)); p1 = nextp(p0 + 1); p2 = nextp(p1 + 1)
f0 = ys[0] if sub else 0
cells = defaultdict(list)
for y in ys:
    d = y - f0
    cells[(mix(d, cs[0]) % p0, mix(d, cs[1]) % p1, mix(d, cs[2]) % p2)].append(y)
dups = {k: v for k, v in cells.items() if len(v) > 1}
print(f'n={n} w={w} primes=({p0},{p1},{p2}) duplicate edges: {len(dups)} {dups}')
print(f'expected duplicate pairs for independent cells n^2/(2 p0 p1 p2) = {n * n / 2 / (p0 * p1 * p2):.2e}')
