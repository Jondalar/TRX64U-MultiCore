#!/usr/bin/env python3
# T330 D6: reference for host/crypto_ecc.v with plain big ints; writes vectors.mem (one record of 50 words per case, hex, 32-bit)
#   word 0: [1:0] op (0 Montgomery, 1 add, 2 sub), [2] size (1 = 384), [5:4] alias (0 distinct, 1 DST=A, 2 DST=B, 3 A and B the same slot),
#           [7] load p and N0 first, [11:8] DST slot, [15:12] A slot, [19:16] B slot
#   words 1-12 A, 13-24 B, 25-36 expected result, 37-48 p, 49 N0 (little-endian words, the words above n are 0)
import random, sys
P256 = 2**256 - 2**224 + 2**192 + 2**96 - 1
P384 = 2**384 - 2**128 - 2**96 + 2**32 - 1
W = 2**32

def n0_of(p):
    return (-pow(p, -1, W)) % W

def mont(a, b, p, n):
    return a * b * pow(2**(32 * n), -1, p) % p

def cios(a, b, p, n, n0):
    # the algorithm the gateware runs, word by word
    aw = [(a >> (32 * k)) & (W - 1) for k in range(n)]
    pw = [(p >> (32 * k)) & (W - 1) for k in range(n)]
    t = [0] * (n + 2)
    for i in range(n):
        bi = (b >> (32 * i)) & (W - 1)
        c = 0
        for j in range(n):
            s = t[j] + aw[j] * bi + c
            t[j], c = s % W, s // W
        s = t[n] + c
        t[n], t[n + 1] = s % W, s // W
        m = t[0] * n0 % W
        s = t[0] + m * pw[0]
        c = s // W
        for j in range(1, n):
            s = t[j] + m * pw[j] + c
            t[j - 1], c = s % W, s // W
        s = t[n] + c
        t[n - 1], c = s % W, s // W
        t[n] = t[n + 1] + c
    r = sum(t[k] << (32 * k) for k in range(n + 1))
    return r - p if r >= p else r

def words(x, n=12):
    return [(x >> (32 * k)) & (W - 1) for k in range(n)]

def cases(rng):
    out = []
    for size, p in ((0, P256), (1, P384)):
        n = 8 + 4 * size
        R = 2**(32 * n) % p
        edge = [0, 1, 2, p - 1, p - 2, W - 1, 2**(32 * n - 1) % p, R, (R * R) % p, (p - 1) // 2, int('ff' * (4 * (n - 1)), 16)]
        edge = [e % p for e in edge]
        first = True
        k = 0
        for op in (0, 1, 2):
            pairs = [(x, y) for x in edge for y in edge]
            pairs += [(rng.randrange(p), rng.randrange(p)) for _ in range(200)]
            for (a, b) in pairs:
                alias = k % 4
                k += 1
                if alias == 3:
                    b = a
                slots = rng.sample(range(15), 3)
                da, sa, sb = slots
                if alias == 1:
                    da = sa
                elif alias == 2:
                    da = sb
                elif alias == 3:
                    sb = sa
                    if da == sa: da = (sa + 1) % 15
                if op == 0:
                    e = mont(a, b, p, n)
                    assert e == cios(a, b, p, n, n0_of(p))
                elif op == 1:
                    e = (a + b) % p
                else:
                    e = (a - b) % p
                hdr = op | (size << 2) | (alias << 4) | ((1 if first else 0) << 7) | (da << 8) | (sa << 12) | (sb << 16)
                first = False
                out.append([hdr] + words(a) + words(b) + words(e) + words(p) + [n0_of(p)])
    return out

if __name__ == '__main__':
    rng = random.Random(330)
    cs = cases(rng)
    with open('vectors.mem', 'w') as f:
        for c in cs:
            for w in c:
                f.write('%08x\n' % w)
    with open('vectors.vh', 'w') as f:
        f.write('localparam NCASES = %d;\n' % len(cs))
    print('ref_ecc: %d cases' % len(cs))
