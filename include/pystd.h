/* pystd.h -- public interface of the pystd library.
 *
 * pystd is a C99 port of eight Python 3.11 standard library functions. Each
 * function takes its input as raw bytes and produces its result as raw bytes,
 * exactly as the pinned Python original does (see README.md, "The protocol").
 *
 * The Python originals operate on text. Their input here is a byte string
 * that stands for the text bytes.decode("utf-8", "surrogateescape") would
 * produce: every byte sequence maps to exactly one Python string and back.
 * Where that matters (counting characters rather than bytes, e.g. fnmatch's
 * "?" or dedent's indentation), the implementations must decode UTF-8 with
 * surrogateescape semantics.
 *
 * A function "fails the way Python failed" by returning PYSTD_ERR_VALUE or
 * PYSTD_ERR_UNICODE_ENCODE; the driver turns those into the error protocol.
 * Implementations must not crash, must not leak (the driver frees the result
 * with pystd_free), and must not modify their inputs.
 */
#ifndef PYSTD_H
#define PYSTD_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PYSTD_OK = 0,                 /* success */
    PYSTD_ERR_VALUE = 1,          /* the Python original raises ValueError */
    PYSTD_ERR_UNICODE_ENCODE = 2, /* the Python original raises UnicodeEncodeError */
    PYSTD_ERR_INTERNAL = 3        /* implementation failure (e.g. allocation);
                                     the driver reports an internal error */
} pystd_status;

typedef struct {
    unsigned char *data; /* result bytes; freed with pystd_free(); may be NULL */
    size_t len;
} pystd_result;

/* Frees a result filled by a pystd function. Safe on a zeroed struct. */
void pystd_free(pystd_result *r);

/* posixpath.normpath(path) */
pystd_status pystd_normpath(const unsigned char *in, size_t in_len,
                            pystd_result *out);

/* posixpath.relpath(path, start=start) */
pystd_status pystd_relpath(const unsigned char *path, size_t path_len,
                           const unsigned char *start, size_t start_len,
                           pystd_result *out);

/* fnmatch.fnmatchcase(name, pat); result is b"True" or b"False" */
pystd_status pystd_fnmatchcase(const unsigned char *name, size_t name_len,
                               const unsigned char *pat, size_t pat_len,
                               pystd_result *out);

/* shlex.split(s, posix=True); words are serialized as described in README */
pystd_status pystd_shlex_split(const unsigned char *in, size_t in_len,
                               pystd_result *out);

/* shlex.quote(s) */
pystd_status pystd_shlex_quote(const unsigned char *in, size_t in_len,
                               pystd_result *out);

/* urllib.parse.quote(s) with the default safe='/' */
pystd_status pystd_quote(const unsigned char *in, size_t in_len,
                         pystd_result *out);

/* urllib.parse.unquote(s) */
pystd_status pystd_unquote(const unsigned char *in, size_t in_len,
                           pystd_result *out);

/* textwrap.dedent(s) */
pystd_status pystd_dedent(const unsigned char *in, size_t in_len,
                          pystd_result *out);

#ifdef __cplusplus
}
#endif

#endif /* PYSTD_H */