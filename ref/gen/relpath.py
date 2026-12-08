"""Generate posixpath.relpath cases: <i>.path and <i>.start per case.

relpath is called with an explicit start, as the project requires. Note the
original raises ValueError on an empty path -- those cases are here too.
"""
from common import N_CASES, rng, write_pair

TOKENS = [b"a", b"bb", b"abc", b".", b"..", b"", b"...",
          b"\xc3\xa9", b"\xff", b"a\x00b", b" ", b"\t"]

EDGE = [
    (b"", b""), (b"", b"/"), (b"", b"."), (b"/", b""), (b"/", b"/a"),
    (b"a", b""), (b"a", b"."), (b"a/b", b"a"), (b"a/b", b""),
    (b"/a/b/c", b"/a"), (b"/a/b", b"/a/c"), (b"a/../b", b""),
    (b"./a", b""), (b"a", b"b/c"), (b"\xff/a", b"/\xff"),
    (b"a\x00b", b"a"), (b"/a/./b/../c", b"/a/b"), (b"a/b/c", b"/a/b/c"),
    (b"/", b"/"), (b"a/b/c/d", b"a/b/d"), (b"../a", b"../b"),
    (b"/a/b", b"../a"), (b"\xc3\xa9/b", b"\xc3\xa9"), (b"a", b"\xff"),
    (b"//a//b", b"//a"), (b"a/./", b"a"), (b".", b".."), (b"..", b"."),
]


def _rand_path(r):
    k = r.randint(0, 6)
    p = b"/".join(r.choice(TOKENS) for _ in range(k))
    if r.random() < 0.4:
        p = b"/" + p
    return p


def main():
    r = rng()
    cases = list(EDGE)
    while len(cases) < N_CASES:
        cases.append((_rand_path(r), _rand_path(r)))
    write_pair("c", cases[:N_CASES], ".path", ".start")


if __name__ == "__main__":
    main()