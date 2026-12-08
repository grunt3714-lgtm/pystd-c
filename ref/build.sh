#!/bin/sh
# Build a driver that exercises exactly one pystd function.
#
#   sh ref/build.sh <fn> [output-binary]
#
# Compiles driver.c and src/<fn>.c with the project's strict flags
# (-std=c99 -Wall -Wextra -Werror) and the sanitizers
# (-fsanitize=address,undefined, halting on the first error). Every other
# function is replaced by an abort() stub, so:
#   - an unimplemented function can never pass a check by accident (its
#     callers crash instead of returning an answer),
#   - a crash or undefined behaviour in the function under test fails the
#     check loudly instead of reporting a wrong answer.
#
# The default output binary is ./pystd-san. Exits nonzero on any problem,
# including a non-libc #include in the files it compiled.
set -eu

fn=${1:?usage: build.sh <fn> [outfile]}
out=${2:-pystd-san}

case "$fn" in
  normpath|relpath|fnmatchcase|shlex_split|shlex_quote|quote|unquote|dedent) ;;
  *) echo "build.sh: unknown function '$fn'" >&2; exit 2 ;;
esac

src="src/$fn.c"
if [ ! -f "$src" ]; then
  echo "build.sh: $src is missing" >&2
  exit 1
fi

sh ref/check_includes.sh driver.c include/pystd.h "$src"

cc=${CC:-cc}
flags="-std=c99 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude"

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# Stub every other function with abort().
{
  printf '#include "pystd.h"\n#include <stdlib.h>\n'
  for other in normpath relpath fnmatchcase shlex_split shlex_quote quote unquote dedent; do
    [ "$other" = "$fn" ] && continue
    case "$other" in
      relpath|fnmatchcase)
        printf 'pystd_status pystd_%s(const unsigned char *a, size_t al, const unsigned char *b, size_t bl, pystd_result *out) { (void)a; (void)al; (void)b; (void)bl; (void)out; abort(); }\n' "$other" ;;
      *)
        printf 'pystd_status pystd_%s(const unsigned char *a, size_t al, pystd_result *out) { (void)a; (void)al; (void)out; abort(); }\n' "$other" ;;
    esac
  done
} > "$tmp/stubs.c"

rm -f "$out"
# shellcheck disable=SC2086
$cc $flags driver.c "$src" "$tmp/stubs.c" -o "$out"