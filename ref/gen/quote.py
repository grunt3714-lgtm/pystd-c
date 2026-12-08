"""Generate urllib.parse.quote cases (default safe='/'): raw input files.

quote succeeds only when the input bytes are valid UTF-8 by Python's strict
rules (no overlong forms, no encoded surrogates, nothing above U+10FFFF,
nothing truncated); otherwise it raises UnicodeEncodeError. The edge list
covers both sides of that line, plus the always-safe set and the safe '/'.
"""
from common import N_CASES, put, rng

VALID_PIECES = [
    b"", b"a", b"Z", b"0", b"9", b"_", b".", b"-", b"~", b"/",
    b" ", b"!", b"$", b"&", b"'", b"(", b")", b"*", b"+", b",",
    b";", b"=", b":", b"?", b"@", b"[", b"]", b"%", b"#",
    b"\xc3\xa9",            # U+00E9
    b"\xc2\x80",            # U+0080
    b"\xe6\xbc\xa2",        # U+6F22
    b"\xf0\x9f\x98\x80",    # U+1F600
    b"\xf4\x8f\xbf\xbf",    # U+10FFFF (highest valid)
    b"\x00",
]

INVALID_PIECES = [
    b"\xff", b"\xfe", b"\x80", b"\xbf",          # stray continuation / invalid start
    b"\xc3",                                       # truncated 2-byte
    b"\xc0\xaf", b"\xc1\xbf",                    # overlong
    b"\xe0\x80\x80",                              # overlong 3-byte
    b"\xe0\xa0\x80",                              # valid! (U+0800) -- keep as trap
    b"\xed\xa0\x80", b"\xed\xbf\xbf",            # encoded surrogates
    b"\xf4\x90\x80\x80", b"\xf4\x90\xbf\xbf",   # above U+10FFFF
    b"\xf5", b"\xf8",                             # invalid starts
    b"\xe2\x82",                                  # truncated 3-byte
    b"\xf0\x9f\x98",                              # truncated 4-byte
    b"\xf0\x88\x80",                              # overlong 4-byte
    b"\xc2", b"\xe2\x80",
]


def _build_edges():
    edges = []
    for p in VALID_PIECES:
        edges.append(p)
    for p in INVALID_PIECES:
        edges.append(p)
        edges.append(b"a" + p + b"b")   # error position must not matter, kind must
    edges += [b"a%20b", b"%", b"%%", b"a/b/c", b"http://x/?a=b&c=d",
              b"\xc3\xa9\xc3\xa9", b"~~__--..//"]
    return edges


EDGE = _build_edges()


def main():
    r = rng()
    n = 0
    for e in EDGE:
        put("c%05d.in" % n, e)
        n += 1
    while n < N_CASES:
        k = r.randint(0, 8)
        parts = []
        for _ in range(k):
            if r.random() < 0.25:
                parts.append(r.choice(INVALID_PIECES))
            else:
                parts.append(r.choice(VALID_PIECES))
        put("c%05d.in" % n, b"".join(parts))
        n += 1


if __name__ == "__main__":
    main()