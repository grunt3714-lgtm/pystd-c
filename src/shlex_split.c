/* src/shlex_split.c -- pystd_shlex_split: a C99 port of
 * shlex.split(s, posix=True) from the Python 3.11 standard library
 * (ref/pylib/shlex.py).
 *
 * The input is raw bytes standing for the text bytes.decode("utf-8",
 * "surrogateescape") produces. The function tokenizes it exactly the way
 * CPython's shlex lexer does with:
 *
 *     posix=True, whitespace_split=True, commenters='',
 *     punctuation_chars='', quotes='\'"', escape='\\',
 *     escapedquotes='"', whitespace=' \t\r\n'
 *
 * and wordchars = [A-Za-z0-9_] plus the accented Latin-1 letters the posix
 * mode adds (U+00C0..U+00FF except U+00D7 and U+00F7).
 *
 * Each word is serialized as "<decimal byte length> <word bytes>\n"; the
 * whole result is the concatenation over all words. An unterminated quote
 * or a trailing backslash raises ValueError in Python, reported here as
 * PYSTD_ERR_VALUE.
 *
 * Decoding: CPython's UTF-8 decoder with the surrogateescape handler maps
 * every invalid byte to one U+DC00+byte code point and resumes right after
 * it, so a malformed sequence yields one surrogate per byte. Valid
 * multi-byte sequences decode to their code point. Both directions are
 * byte-exact inverses, so a word's bytes are just the original input bytes
 * of the characters it keeps.
 */
#include "pystd.h"
#include <stdlib.h>
#include <string.h>

/* One decoded input character: its code point and the span of original bytes
 * that produced it (1 byte for ASCII and for surrogateescape surrogates, up
 * to 4 for a valid multi-byte sequence). */
typedef struct {
    unsigned int cp;
    size_t off;
    size_t len;
} Chr;

/* Growable byte buffer. */
typedef struct {
    unsigned char *data;
    size_t len;
    size_t cap;
} Buf;

static int buf_ensure(Buf *b, size_t extra)
{
    size_t need, cap;
    unsigned char *p;
    if (extra > (size_t)-1 - b->len)
        return -1;
    need = b->len + extra;
    if (need <= b->cap)
        return 0;
    cap = b->cap != 0 ? b->cap : 64;
    while (cap < need) {
        if (cap > (size_t)-1 / 2) {
            cap = need;
            break;
        }
        cap *= 2;
    }
    p = realloc(b->data, cap);
    if (p == NULL)
        return -1;
    b->data = p;
    b->cap = cap;
    return 0;
}

static int buf_add(Buf *b, const void *src, size_t n)
{
    if (n == 0)
        return 0;
    if (buf_ensure(b, n) != 0)
        return -1;
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return 0;
}

static int buf_add_u8(Buf *b, unsigned char c)
{
    return buf_add(b, &c, 1);
}

/* Append a non-negative integer in decimal. */
static int buf_add_uint(Buf *b, unsigned long long v)
{
    char rev[24];
    char tmp[24];
    int n = 0, k;
    if (v == 0)
        tmp[n++] = '0';
    else {
        while (v != 0) {
            tmp[n++] = (char)('0' + (int)(v % 10));
            v /= 10;
        }
    }
    for (k = 0; k < n; k++)
        rev[k] = tmp[n - 1 - k];
    return buf_add(b, rev, (size_t)n);
}

/* Lexer states, mirroring shlex.shlex's self.state values. */
enum {
    ST_WS = 0,   /* ' '  whitespace / between words */
    ST_SQ,       /* '\'' inside single quotes */
    ST_DQ,       /* '"'  inside double quotes */
    ST_ESC,      /* '\\' escape */
    ST_WORD,     /* 'a'  inside a word */
    ST_EOF       /* None end of input */
};

static int is_ws(unsigned int cp)
{
    return cp == (unsigned int)' ' || cp == (unsigned int)'\t'
        || cp == (unsigned int)'\r' || cp == (unsigned int)'\n';
}

static int is_wordchar(unsigned int cp)
{
    if (cp >= 'a' && cp <= 'z')
        return 1;
    if (cp >= 'A' && cp <= 'Z')
        return 1;
    if (cp >= '0' && cp <= '9')
        return 1;
    if (cp == '_')
        return 1;
    /* posix mode adds the accented Latin-1 letters (U+00C0..U+00FF except
     * U+00D7 '×' and U+00F7 '÷'). */
    if (cp >= 0xC0 && cp <= 0xFF && cp != 0xD7 && cp != 0xF7)
        return 1;
    return 0;
}

/* Decode `in` (in_len bytes) into a freshly allocated Chr array. Returns
 * PYSTD_OK and stores the array (and its count) through *out / *out_n, or
 * PYSTD_ERR_INTERNAL on allocation failure. The caller frees *out. */
static pystd_status decode_input(const unsigned char *in, size_t in_len,
                                 Chr **out, size_t *out_n)
{
    Chr *arr;
    size_t n = 0, i = 0;

    arr = malloc((in_len + 1) * sizeof(Chr));
    if (arr == NULL)
        return PYSTD_ERR_INTERNAL;

    while (i < in_len) {
        size_t start = i;
        unsigned char b = in[i];
        unsigned int cp;
        size_t adv;

        if (b < 0x80) {                 /* ASCII */
            cp = b;
            adv = 1;
        } else if (b < 0xC2) {          /* 0x80..0xC1: invalid lead byte */
            cp = 0xDC00u + b;
            adv = 1;
        } else if (b < 0xE0) {          /* 0xC2..0xDF: two-byte sequence */
            if (i + 1 < in_len && (in[i + 1] & 0xC0) == 0x80) {
                cp = ((unsigned int)(b & 0x1F) << 6)
                   | (unsigned int)(in[i + 1] & 0x3F);
                adv = 2;
            } else {
                cp = 0xDC00u + b;
                adv = 1;
            }
        } else if (b < 0xF0) {          /* 0xE0..0xEF: three-byte sequence */
            unsigned int lo2, hi2;
            if (b == 0xE0) { lo2 = 0xA0; hi2 = 0xBF; }
            else if (b == 0xED) { lo2 = 0x80; hi2 = 0x9F; }
            else { lo2 = 0x80; hi2 = 0xBF; }
            if (i + 1 < in_len) {
                unsigned int b1 = in[i + 1];
                if (b1 >= lo2 && b1 <= hi2 && i + 2 < in_len
                    && (in[i + 2] & 0xC0) == 0x80) {
                    cp = ((unsigned int)(b & 0x0F) << 12)
                       | ((unsigned int)(b1 & 0x3F) << 6)
                       | (unsigned int)(in[i + 2] & 0x3F);
                    adv = 3;
                } else {
                    cp = 0xDC00u + b;
                    adv = 1;
                }
            } else {
                cp = 0xDC00u + b;
                adv = 1;
            }
        } else if (b < 0xF5) {          /* 0xF0..0xF4: four-byte sequence */
            unsigned int lo2, hi2;
            if (b == 0xF0) { lo2 = 0x90; hi2 = 0xBF; }
            else if (b == 0xF4) { lo2 = 0x80; hi2 = 0x8F; }
            else { lo2 = 0x80; hi2 = 0xBF; }
            if (i + 3 < in_len) {
                unsigned int b1 = in[i + 1];
                unsigned int b2 = in[i + 2];
                unsigned int b3 = in[i + 3];
                if (b1 >= lo2 && b1 <= hi2 && (b2 & 0xC0) == 0x80
                    && (b3 & 0xC0) == 0x80) {
                    cp = ((unsigned int)(b & 0x07) << 18)
                       | ((unsigned int)(b1 & 0x3F) << 12)
                       | ((unsigned int)(b2 & 0x3F) << 6)
                       | (unsigned int)(b3 & 0x3F);
                    adv = 4;
                } else {
                    cp = 0xDC00u + b;
                    adv = 1;
                }
            } else {
                cp = 0xDC00u + b;
                adv = 1;
            }
        } else {                        /* 0xF5..0xFF: invalid lead byte */
            cp = 0xDC00u + b;
            adv = 1;
        }

        arr[n].cp = cp;
        arr[n].off = start;
        arr[n].len = adv;
        n++;
        i += adv;
    }

    *out = arr;
    *out_n = n;
    return PYSTD_OK;
}

pystd_status pystd_shlex_split(const unsigned char *in, size_t in_len,
                               pystd_result *out)
{
    Chr *chars = NULL;
    size_t nchars = 0, i = 0;
    Buf token, output;
    pystd_status st;
    int state = ST_WS;
    int oom = 0;

    out->data = NULL;
    out->len = 0;

    token.data = NULL;
    token.len = 0;
    token.cap = 0;
    output.data = NULL;
    output.len = 0;
    output.cap = 0;

    st = decode_input(in, in_len, &chars, &nchars);
    if (st != PYSTD_OK)
        return st;

    /* One iteration of the outer loop is one shlex.read_token() call: it
     * consumes characters until it emits a word, reaches end of input, or
     * raises. `state` carries over between calls exactly as shlex's
     * self.state does; `quoted` and the word buffer do not. */
    while (state != ST_EOF) {
        int quoted = 0;
        int escapedstate = ST_WORD;
        int emit = 0;

        token.len = 0;

        while (!emit) {
            int have = (i < nchars);
            unsigned int cp = have ? chars[i].cp : 0;

            if (state == ST_WS) {
                if (!have) {
                    state = ST_EOF;
                    emit = 1;
                } else if (is_ws(cp)) {
                    i++;                    /* skip; word buffer is empty here */
                } else if (cp == (unsigned int)'\\') {
                    escapedstate = ST_WORD;
                    state = ST_ESC;
                    i++;
                } else if (is_wordchar(cp)) {
                    if (buf_add(&token, in + chars[i].off, chars[i].len) != 0) {
                        oom = 1; emit = 1; break;
                    }
                    state = ST_WORD;
                    i++;
                } else if (cp == (unsigned int)'\'' || cp == (unsigned int)'"') {
                    state = (cp == (unsigned int)'\'' ? ST_SQ : ST_DQ);
                    i++;
                } else {
                    /* whitespace_split is on and punctuation_chars is empty,
                     * so any other character starts a word. */
                    if (buf_add(&token, in + chars[i].off, chars[i].len) != 0) {
                        oom = 1; emit = 1; break;
                    }
                    state = ST_WORD;
                    i++;
                }
            } else if (state == ST_SQ || state == ST_DQ) {
                quoted = 1;
                if (!have) {
                    st = PYSTD_ERR_VALUE;   /* "No closing quotation" */
                    goto done;
                }
                if (cp == (state == ST_SQ ? (unsigned int)'\''
                                          : (unsigned int)'"')) {
                    state = ST_WORD;
                    i++;
                } else if (cp == (unsigned int)'\\' && state == ST_DQ) {
                    escapedstate = ST_DQ;
                    state = ST_ESC;
                    i++;
                } else {
                    if (buf_add(&token, in + chars[i].off, chars[i].len) != 0) {
                        oom = 1;
                        goto done;
                    }
                    i++;
                }
            } else if (state == ST_ESC) {
                if (!have) {
                    st = PYSTD_ERR_VALUE;   /* "No escaped character" */
                    goto done;
                }
                /* Inside double quotes only the quote itself or the escape
                 * character may be escaped; anywhere else the backslash is
                 * dropped. */
                if (escapedstate == ST_DQ && cp != (unsigned int)'\\'
                    && cp != (unsigned int)'"') {
                    if (buf_add_u8(&token, (unsigned char)'\\') != 0) {
                        oom = 1;
                        goto done;
                    }
                }
                if (buf_add(&token, in + chars[i].off, chars[i].len) != 0) {
                    oom = 1;
                    goto done;
                }
                state = escapedstate;
                i++;
            } else { /* ST_WORD */
                if (!have) {
                    state = ST_EOF;
                    emit = 1;
                } else if (is_ws(cp)) {
                    state = ST_WS;
                    i++;
                    if (token.len != 0 || quoted)
                        emit = 1;
                } else if (cp == (unsigned int)'\'' || cp == (unsigned int)'"') {
                    state = (cp == (unsigned int)'\'' ? ST_SQ : ST_DQ);
                    i++;
                } else if (cp == (unsigned int)'\\') {
                    escapedstate = ST_WORD;
                    state = ST_ESC;
                    i++;
                } else {
                    if (buf_add(&token, in + chars[i].off, chars[i].len) != 0) {
                        oom = 1; emit = 1; break;
                    }
                    i++;
                }
            }
        }

        if (oom) {
            st = PYSTD_ERR_INTERNAL;
            goto done;
        }

        /* read_token's return value: an empty, unquoted token means None
         * (end of input); anything else -- including an empty quoted token
         * -- is a word. */
        if (!quoted && token.len == 0)
            break;

        if (buf_add_uint(&output, (unsigned long long)token.len) != 0
            || buf_add_u8(&output, (unsigned char)' ') != 0
            || buf_add(&output, token.data, token.len) != 0
            || buf_add_u8(&output, (unsigned char)'\n') != 0) {
            oom = 1;
            break;
        }
    }

    if (oom)
        st = PYSTD_ERR_INTERNAL;

done:
    free(chars);
    free(token.data);
    if (st != PYSTD_OK) {
        free(output.data);
        out->data = NULL;
        out->len = 0;
        return st;
    }
    out->data = output.data;
    out->len = output.len;
    return PYSTD_OK;
}