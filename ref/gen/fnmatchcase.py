"""Generate fnmatch.fnmatchcase cases: <i>.name and <i>.pat per case.

fnmatchcase never raises on the pinned original (it translates the pattern
to a regular expression, sanitising invalid character ranges), but the
translation has sharp edges: an unclosed "[", a leading "]", "!", ranges
that cross backwards, set characters like "^", "&", "~", "|", and "?" that
must match exactly one CHARACTER (which may be several bytes). All of that
is in the edge list below.
"""
from common import N_CASES, rng, write_pair

PCHARS = [b"a", b"b", b"c", b"z", b"0", b"*", b"?", b"[", b"]", b"!",
          b"-", b"\\", b"^", b"&", b"~", b"|", b".", b" ", b"\n", b"\t",
          b"\xff", b"\xc3", b"\xa9", b"\x00"]

EDGE_PATS = [
    b"", b"*", b"**", b"?", b"***", b"?*", b"a", b"abc", b"a*c",
    b"[]]", b"[!]", b"[a-]", b"[-a]", b"[a--z]", b"[c-a]", b"[z-a]",
    b"[[]", b"a[b", b"[\\]", b"[^a]", b"[!a]", b"[a-c]", b"[!-~]",
    b"[abc]", b"[a-cx-z]", b"*a*b", b"a?c", b"[\xff]", b"[!\xff]",
    b"[\xc3\xa9]", b"?[\xc3\xa9]", b"[*]", b"[?]", b"[a*\xc3]", b"[!a-c]",
    b"[--z]", b"[a--]", b"[-]", b"[!-]", b"[]a]", b"[!]a]", b"[a\\]b]",
    b"*?*?", b"a**b", b"\xff*", b"*\xff", b"?[\x00]", b"[a\x00c]",
    b"^a$", b"a|b", b"a~b", b"a&b", b"[^]", b"[!!]", b"[!]]",
]

EDGE_NAMES = [
    b"", b"a", b"abc", b"aaa", b"\xff", b"\xc3\xa9", b"a\xffb",
    b" ", b"\n", b"\t", b"a\nb", b"\x00", b"a\x00b", b"[a]", b"*",
    b"z", b"0", b"ab", b"Ac", b"A", b"~", b"|", b"^", b"&",
]


def _rand_pat(r):
    return bytes(r.choice(PCHARS) for _ in range(r.randint(0, 10)))


def main():
    r = rng()
    cases = []
    for pat in EDGE_PATS:
        cases.append((r.choice(EDGE_NAMES) + (b"x" if r.random() < 0.5 else b""), pat))
        cases.append((pat, pat))
    while len(cases) < N_CASES:
        cases.append((_rand_pat(r) if r.random() < 0.3 else
                      bytes(r.choice([b"a", b"b", b"c", b"z", b"0", b" ",
                                      b"\xff", b"\xc3", b"\xa9", b"\n"])
                            for _ in range(r.randint(0, 8))),
                      _rand_pat(r)))
    write_pair("c", cases[:N_CASES], ".name", ".pat")


if __name__ == "__main__":
    main()