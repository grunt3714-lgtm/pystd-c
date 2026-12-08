/* driver.c -- command-line driver for the pystd library.
 *
 * Usage:
 *   pystd <function> <input-file> [second-input-file]
 *
 * <function> is one of: normpath, relpath, fnmatchcase, shlex-split,
 * shlex-quote, quote, unquote, dedent.  relpath takes <path-file> then
 * <start-file>; fnmatchcase takes <name-file> then <pattern-file>; every
 * other function takes a single input file.
 *
 * The result is written to stdout using the project's output protocol
 * (README.md, "The protocol"):
 *   success:  "0\n" followed by the result bytes
 *   error:    "1 ValueError\n" or "1 UnicodeEncodeError\n"
 *
 * Exit status: 0 when the function ran (whether it succeeded or reported a
 * Python-style error), 2 on a usage or input error, 3 on an internal error
 * (a function returned an unknown status).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pystd.h"

void pystd_free(pystd_result *r)
{
    if (r != NULL) {
        free(r->data);
        r->data = NULL;
        r->len = 0;
    }
}

/* Reads a whole file into a malloc'd buffer. Returns NULL on any error
 * (including a directory or an unreadable file). An empty file yields a
 * non-NULL buffer of length 0. */
static unsigned char *read_file(const char *path, size_t *len_out)
{
    FILE *f;
    unsigned char *buf;
    size_t len = 0, cap = 4096;

    f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    buf = malloc(cap);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    for (;;) {
        size_t n;
        if (len == cap) {
            unsigned char *grown;
            if (cap > (size_t)-1 / 2) {
                free(buf);
                fclose(f);
                return NULL;
            }
            grown = realloc(buf, cap * 2);
            if (grown == NULL) {
                free(buf);
                fclose(f);
                return NULL;
            }
            buf = grown;
            cap *= 2;
        }
        n = fread(buf + len, 1, cap - len, f);
        if (n == 0) {
            if (ferror(f)) {
                free(buf);
                fclose(f);
                return NULL;
            }
            break;
        }
        len += n;
    }
    fclose(f);
    *len_out = len;
    return buf;
}

static int write_ok(const pystd_result *r)
{
    if (fwrite("0\n", 1, 2, stdout) != 2)
        return -1;
    if (r->len > 0) {
        if (fwrite(r->data, 1, r->len, stdout) != r->len)
            return -1;
    }
    return fflush(stdout) == 0 ? 0 : -1;
}

static void usage(void)
{
    fprintf(stderr,
            "usage: pystd <normpath|relpath|fnmatchcase|shlex-split|"
            "shlex-quote|quote|unquote|dedent> <input-file> [second-file]\n");
}

int main(int argc, char **argv)
{
    const char *fn;
    unsigned char *a = NULL, *b = NULL;
    size_t a_len = 0, b_len = 0;
    pystd_result res;
    pystd_status st;
    int rc = 2;

    res.data = NULL;
    res.len = 0;

    if (argc < 2) {
        usage();
        return 2;
    }
    fn = argv[1];

    if (strcmp(fn, "relpath") == 0 || strcmp(fn, "fnmatchcase") == 0) {
        if (argc != 4) {
            usage();
            return 2;
        }
        a = read_file(argv[2], &a_len);
        if (a == NULL) {
            fprintf(stderr, "pystd: cannot read '%s'\n", argv[2]);
            return 2;
        }
        b = read_file(argv[3], &b_len);
        if (b == NULL) {
            fprintf(stderr, "pystd: cannot read '%s'\n", argv[3]);
            free(a);
            return 2;
        }
    } else {
        if (argc != 3) {
            usage();
            return 2;
        }
        a = read_file(argv[2], &a_len);
        if (a == NULL) {
            fprintf(stderr, "pystd: cannot read '%s'\n", argv[2]);
            return 2;
        }
    }

    if (strcmp(fn, "normpath") == 0)
        st = pystd_normpath(a, a_len, &res);
    else if (strcmp(fn, "relpath") == 0)
        st = pystd_relpath(a, a_len, b, b_len, &res);
    else if (strcmp(fn, "fnmatchcase") == 0)
        st = pystd_fnmatchcase(a, a_len, b, b_len, &res);
    else if (strcmp(fn, "shlex-split") == 0)
        st = pystd_shlex_split(a, a_len, &res);
    else if (strcmp(fn, "shlex-quote") == 0)
        st = pystd_shlex_quote(a, a_len, &res);
    else if (strcmp(fn, "quote") == 0)
        st = pystd_quote(a, a_len, &res);
    else if (strcmp(fn, "unquote") == 0)
        st = pystd_unquote(a, a_len, &res);
    else if (strcmp(fn, "dedent") == 0)
        st = pystd_dedent(a, a_len, &res);
    else {
        fprintf(stderr, "pystd: unknown function '%s'\n", fn);
        usage();
        rc = 2;
        goto out;
    }

    switch (st) {
    case PYSTD_OK:
        if (write_ok(&res) != 0) {
            fprintf(stderr, "pystd: write error\n");
            rc = 2;
        } else {
            rc = 0;
        }
        break;
    case PYSTD_ERR_VALUE:
        fputs("1 ValueError\n", stdout);
        rc = 0;
        break;
    case PYSTD_ERR_UNICODE_ENCODE:
        fputs("1 UnicodeEncodeError\n", stdout);
        rc = 0;
        break;
    default:
        fprintf(stderr, "pystd: internal error (status %d)\n", (int)st);
        rc = 3;
        break;
    }

out:
    free(a);
    free(b);
    pystd_free(&res);
    return rc;
}