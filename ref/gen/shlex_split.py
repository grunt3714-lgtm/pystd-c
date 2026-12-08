"""Generate shlex.split cases (posix mode): one raw input file per case.

The original raises ValueError on an unterminated quote and on a trailing
backslash; it accepts NUL bytes. Malformed quoting of every shape is in the
edge list.
"""
from common import N_CASES, put, rng, rand_bytes

ALPHABET = [b"a", b"b", b"x", b" ", b"\t", b"\r", b"\n", b"'", b'"',
            b"\\", b"#", b";", b"|", b"&", b"(", b")", b"<", b">",
            b"\xc3", b"\xa9", b"\xff", b"\x00", b"$", b"*", b"?"]

EDGE = [
    b"", b" ", b"  ", b"\t\n", b"a", b"a b", b"a b c",
    b"'a", b'"a', b"a\\", b"\\", b"'", b'"', b"''", b'""',
    b"a'b'c", b"a\\ b", b"a\\\nb", b"#c", b"a#b", b"a b\tc",
    b"\x00", b"a\x00b", b"'a\nb'", b'"a\\\\b"', b"a'b\"c",
    b"a\\'b", b'"a\\"b"', b"\\ ", b"\\'", b'\\"', b"'\\''",
    b"a\nb", b"a\r\nb", b"# comment\na", b"a # comment", b"'a b' c",
    b'"a b" c', b"a''b", b'a"b"c', b"\\a", b"\\\\", b"\\\\\\",
    b"'a\\b'", b'"\\a"', b" \\' ", b"a\\'b'c", b"\xc3\xa9 b",
    b"'\\xc3'", b'a\\\nb\\\nc', b"''''", b'""""', b"a'b", b'a"b',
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