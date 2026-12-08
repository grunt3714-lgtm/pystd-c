"""Generate shlex.quote cases: one raw input file per case.

shlex.quote never raises; the interesting inputs are the ones containing
quotes, backslashes, spaces, newlines, NUL and non-ASCII bytes.
"""
from common import N_CASES, put, rng, rand_bytes

ALPHABET = [b"a", b"b", b" ", b"\t", b"\n", b"\r", b"'", b'"', b"\\",
            b"#", b";", b"|", b"&", b"$", b"`", b"(", b")", b"*", b"?",
            b"<", b">", b"!", b"~", b"\xc3", b"\xa9", b"\xff", b"\x00",
            b"\xe2", b"\x80", b"\xa8"]

EDGE = [
    b"", b"a", b"a b", b"'", b'"', b"a'b", b'a"b', b"a'b\"c",
    b"\n", b"\t", b"a\nb", b"$x", b"`x", b"(x)", b"x|y", b"x&&y",
    b"x;y", b"x#y", b"*", b"?", b"[a]", b"{a}", b"~", b"!",
    b"\xc3\xa9", b"\xff", b"\x00", b"a\x00b", b"\\", b"\\\\",
    b" ", b"  ", b"\r\n", b"'\\''", b'"\\\\"" ', b"-h", b"--x=y",
]


def main():
    r = rng()
    n = 0
    for e in EDGE:
        put("c%05d.in" % n, e)
        n += 1
    while n < N_CASES:
        put("c%05d.in" % n, rand_bytes(r, ALPHABET, maxlen=20))
        n += 1


if __name__ == "__main__":
    main()