"""Generate posixpath.normpath cases: one raw input file per case (<i>.in)."""
from common import N_CASES, put, rng, rand_bytes

# Path components used for random inputs. Includes non-ASCII bytes, a NUL
# byte, spaces and dots of every shape.
TOKENS = [b"a", b"bb", b"abc", b".", b"..", b"", b"...", b"....",
          b"\xc3\xa9", b"\xff", b"a\x00b", b" ", b"\t", b"a b", b"-"]

EDGE = [
    b"", b"/", b"//", b"///", b".", b"..", b"a", b"/a", b"a/", b"a//b",
    b"a/./b", b"a/../b", b"a/b/..", b"a/b/c/../..", b"../a", b"./.",
    b"a/..", b"/../a", b"//a//b//", b"a/../../b", b"....", b".../",
    b".hidden", b"a\xc3\xa9", b"\xff\xfe", b"a\x00b", b"/a\x00",
    b"a/b/.", b"a/b/./", b"a/b/../", b"a//", b"a/ ", b" a", b"a/\tb",
    b"/a/b/c/../../d", b"a/./././b", b"/..", b"a/../..", b"a/..//",
    b"//../a", b".//", b"..//", b"a/./../..", b"\xc3\xa9/\xff/..",
]


def main():
    r = rng()
    n = 0
    for e in EDGE:
        put("c%05d.in" % n, e)
        n += 1
    while n < N_CASES:
        k = r.randint(0, 9)
        path = b"/".join(rand_bytes(r, [b"a", b".", b"..", b"", b"\xff", b" "])
                         if r.random() < 0.1 else r.choice(TOKENS)
                         for _ in range(k))
        if r.random() < 0.3:
            path = b"/" + path
        put("c%05d.in" % n, path)
        n += 1


if __name__ == "__main__":
    main()