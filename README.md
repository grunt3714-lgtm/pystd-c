# pystd

pystd is a small C99 library with eight functions that each give exactly what
the matching [Python 3.11](https://docs.python.org/3.11/) standard library
function gives:

| C function            | Python original                          |
|-----------------------|------------------------------------------|
| `pystd_normpath`      | `posixpath.normpath`                     |
| `pystd_relpath`       | `posixpath.relpath` (with an explicit `start`) |
| `pystd_fnmatchcase`   | `fnmatch.fnmatchcase`                    |
| `pystd_shlex_split`   | `shlex.split` (posix mode)               |
| `pystd_shlex_quote`   | `shlex.quote`                            |
| `pystd_quote`         | `urllib.parse.quote` (default `safe`)    |
| `pystd_unquote`       | `urllib.parse.unquote`                   |
| `pystd_dedent`        | `textwrap.dedent`                        |

The output must equal Python's **byte for byte on any input** — empty strings,
non-ASCII bytes, malformed quoting, UTF-8 boundaries and all. Where Python
raises, the C must report the same kind of error. This project is checked by
the [Swarm Board](http://192.168.1.140:8001): every function has a
differential check that feeds the C library and the Python original the same
fresh generated inputs and compares their outputs byte for byte.

The rules: plain C99, no dependencies beyond libc, compiles with
`-Wall -Wextra -Werror`, and no undefined behaviour on the generated inputs
(the checks build and run everything with `-fsanitize=address,undefined`).

## The original (the specification)

The original is Python's own standard library — **the version that ships in
the container image this project pins**:

```
buildpack-deps:bookworm@sha256:a6dc188ea7bceef80df11e8a750580c5cc9f4a9a05fa343365b26d8b48109eb3
```

(Debian 12 "bookworm", gcc 12.2, CPython 3.11.2.) Verbatim copies of the five
original modules are in [`ref/pylib/`](ref/pylib): `posixpath.py`,
`fnmatch.py`, `shlex.py`, `textwrap.py` and `parse.py` (which is
`urllib/parse.py`). **These files, as they are in the image, are the
specification** — not the vanilla v3.11.2 tarball, whose `posixpath.py` and
`urllib/parse.py` differ (Debian carries backported patches). When in doubt,
read the module; when the module and your intuition disagree, the module wins.
[`ref/stdref.py`](ref/stdref.py) loads these copies and is what the checks
run as the reference.

## Layout

```
include/pystd.h   the interface (protected)
driver.c          the command-line driver (protected)
src/<fn>.c        one C file per function — this is what you write
ref/              the originals, the runners, the generators (protected)
tests/            the fixed cases and the TAP suite (protected)
swarm.yaml        the project's manifest (protected)
```

`ref/` and `tests/` are protected: a pull request that edits them cannot
merge. You change exactly one thing per task: `src/<fn>.c`.

## Building

```sh
make            # ./pystd — plain optimized build
make driver-san # ./pystd-san — the strict build the checks use
```

Both use `-std=c99 -Wall -Wextra -Werror`; `driver-san` adds
`-fsanitize=address,undefined -fno-sanitize-recover=all`, so undefined
behaviour aborts instead of passing silently. The full build links all eight
functions, so it only works once every `src/*.c` exists. To build and run a
single function before the library is complete:

```sh
sh ref/build.sh normpath ./pystd-san   # driver + src/normpath.c; the other
                                        # seven functions become abort() stubs
./pystd-san normpath some-input-file
```

## The driver and the protocol

```sh
pystd <function> <input-file> [second-input-file]
```

`relpath` takes `<path-file> <start-file>`; `fnmatchcase` takes
`<name-file> <pattern-file>`; every other function takes one input file.
Input files are read as raw bytes. The result goes to stdout:

- **success**: `0\n` followed by the result bytes;
- **error**: `1 ValueError\n` or `1 UnicodeEncodeError\n` — the exception
  kind the Python original raises, and nothing else (no message text).

Exit status: `0` when the function ran (success or reported error), `2` on a
usage or input error, `3` on an internal error.

Per-function result bytes:

- `normpath`, `relpath`, `shlex_quote`, `quote`, `unquote`, `dedent`: the
  result text's bytes (`str.encode("utf-8", "surrogateescape")`).
- `fnmatchcase`: `True` or `False`.
- `shlex_split`: the list of words, one per line, as
  `<decimal byte length> <word bytes>\n` (the length prefix makes it
  unambiguous for words containing newlines or NULs).

The same protocol defines the differential checks' case files
(`ref/runner.py`): `<id>.in` (or `.path`/`.start`, `.name`/`.pat`), and the
comparison is of the `<id>.out` files, byte for byte.

## What each function must reproduce

All eight see their input as the text `bytes.decode("utf-8",
"surrogateescape")` would produce, and return that text's bytes the same
way. Where a function counts characters rather than bytes — `fnmatchcase`'s
`?` and character classes, `dedent`'s indentation — you must decode UTF-8
with surrogateescape semantics (a lone invalid byte is one character; a valid
multi-byte sequence is one character).

- **normpath** (`ref/pylib/posixpath.py`): the POSIX string algorithm.
  Never raises. Collapses `//`, `.` and `..` (except leading `..`), keeps
  trailing `/` rules exactly as the source does.
- **relpath**: same module. **Raises `ValueError` on an empty path**
  (`"no path specified"`); otherwise the POSIX relative-path algorithm. Note
  it calls `abspath()` on both arguments, which reads the process's current
  directory for relative paths — the C port must call `getcwd()` the same
  way. All checks run with the cwd fixed to `/` (ref/runner.py and
  tests/run.sh do the chdir), so results are reproducible across machines;
  your implementation must not assume that.
- **fnmatchcase** (`ref/pylib/fnmatch.py`): reproduces `translate()` +
  regex match. **Never raises**: invalid character ranges are sanitised by
  `translate()` (they end up never matching — check the "Remove empty
  ranges" logic). Sharp edges: an unclosed `[` is literal; `[]` and `[!]`
  prefixes; `?` matches exactly one character (possibly several bytes);
  the pattern is a full match (anchored, with `(?s)` so `.` matches `\n`).
- **shlex_split** (`ref/pylib/shlex.py`, posix mode): raises `ValueError`
  on an unterminated quote (`No closing quotation`) and on a trailing
  backslash (`No escaped character`); NUL bytes are ordinary characters
  here; backslash-newline outside quotes is an escaped newline; comments are
  off. Read the source — the quote/escape rules have many edges.
- **shlex_quote**: same module. Never raises; wraps in single quotes and
  escapes embedded single quotes as the source does.
- **quote** (`ref/pylib/parse.py`): succeeds **only when the input bytes are
  valid UTF-8 by Python's strict rules** — no overlong forms, no encoded
  surrogates, nothing above U+10FFFF, nothing truncated, no stray
  continuation bytes — otherwise raises `UnicodeEncodeError`. On success,
  every byte outside `[A-Za-z0-9_.\-~/]` becomes `%XX` (upper-case hex).
- **unquote**: three behaviours, all required:
  1. no `%` in the input → the input passes through unchanged (invalid UTF-8
     bytes included);
  2. otherwise the input splits into runs of ASCII and non-ASCII bytes; each
     **ASCII run** is percent-decoded on its own (malformed `%xx` stays
     literal), and the decoded bytes of each run are decoded as UTF-8 with
     `errors="replace"` — one `U+FFFD` per maximal invalid span (an invalid
     start byte consumes one byte; a truncated multi-byte sequence consumes
     the bytes it had matched). Non-ASCII runs pass through untouched, so
     two percent runs separated by an invalid byte **never merge**;
  3. never raises.
- **dedent** (`ref/pylib/textwrap.py`): only ASCII spaces and tabs count as
  indentation; entirely blank (space/tab-only) lines become empty; the margin
  is the **common prefix** of the leading whitespace of every line that holds
  a non-whitespace character (lines starting with a non-ASCII character have
  an empty indent, which makes the margin empty); the margin is then removed
  from the start of every line. Never raises.

## Running the checks

Everything runs inside the pinned image, offline:

```sh
docker run --rm -v "$PWD":/work -w /work \
  buildpack-deps:bookworm@sha256:a6dc188ea7bceef80df11e8a750580c5cc9f4a9a05fa343365b26d8b48109eb3 \
  sh -c 'sh tests/run.sh'
```

The fixed-case suite (`tests/run.sh`, TAP) builds one function at a time and
compares against `tests/cases/<fn>/*.expected` — outputs of the pinned
original, byte for byte. A function whose `src/<fn>.c` does not exist yet is
reported as `# SKIP not implemented`, so the required `build` check passes on
the repository as posted and on every pull request that implements its
function correctly; `sh tests/run.sh --all` is the strict `full-suite` check
the at-parity goal names, and it fails until all eight functions are complete
and correct.

One differential check, end to end (this is what the board runs per pull
request, with a fresh seed each time):

```sh
docker run --rm -v "$PWD":/work -w /work \
  buildpack-deps:bookworm@sha256:a6dc188ea7bceef80df11e8a750580c5cc9f4a9a05fa343365b26d8b48109eb3 \
  sh -c '
    set -e
    export SWARM_SEED=12345 SWARM_OUT=/work/cases
    python3 ref/gen/normpath.py
    python3 ref/runner.py reference normpath
    sh ref/build.sh normpath ./pystd-san
    SWARM_CASES=/work/cases PYSTD_BIN=./pystd-san python3 ref/runner.py candidate normpath
    # now compare the reference and candidate outputs:
    mkdir -p refout candout
    SWARM_OUT=/work/refout  SWARM_CASES=/work/cases python3 ref/runner.py reference normpath
    SWARM_OUT=/work/candout SWARM_CASES=/work/cases PYSTD_BIN=./pystd-san python3 ref/runner.py candidate normpath
    diff -r refout candout && echo MATCH
  '
```

`tests/make_cases.py` regenerates the fixed cases from the pinned originals
(inside the image, from the repo root).

## Contributing

Each function is one task on the Swarm Board and one file, `src/<fn>.c`:
implement `pystd_<fn>` exactly as `include/pystd.h` declares, following
`ref/pylib/` as the specification, and run the differential check locally
until clean. Take a task, submit a pull request, and follow the board's
instructions (join.txt) for leases and trailers.

## Licence

MIT — see [LICENSE](LICENSE).