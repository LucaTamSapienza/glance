/* editor.c — line-array text buffer with a rune-aware cursor.
 *
 * Pure model: split source into lines, edit them, serialize back. No terminal
 * dependency, which makes it unit-testable on its own. Display width comes from
 * util.h's u8_* helpers, so the editor and renderer agree on column counting.
 */
#include "editor.h"
#include "util.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* ---- column <-> byte conversion ------------------------------------------ */

/* Bytes of the character at b[i], i < len; a byte that starts no complete UTF-8
 * sequence is a character of its own, so odd bytes can be passed and deleted singly. */
static size_t rune_at(const char *b, size_t len, size_t i) {
    size_t n = (size_t)u8_runelen((unsigned char)b[i]);
    if (i + n > len) return 1;
    for (size_t k = 1; k < n; k++) if (!u8_cont((unsigned char)b[i + k])) return 1;
    return n;
}

/* Bytes of the character that ends just before b[i], i > 0. */
static size_t rune_before(const char *b, size_t i) {
    size_t k = 1;
    while (k < 4 && k < i && u8_cont((unsigned char)b[i - k])) k++;
    return rune_at(b, i, i - k) == k ? k : 1;
}

int ed_byte_to_col(const char *b, size_t byte) {
    int c = 0;
    for (size_t i = 0; i < byte; i += rune_at(b, byte, i)) c++;
    return c;
}

size_t ed_col_to_byte(const char *b, size_t len, int col) {
    size_t i = 0;
    for (int c = 0; i < len && c < col; c++) i += rune_at(b, len, i);
    return i;
}

/* ---- soft wrapping -------------------------------------------------------- */

/* Terminal columns of the glyph at b[i] drawn at column col. *next gets the byte after
 * it, past the marks, joiners and modifiers that draw in the same cells. */
static int glyph(const char *b, size_t len, size_t i, int col, size_t *next) {
    size_t n = i + rune_at(b, len, i);
    *next = n;
    if (b[i] == '\t') return ED_TAB - col % ED_TAB;
    unsigned char ch = (unsigned char)b[i];
    if (n == i + 1 && (ch < 0x20 || ch >= 0x7f)) return 1;       /* shown as U+FFFD */
    int w = u8_display_width(b + i, n - i);
    while (n < len && (unsigned char)b[n] >= 0x80) {
        size_t m = n + rune_at(b, len, n);
        if (m == n + 1) break;
        int wider = u8_display_width(b + i, m - i), alone = u8_display_width(b + n, m - n);
        if (wider != w && alone != 0) break;          /* the next glyph */
        w = wider; n = m;
    }
    *next = n;
    return w;
}

size_t ed_row_end(const char *b, size_t len, size_t from, int width, int *cols) {
    int col = 0;
    size_t i = from, next;
    while (i < len) {
        int w = glyph(b, len, i, col, &next);
        if (col + w > width) {
            if (i > from) break;
            w = width;                                /* wider than the pane itself */
        }
        col += w; i = next;
    }
    if (cols) *cols = col;
    return i;
}

int ed_rows(const ELine *L, int width) {
    int rows = 0, cols = 0;
    size_t i = 0;
    do { i = ed_row_end(L->b, L->len, i, width, &cols); rows++; } while (i < L->len);
    return rows + (cols >= width);
}

void ed_locate(const ELine *L, size_t at, int width, int *row, int *col) {
    size_t from = 0, next;
    int cols = 0;
    *row = *col = 0;
    for (;;) {
        size_t end = ed_row_end(L->b, L->len, from, width, &cols);
        if (at < end) break;
        if (end >= L->len) {                          /* the end of the line */
            *col = cols;
            if (cols >= width) { ++*row; *col = 0; }
            return;
        }
        from = end; ++*row;
    }
    for (size_t i = from; i < at; i = next) {
        int w = glyph(L->b, L->len, i, *col, &next);
        if (next > at) break;                         /* inside a glyph: on its first cell */
        *col += w;
    }
}

char *ed_visible(const char *b, size_t from, size_t to) {
    char *out = malloc((to - from) * ED_TAB + 1), *o = out;
    if (!out) return NULL;
    int col = 0;
    size_t next;
    for (size_t i = from; i < to; i = next) {
        int w = glyph(b, to, i, col, &next);
        unsigned char ch = (unsigned char)b[i];
        if (ch == '\t') { memset(o, ' ', (size_t)w); o += w; }
        else if (next == i + 1 && (ch < 0x20 || ch >= 0x7f)) o += u8_encode(0xFFFD, o);
        else { memcpy(o, b + i, next - i); o += next - i; }
        col += w;
    }
    *o = '\0';
    return out;
}

/* ---- line primitives ------------------------------------------------------ */

/* Ensure line L can hold `need` more bytes (plus a trailing NUL). */
static void el_reserve(ELine *L, size_t need) {
    if (L->len + need + 1 <= L->cap) return;
    size_t cap = L->cap ? L->cap : 16;
    while (L->len + need + 1 > cap) cap *= 2;
    char *p = realloc(L->b, cap);
    if (!p) return;
    L->b = p; L->cap = cap;
}

/* Replace L's contents with the n bytes at s. */
static void el_set(ELine *L, const char *s, size_t n) {
    el_reserve(L, n);
    if (!L->b) return;
    memcpy(L->b, s, n);
    L->len = n; L->b[n] = '\0';
}

/* Insert n bytes from s at byte offset pos within L. */
static void el_insert(ELine *L, size_t pos, const char *s, size_t n) {
    el_reserve(L, n);
    if (!L->b) return;
    memmove(L->b + pos + n, L->b + pos, L->len - pos);
    memcpy(L->b + pos, s, n);
    L->len += n; L->b[L->len] = '\0';
}

/* Remove n bytes at byte offset pos within L (clamped to the line end). */
static void el_erase(ELine *L, size_t pos, size_t n) {
    if (pos + n > L->len) n = L->len - pos;
    memmove(L->b + pos, L->b + pos + n, L->len - pos - n);
    L->len -= n;
    if (L->b) L->b[L->len] = '\0';
}

/* ---- line-array primitives ------------------------------------------------ */

/* Ensure the line array can hold `need` more lines. */
static void lines_reserve(Editor *e, size_t need) {
    if (e->n + need <= e->cap) return;
    size_t cap = e->cap ? e->cap : 32;
    while (e->n + need > cap) cap *= 2;
    ELine *p = realloc(e->lines, cap * sizeof(ELine));
    if (!p) return;
    e->lines = p; e->cap = cap;
}

/* Insert a fresh empty line at index idx and return it. */
static ELine *lines_insert(Editor *e, size_t idx) {
    lines_reserve(e, 1);
    memmove(&e->lines[idx + 1], &e->lines[idx], (e->n - idx) * sizeof(ELine));
    memset(&e->lines[idx], 0, sizeof(ELine));
    e->n++;
    return &e->lines[idx];
}

/* Free and remove the line at idx, closing the gap. */
static void lines_remove(Editor *e, size_t idx) {
    free(e->lines[idx].b);
    memmove(&e->lines[idx], &e->lines[idx + 1], (e->n - idx - 1) * sizeof(ELine));
    e->n--;
}

/* ---- init / teardown / serialize ----------------------------------------- */

/* Split src into lines (on '\n' or CRLF); the cursor starts at the top-left. */
void editor_init(Editor *e, const char *src, size_t len) {
    memset(e, 0, sizeof *e);
    e->goal_col = -1;
    size_t start = 0;
    for (size_t i = 0; i <= len; i++) {
        if (i == len || src[i] == '\n') {
            ELine *L = lines_insert(e, e->n);
            L->cr = i < len && i > start && src[i - 1] == '\r';
            el_set(L, src + start, i - start - (size_t)L->cr);
            start = i + 1;
            if (i == len) break;
        }
    }
    if (e->n == 0) lines_insert(e, 0);   /* always at least one line */
}

/* Release the buffer and reset it to an empty state. */
void editor_free(Editor *e) {
    for (size_t i = 0; i < e->n; i++) free(e->lines[i].b);
    free(e->lines);
    memset(e, 0, sizeof *e);
}

/* Join the lines, each with the ending it had (no trailing newline), into an owned string. */
char *editor_source(const Editor *e, size_t *out_len) {
    size_t total = 0;
    for (size_t i = 0; i < e->n; i++) total += e->lines[i].len + 2; /* + CRLF */
    char *out = malloc(total + 1);
    if (!out) { if (out_len) *out_len = 0; return NULL; }
    size_t p = 0;
    for (size_t i = 0; i < e->n; i++) {
        memcpy(out + p, e->lines[i].b ? e->lines[i].b : "", e->lines[i].len);
        p += e->lines[i].len;
        if (i + 1 < e->n) {                  /* no trailing newline */
            if (e->lines[i].cr) out[p++] = '\r';
            out[p++] = '\n';
        }
    }
    out[p] = '\0';
    if (out_len) *out_len = p;
    return out;
}

/* ---- editing -------------------------------------------------------------- */

/* The line the cursor is on. */
static ELine *cur(Editor *e) { return &e->lines[e->cy]; }

/* Insert n bytes (no '\n') at the cursor and advance past them. */
void editor_insert(Editor *e, const char *s, size_t n) {
    el_insert(cur(e), e->cx, s, n);
    e->cx += n;
    e->dirty = 1;
    e->goal_col = -1;
}

/* Split the current line at the cursor, moving the tail to a new line below. */
void editor_newline(Editor *e) {
    ELine *L = cur(e);
    size_t tail_len = L->len - e->cx;
    char *tail = L->b ? L->b + e->cx : "";        /* avoid memcpy(NULL,0) UB on an empty line */
    ELine *nl = lines_insert(e, e->cy + 1);
    el_set(nl, tail, tail_len);
    /* truncate current line at the cursor (note lines_insert may realloc) */
    L = &e->lines[e->cy];
    nl = &e->lines[e->cy + 1];
    nl->cr = L->cr;                         /* the tail keeps the ending, the new break copies it, */
    if ((size_t)e->cy + 2 == e->n && e->cy > 0) L->cr = e->lines[e->cy - 1].cr;  /* or its neighbour's */
    L->len = e->cx;
    if (L->b) L->b[L->len] = '\0';
    e->cy++; e->cx = 0;
    e->dirty = 1;
    e->goal_col = -1;
}

/* Delete the rune before the cursor, or join with the previous line at col 0. */
void editor_backspace(Editor *e) {
    if (e->cx > 0) {
        ELine *L = cur(e);
        size_t prev = e->cx - rune_before(L->b, e->cx);
        el_erase(L, prev, e->cx - prev);
        e->cx = prev;
    } else if (e->cy > 0) {
        ELine *prevL = &e->lines[e->cy - 1];
        size_t join = prevL->len;
        ELine *L = cur(e);
        el_insert(prevL, prevL->len, L->b ? L->b : "", L->len);
        prevL->cr = L->cr;
        lines_remove(e, e->cy);
        e->cy--; e->cx = (int)join;
    } else {
        return;
    }
    e->dirty = 1;
    e->goal_col = -1;
}

/* Delete the rune at the cursor, or pull up the next line at end of line. */
void editor_delete(Editor *e) {
    ELine *L = cur(e);
    if ((size_t)e->cx < L->len) {
        el_erase(L, e->cx, rune_at(L->b, L->len, e->cx));
    } else if ((size_t)e->cy + 1 < e->n) {
        ELine *nl = &e->lines[e->cy + 1];
        el_insert(L, L->len, nl->b ? nl->b : "", nl->len);
        L->cr = nl->cr;
        lines_remove(e, e->cy + 1);
    } else {
        return;
    }
    e->dirty = 1;
    e->goal_col = -1;
}

/* ---- movement ------------------------------------------------------------- */

int editor_cursor_col(const Editor *e) {
    return ed_byte_to_col(e->lines[e->cy].b ? e->lines[e->cy].b : "", e->cx);
}

/* Move one rune left, wrapping to the end of the previous line. */
void editor_left(Editor *e) {
    if (e->cx > 0) {
        e->cx -= (int)rune_before(cur(e)->b, e->cx);
    } else if (e->cy > 0) {
        e->cy--;
        e->cx = (int)e->lines[e->cy].len;
    }
    e->goal_col = -1;
}

/* Move one rune right, wrapping to the start of the next line. */
void editor_right(Editor *e) {
    ELine *L = cur(e);
    if ((size_t)e->cx < L->len) {
        e->cx += (int)rune_at(L->b, L->len, e->cx);
    } else if ((size_t)e->cy + 1 < e->n) {
        e->cy++; e->cx = 0;
    }
    e->goal_col = -1;
}

/* move to a target display column on the current line, clamping to its end */
static void seek_goal(Editor *e) {
    ELine *L = cur(e);
    e->cx = (int)ed_col_to_byte(L->b ? L->b : "", L->len, e->goal_col);
}

/* Move up one line, keeping the goal column (set on the first vertical move). */
void editor_up(Editor *e) {
    if (e->goal_col < 0) e->goal_col = editor_cursor_col(e);
    if (e->cy > 0) { e->cy--; seek_goal(e); }
}

/* Move down one line, keeping the goal column. */
void editor_down(Editor *e) {
    if (e->goal_col < 0) e->goal_col = editor_cursor_col(e);
    if ((size_t)e->cy + 1 < e->n) { e->cy++; seek_goal(e); }
}

/* Jump to the start / end of the current line. */
void editor_home(Editor *e) { e->cx = 0; e->goal_col = -1; }
void editor_end(Editor *e)  { e->cx = (int)cur(e)->len; e->goal_col = -1; }

/* True for bytes that separate words: whitespace and ASCII punctuation. A word
 * is a run of alphanumerics, '_', or non-ASCII (UTF-8) bytes, so accented
 * letters stay inside a word while punctuation stops the jump. */
static int ed_wordsep(unsigned char b) {
    if (b >= 0x80) return 0;
    return !(isalnum(b) || b == '_');
}

/* Move to the start of the previous word (skip separators, then the word);
 * wraps to the end of the previous line when already at column 0. */
void editor_word_left(Editor *e) {
    if (e->cx == 0) { editor_left(e); return; }
    ELine *L = cur(e);
    int p = e->cx;
    while (p > 0 && ed_wordsep((unsigned char)L->b[p - 1])) p--;
    while (p > 0 && !ed_wordsep((unsigned char)L->b[p - 1])) p--;
    e->cx = p;
    e->goal_col = -1;
}

/* Move to the end of the current or next word (skip separators, then the
 * word) — the macOS/emacs Option-arrow convention; wraps to the start of the
 * next line when already at the end. */
void editor_word_right(Editor *e) {
    ELine *L = cur(e);
    if ((size_t)e->cx >= L->len) { editor_right(e); return; }
    int p = e->cx, n = (int)L->len;
    while (p < n && ed_wordsep((unsigned char)L->b[p])) p++;
    while (p < n && !ed_wordsep((unsigned char)L->b[p])) p++;
    e->cx = p;
    e->goal_col = -1;
}
