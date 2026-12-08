"""Regenerate the fixed test cases in tests/cases from the pinned originals.

Poster tool -- run from the repository root inside the project's container
image:

    python3 tests/make_cases.py

For every function it writes the edge cases from ref/gen/<fn>.py as input
files plus their .expected output: what the pinned Python original in
ref/pylib produces, byte for byte, under the output protocol in README.md.
The C library must match these; the differential checks then explore far
beyond them with fresh inputs.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "ref"))
sys.path.insert(0, os.path.join(ROOT, "ref", "gen"))

import stdref  # noqa: E402

CASES = os.path.join(HERE, "cases")

# relpath's original calls abspath(), which reads the process's current
# directory; the fixed cases must be computed, and the driver run (by
# tests/run.sh), with one fixed cwd so the expectations are reproducible.
os.chdir("/")


def emit(fn, suffixes, cases):
    d = os.path.join(CASES, fn)
    os.makedirs(d, exist_ok=True)
    for f in os.listdir(d):
        os.remove(os.path.join(d, f))
    for i, inputs in enumerate(cases):
        stem = "c%05d" % i
        for suf, data in zip(suffixes, inputs):
            with open(os.path.join(d, stem + suf), "wb") as f:
                f.write(data)
        out = stdref.run(fn, inputs)
        with open(os.path.join(d, stem + ".expected"), "wb") as f:
            f.write(out)


def main():
    import dedent
    import fnmatchcase
    import normpath
    import quote
    import relpath
    import shlex_quote
    import shlex_split
    import unquote

    emit("normpath", (".in",), [(e,) for e in normpath.EDGE])
    emit("relpath", (".path", ".start"), relpath.EDGE)
    fncases = []
    for pat in fnmatchcase.EDGE_PATS:
        for name in fnmatchcase.EDGE_NAMES[::6]:
            fncases.append((name, pat))
        fncases.append((pat, pat))
    emit("fnmatchcase", (".name", ".pat"), fncases)
    emit("shlex_split", (".in",), [(e,) for e in shlex_split.EDGE])
    emit("shlex_quote", (".in",), [(e,) for e in shlex_quote.EDGE])
    emit("quote", (".in",), [(e,) for e in quote.EDGE])
    emit("unquote", (".in",), [(e,) for e in unquote.EDGE])
    emit("dedent", (".in",), [(e,) for e in dedent.EDGE])


if __name__ == "__main__":
    main()