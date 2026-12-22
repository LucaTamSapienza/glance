/* preprocess.c — tolerant-Markdown source fix-ups (see preprocess.h).
 *
 * Works line by line. Bold tightening rewrites "** x **" to "**x**" outside of
 * code; setext neutralizing inserts a blank line before a stray "---"/"==="
 * underline so it can't absorb the paragraph above into a heading. Fenced and
 * inline code are left untouched.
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

/* Offsets of the first and one-past-last non-space/tab byte of [s, s+n). */
static void trim_bounds(const char *s, size_t n, size_t *lo, size_t *hi) {
    size_t a = 0, b = n;
    while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
    *lo = a; *hi = b;
}

/* A fence marker line: trimmed text starts with ``` or ~~~. */
static int is_fence(const char *s, size_t n) {
    size_t lo, hi; trim_bounds(s, n, &lo, &hi);
    return hi - lo >= 3 &&
           ((s[lo] == '`' && s[lo+1] == '`' && s[lo+2] == '`') ||
            (s[lo] == '~' && s[lo+1] == '~' && s[lo+2] == '~'));
}

/* A setext underline: a run of only '-' or only '=' (length >= 1). */
static int is_setext_underline(const char *s, size_t n) {
    size_t lo, hi; trim_bounds(s, n, &lo, &hi);
    if (hi == lo) return 0;
    char c = s[lo];
    if (c != '-' && c != '=') return 0;
    for (size_t i = lo; i < hi; i++) if (s[i] != c) return 0;
    return 1;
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

/* Copy a line, tightening one delimiter (d = '*' or '_', doubled): "<d><d> x <d><d>"
 * becomes "<d><d>x<d><d>". Delimiters pair up from the left over the whole line, code
 * spans included, so the end of one span is never taken for the start of another.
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

char *preprocess(const char *src, size_t len, size_t *out_len) {
    return preprocess_map(src, len, out_len, NULL, NULL);
}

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

char *preprocess_map(const char *src, size_t len, size_t *out_len,
                     int **out_map, int *out_n) {
    SB out = {0};
    int in_fence = 0, prev_nonblank = 0;
    size_t i = 0;
    int *map = NULL; size_t mn = 0, mcap = 0;
    int src_line = 0;                         /* 0-based original source line */
    while (i <= len) {
        size_t start = i;
        while (i < len && src[i] != '\n') i++;
        size_t llen = i - start;             /* current line, sans newline */
        const char *line = src + start;

        int fence = is_fence(line, llen);
        if (!in_fence && !fence && prev_nonblank &&
            (is_thematic_break(line, llen) || is_setext_underline(line, llen))) {
            sb_putc(&out, '\n');             /* keep it off the paragraph above */
            map_push(&map, &mn, &mcap, src_line);   /* the inserted blank pp line */
        }
        map_push(&map, &mn, &mcap, src_line);       /* this source line's pp line */

        if (fence) {
            in_fence = !in_fence;
            sb_putn(&out, line, llen);
        } else if (in_fence) {
            sb_putn(&out, line, llen);       /* code content: verbatim */
        } else {
            tighten_line(&out, line, llen);
        }

        size_t lo, hi; trim_bounds(line, llen, &lo, &hi);
        prev_nonblank = hi > lo;

        if (i < len) sb_putc(&out, '\n');    /* re-add the separator */
        i++;                                  /* step past the '\n' (or end) */
        src_line++;
    }
    if (!out.data) out.data = calloc(1, 1);
    if (out_len) *out_len = out.len;
    if (out_map) *out_map = map; else free(map);
    if (out_n) *out_n = (int)mn;
    return out.data;
}
