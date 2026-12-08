#!/bin/sh
# TAP tests for pystd.  Run from anywhere:  sh tests/run.sh [--all]
#
#   1        every C file under src/ compiles with -std=c99 -Wall -Wextra
#            -Werror (and the sanitizers)
#   2        no C file includes anything but libc / the project's own header
#   3..10    each function, through the driver, matches the pinned original
#            on the fixed cases in tests/cases (expected output = the
#            original's, under the protocol in README.md)
#   11       src/ holds exactly one C file per function, no more, no less
#   12       the complete driver links and runs
#
# Default mode is for the required build check, which every pull request
# must pass from the first one: a function whose src/<fn>.c does not exist
# yet is reported as "ok ... # SKIP not implemented", never as a failure.
# A function that DOES have a source file is built and run for real, so a
# broken or wrong implementation fails its PR.
#
# --all is the strict mode (the full-suite check and the at-parity goal):
# every function must exist and pass, and the layout and full-driver tests
# are enforced. It fails until all eight functions are implemented.
#
# Tests 3..10 build one function at a time (ref/build.sh stubs the others
# with abort()), so a correct single-function build is reported accurately
# even before the whole library is complete.
set -u
cd "$(dirname "$0")/.." || exit 1

ALL=0
[ "${1:-}" = "--all" ] && ALL=1

FNS="normpath relpath fnmatchcase shlex_split shlex_quote quote unquote dedent"
SRC_FILES="dedent.c fnmatchcase.c normpath.c quote.c relpath.c shlex_quote.c shlex_split.c unquote.c"
CC=${CC:-cc}
STRICT="-std=c99 -Wall -Wextra -Werror"
SAN="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

echo "1..12"
fail=0

note() { printf '# %s\n' "$1"; }

# --- 1: every existing C file compiles cleanly ----------------------------
t=1
srcs=$(ls src/*.c 2>/dev/null)
if [ -z "$srcs" ] && [ "$ALL" != 1 ]; then
    echo "ok $t - every C file under src/ compiles with -std=c99 -Wall -Wextra -Werror # SKIP no C files under src/ yet"
else
    ok=1
    if [ -z "$srcs" ]; then
        note "no C files under src/ yet"
        ok=0
    fi
    for f in $srcs; do
        if ! timeout 300 $CC $STRICT $SAN -Iinclude -c "$f" -o "$tmp/x.o" 2>"$tmp/err"; then
            ok=0
            note "$f failed to compile:"
            sed 's/^/#   /' "$tmp/err"
        fi
    done
    if [ "$ok" = 1 ]; then
        echo "ok $t - every C file under src/ compiles with -std=c99 -Wall -Wextra -Werror"
    else
        echo "not ok $t - every C file under src/ compiles cleanly"
        fail=$((fail + 1))
    fi
fi

# --- 2: libc-only includes ------------------------------------------------
t=2
if sh ref/check_includes.sh driver.c include/pystd.h $srcs 2>"$tmp/err"; then
    echo "ok $t - C files include only libc and pystd.h"
else
    echo "not ok $t - C files include only libc and pystd.h"
    sed 's/^/#   /' "$tmp/err"
    fail=$((fail + 1))
fi

# --- 3..10: each function against its fixed cases -------------------------
for fn in $FNS; do
    t=$((t + 1))
    name="pystd $fn matches the pinned original on the fixed cases"
    if [ ! -f "src/$fn.c" ]; then
        if [ "$ALL" = 1 ]; then
            echo "not ok $t - $name"
            note "src/$fn.c does not exist"
            fail=$((fail + 1))
        else
            echo "ok $t - $name # SKIP src/$fn.c not implemented"
        fi
        continue
    fi
    case "$fn" in
        relpath)     sufs=".path .start" ;;
        fnmatchcase) sufs=".name .pat" ;;
        *)           sufs=".in" ;;
    esac
    bin="$tmp/pystd-san-$fn"
    if ! timeout 300 sh ref/build.sh "$fn" "$bin" 2>"$tmp/err"; then
        echo "not ok $t - $name"
        sed 's/^/#   /' "$tmp/err"
        fail=$((fail + 1))
        continue
    fi
    bad=0
    n=0
    for first in $sufs; do
        for inp in tests/cases/$fn/*"$first"; do
            [ -f "$inp" ] || continue
            stem=${inp%"$first"}
            n=$((n + 1))
            # The driver runs with cwd fixed to "/", like ref/runner.py:
            # relpath's original reads the cwd through abspath(). The case
            # paths must therefore be absolute.
            stem="$PWD/$stem"
            case "$fn" in
                relpath)
                    run_bin() { (cd / && timeout 60 "$bin" "$fn" "$stem.path" "$stem.start"); }
                    ;;
                fnmatchcase)
                    run_bin() { (cd / && timeout 60 "$bin" "$fn" "$stem.name" "$stem.pat"); }
                    ;;
                *)
                    run_bin() { (cd / && timeout 60 "$bin" "$fn" "$stem.in"); }
                    ;;
            esac
            if ! run_bin > "$tmp/out" 2>"$tmp/err"; then
                bad=1
                note "$fn case $(basename "$stem"): driver failed:"
                sed 's/^/#   /' "$tmp/err"
                continue
            fi
            if ! cmp -s "$tmp/out" "$stem.expected"; then
                bad=1
                note "$fn case $(basename "$stem"): output differs from the pinned original"
            fi
        done
    done
    if [ "$n" = 0 ]; then
        bad=1
        note "no fixed cases found under tests/cases/$fn"
    fi
    if [ "$bad" = 0 ]; then
        echo "ok $t - $name ($n cases)"
    else
        echo "not ok $t - $name"
        fail=$((fail + 1))
    fi
done

# --- 11: layout ------------------------------------------------------------
t=11
actual=$(ls src/ 2>/dev/null | sort | tr '\n' ' ')
want=$(echo "$SRC_FILES" | tr ' ' '\n' | sort | tr '\n' ' ')
if [ "$actual" != "$want" ] && [ "$ALL" != 1 ]; then
    have=$(ls src/*.c 2>/dev/null | wc -l)
    echo "ok $t - src/ holds exactly one C file per function # SKIP src/ incomplete ($have of 8)"
elif [ "$actual" = "$want" ]; then
    echo "ok $t - src/ holds exactly one C file per function"
else
    echo "not ok $t - src/ holds exactly one C file per function"
    note "expected: $want"
    note "found:    $actual"
    fail=$((fail + 1))
fi

# --- 12: the complete driver links and runs --------------------------------
t=12
if [ "$actual" != "$want" ]; then
    if [ "$ALL" = 1 ]; then
        echo "not ok $t - the complete driver links and runs"
        note "src/ is incomplete (see test 11)"
        fail=$((fail + 1))
    else
        echo "ok $t - the complete driver links and runs # SKIP src/ incomplete (see test 11)"
    fi
else
    if timeout 300 $CC $STRICT $SAN -Iinclude driver.c src/*.c -o "$tmp/full" 2>"$tmp/err"; then
        printf 'a//b' > "$tmp/in"
        if (cd / && timeout 60 "$tmp/full" normpath "$tmp/in") > "$tmp/out" 2>"$tmp/err" \
           && [ "$(cat "$tmp/out")" = "0
a/b" ]; then
            echo "ok $t - the complete driver links and runs"
        else
            echo "not ok $t - the complete driver links and runs"
            note "smoke test failed:"
            sed 's/^/#   /' "$tmp/err"
            od -An -c "$tmp/out" | sed 's/^/#   /'
            fail=$((fail + 1))
        fi
    else
        echo "not ok $t - the complete driver links and runs"
        sed 's/^/#   /' "$tmp/err"
        fail=$((fail + 1))
    fi
fi

[ "$fail" = 0 ] && exit 0
exit 1