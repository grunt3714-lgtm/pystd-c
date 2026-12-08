"""Run one pystd function on the pinned Python original.

The originals are the files under ref/pylib, copied verbatim from the Python
3.11 standard library as it ships in the project's pinned container image
(see README.md, "The original"). They -- and not any other Python -- are the
specification: the differential checks compare the C library against these
files, byte for byte.

This module is used by ref/runner.py (reference mode) and by
tests/make_cases.py (the fixed test cases). It is protected: a pull request
cannot edit it.
"""
import importlib.util
import os

HERE = os.path.dirname(os.path.abspath(__file__))
PYLIB = os.path.join(HERE, "pylib")

_cache = {}


def _load(name, filename):
    if name not in _cache:
        path = os.path.join(PYLIB, filename)
        spec = importlib.util.spec_from_file_location(name, path)
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        _cache[name] = mod
    return _cache[name]


def _dec(b):
    return b.decode("utf-8", "surrogateescape")


def _enc(s):
    return s.encode("utf-8", "surrogateescape")


def _err_label(e):
    t = type(e)
    if t.__module__ == "builtins":
        return t.__name__
    return t.__module__ + "." + t.__name__


def _ok(payload):
    return b"0\n" + payload


def _words(words):
    """Serialize a shlex.split result: one word per line,
    "<decimal byte length> <word bytes>\n". Unambiguous because the length
    prefixes every word."""
    out = bytearray()
    for w in words:
        wb = _enc(w)
        out += str(len(wb)).encode() + b" " + wb + b"\n"
    return bytes(out)


def run(fn, inputs):
    """Run one function on raw-byte inputs; return the .out file bytes.

    inputs is the list of input files for the function (one, except relpath
    and fnmatchcase, which take two). The result follows the output protocol
    in README.md:
      success:  b"0\\n" + result bytes
      error:    b"1 ValueError\\n" or b"1 UnicodeEncodeError\\n"
    """
    try:
        if fn == "normpath":
            r = _load("ref_posixpath", "posixpath.py").normpath(_dec(inputs[0]))
            payload = _enc(r)
        elif fn == "relpath":
            p = _load("ref_posixpath", "posixpath.py").relpath(
                _dec(inputs[0]), start=_dec(inputs[1]))
            payload = _enc(p)
        elif fn == "fnmatchcase":
            m = _load("ref_fnmatch", "fnmatch.py").fnmatchcase(
                _dec(inputs[0]), _dec(inputs[1]))
            payload = b"True" if m else b"False"
        elif fn == "shlex_split":
            words = _load("ref_shlex", "shlex.py").split(_dec(inputs[0]), posix=True)
            payload = _words(words)
        elif fn == "shlex_quote":
            r = _load("ref_shlex", "shlex.py").quote(_dec(inputs[0]))
            payload = _enc(r)
        elif fn == "quote":
            r = _load("ref_uparse", "parse.py").quote(_dec(inputs[0]))
            payload = _enc(r)
        elif fn == "unquote":
            r = _load("ref_uparse", "parse.py").unquote(_dec(inputs[0]))
            payload = _enc(r)
        elif fn == "dedent":
            r = _load("ref_textwrap", "textwrap.py").dedent(_dec(inputs[0]))
            payload = _enc(r)
        else:
            raise AssertionError("unknown function: " + fn)
    except (ValueError, UnicodeEncodeError) as e:
        return b"1 " + _err_label(e).encode() + b"\n"
    return _ok(payload)