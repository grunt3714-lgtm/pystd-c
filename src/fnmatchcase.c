/* fnmatchcase.c -- pystd_fnmatchcase: fnmatch.fnmatchcase in C99.
 *
 * Faithful port of ref/pylib/fnmatch.py's translate() plus the match of the
 * regex it produces, on codepoints decoded from UTF-8 with surrogateescape
 * semantics (an invalid byte is one character, codepoint 0xDC00+byte, just
 * as bytes.decode("utf-8", "surrogateescape") produces).
 *
 * translate() turns the pattern into a token list:
 *   - runs of '*' collapse to one STAR;
 *   - '?' becomes '.' (any one character; the final regex is wrapped in
 *     (?s:...) so it matches newlines too);
 *   - '[' starts a character class, parsed by exactly the chunk logic of
 *     translate(): hyphen-separated chunks, backslashes and hyphens merged
 *     away by "remove empty ranges", the result sanitised so an invalid
 *     range can never make re.compile raise -- such a class ends up never
 *     matching;
 *   - every other character is literal.
 *
 * The trailing part of translate() pairs each STAR with the fixed piece
 * that follows it, spelling (?>.*?fixed) -- an atomic group. For deciding
 * whether a match exists, taking the first occurrence of `fixed` after the
 * STAR and committing there is equivalent (any later occurrence leaves a
 * subset of the options for the rest of the pattern), which is what the
 * recursive matcher below does. A STAR with nothing after it is ".*".
 *
 * The match is anchored at both ends: the regex is (?s:res)\Z.
 */
#include <stdlib.h>
#include <string.h>
#include "pystd.h"

/* ---------------------------------------------------------------------------
 * UTF-8 decode with surrogateescape semantics.
 *
 * Reads one character at *pos and returns its codepoint, advancing *pos.
 * Every byte that is not part of a valid UTF-8 sequence is one character
 * with codepoint 0xDC00+byte, exactly like Python's surrogateescape.
 * Overlong forms, encoded surrogates and anything above U+10FFFF are
 * invalid and decode that way too.
 * ------------------------------------------------------------------------ */
static long decode_one(const unsigned char *d, size_t len, size_t *pos)
{
    size_t p = *pos;
    unsigned char b0, b1;
    if (p >= len)
        return -1;
    b0 = d[p];

    if (b0 < 0x80) { *pos = p + 1; return b0; }
    if (b0 < 0xC2) { *pos = p + 1; return 0xDC00L + b0; } /* 0x80..0xC1: never a leader */

    if (b0 <= 0xDF) { /* 2-byte sequence */
        if (p + 1 >= len || (d[p+1] & 0xC0) != 0x80) {
            *pos = p + 1; return 0xDC00L + b0;
        }
        *pos = p + 2;
        return ((long)(b0 & 0x1F) << 6) | (long)(d[p+1] & 0x3F);
    }
    if (b0 <= 0xEF) { /* 3-byte sequence */
        if (p + 1 >= len || (d[p+1] & 0xC0) != 0x80) {
            *pos = p + 1; return 0xDC00L + b0;
        }
        if (b0 == 0xE0 && d[p+1] < 0xA0) { /* overlong */
            *pos = p + 1; return 0xDC00L + b0;
        }
        if (b0 == 0xED && d[p+1] >= 0xA0) { /* encoded surrogate */
            *pos = p + 1; return 0xDC00L + b0;
        }
        if (p + 2 >= len || (d[p+2] & 0xC0) != 0x80) {
            *pos = p + 1; return 0xDC00L + b0;
        }
        *pos = p + 3;
        return ((long)(b0 & 0x0F) << 12) | ((long)(d[p+1] & 0x3F) << 6)
             | (long)(d[p+2] & 0x3F);
    }
    if (b0 <= 0xF4) { /* 4-byte sequence */
        b1 = d[p+1];
        if (p + 1 >= len || (b1 & 0xC0) != 0x80) {
            *pos = p + 1; return 0xDC00L + b0;
        }
        if (b0 == 0xF0 && b1 < 0x90) { /* overlong */
            *pos = p + 1; return 0xDC00L + b0;
        }
        if (b0 == 0xF4 && b1 >= 0x90) { /* above U+10FFFF */
            *pos = p + 1; return 0xDC00L + b0;
        }
        if (p + 2 >= len || (d[p+2] & 0xC0) != 0x80) {
            *pos = p + 1; return 0xDC00L + b0;
        }
        if (p + 3 >= len || (d[p+3] & 0xC0) != 0x80) {
            *pos = p + 1; return 0xDC00L + b0;
        }
        *pos = p + 4;
        return ((long)(b0 & 0x07) << 18) | ((long)(b1 & 0x3F) << 12)
             | ((long)(d[p+2] & 0x3F) << 6) | (long)(d[p+3] & 0x3F);
    }
    /* 0xF5..0xFF: never valid */
    *pos = p + 1;
    return 0xDC00L + b0;
}

static long *decode_all(const unsigned char *d, size_t len, size_t *out_n)
{
    long *buf = malloc((len + 1) * sizeof(long));
    size_t i, p = 0;
    if (!buf) { *out_n = 0; return NULL; }
    for (i = 0; p < len; i++)
        buf[i] = decode_one(d, len, &p);
    buf[i] = -1;
    *out_n = i;
    return buf;
}

/* ---------------------------------------------------------------------------
 * Dynamic arrays
 * ------------------------------------------------------------------------ */
typedef struct {
    long *d;
    size_t len, cap;
} lstack;

static int ls_init(lstack *s)
{
    s->cap = 32;
    s->d = malloc(s->cap * sizeof(long));
    s->len = 0;
    return s->d != NULL;
}

static int ls_push(lstack *s, long v)
{
    if (s->len == s->cap) {
        long *nd;
        if (s->cap > (size_t)-1 / sizeof(long) / 2)
            return -1;
        nd = realloc(s->d, s->cap * 2 * sizeof(long));
        if (!nd)
            return -1;
        s->d = nd;
        s->cap *= 2;
    }
    s->d[s->len++] = v;
    return 0;
}

static void ls_free(lstack *s)
{
    free(s->d);
    s->d = NULL;
    s->len = s->cap = 0;
}

/* ---------------------------------------------------------------------------
 * Character class
 *
 * kind: 0 = never match (translate()'s "(?!)" for an empty class),
 *       1 = match any character (the "!"-only class, translate()'s "."),
 *       2 = ordinary class: negated or not, with n_items (lo, hi) pairs.
 * ------------------------------------------------------------------------ */
typedef struct {
    int kind;
    int negated;
    size_t n;
    long *lo, *hi;
} cls_t;

static void cls_free(cls_t *c)
{
    free(c->lo);
    free(c->hi);
    c->lo = c->hi = NULL;
    c->n = 0;
}

static int cls_add(cls_t *c, long lo, long hi)
{
    long *nlo, *nhi;
    if (c->n > (size_t)-1 / 8)
        return -1;
    nlo = realloc(c->lo, (c->n + 1) * sizeof(long));
    if (!nlo)
        return -1;
    c->lo = nlo;
    nhi = realloc(c->hi, (c->n + 1) * sizeof(long));
    if (!nhi)
        return -1;
    c->hi = nhi;
    c->lo[c->n] = lo;
    c->hi[c->n] = hi;
    c->n++;
    return 0;
}

static int cls_match(const cls_t *c, long cp)
{
    size_t i;
    int in = 0;
    if (c->kind == 0)
        return 0;
    if (c->kind == 1)
        return 1;
    for (i = 0; i < c->n; i++) {
        if (cp >= c->lo[i] && cp <= c->hi[i]) {
            in = 1;
            break;
        }
    }
    return c->negated ? !in : in;
}

/* One chunk of translate()'s class parsing: a run of codepoints copied out
 * of the pattern, optionally with a trailing '-' appended (the
 * "chunks[-1] += '-'" case when the final chunk came out empty). */
typedef struct {
    long *d;
    size_t len;
    int hyphen; /* append '-' when used */
} chunk_t;

typedef struct {
    chunk_t *d;
    size_t len, cap;
} chunklist;

static void chunk_free(chunk_t *ch)
{
    free(ch->d);
    ch->d = NULL;
    ch->len = 0;
}

static int cl_init(chunklist *cl)
{
    cl->cap = 8;
    cl->d = malloc(cl->cap * sizeof(chunk_t));
    cl->len = 0;
    return cl->d != NULL;
}

static int cl_push(chunklist *cl, chunk_t ch)
{
    chunk_t *nd;
    if (cl->len == cl->cap) {
        if (cl->cap > (size_t)-1 / sizeof(chunk_t) / 2)
            return -1;
        nd = realloc(cl->d, cl->cap * 2 * sizeof(chunk_t));
        if (!nd)
            return -1;
        cl->d = nd;
        cl->cap *= 2;
    }
    cl->d[cl->len++] = ch;
    return 0;
}

static void cl_free(chunklist *cl)
{
    size_t i;
    for (i = 0; i < cl->len; i++)
        chunk_free(&cl->d[i]);
    free(cl->d);
    cl->d = NULL;
    cl->len = cl->cap = 0;
}

/* The hyphen branch of translate()'s '[' handling, on codepoints.
 *
 * pat is the whole pattern, s0 the index just past '[', j the index of the
 * closing ']'. Builds the final class into *cls. Returns 0 on success, -1
 * on allocation failure.
 *
 * translate() does, verbatim:
 *   k = i+2 if pat[i] == '!' else i+1
 *   while True:
 *       k = pat.find('-', k, j)
 *       if k < 0: break
 *       chunks.append(pat[i:k]); i = k+1; k = k+3
 *   chunk = pat[i:j]
 *   if chunk: chunks.append(chunk)
 *   else: chunks[-1] += '-'
 *   for k in range(len(chunks)-1, 0, -1):
 *       if chunks[k-1][-1] > chunks[k][0]:
 *           chunks[k-1] = chunks[k-1][:-1] + chunks[k][1:]
 *           del chunks[k]
 *   stuff = '-'.join(chunks)
 * (The backslash/hyphen escaping translate() applies per chunk only
 * affects the regex syntax; as codepoints every escaped character is
 * itself, and ranges still form between adjacent items exactly as the
 * regex engine sees them.)
 */
static int class_from_chunks(const long *pat, size_t s0, size_t j, cls_t *cls)
{
    chunklist chunks;
    lstack stuff;
    size_t ci, k, q;
    int rc = -1;

    memset(cls, 0, sizeof(*cls));
    if (!cl_init(&chunks))
        return -1;
    if (!ls_init(&stuff)) {
        cl_free(&chunks);
        return -1;
    }

    ci = s0;
    k = (pat[s0] != '!') ? s0 + 1 : s0 + 2;
    for (;;) {
        /* k = pat.find('-', k, j) */
        long found = -1;
        for (q = k; q < j; q++) {
            if (pat[q] == '-') { found = (long)q; break; }
        }
        if (found < 0)
            break;
        {
            chunk_t ch;
            ch.d = malloc((found - (long)ci + 1) * sizeof(long));
            ch.hyphen = 0;
            if (!ch.d)
                goto done;
            ch.len = 0;
            for (q = ci; q < (size_t)found; q++)
                ch.d[ch.len++] = pat[q];
            if (cl_push(&chunks, ch)) {
                free(ch.d);
                goto done;
            }
        }
        ci = (size_t)found + 1;
        k = (size_t)found + 3;
    }

    /* chunk = pat[i:j]; if chunk: append; else chunks[-1] += '-' */
    if (j > ci) {
        chunk_t ch;
        ch.d = malloc((j - ci + 1) * sizeof(long));
        if (!ch.d)
            goto done;
        ch.hyphen = 0;
        ch.len = 0;
        for (q = ci; q < j; q++)
            ch.d[ch.len++] = pat[q];
        if (cl_push(&chunks, ch)) {
            free(ch.d);
            goto done;
        }
    } else if (chunks.len > 0) {
        chunks.d[chunks.len - 1].hyphen = 1;
    } else {
        /* Unreachable: a '-' inside stuff guarantees a chunk above. */
        goto done;
    }

    /* Remove empty ranges -- invalid in RE. */
    for (q = chunks.len; q-- > 1; ) {
        chunk_t *prev = &chunks.d[q - 1];
        chunk_t *cur = &chunks.d[q];
        long prev_last = prev->len > 0 ? prev->d[prev->len - 1] : -1;
        long cur_first = cur->len > 0 ? cur->d[0] : -1;
        if (prev_last < 0 || cur_first < 0)
            continue; /* empty chunk: translate() would raise; cannot happen */
        if (prev_last > cur_first) {
            long *nd;
            size_t nlen = (prev->len - 1) + (cur->len - 1);
            size_t t;
            nd = malloc((nlen + 1) * sizeof(long));
            if (!nd)
                goto done;
            nlen = 0;
            for (t = 0; t + 1 < prev->len; t++)
                nd[nlen++] = prev->d[t];
            for (t = 1; t < cur->len; t++)
                nd[nlen++] = cur->d[t];
            free(prev->d);
            prev->d = nd;
            prev->len = nlen;
            chunk_free(cur);
            for (t = q; t + 1 < chunks.len; t++)
                chunks.d[t] = chunks.d[t + 1];
            chunks.len--;
        }
    }

    /* stuff = '-'.join(chunks), then translate()'s post-processing:
     * empty -> never match; "!" -> match any; leading '!' -> negated;
     * leading '^' or '[' -> plain literal items (the regex escape only
     * keeps them from being special). */
    {
        size_t t, u;
        int neg = 0;
        size_t start = 0;
        int is_bang_only = (chunks.len == 1 && chunks.d[0].len == 1
                            && !chunks.d[0].hyphen
                            && chunks.d[0].d[0] == '!');
        if (chunks.len == 0) {
            cls->kind = 0; /* never match */
            rc = 0;
            goto done;
        }
        if (is_bang_only) {
            cls->kind = 1; /* match any character */
            rc = 0;
            goto done;
        }
        if (chunks.d[0].len > 0 && chunks.d[0].d[0] == '!') {
            neg = 1;
            start = 1; /* skip the '!' inside the first chunk */
        }
        cls->kind = 2;
        cls->negated = neg;
        /* Build the joined codepoint sequence, honouring hyphen flags. */
        for (t = 0; t < chunks.len; t++) {
            chunk_t *ch = &chunks.d[t];
            size_t from = (t == 0) ? start : 0;
            if (t > 0 && ls_push(&stuff, '-'))
                goto done;
            for (u = from; u < ch->len; u++) {
                if (ls_push(&stuff, ch->d[u]))
                    goto done;
            }
            if (ch->hyphen && ls_push(&stuff, '-'))
                goto done;
        }
        /* Parse the class body into ranges, exactly as a regex engine
         * reads it: X-Y with a '-' between two items is a range; a '-'
         * at either end of the body is a literal item. */
        for (t = 0; t < stuff.len; ) {
            if (t + 2 < stuff.len && stuff.d[t + 1] == '-') {
                if (cls_add(cls, stuff.d[t], stuff.d[t + 2]))
                    goto done;
                t += 3;
            } else {
                if (cls_add(cls, stuff.d[t], stuff.d[t]))
                    goto done;
                t += 1;
            }
        }
        rc = 0;
    }

done:
    ls_free(&stuff);
    cl_free(&chunks);
    return rc;
}

/* The no-hyphen branch of translate()'s '[' handling. stuff is a run of
 * codepoints; the backslash-doubling translate() applies there is regex
 * syntax only -- every codepoint is itself a literal item. The post-
 * processing is the same as in the hyphen branch: empty -> never match;
 * "!" -> match any; leading '!' -> negated; leading '^' or '[' -> plain
 * literal items. Returns 0, or -1 on allocation failure. */
static int class_literal(const long *stuff, size_t slen, cls_t *cls)
{
    size_t i, from;
    memset(cls, 0, sizeof(*cls));
    if (slen == 0) {
        cls->kind = 0; /* empty range: never match */
        return 0;
    }
    if (slen == 1 && stuff[0] == '!') {
        cls->kind = 1; /* negated empty range: match any character */
        return 0;
    }
    cls->kind = 2;
    cls->negated = 0;
    from = 0;
    if (stuff[0] == '!') {
        cls->negated = 1;
        from = 1;
    }
    for (i = from; i < slen; i++) {
        if (cls_add(cls, stuff[i], stuff[i]))
            return -1;
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * Pattern tokens
 * ------------------------------------------------------------------------ */
enum { T_STAR, T_DOT, T_CHAR, T_CLASS };

typedef struct {
    int type;
    long ch;      /* T_CHAR */
    cls_t cls;    /* T_CLASS */
} tok_t;

typedef struct {
    tok_t *d;
    size_t len, cap;
} toklist;

static int tl_push(toklist *tl, tok_t t)
{
    tok_t *nd;
    if (tl->len == tl->cap) {
        if (tl->cap > (size_t)-1 / sizeof(tok_t) / 2)
            return -1;
        nd = realloc(tl->d, tl->cap * 2 * sizeof(tok_t));
        if (!nd)
            return -1;
        tl->d = nd;
        tl->cap *= 2;
    }
    tl->d[tl->len++] = t;
    return 0;
}

static void tl_free(toklist *tl)
{
    size_t i;
    for (i = 0; i < tl->len; i++) {
        if (tl->d[i].type == T_CLASS)
            cls_free(&tl->d[i].cls);
    }
    free(tl->d);
    tl->d = NULL;
    tl->len = tl->cap = 0;
}

/* translate()'s first pass: pattern codepoints -> token list. */
static int translate(const long *pat, size_t n, toklist *tl)
{
    size_t i = 0;
    memset(tl, 0, sizeof(*tl));
    tl->cap = 32;
    tl->d = malloc(tl->cap * sizeof(tok_t));
    if (!tl->d)
        return -1;

    while (i < n) {
        long c = pat[i];
        tok_t t;
        memset(&t, 0, sizeof(t));
        i++;
        if (c == '*') {
            /* compress consecutive `*` into one */
            if (tl->len == 0 || tl->d[tl->len - 1].type != T_STAR) {
                t.type = T_STAR;
                if (tl_push(tl, t))
                    goto fail;
            }
        } else if (c == '?') {
            t.type = T_DOT;
            if (tl_push(tl, t))
                goto fail;
        } else if (c == '[') {
            size_t j = i;
            if (j < n && pat[j] == '!')
                j++;
            if (j < n && pat[j] == ']')
                j++;
            while (j < n && pat[j] != ']')
                j++;
            if (j >= n) {
                /* Unclosed: a literal '\['. */
                t.type = T_CHAR;
                t.ch = '[';
                if (tl_push(tl, t))
                    goto fail;
            } else {
                /* stuff = pat[i:j] */
                size_t slen = j - i;
                int has_dash = 0;
                size_t q;
                cls_t cls;
                int r;
                for (q = i; q < j; q++) {
                    if (pat[q] == '-') { has_dash = 1; break; }
                }
                if (has_dash)
                    r = class_from_chunks(pat, i, j, &cls);
                else
                    r = class_literal(pat + i, slen, &cls);
                if (r != 0) {
                    cls_free(&cls);
                    goto fail;
                }
                t.type = T_CLASS;
                t.cls = cls;
                if (tl_push(tl, t)) {
                    cls_free(&cls);
                    goto fail;
                }
                i = j + 1;
            }
        } else {
            t.type = T_CHAR;
            t.ch = c;
            if (tl_push(tl, t))
                goto fail;
        }
    }
    return 0;
fail:
    tl_free(tl);
    return -1;
}

/* ---------------------------------------------------------------------------
 * Matching
 *
 * translate()'s output regex is deterministic, so the match is too:
 *
 *   - literal characters, '.' and character classes match one codepoint;
 *   - a STAR with nothing after it is ".*" -- any suffix matches;
 *   - a STAR whose fixed piece runs to the end of the pattern is
 *     ".*fixed\Z" -- the fixed piece must be a suffix of the rest;
 *   - an interior STAR with a fixed piece is the atomic group
 *     (?>.*?fixed): its one possible outcome is the FIRST occurrence of
 *     the fixed piece, and the group commits there -- if what follows
 *     fails, the whole match fails, without retrying later occurrences.
 * ------------------------------------------------------------------------ */
static int tok_matches(const tok_t *t, long cp)
{
    switch (t->type) {
    case T_DOT:
        return 1; /* (?s:...) -- any character, newlines included */
    case T_CHAR:
        return t->ch == cp;
    case T_CLASS:
        return cls_match(&t->cls, cp);
    default:
        return 0;
    }
}

static int fixed_matches(const tok_t *toks, size_t from, size_t flen,
                         const long *name, size_t nlen, size_t at)
{
    size_t a;
    if (at + flen > nlen)
        return 0;
    for (a = 0; a < flen; a++) {
        if (!tok_matches(&toks[from + a], name[at + a]))
            return 0;
    }
    return 1;
}

static int do_match(const tok_t *toks, size_t tlen,
                    const long *name, size_t nlen, size_t ni)
{
    size_t ti = 0;
    while (ti < tlen) {
        if (toks[ti].type == T_STAR) {
            size_t fj = ti + 1;
            size_t flen, s;
            while (fj < tlen && toks[fj].type != T_STAR)
                fj++;
            flen = fj - (ti + 1);
            if (flen == 0) {
                /* ".*" -- any suffix matches. (Consecutive STARs are
                 * compressed, so this STAR is the last token.) */
                return 1;
            }
            if (fj >= tlen) {
                /* ".*fixed\Z": the fixed piece must be a suffix of the
                 * name, starting at or after ni. */
                if (flen > nlen || nlen - flen < ni)
                    return 0;
                return fixed_matches(toks, ti + 1, flen, name, nlen,
                                     nlen - flen);
            }
            /* Atomic (?>.*?fixed): the first occurrence commits. */
            {
                int found = 0;
                for (s = ni; s + flen <= nlen; s++) {
                    if (fixed_matches(toks, ti + 1, flen, name, nlen, s)) {
                        ni = s + flen;
                        found = 1;
                        break;
                    }
                }
                if (!found)
                    return 0;
            }
            ti = fj;
            continue;
        }
        if (ni >= nlen)
            return 0;
        if (!tok_matches(&toks[ti], name[ni]))
            return 0;
        ti++;
        ni++;
    }
    return ni >= nlen;
}

/* ---------------------------------------------------------------------------
 * Entry point
 * ------------------------------------------------------------------------ */
pystd_status pystd_fnmatchcase(const unsigned char *name, size_t name_len,
                               const unsigned char *pat, size_t pat_len,
                               pystd_result *out)
{
    long *nbuf, *pbuf;
    size_t nn = 0, pn = 0;
    toklist tl;
    int result;

    out->data = NULL;
    out->len = 0;

    nbuf = decode_all(name, name_len, &nn);
    pbuf = decode_all(pat, pat_len, &pn);
    if (!nbuf || !pbuf) {
        free(nbuf);
        free(pbuf);
        return PYSTD_ERR_INTERNAL;
    }

    if (translate(pbuf, pn, &tl) != 0) {
        free(nbuf);
        free(pbuf);
        return PYSTD_ERR_INTERNAL;
    }

    result = do_match(tl.d, tl.len, nbuf, nn, 0);
    tl_free(&tl);
    free(nbuf);
    free(pbuf);

    {
        const char *s = result ? "True" : "False";
        size_t sl = result ? 4 : 5;
        out->data = malloc(sl);
        if (!out->data)
            return PYSTD_ERR_INTERNAL;
        memcpy(out->data, s, sl);
        out->len = sl;
    }
    return PYSTD_OK;
}