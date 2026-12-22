/* preprocess.c — tolerant-Markdown source fix-ups (see preprocess.h).
 *
 * Works line by line. Bold tightening rewrites "** x **" to "**x**" outside of
 * code; setext neutralizing inserts a blank line before a stray "---"
 * underline so it can't absorb the paragraph above into a heading. Code (fenced,
 * indented, inline) is left untouched, also inside quotes and list items.
 */
#include "preprocess.h"

#include <stdlib.h>
#include <string.h>

/* ---- tiny string builder -------------------------------------------------- */

typedef struct { char *data; size_t len, cap; } SB;

/* Append n bytes, growing the buffer as needed. */
static void sb_putn(SB *sb, const char *s, size_t n) {
    if (sb->len + n + 1 > sb->cap) {
        size_t cap = sb->cap ? sb->cap : 256;
        while (sb->len + n + 1 > cap) cap *= 2;
        char *p = realloc(sb->data, cap);
        if (!p) return;
        sb->data = p; sb->cap = cap;
    }
    memcpy(sb->data + sb->len, s, n);
    sb->len += n; sb->data[sb->len] = '\0';
}
/* Append one character. */
static void sb_putc(SB *sb, char c) { sb_putn(sb, &c, 1); }

/* ---- line classification -------------------------------------------------- */

/* Offsets of the first and one-past-last byte of [s, s+n) that is not a space, a tab or
 * the carriage return of a CRLF line ending. */
static void trim_bounds(const char *s, size_t n, size_t *lo, size_t *hi) {
    size_t a = 0, b = n;
    while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    *lo = a; *hi = b;
}

/* A line that would turn the text above into a heading unwanted: only '-', or one or two
 * '='. Three or more '=' do mean a heading. */
static int is_stray_underline(const char *s, size_t n) {
    size_t lo, hi; trim_bounds(s, n, &lo, &hi);
    if (hi == lo) return 0;
    char c = s[lo];
    if (c != '-' && c != '=') return 0;
    for (size_t i = lo; i < hi; i++) if (s[i] != c) return 0;
    return c == '-' || hi - lo < 3;
}

/* A thematic break: >= 3 of one of - * _, with optional spaces between. */
static int is_thematic_break(const char *s, size_t n) {
    size_t lo, hi; trim_bounds(s, n, &lo, &hi);
    if (hi - lo < 3) return 0;
    char c = s[lo];
    if (c != '-' && c != '*' && c != '_') return 0;
    int count = 0;
    for (size_t i = lo; i < hi; i++) {
        if (s[i] == c) count++;
        else if (s[i] != ' ' && s[i] != '\t') return 0;
    }
    return count >= 3;
}

/* ---- code blocks --------------------------------------------------------- */

#define MAX_NEST 64

/* The blocks open around the current line: the quotes and list items that hold it,
 * outermost first, and the code block it may belong to. */
typedef struct {
    int n, item[MAX_NEST];     /* for a list item the columns its text is indented by, 0 for a quote */
    char fence; int fence_len; /* the open fence's character and length, or 0 */
    int fresh;                 /* no paragraph is open: the next line starts a block */
    int indented;              /* the last line was indented code */
    int began;                 /* the last line did not go on with a paragraph */
    int held;                  /* how many of the blocks open above it the last line went on with */
    size_t body;               /* where its text starts, if it goes on with every open block, else 0 */
} Blocks;

/* A place in a line: a byte that is not blank, and how far the blanks before it reach. */
typedef struct { const char *s; size_t n, i; int col, indent; } At;

/* Step over spaces and tabs, adding their columns to the indent. */
static void at_blanks(At *a) {
    for (; a->i < a->n && (a->s[a->i] == ' ' || a->s[a->i] == '\t'); a->i++) {
        int w = a->s[a->i] == '\t' ? 4 - a->col % 4 : 1;
        a->col += w; a->indent += w;
    }
}

/* Step over the k bytes of a marker and the blanks after it. */
static void at_step(At *a, size_t k) {
    a->i += k; a->col += (int)k; a->indent = 0;
    at_blanks(a);
}

/* Step over a quote marker and the one space that belongs to it; 0 when there is none. */
static int at_quote(At *a) {
    if (a->indent > 3 || a->i >= a->n || a->s[a->i] != '>') return 0;
    at_step(a, 1);
    if (a->indent) a->indent--;
    return 1;
}

/* Bytes of a list item marker (-, +, *, or up to nine digits and . or )) that starts
 * at s and has a space or the line's end after it, or 0. */
static size_t item_marker(const char *s, size_t n) {
    size_t i = 0;
    if (n && strchr("-+*", s[0])) i = 1;
    else {
        while (i < n && i < 9 && s[i] >= '0' && s[i] <= '9') i++;
        if (!i || i >= n || (s[i] != '.' && s[i] != ')')) return 0;
        i++;
    }
    return i == n || strchr(" \t\r", s[i]) ? i : 0;
}

/* Length of the fence (three or more ` or ~) at s, or 0. An opening backtick fence
 * has no backtick after it; a closing one (ch, at least len long) has nothing. */
static int fence_at(const char *s, size_t n, char ch, int len) {
    size_t k = 0;
    if (!n || (s[0] != '`' && s[0] != '~') || (ch && s[0] != ch)) return 0;
    while (k < n && s[k] == s[0]) k++;
    if (k < 3 || (ch && (int)k < len)) return 0;
    for (size_t i = k; i < n; i++)
        if (ch ? !strchr(" \t\r", s[i]) : (s[0] == '`' && s[i] == '`')) return 0;
    return (int)k;
}

/* Three or more '=' and nothing else, which make a heading of the paragraph above. */
static int is_title_line(const char *s, size_t n) {
    size_t lo, hi; trim_bounds(s, n, &lo, &hi);
    for (size_t i = lo; i < hi; i++) if (s[i] != '=') return 0;
    return hi - lo > 2;
}

/* Take the next line into account; returns 1 when it is code or a fence, so its bytes
 * must stay as they are. */
static int is_code(Blocks *b, const char *line, size_t n) {
    size_t lo, hi, m;
    trim_bounds(line, n, &lo, &hi);
    At a = { line, hi, 0, 0, 0 };
    at_blanks(&a);
    int k = 0;                                        /* the open blocks this line goes on with */
    for (; k < b->n; k++) {
        if (!b->item[k]) { if (!at_quote(&a)) break; }
        else if (a.i < hi && a.indent < b->item[k]) break;
        else a.indent -= b->item[k];
    }
    const char *s = line + a.i;
    int left = (int)(hi - a.i), blank = left == 0;
    b->began = b->fresh;
    b->body = k == b->n ? a.i : 0;
    b->held = k;
    if (k == b->n && b->fence) {
        if (a.indent < 4 && fence_at(s, (size_t)left, b->fence, b->fence_len)) { b->fence = 0; b->fresh = 1; }
        return 1;
    }
    if (blank) {
        while (k < b->n && b->item[k]) k++;           /* a blank line ends a quote, not a list */
        b->held = k;
        if (k < b->n) { b->n = k; b->fence = 0; b->indented = 0; }
        b->fresh = 1;
        return b->indented;
    }
    int starts = a.indent < 4 && (*s == '>' || *s == '#' || item_marker(s, (size_t)left) ||
                                  is_thematic_break(s, (size_t)left) || fence_at(s, (size_t)left, 0, 0));
    if (k < b->n) {
        if (!b->fresh && !starts && !b->fence) { b->held = b->n; return 0; }   /* the open paragraph runs on */
        b->began = 1;
        b->n = k; b->fence = 0; b->indented = 0;
        b->fresh = 1;
    }
    for (;;) {                                        /* the blocks that start on this line */
        s = line + a.i; left = (int)(hi - a.i);
        if (left && a.indent > 3) {
            b->indented = b->indented || b->fresh;
            b->fresh = b->indented;
            return b->indented;
        }
        b->indented = 0;
        if (b->n == MAX_NEST) break;
        if (at_quote(&a)) { b->item[b->n++] = 0; b->fresh = 1; continue; }
        if (is_thematic_break(s, (size_t)left) || !(m = item_marker(s, (size_t)left))) break;
        int before = a.indent;
        at_step(&a, m);
        int pad = a.i < hi && a.indent < 5 ? a.indent : 1;   /* more is indented code in the item */
        b->item[b->n++] = before + (int)m + pad;
        a.indent = a.indent > pad ? a.indent - pad : 0;
        b->fresh = 1;
    }
    b->fresh = !left || *s == '#' || is_thematic_break(s, (size_t)left) ||
               (!b->began && is_title_line(s, (size_t)left));
    b->fence_len = left ? fence_at(s, (size_t)left, 0, 0) : 0;
    if (b->fence_len) b->fence = *s;
    return b->fence_len > 0;
}

/* ---- bold tightening ------------------------------------------------------ */

/* If a piece that hides delimiters starts at s[i] (a backslash escape, an inline code
 * span, or a backtick run that never closes), return its end; else return i. */
static size_t skip_opaque(const char *s, size_t n, size_t i) {
    if (s[i] == '\\' && i + 1 < n) return i + 2;
    if (s[i] != '`') return i;
    size_t j = i;
    while (j < n && s[j] == '`') j++;
    for (size_t k = j; k < n; ) {             /* a backtick run of equal length closes it */
        if (s[k] != '`') { k++; continue; }
        size_t m = k;
        while (m < n && s[m] == '`') m++;
        if (m - k == j - i) return m;
        k = m;
    }
    return j;
}

/* Find the next run of two or more d at or after i, outside opaque pieces. Returns
 * its start and its length in *run, or n when there is none. */
static size_t next_run(const char *s, size_t n, size_t i, char d, size_t *run) {
    while (i < n) {
        size_t e = skip_opaque(s, n, i);
        if (e > i) { i = e; continue; }
        if (s[i] != d) { i++; continue; }
        size_t j = i;
        while (j < n && s[j] == d) j++;
        if (j - i >= 2) { *run = j - i; return i; }
        i = j;                                /* a single one: emphasis inside */
    }
    return n;
}

/* True for a byte of a word: a letter, a digit, or part of a non-ASCII character. */
static int is_word(unsigned char c) {
    return c >= 0x80 || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* Copy a line, tightening one delimiter (d = '*' or '_', doubled): "<d><d> x <d><d>"
 * becomes "<d><d>x<d><d>". Delimiters pair up from the left over the whole line, code
 * spans included, so the end of one span is never taken for the start of another.
 * A run right after a word and before a space ("price** and") opens nothing.
 * Empty spans ("** **"), tight ones and longer runs ("***") are left as they are. */
static void tighten(SB *out, const char *s, size_t n, char d) {
    size_t i = 0, run = 0, close_run = 0;
    while (i < n) {
        size_t open = next_run(s, n, i, d, &run);
        sb_putn(out, s + i, open - i);
        if (open == n) return;
        size_t in = open + run, close = next_run(s, n, in, d, &close_run), lo, hi;
        if (close == n) { sb_putn(out, s + open, n - open); return; }
        trim_bounds(s + in, close - in, &lo, &hi);
        if (lo && open && is_word((unsigned char)s[open-1])) {   /* "x** y": it can only close */
            sb_putn(out, s + open, run);
            i = in;
            continue;
        }
        if (run != 2 || close_run != 2 || hi == lo) { lo = 0; hi = close - in; }
        sb_putn(out, s + open, run);
        sb_putn(out, s + in + lo, hi - lo);
        sb_putn(out, s + close, close_run);
        i = close + close_run;
    }
}

/* Apply bold tightening to a line, for ** and then for __. */
static void tighten_line(SB *out, const char *s, size_t n) {
    SB tmp = {0};
    tighten(&tmp, s, n, '*');
    if (tmp.data) tighten(out, tmp.data, tmp.len, '_');
    free(tmp.data);
}

/* ---- driver --------------------------------------------------------------- */

/* Append one pp-line -> src-line entry to a growable map. */
static void map_push(int **map, size_t *n, size_t *cap, int src_line) {
    if (*n + 1 > *cap) {
        size_t nc = *cap ? *cap * 2 : 64;
        int *p = realloc(*map, nc * sizeof(int));
        if (!p) return;
        *map = p; *cap = nc;
    }
    if (*map) (*map)[(*n)++] = src_line;
}

char *preprocess(const char *src, size_t len, size_t *out_len,
                 int **out_map, int **out_began, int **out_held, int *out_n) {
    SB out = {0};
    Blocks blocks = { .fresh = 1 };
    int prev_nonblank = 0;
    size_t i = 0;
    int *map = NULL, *began = NULL, *held = NULL;
    size_t mn = 0, mcap = 0, bn = 0, bcap = 0, hn = 0, hcap = 0;
    int src_line = 0;                         /* 0-based original source line */
    while (i <= len) {
        size_t start = i;
        while (i < len && src[i] != '\n') i++;
        size_t llen = i - start;             /* current line, sans newline */
        const char *line = src + start;

        int code = is_code(&blocks, line, llen), apart = 0;
        if (!code && prev_nonblank &&
            (is_thematic_break(line, llen) || is_stray_underline(line, llen))) {
            apart = 1;                       /* keep it off the paragraph above */
        } else if (!code && !blocks.began && blocks.body && memchr(line, '>', blocks.body) &&
                   is_stray_underline(line + blocks.body, llen - blocks.body)) {
            sb_putn(&out, line, blocks.body);         /* and off the one in the quote */
            apart = 1;
        }
        if (apart) {
            sb_putc(&out, '\n');
            map_push(&map, &mn, &mcap, src_line);   /* the inserted blank pp line */
            map_push(&began, &bn, &bcap, 1);
            map_push(&held, &hn, &hcap, blocks.held);
        }
        map_push(&map, &mn, &mcap, src_line);       /* this source line's pp line */
        map_push(&began, &bn, &bcap, apart || blocks.began);
        map_push(&held, &hn, &hcap, blocks.held);

        if (code) sb_putn(&out, line, llen);
        else      tighten_line(&out, line, llen);

        size_t lo, hi; trim_bounds(line, llen, &lo, &hi);
        prev_nonblank = hi > lo;

        if (i < len) sb_putc(&out, '\n');    /* re-add the separator */
        i++;                                  /* step past the '\n' (or end) */
        src_line++;
    }
    if (!out.data) out.data = calloc(1, 1);
    if (out_len) *out_len = out.len;
    if (bn != mn) { free(began); began = NULL; }        /* memory ran out */
    if (hn != mn) { free(held); held = NULL; }
    if (out_map) *out_map = map; else free(map);
    if (out_began) *out_began = began; else free(began);
    if (out_held) *out_held = held; else free(held);
    if (out_n) *out_n = (int)mn;
    return out.data;
}
