#!/usr/bin/env python3
# framecmp.py LOG LOG [LOG LOG ...]: compares the frames of two builds' runs
# with -framehash (run.sh's logs), pair by pair: the last frame of each tic,
# since how many the melt between screens takes depends on the time. Two
# builds, or one with and without strips (TTRAM, run.sh), can differ by a
# pixel in a few frames: the row above a short texture's top is read past the
# texture's end, from whatever is there.
import re, sys

def frames(f):
    t = open(f, errors="replace").read()
    return dict(re.findall(r"^FH (\d+) ([0-9a-f]{8})", t, re.M))

bad = 0
a = sys.argv[1:]
for x, y in zip(a[::2], a[1::2]):
    p, q = frames(x), frames(y)
    d = [t for t in p if p[t] != q.get(t)]
    print("%s: %d and %d tics, %d differ%s" % (x.split("/")[-2], len(p), len(q),
          len(d), " (" + " ".join(d[:12]) + ")" if d else ""))
    bad += bool(d) or len(p) != len(q) or not p
sys.exit(bad != 0)
