/* util.c — shared UTF-8 and file helpers (see util.h). */
#include "util.h"
#include "width_table.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>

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

/* Names of the character references for U+00A0 to U+00FF, in order. */
static const char *const latin1_names[96] = {
    "nbsp", "iexcl", "cent", "pound", "curren", "yen", "brvbar", "sect", "uml", "copy",
    "ordf", "laquo", "not", "shy", "reg", "macr", "deg", "plusmn", "sup2", "sup3", "acute",
    "micro", "para", "middot", "cedil", "sup1", "ordm", "raquo", "frac14", "frac12",
    "frac34", "iquest", "Agrave", "Aacute", "Acirc", "Atilde", "Auml", "Aring", "AElig",
    "Ccedil", "Egrave", "Eacute", "Ecirc", "Euml", "Igrave", "Iacute", "Icirc", "Iuml",
    "ETH", "Ntilde", "Ograve", "Oacute", "Ocirc", "Otilde", "Ouml", "times", "Oslash",
    "Ugrave", "Uacute", "Ucirc", "Uuml", "Yacute", "THORN", "szlig", "agrave", "aacute",
    "acirc", "atilde", "auml", "aring", "aelig", "ccedil", "egrave", "eacute", "ecirc",
    "euml", "igrave", "iacute", "icirc", "iuml", "eth", "ntilde", "ograve", "oacute",
    "ocirc", "otilde", "ouml", "divide", "oslash", "ugrave", "uacute", "ucirc", "uuml",
    "yacute", "thorn", "yuml",
};
/* The other names people type: punctuation, arrows, mathematics and Greek. */
static const struct { const char *name; uint16_t cp; } entity_names[] = {
    {"quot",0x22}, {"amp",0x26}, {"lt",0x3C}, {"gt",0x3E}, {"apos",0x27}, {"OElig",0x152},
    {"oelig",0x153}, {"Scaron",0x160}, {"scaron",0x161}, {"ensp",0x2002}, {"emsp",0x2003},
    {"thinsp",0x2009}, {"zwnj",0x200C}, {"zwj",0x200D}, {"ndash",0x2013}, {"mdash",0x2014},
    {"lsquo",0x2018}, {"rsquo",0x2019}, {"sbquo",0x201A}, {"ldquo",0x201C},
    {"rdquo",0x201D}, {"bdquo",0x201E}, {"dagger",0x2020}, {"Dagger",0x2021},
    {"bull",0x2022}, {"hellip",0x2026}, {"permil",0x2030}, {"prime",0x2032},
    {"Prime",0x2033}, {"lsaquo",0x2039}, {"rsaquo",0x203A}, {"euro",0x20AC},
    {"trade",0x2122}, {"larr",0x2190}, {"uarr",0x2191}, {"rarr",0x2192}, {"darr",0x2193},
    {"harr",0x2194}, {"rArr",0x21D2}, {"lArr",0x21D0}, {"hArr",0x21D4}, {"forall",0x2200},
    {"part",0x2202}, {"exist",0x2203}, {"empty",0x2205}, {"nabla",0x2207}, {"isin",0x2208},
    {"notin",0x2209}, {"ni",0x220B}, {"prod",0x220F}, {"sum",0x2211}, {"minus",0x2212},
    {"radic",0x221A}, {"infin",0x221E}, {"cap",0x2229}, {"cup",0x222A}, {"int",0x222B},
    {"there4",0x2234}, {"sim",0x223C}, {"cong",0x2245}, {"asymp",0x2248}, {"ne",0x2260},
    {"equiv",0x2261}, {"le",0x2264}, {"ge",0x2265}, {"sub",0x2282}, {"sup",0x2283},
    {"oplus",0x2295}, {"otimes",0x2297}, {"perp",0x22A5}, {"sdot",0x22C5}, {"loz",0x25CA},
    {"spades",0x2660}, {"clubs",0x2663}, {"hearts",0x2665}, {"diams",0x2666},
    {"check",0x2713}, {"cross",0x2717}, {"Alpha",0x391}, {"Beta",0x392}, {"Gamma",0x393},
    {"Delta",0x394}, {"Epsilon",0x395}, {"Zeta",0x396}, {"Eta",0x397}, {"Theta",0x398},
    {"Iota",0x399}, {"Kappa",0x39A}, {"Lambda",0x39B}, {"Mu",0x39C}, {"Nu",0x39D},
    {"Xi",0x39E}, {"Omicron",0x39F}, {"Pi",0x3A0}, {"Rho",0x3A1}, {"Sigma",0x3A3},
    {"Tau",0x3A4}, {"Upsilon",0x3A5}, {"Phi",0x3A6}, {"Chi",0x3A7}, {"Psi",0x3A8},
    {"Omega",0x3A9}, {"alpha",0x3B1}, {"beta",0x3B2}, {"gamma",0x3B3}, {"delta",0x3B4},
    {"epsilon",0x3B5}, {"zeta",0x3B6}, {"eta",0x3B7}, {"theta",0x3B8}, {"iota",0x3B9},
    {"kappa",0x3BA}, {"lambda",0x3BB}, {"mu",0x3BC}, {"nu",0x3BD}, {"xi",0x3BE},
    {"omicron",0x3BF}, {"pi",0x3C0}, {"rho",0x3C1}, {"sigmaf",0x3C2}, {"sigma",0x3C3},
    {"tau",0x3C4}, {"upsilon",0x3C5}, {"phi",0x3C6}, {"chi",0x3C7}, {"psi",0x3C8},
    {"omega",0x3C9},
};

size_t u8_entity(const char *s, size_t n, char out[4]) {
    uint32_t cp = 0;
    if (n < 4 || s[0] != '&' || s[n-1] != ';') return 0;
    if (s[1] == '#') {
        int hex = s[2] == 'x' || s[2] == 'X';
        cp = (uint32_t)strtoul(s + 2 + hex, NULL, hex ? 16 : 10);   /* the parser caps the digits */
        if (cp == '\n' || cp == '\t' || cp == '\r') cp = ' ';
        cp = cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) ? 0xFFFD : printable(cp);
        return (size_t)u8_encode(cp, out);
    }
    for (size_t i = 0; !cp && i < 96; i++)
        if (!strncmp(latin1_names[i], s + 1, n - 2) && !latin1_names[i][n-2]) cp = 0xA0 + (uint32_t)i;
    for (size_t i = 0; !cp && i < sizeof entity_names / sizeof *entity_names; i++)
        if (!strncmp(entity_names[i].name, s + 1, n - 2) && !entity_names[i].name[n-2]) cp = entity_names[i].cp;
    return cp ? (size_t)u8_encode(cp, out) : 0;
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
    if (ferror(f)) {   /* a folder, or a disk error halfway: part of a file is no file */
        int why = errno;
        free(buf);
        errno = why;
        return NULL;
    }
    buf[n] = '\0';   /* n < cap here: the buffer grows whenever it fills */
    *len = n;
    return buf;
}

/* Milliseconds on the monotonic clock. */
long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* The part of a path after its last slash. */
const char *path_base(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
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
