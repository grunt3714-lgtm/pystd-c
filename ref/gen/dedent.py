"""Generate textwrap.dedent cases: raw input files, joined by newlines.

dedent on the pinned original treats only ASCII spaces and tabs as
indentation, normalises entirely blank (space/tab-only) lines to empty,
takes the common prefix of the leading whitespace of every line that holds
a non-whitespace character, and removes that prefix from each line. Lines
holding non-ASCII whitespace (e.g. U+00A0) count as content, not indent.
"""
from common import N_CASES, put, rng

INDENTS = [b"", b" ", b"  ", b"   ", b"\t", b"\t ", b" \t", b"  \t",
           b"\xc2\xa0", b" \xc2\xa0", b"\xff", b"  \xff", b"\t\t"]

CONTENTS = [b"a", b"ab", b"", b" ", b"\t", b"x", b"a b", b"\xc2\xa0a",
            b"\xff", b"a\x00b", b"  ", b"a  ", b"\xc2\xa0", b"\xe2\x80\x88x"]

EDGE = [
    b"", b"\n", b" \n ", b"  a\n   b\n  c", b"\ta\n\t\tb", b"   \n  a",
    b"x\n  y", b" \n\ta\n", b"\r\n  a\r\n", b"  a\r\n", b"\t", b" \t ",
    b"  a\n \t b", b"  a  \n b", b"\xc2\xa0a\n  b", b"  \xc2\xa0a\n  b",
    b"   \n", b"\n   ", b" \ta\n\tb", b"  \n  \n  a", b"a\n\n\n  b",
    b"  a\n\tb", b"\t a\n  b", b" \xff x\n  y", b"  a\n   \n  b",
    b"   a\n  \xffb\n", b"\n\n", b"  ", b"  \t  \n  a",
]


def main():
    r = rng()
    n = 0
    for e in EDGE:
        put("c%05d.in" % n, e)
        n += 1
    while n < N_CASES:
        k = r.randint(1, 6)
        lines = []
        for _ in range(k):
            lines.append(r.choice(INDENTS) + r.choice(CONTENTS))
        put("c%05d.in" % n, b"\n".join(lines))
        n += 1


if __name__ == "__main__":
    main()