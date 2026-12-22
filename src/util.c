/* util.c — shared UTF-8 and file helpers (see util.h). */
#include "util.h"
#include "width_table.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* True if b is a UTF-8 continuation byte. */
int u8_cont(unsigned char b) { return (b & 0xC0) == 0x80; }

/* Bytes in the UTF-8 sequence led by b; invalid lead bytes count as 1. */
int u8_runelen(unsigned char b) {
    if (b < 0x80)        return 1;
    if ((b & 0xE0) == 0xC0) return 2;
    if ((b & 0xF0) == 0xE0) return 3;
    if ((b & 0xF8) == 0xF0) return 4;
    return 1;
}

/* Count codepoints: one column each, i.e. every non-continuation byte. */
int u8_width(const char *s, size_t n) {
    int w = 0;
    for (size_t i = 0; i < n; i++)
        if (!u8_cont((unsigned char)s[i])) w++;
    return w;
}

/* True if cp falls in one of the n sorted, disjoint ranges of t. */
static int in_ranges(uint32_t cp, const U8Range *t, size_t n) {
    if (n == 0 || cp < t[0].first || cp > t[n - 1].last) return 0;
    size_t lo = 0, hi = n;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (cp > t[mid].last)       lo = mid + 1;
        else if (cp < t[mid].first) hi = mid;
        else return 1;
    }
    return 0;
}

/* Terminal columns of one codepoint: 0, 1 or 2 (see width_table.h). */
static int cp_columns(uint32_t cp) {
    if (cp < 0x300) return 1;   /* Latin-1 and its extensions hold no mark or wide character */
    if (in_ranges(cp, u8_zero_width, sizeof u8_zero_width / sizeof *u8_zero_width)) return 0;
    if (in_ranges(cp, u8_double_width, sizeof u8_double_width / sizeof *u8_double_width)) return 2;
    return 1;
}

/* Encode one codepoint as UTF-8; returns the byte count (1..4). */
int u8_encode(uint32_t cp, char *out) {
    if (cp < 0x80)    { out[0] = (char)cp; return 1; }
    if (cp < 0x800)   { out[0] = 0xC0 | (cp >> 6);  out[1] = 0x80 | (cp & 0x3F); return 2; }
    if (cp < 0x10000) { out[0] = 0xE0 | (cp >> 12); out[1] = 0x80 | ((cp >> 6) & 0x3F);
                        out[2] = 0x80 | (cp & 0x3F); return 3; }
    out[0] = 0xF0 | (cp >> 18); out[1] = 0x80 | ((cp >> 12) & 0x3F);
    out[2] = 0x80 | ((cp >> 6) & 0x3F); out[3] = 0x80 | (cp & 0x3F); return 4;
}

/* Decode the well-formed UTF-8 sequence at b (n bytes left) into *cp; returns its
 * length, or 0 when it is malformed, overlong, a surrogate or past U+10FFFF. */
static int u8_decode(const unsigned char *b, size_t n, uint32_t *cp) {
    static const uint32_t least[5] = { 0, 0, 0x80, 0x800, 0x10000 };
    int len = u8_runelen(b[0]);
    if (b[0] < 0x80) { *cp = b[0]; return 1; }
    if (len == 1 || (size_t)len > n) return 0;
    uint32_t c = b[0] & (0x7F >> len);
    for (int k = 1; k < len; k++) {
        if (!u8_cont(b[k])) return 0;
        c = (c << 6) | (b[k] & 0x3F);
    }
    if (c < least[len] || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) return 0;
    *cp = c;
    return len;
}

/* The codepoint to show in place of cp: a control picture for a C0 control or DEL,
 * U+FFFD for NUL and the C1 controls, cp itself for everything else. */
static uint32_t printable(uint32_t cp) {
    if (cp == 0 || (cp >= 0x80 && cp < 0xA0)) return 0xFFFD;
    if (cp == 0x7F) return 0x2421;
    return cp < 0x20 ? 0x2400 + cp : cp;
}

char *u8_clean(const char *s, size_t n, size_t *out_len) {
    const unsigned char *b = (const unsigned char *)s;
    char *out = NULL;
    size_t i0 = n >= 3 && !memcmp(s, "\xef\xbb\xbf", 3) ? 3 : 0, o = 0;
    for (int pass = 0; pass < 2; pass++) {        /* measure, then write */
        o = 0;
        for (size_t i = i0; i < n; ) {
            uint32_t cp = 0;
            char enc[4];
            int len = u8_decode(b + i, n - i, &cp);
            if (!len) cp = 0;                     /* a malformed byte shows as U+FFFD */
            if (cp != '\n' && cp != '\r' && cp != '\t') cp = printable(cp);
            int el = u8_encode(cp, enc);
            if (out) memcpy(out + o, enc, (size_t)el);
            o += (size_t)el;
            i += len ? (size_t)len : 1;
        }
        if (!out && !(out = malloc(o + 1))) return NULL;
    }
    out[o] = '\0';
    *out_len = o;
    return out;
}

/* Walk the span codepoint by codepoint, up to `cols` terminal columns. A lead
 * byte without its full sequence counts one column and a stray continuation
 * byte none, the same as u8_width, so malformed input never widens a line.
 *
 * An emoji sequence draws as one two-column glyph in current terminals, so a
 * codepoint-by-codepoint sum would misjudge it: a variation selector 16 widens
 * a one-column base (✔️), and a skin-tone modifier (👍🏽) or a codepoint joined
 * by ZWJ (👨‍👩‍👧) adds nothing to the emoji before it. */
size_t u8_fit(const char *s, size_t n, int cols, int *width) {
    const unsigned char *b = (const unsigned char *)s;
    int w = 0;
    int emoji = 0;    /* the last base drawn was a two-column glyph */
    int joined = 0;   /* the previous codepoint was a ZWJ after such a glyph */
    int narrow = 0;   /* the previous codepoint was a one-column base */
    size_t i = 0, base = 0;   /* base: start of the last glyph */
    while (i < n) {
        if (u8_cont(b[i])) { i++; continue; }
        int len = u8_runelen(b[i]);
        int ok = i + (size_t)len <= n;
        for (int k = 1; ok && k < len; k++) ok = u8_cont(b[i + k]);
        if (len == 1 || !ok) {
            if (w + 1 > cols) break;
            base = i; w++; i++; emoji = joined = 0; narrow = 1;
            continue;
        }
        uint32_t cp = b[i] & (0x7F >> len);
        for (int k = 1; k < len; k++) cp = (cp << 6) | (b[i + k] & 0x3F);

        int c = cp_columns(cp);
        if (joined || (emoji && cp >= 0x1F3FB && cp <= 0x1F3FF)) {
            c = 0;
        } else if (cp == 0xFE0F) {
            if (narrow) {
                if (w + 1 > cols) { i = base; w--; break; }   /* the glyph it widens goes too */
                c = 1; emoji = 1;
            }
        } else if (c > 0) {
            if (w + c > cols) break;
            base = i;
            emoji = (c == 2);
        }
        i += (size_t)len;
        joined = emoji && cp == 0x200D;
        narrow = (c == 1 && cp != 0xFE0F);
        w += c;
    }
    if (width) *width = w;
    return i;
}

/* The width of the whole span; see util.h. */
int u8_display_width(const char *s, size_t n) {
    int w;
    u8_fit(s, n, INT_MAX, &w);
    return w;
}

/* Slurp a whole stream, doubling the buffer as needed. */
char *read_file(FILE *f, size_t *len) {
    size_t cap = 1 << 16, n = 0;
    char *buf = malloc(cap);
    if (!buf) return NULL;
    for (size_t r; (r = fread(buf + n, 1, cap - n, f)) > 0; ) {
        n += r;
        if (n == cap) {
            char *p = realloc(buf, cap *= 2);
            if (!p) { free(buf); return NULL; }
            buf = p;
        }
    }
    buf[n] = '\0';   /* n < cap here: the buffer grows whenever it fills */
    *len = n;
    return buf;
}

/* Resolve a path against a base directory; see util.h. */
char *path_resolve(const char *basedir, const char *src) {
    if (!src) return NULL;
    if (strncmp(src, "http://", 7) == 0 || strncmp(src, "https://", 8) == 0) return NULL;
    if (src[0] == '/' || !basedir || !*basedir) return strdup(src);
    size_t need = strlen(basedir) + 1 + strlen(src) + 1;
    char *out = malloc(need);
    if (out) snprintf(out, need, "%s/%s", basedir, src);
    return out;
}
