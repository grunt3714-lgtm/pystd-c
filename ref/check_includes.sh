#!/bin/sh
# Fail if any given file includes a header that is not libc or the project's
# own. The project allows no dependencies beyond libc (README.md), so every
# #include must be a standard C/POSIX header or "pystd.h".
#
# Usage: sh ref/check_includes.sh FILE...
set -eu

bad=0
for f in "$@"; do
  [ -f "$f" ] || continue
  # Extract the header names from #include <...> and #include "..." lines.
  incs=$(sed -n 's/^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"]\([^">]*\)[>"].*/\1/p' "$f")
  for h in $incs; do
    case "$h" in
      pystd.h) continue ;;
    esac
    base=$(basename "$h")
    case "$base" in
      assert.h|ctype.h|errno.h|fcntl.h|float.h|inttypes.h|iso646.h|limits.h|locale.h|math.h|setjmp.h|signal.h|stdarg.h|stdbool.h|stddef.h|stdint.h|stdio.h|stdlib.h|string.h|time.h|uchar.h|unistd.h|wchar.h|wctype.h)
        continue ;;
      types.h|wait.h)
        # only acceptable as <sys/types.h> / <sys/wait.h>
        case "$h" in
          sys/types.h|sys/wait.h) continue ;;
        esac
        ;;
    esac
    echo "check_includes: $f includes non-libc header <$h>" >&2
    bad=1
  done
done
exit $bad