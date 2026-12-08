"""Shared helpers for the pystd case generators.

Each generator writes case files to $SWARM_OUT (falling back to the current
directory) and takes its randomness from $SWARM_SEED. Case file suffixes are
those ref/runner.py expects; see README.md, "The protocol".

The generators mix hand-picked edge cases (empty inputs, non-ASCII bytes,
malformed quoting, UTF-8 boundaries) with seeded random inputs, so a fresh
run of the differential check explores inputs a fixed test file cannot be
tuned to.
"""
import os
import random

N_CASES = 200


def out_dir():
    return os.environ.get("SWARM_OUT") or "."


def rng():
    s = os.environ.get("SWARM_SEED", "0")
    try:
        seed = int(s)
    except ValueError:
        seed = abs(hash(s)) % (2 ** 32)
    return random.Random(seed)


def put(name, data):
    d = out_dir()
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, name), "wb") as f:
        f.write(data)


def write_one(fn_stem, cases):
    """cases: list of bytes -> <i>.in files"""
    for i, data in enumerate(cases):
        put("%s%05d.in" % (fn_stem, i), data)


def write_pair(fn_stem, cases, suf_a, suf_b):
    """cases: list of (bytes, bytes) -> <i><suf_a>/<i><suf_b> files"""
    for i, (a, b) in enumerate(cases):
        put("%s%05d%s" % (fn_stem, i, suf_a), a)
        put("%s%05d%s" % (fn_stem, i, suf_b), b)


def rand_bytes(r, alphabet, maxlen=24):
    n = r.randint(0, maxlen)
    return bytes(r.choice(alphabet) for _ in range(n))