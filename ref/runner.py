"""Run one pystd function over a directory of generated cases.

Usage:
    python3 ref/runner.py reference <fn>   # run the pinned originals
    python3 ref/runner.py candidate <fn>   # run the compiled C driver

Cases are read from $SWARM_CASES (falling back to $SWARM_OUT, then ./cases):
  one-input functions:  <id>.in               raw input bytes
  relpath:              <id>.path and <id>.start
  fnmatchcase:          <id>.name and <id>.pat

For every case it writes $SWARM_OUT/<id>.out (falling back to the cases
directory) with the bytes produced by the output protocol (README.md).

Candidate mode runs the driver named by $PYSTD_BIN (default ./pystd-san);
build it first with ref/build.sh. The runner exits nonzero if any case could
not be produced -- a missing binary or a crashing driver fails the check
instead of silently reporting nothing.
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import stdref  # noqa: E402

SUFFIXES = {
    "normpath": (".in",),
    "relpath": (".path", ".start"),
    "fnmatchcase": (".name", ".pat"),
    "shlex_split": (".in",),
    "shlex_quote": (".in",),
    "quote": (".in",),
    "unquote": (".in",),
    "dedent": (".in",),
}


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("reference", "candidate"):
        sys.stderr.write("usage: runner.py reference|candidate <fn>\n")
        return 2
    mode, fn = sys.argv[1], sys.argv[2]
    if fn not in SUFFIXES:
        sys.stderr.write("runner.py: unknown function: " + fn + "\n")
        return 2
    suffixes = SUFFIXES[fn]

    # Resolve the case and output directories before changing directory:
    # relpath's original calls abspath(), which reads the process's current
    # directory, so both the reference and the candidate must run with the
    # same, fixed cwd. Every run of every check uses "/".
    cases_dir = os.path.abspath(os.environ.get("SWARM_CASES") or os.environ.get("SWARM_OUT") or "cases")
    out_dir = os.path.abspath(os.environ.get("SWARM_OUT") or cases_dir)
    os.chdir("/")
    os.makedirs(out_dir, exist_ok=True)

    first = suffixes[0]
    try:
        entries = sorted(os.listdir(cases_dir))
    except OSError as e:
        sys.stderr.write("runner.py: cannot list %s: %s\n" % (cases_dir, e))
        return 1
    ids = []
    for name in entries:
        if name.endswith(first):
            cid = name[: -len(first)]
            if cid and not cid.endswith(".out"):
                ids.append(cid)

    if not ids:
        sys.stderr.write("runner.py: no cases found in %s\n" % cases_dir)
        return 1

    binpath = os.environ.get("PYSTD_BIN", "./pystd-san")
    failed = False
    for cid in ids:
        inputs = []
        case_ok = True
        for suf in suffixes:
            p = os.path.join(cases_dir, cid + suf)
            try:
                with open(p, "rb") as f:
                    inputs.append(f.read())
            except OSError as e:
                sys.stderr.write("runner.py: cannot read %s: %s\n" % (p, e))
                case_ok = False
                break
        if not case_ok:
            failed = True
            continue

        if mode == "reference":
            data = stdref.run(fn, inputs)
        else:
            args = [binpath, fn]
            for suf in suffixes:
                args.append(os.path.join(cases_dir, cid + suf))
            try:
                proc = subprocess.run(args, stdout=subprocess.PIPE,
                                      stderr=subprocess.PIPE, timeout=60)
            except (OSError, subprocess.TimeoutExpired) as e:
                sys.stderr.write("runner.py: cannot run %s: %s\n" % (binpath, e))
                failed = True
                continue
            if proc.returncode != 0:
                sys.stderr.write("runner.py: %s exited %d on case %s: %s\n"
                                 % (binpath, proc.returncode, cid,
                                    proc.stderr.decode("utf-8", "replace")[:200]))
                failed = True
                continue
            data = proc.stdout

        out_path = os.path.join(out_dir, cid + ".out")
        with open(out_path, "wb") as f:
            f.write(data)

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())