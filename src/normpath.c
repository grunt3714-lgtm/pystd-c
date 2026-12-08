/* normpath.c -- pystd_normpath: a C99 port of posixpath.normpath().
 *
 * The specification is ref/pylib/posixpath.py (the copy that ships in the
 * pinned image). On the image's Python, `posix._path_normpath` does not
 * exist, so normpath() runs its pure-Python branch; that is the algorithm
 * reproduced here, operating on raw bytes. The function never raises: the
 * Python original cannot fail either.
 *
 *   if path == "":            return "."
 *   initial_slashes = 1 if path starts with "/", 2 if it starts with
 *                     exactly "//", else 0.
 *   comps = path.split("/")
 *   new_comps = []
 *   for comp in comps:
 *       if comp in ("", "."): continue
 *       if comp != ".." or (not initial_slashes and not new_comps)
 *                          or (new_comps and new_comps[-1] == ".."):
 *           new_comps.append(comp)
 *       elif new_comps:
 *           new_comps.pop()
 *   path = "/".join(new_comps)
 *   if initial_slashes: path = "/" * initial_slashes + path
 *   return path or "."
 */
#include "pystd.h"

#include <stdlib.h>
#include <string.h>

/* One component of the path: a slice [start, start + len) of the input. */
typedef struct {
    size_t start;
    size_t len;
} component;

/* Growable array of components. */
typedef struct {
    component *items;
    size_t len;
    size_t cap;
} comps_t;

static void comps_free(comps_t *c)
{
    free(c->items);
    c->items = NULL;
    c->len = 0;
    c->cap = 0;
}

/* Returns 0 on success, -1 on allocation failure. */
static int comps_push(comps_t *c, component item)
{
    if (c->len == c->cap) {
        size_t newcap = c->cap ? c->cap * 2 : 8;
        component *p = realloc(c->items, newcap * sizeof(*p));
        if (p == NULL)
            return -1;
        c->items = p;
        c->cap = newcap;
    }
    c->items[c->len] = item;
    c->len++;
    return 0;
}

static int comp_eq(const unsigned char *in, size_t start, size_t len,
                   const char *lit)
{
    size_t n = strlen(lit);
    if (len != n)
        return 0;
    return memcmp(in + start, lit, n) == 0;
}

pystd_status pystd_normpath(const unsigned char *in, size_t in_len,
                            pystd_result *out)
{
    if (out == NULL)
        return PYSTD_ERR_INTERNAL;
    out->data = NULL;
    out->len = 0;

    /* path == empty -> "." */
    if (in_len == 0) {
        unsigned char *d = malloc(2);
        if (d == NULL)
            return PYSTD_ERR_INTERNAL;
        d[0] = '.';
        d[1] = '\0';
        out->data = d;
        out->len = 1;
        return PYSTD_OK;
    }

    /* initial_slashes: 1, 2 (only for exactly two) or 0. */
    unsigned int initial_slashes = 0;
    if (in[0] == '/') {
        initial_slashes = 1;
        if (in_len >= 2 && in[1] == '/' && !(in_len >= 3 && in[2] == '/'))
            initial_slashes = 2;
    }

    /* Pass 1: split on '/', dropping "" and "." components, applying the
     * ".." rule. Components are slices of the input; nothing is copied yet. */
    comps_t comps;
    memset(&comps, 0, sizeof(comps));

    size_t i = 0;
    pystd_status status = PYSTD_OK;
    while (i <= in_len) {
        /* Find the next '/' at or after i; the component is [i, end). */
        size_t end = i;
        while (end < in_len && in[end] != '/')
            end++;

        size_t clen = end - i;
        int skip = 0;
        if (clen == 0 || comp_eq(in, i, clen, ".")) {
            skip = 1; /* empty or "." -> continue */
        } else if (comp_eq(in, i, clen, "..")) {
            /* Python appends ".." only when (not initial_slashes and not
             * new_comps) or (new_comps and new_comps[-1] == "..");
             * otherwise it pops new_comps (if any) or does nothing. */
            int last_is_dotdot = comps.len > 0 &&
                comps.items[comps.len - 1].len == 2 &&
                comp_eq(in, comps.items[comps.len - 1].start, 2, "..");
            if (!initial_slashes && comps.len == 0) {
                /* keep: relative path with nothing to pop */
            } else if (comps.len > 0 && last_is_dotdot) {
                /* keep: nothing above ".." to cancel it */
            } else if (comps.len > 0) {
                comps.len--; /* pop */
                skip = 1;
            } else {
                skip = 1; /* initial slashes, no components: drop ".." */
            }
        }
        if (!skip) {
            component c;
            c.start = i;
            c.len = clen;
            if (comps_push(&comps, c) != 0) {
                status = PYSTD_ERR_INTERNAL;
                break;
            }
        }

        if (end == in_len)
            break; /* consumed the last (possibly empty) component */
        i = end + 1; /* step over the '/' */
    }

    if (status != PYSTD_OK) {
        comps_free(&comps);
        return status;
    }

    /* Pass 2: join with '/' and prefix the initial slashes. */
    size_t total = (size_t)initial_slashes;
    for (size_t k = 0; k < comps.len; k++)
        total += comps.items[k].len + 1; /* component + separating '/' */

    unsigned char *res = malloc(total + 2); /* +2: room for "." and NUL when
                                             * the joined path is empty */
    if (res == NULL) {
        comps_free(&comps);
        return PYSTD_ERR_INTERNAL;
    }

    size_t n = 0;
    for (unsigned int k = 0; k < initial_slashes; k++)
        res[n++] = '/';
    for (size_t k = 0; k < comps.len; k++) {
        if (k > 0)
            res[n++] = '/';
        memcpy(res + n, in + comps.items[k].start, comps.items[k].len);
        n += comps.items[k].len;
    }
    res[n] = '\0';

    if (n == 0) { /* empty result -> "." */
        res[0] = '.';
        res[1] = '\0';
        n = 1;
    }

    comps_free(&comps);
    out->data = res;
    out->len = n;
    return PYSTD_OK;
}