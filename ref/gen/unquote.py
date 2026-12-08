"""Generate urllib.parse.unquote cases: raw input files.

unquote has three behaviours that must all be reproduced:
  - no '%' in the input: the input passes through unchanged (even invalid
    UTF-8 bytes);
  - with '%': the input is split into runs of ASCII and non-ASCII bytes;
    each ASCII run is percent-decoded on its own, and the decoded bytes of
    each run are decoded as UTF-8 with errors='replace' (one U+FFFD per
    maximal invalid span); non-ASCII runs pass through untouched, so two
    percent runs separated by an invalid byte never merge;
  - malformed '%' sequences stay literal.
"""
from common import N_CASES, put, rng, rand_bytes

TOKENS = [
    b"%41", b"%FF", b"%ff", b"%2f", b"%25", b"%", b"%%41", b"%4", b"%zz",
    b"%2", b"a", b"b", b" ", b"\xff", b"\xc3\xa9", b"\xc3", b"\x80",
    b"%C3%A9", b"%E2%82%AC", b"%E2%82", b"%28", b"%29", b"\xe2\x82",
    b"%C3", b"%A9", b"\x00", b"%00", b"%C2%80", b"%ED%A0%80", b"%F5",
    b"%C0%AF", b"%E0%80%80", b"%F0%9F%98", b"\xe6\xbc\xa2",
]

EDGE = [
    b"", b"%", b"%4", b"%zz", b"%FF", b"%ff", b"%C3%A9", b"%E2%82%AC",
    b"%E2%82", b"%C0%AF", b"%ED%A0%80", b"%F5", b"%80", b"a%FFb",
    b"%C3%28", b"%2F", b"%%41", b"%41%42", b"\xff", b"\xc3\xa9",
    b"%\xff", b"\xff%41", b"%C3%A9\xff%41", b"a%41", b"%41a",
    b"%C3" + b"\xff" + b"%A9", b"%E2%82" + b"\xff" + b"%AC",
    b"%41\x00%42", b"%00", b"a b%20c", b"%7e%5f", b"%2D%2E",
]


def main():
    r = rng()
    n = 0
    for e in EDGE:
        put("c%05d.in" % n, e)
        n += 1
    while n < N_CASES:
        k = r.randint(0, 8)
        put("c%05d.in" % n, b"".join(r.choice(TOKENS) for _ in range(k)))
        n += 1


if __name__ == "__main__":
    main()