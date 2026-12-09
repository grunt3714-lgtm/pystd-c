/* src/relpath.c -- pystd_relpath: a C99 port of posixpath.relpath.
 *
 * The specification is ref/pylib/posixpath.py (pinned original):
 *
 *   def relpath(path, start=None):
 *       if not path:
 *           raise ValueError("no path specified")
 *       ...
 *       start_list = [x for x in abspath(start).split(sep) if x]
 *       path_list  = [x for x in abspath(path).split(sep) if x]
 *       i = len(commonprefix([start_list, path_list]))
 *       rel_list = [pardir] * (len(start_list)-i) + path_list[i:]
 *       if not rel_list:
 *           return curdir
 *       return join(*rel_list)
 *
 * with abspath(p) = normpath(p) when p starts with '/', else
 * normpath(join(cwd, p)) and join(a, b) = b when b starts with '/',
 * a + b when a is empty or ends with '/', else a + '/' + b.
 *
 * Everything here is pure byte/string manipulation: the original never
 * touches the filesystem except through os.getcwd() (called once per
 * abspath of a relative argument), and no step counts characters, so the
 * port works on raw bytes with explicit lengths. Components may contain
 * NUL bytes and invalid UTF-8; byte equality of components is the same
 * relation as codepoint equality of their surrogateescape decodings.
 *
 * normpath is the pinned posixpath.normpath algorithm:
 *
 *   if path == '': return '.'
 *   initial_slashes = path.startswith('/')
 *   if initial_slashes and path.startswith('//') and not path.startswith('///'):
 *       initial_slashes = 2
 *   comps = path.split('/'); new_comps = []
 *   for comp in comps:
 *       if comp in ('', '.'): continue
 *       if (comp != '..' or (not initial_slashes and not new_comps) or
 *           (new_comps and new_comps[-1] == '..')):
 *           new_comps.append(comp)
 *       elif new_comps:
 *           new_comps.pop()
 *   path = '/'.join(new_comps)
 *   if initial_slashes: path = '/'*initial_slashes + path
 *   return path or '.'
 */
#include "pystd.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* growable byte buffer                                                */

typedef struct {
    unsigned char *d;
    size_t n;
    size_t cap;
    int bad; /* allocation failed */
} buf;

static void buf_init(buf *b)
{
    b->d = NULL;
    b->n = 0;
    b->cap = 0;
    b->bad = 0;
}

static int buf_reserve(buf *b, size_t extra)
{
    size_t want;
    unsigned char *grown;

    if (b->bad)
        return -1;
    if (extra > (size_t)-1 - b->n) {
        b->bad = 1;
        return -1;
    }
    want = b->n + extra;
    if (want <= b->cap)
        return 0;
    if (b->cap == 0)
        b->cap = 64;
    while (b->cap < want) {
        if (b->cap > (size_t)-1 / 2) {
            b->bad = 1;
            return -1;
        }
        b->cap *= 2;
    }
    grown = realloc(b->d, b->cap);
    if (grown == NULL) {
        b->bad = 1;
        return -1;
    }
    b->d = grown;
    return 0;
}

static int buf_push(buf *b, const unsigned char *p, size_t len)
{
    if (buf_reserve(b, len) != 0)
        return -1;
    if (len > 0)
        memcpy(b->d + b->n, p, len);
    b->n += len;
    return 0;
}

static int buf_pushch(buf *b, unsigned char c)
{
    return buf_push(b, &c, 1);
}

/* ------------------------------------------------------------------ */
/* path components (pointer + length pairs into another buffer)       */

typedef struct {
    const unsigned char *p;
    size_t n;
} comp;

typedef struct {
    comp *v;
    size_t n;
    size_t cap;
    int bad;
} comps;

static void comps_init(comps *c)
{
    c->v = NULL;
    c->n = 0;
    c->cap = 0;
    c->bad = 0;
}

static int comps_push(comps *c, const unsigned char *p, size_t n)
{
    comp *grown;

    if (c->n == c->cap) {
        size_t ncap = c->cap ? c->cap * 2 : 8;
        grown = realloc(c->v, ncap * sizeof(*grown));
        if (grown == NULL) {
            c->bad = 1;
            return -1;
        }
        c->v = grown;
        c->cap = ncap;
    }
    c->v[c->n].p = p;
    c->v[c->n].n = n;
    c->n++;
    return 0;
}

/* Split p[0..len) on '/', dropping empty components. */
static int split_nonempty(const unsigned char *p, size_t len, comps *out)
{
    size_t i = 0;

    while (i < len) {
        size_t j = i;
        while (j < len && p[j] != '/')
            j++;
        if (j > i) {
            if (comps_push(out, p + i, j - i) != 0)
                return -1;
        }
        i = j + 1;
    }
    return 0;
}

static int comp_eq(const comp *a, const comp *b)
{
    return a->n == b->n && (a->n == 0 || memcmp(a->p, b->p, a->n) == 0);
}

static int comp_is(const comp *a, const char *s)
{
    size_t n = strlen(s);

    return a->n == n && memcmp(a->p, s, n) == 0;
}

/* ------------------------------------------------------------------ */
/* normpath (pinned algorithm), appended into a buffer                 */

static int normpath_append(const unsigned char *p, size_t len, buf *out)
{
    int initial_slashes = 0; /* 0: none, 1: '/', 2: '//' */
    comps kept;
    size_t i = 0;
    size_t k;
    size_t start_n = out->n;

    comps_init(&kept);

    if (len == 0) {
        return buf_pushch(out, '.');
    }
    if (p[0] == '/') {
        initial_slashes = 1;
        if (len >= 2 && p[1] == '/' && !(len >= 3 && p[2] == '/'))
            initial_slashes = 2;
    }
    while (i < len) {
        size_t j = i;
        int is_dot, is_dotdot;

        while (j < len && p[j] != '/')
            j++;
        is_dot = (j - i == 1 && p[i] == '.');
        is_dotdot = (j - i == 2 && p[i] == '.' && p[i + 1] == '.');
        if (!is_dot && j > i) {
            /* comp is not '' and not '.' */
            if (!is_dotdot
                || (!initial_slashes && kept.n == 0)
                || (kept.n > 0 && comp_is(&kept.v[kept.n - 1], ".."))) {
                if (comps_push(&kept, p + i, j - i) != 0)
                    goto fail;
            } else if (kept.n > 0) {
                kept.n--;
            }
        }
        i = j + 1;
    }

    if (initial_slashes > 0) {
        if (buf_pushch(out, '/') != 0)
            goto fail;
        if (initial_slashes == 2 && buf_pushch(out, '/') != 0)
            goto fail;
    }
    for (k = 0; k < kept.n; k++) {
        if (k > 0 && buf_pushch(out, '/') != 0)
            goto fail;
        if (buf_push(out, kept.v[k].p, kept.v[k].n) != 0)
            goto fail;
    }
    if (out->n == start_n) {
        /* path or '.': the joined result is empty and there is no prefix */
        if (buf_pushch(out, '.') != 0)
            goto fail;
    }
    free(kept.v);
    return out->bad ? -1 : 0;
fail:
    free(kept.v);
    return -1;
}

/* ------------------------------------------------------------------ */
/* abspath: normpath of the joined path, using cwd for relative ones   */

static int getcwd_buf(unsigned char **out, size_t *out_len)
{
    size_t cap = 256;

    for (;;) {
        char *tmp = malloc(cap);
        if (tmp == NULL)
            return -1;
        if (getcwd(tmp, cap) != NULL) {
            *out = (unsigned char *)tmp;
            *out_len = strlen(tmp);
            return 0;
        }
        free(tmp);
        if (errno != ERANGE)
            return -1;
        if (cap > (size_t)-1 / 2)
            return -1;
        cap *= 2;
    }
}

/* Append abspath(p) (pinned algorithm) to out. cwd is the process's
 * current directory, NUL-terminated. */
static int abspath_append(const unsigned char *p, size_t len,
                          const unsigned char *cwd, size_t cwd_len,
                          buf *out)
{
    buf joined;

    buf_init(&joined);
    if (len > 0 && p[0] == '/') {
        /* isabs: normpath(p) directly */
        int rc = normpath_append(p, len, out);
        return rc;
    }
    /* join(cwd, p): p does not start with '/'.
     *   path == '' or path.endswith('/'): path += p
     *   else:                             path += '/' + p
     * (cwd is never '' from getcwd; p may be '') */
    if (buf_push(&joined, cwd, cwd_len) != 0)
        goto fail;
    if (cwd_len == 0 || cwd[cwd_len - 1] != '/') {
        if (buf_pushch(&joined, '/') != 0)
            goto fail;
    }
    if (buf_push(&joined, p, len) != 0)
        goto fail;
    {
        int rc = normpath_append(joined.d, joined.n, out);
        free(joined.d);
        return rc;
    }
fail:
    free(joined.d);
    return -1;
}

/* ------------------------------------------------------------------ */

pystd_status pystd_relpath(const unsigned char *path, size_t path_len,
                           const unsigned char *start, size_t start_len,
                           pystd_result *out)
{
    unsigned char *cwd = NULL;
    size_t cwd_len = 0;
    buf path_abs, start_abs, res;
    comps path_list, start_list;
    size_t i = 0;      /* common prefix length */
    size_t ups;        /* '..' components to emit */
    size_t downs;      /* remaining path components to emit */
    size_t total;
    size_t k;
    pystd_status st = PYSTD_OK;

    out->data = NULL;
    out->len = 0;

    if (path_len == 0)
        return PYSTD_ERR_VALUE; /* "no path specified" */

    if (getcwd_buf(&cwd, &cwd_len) != 0)
        return PYSTD_ERR_INTERNAL;

    buf_init(&path_abs);
    buf_init(&start_abs);
    buf_init(&res);
    comps_init(&path_list);
    comps_init(&start_list);

    if (abspath_append(path, path_len, cwd, cwd_len, &path_abs) != 0
        || abspath_append(start, start_len, cwd, cwd_len, &start_abs) != 0) {
        st = PYSTD_ERR_INTERNAL;
        goto out;
    }
    if (split_nonempty(path_abs.d, path_abs.n, &path_list) != 0
        || split_nonempty(start_abs.d, start_abs.n, &start_list) != 0) {
        st = PYSTD_ERR_INTERNAL;
        goto out;
    }

    /* commonprefix([start_list, path_list]): the first differing index;
     * when one list is a prefix of the other, the shorter length. */
    {
        size_t m = path_list.n < start_list.n ? path_list.n : start_list.n;
        while (i < m && comp_eq(&start_list.v[i], &path_list.v[i]))
            i++;
    }

    ups = start_list.n - i;
    downs = path_list.n - i;
    total = ups + downs;
    if (total == 0) {
        /* rel_list empty -> curdir */
        if (buf_pushch(&res, '.') != 0) {
            st = PYSTD_ERR_INTERNAL;
            goto out;
        }
    } else {
        for (k = 0; k < total; k++) {
            if (k > 0 && buf_pushch(&res, '/') != 0) {
                st = PYSTD_ERR_INTERNAL;
                goto out;
            }
            if (k < ups) {
                if (buf_push(&res, (const unsigned char *)"..", 2) != 0) {
                    st = PYSTD_ERR_INTERNAL;
                    goto out;
                }
            } else {
                const comp *c = &path_list.v[i + (k - ups)];
                if (buf_push(&res, c->p, c->n) != 0) {
                    st = PYSTD_ERR_INTERNAL;
                    goto out;
                }
            }
        }
    }

    out->data = res.d;
    out->len = res.n;
    res.d = NULL; /* ownership transferred */
out:
    free(cwd);
    free(path_abs.d);
    free(start_abs.d);
    free(res.d);
    free(path_list.v);
    free(start_list.v);
    return st;
}