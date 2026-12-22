/* render.c — glance's Markdown renderer: md4c → structured Doc.
 *
 * md4c parses; the callbacks here build a Doc (lines of styled runs). Inline
 * flow is word-wrapped to the target width. Block constructs (headings, lists,
 * quotes, code fences, tables, rules) get their own styling. A Style stack
 * tracks nested inline emphasis so leaving a span restores exactly the style
 * that was active before it (including a heading's colour).
 */
#include "render.h"
#include "frontmatter.h"
#include "theme.h"
#include "preprocess.h"
#include "highlight.h"
#include "image_size.h"
#include "util.h"   /* u8_fit, u8_display_width, u8_clean, path_resolve */

#include <md4c.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* ---- palette -------------------------------------------------------------- */
/* Element colours now come from the active Theme (see theme.h); these thin
 * accessors keep the call sites in this file readable. */

/* Build a colour from its components. */
static RGB rgb(uint8_t r, uint8_t g, uint8_t b) { RGB c = {r, g, b}; return c; }

/* Heading colour by level (1..6). */
static RGB heading_fg(const Theme *t, int level) {
    if (level < 1) level = 1;
    if (level > 6) level = 6;
    return t->heading[level - 1];
}
/* The theme's colour for each kind of text. */
static RGB code_bg(const Theme *t)   { return t->code_bg; }
static RGB code_fg(const Theme *t)   { return t->code_fg; }
static RGB link_fg(const Theme *t)   { return t->link; }
static RGB accent_fg(const Theme *t) { return t->accent; }
static RGB quote_fg(const Theme *t)  { return t->quote; }
static RGB rule_fg(const Theme *t)   { return t->rule; }

/* Background bar behind a top-level heading (level 1/2); the muted tint follows
 * the theme's polarity so the bright heading foreground still reads on top. */
static RGB heading_bg(const Theme *t, int level) {
    if (t->dark) return level == 1 ? rgb(64, 36, 64) : rgb(28, 50, 66);
    return level == 1 ? rgb(246, 226, 246) : rgb(222, 238, 248);
}

/* Foreground for a syntax-highlight token kind. HL_TEXT maps to the plain code
 * colour (set up in theme.c) so un-tokenised code keeps the box's look. */
static RGB hl_fg(HLKind k, const Theme *t) { return t->syntax[k]; }

/* ---- renderer state ------------------------------------------------------- */

#define MAX_LIST  16
#define MAX_STYLE 32
#define MAX_COLS  128   /* md4c reads no table wider than this (TABLE_MAXCOLCOUNT) */

/* A table cell: a small list of styled runs plus its display width. */
typedef struct { Run *runs; size_t nrun, cap; int width; } Cell;
/* A table row: one cell per column of the table; header rows render bold. */
typedef struct { Cell *cells; int ncell, header; } TRow;

typedef struct {
    Doc  *doc;
    int   width;
    const Theme *theme;
    const char *basedir;   /* document directory, for sizing local images */

    /* pending visual line being assembled */
    Run  *line; size_t line_n, line_cap;
    int   line_cols, line_has;

    /* pending word (may hold >1 run if styles change mid-word) */
    Run  *word; size_t word_n, word_cap;
    int   word_cols;

    /* current inline style + a save stack for nested spans/blocks */
    Style cur;
    Style stack[MAX_STYLE]; int sp;
    char *cur_link;        /* href of the enclosing link span, or NULL */

    /* block context */
    int     in_code, in_html;
    char   *code_buf; size_t code_len, code_cap;
    int     code_col;      /* column where the current code line's text starts */
    int     code_lang;     /* hl_lang() id for the current fence, or -1 */
    HLState hl;            /* multi-line highlighter state within the fence */

    /* image span being collected: src + the alt text accumulated from it */
    int    in_image;
    char  *img_src;
    char  *img_alt; size_t img_alt_len, img_alt_cap;

    /* table buffering: rows collected here, emitted aligned on leave TABLE */
    int      in_table, in_cell, tbl_header;
    int      tbl_ncol, tbl_col, tbl_nrow, tbl_rowcap;
    MD_ALIGN tbl_align[MAX_COLS];
    TRow    *tbl_rows;

    int    quote_depth;
    int    list_depth;
    char   list_mark[MAX_LIST];
    int    ol_next[MAX_LIST];
    int    li_pending;
    int    heading;        /* current heading level (inside MD_BLOCK_H) */
    int    heading_start;  /* doc line index where the heading's text begins */

    /* exact source-line mapping: md4c hands text pointers that index into the
     * (preprocessed) source, so an offset gives the source line directly. */
    const char   *pp;        /* preprocessed source base */
    size_t        pp_len;
    const size_t *ls;        /* pp line-start byte offsets */
    int           nls;
    const int    *map;       /* pp-line -> source-line (0-based), or NULL */
    int           nmap;
    int    skipped;          /* source lines above the parsed text (frontmatter) */
    int    cur_src;          /* 1-based source line of the latest text, or 0 */
    int    line_src;         /* source line tagged onto the pending Doc line, or 0 */
    int    code_line_src;    /* source line of the next code-block line to emit */
} R;

/* ---- run / line builders -------------------------------------------------- */

/* Append a copy of (text,len,st) to a growable run array, with a space for a tab or a
 * carriage return, which would move the terminal's cursor. Returns -1 on OOM. */
static int runs_push(Run **arr, size_t *n, size_t *cap,
                     const char *text, size_t len, Style st) {
    if (*n == *cap) {
        size_t nc = *cap ? *cap * 2 : 8;
        Run *p = realloc(*arr, nc * sizeof(Run));
        if (!p) return -1;
        *arr = p; *cap = nc;
    }
    char *t = malloc(len + 1);
    if (!t) return -1;
    for (size_t i = 0; i < len; i++) t[i] = text[i] == '\t' || text[i] == '\r' ? ' ' : text[i];
    t[len] = '\0';
    (*arr)[*n].text = t;
    (*arr)[*n].len  = len;
    (*arr)[*n].st   = st;
    (*arr)[*n].link = NULL;
    (*n)++;
    return 0;
}

/* 1-based source line of the text at pointer `t` — md4c hands out pointers that
 * index into the preprocessed source, so the byte offset maps straight to a line
 * (via the pp-line starts and the pp->src line map). 0 if `t` isn't source-backed
 * (entities, soft breaks, and other synthesised text use private buffers). */
static int src_line_at(R *r, const char *t) {
    if (!r->pp || t < r->pp) return 0;
    size_t off = (size_t)(t - r->pp);
    if (off >= r->pp_len) return 0;
    int lo = 0, hi = r->nls - 1, ppl = 0;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (r->ls[mid] <= off) { ppl = mid; lo = mid + 1; } else hi = mid - 1;
    }
    int src = (ppl < r->nmap) ? r->map[ppl] : ppl;
    return r->skipped + src + 1;
}

/* Save / restore the current inline style around a nested span or block; levels past
 * MAX_STYLE are counted but not saved, so the ones below still restore in order. */
static void style_push(R *r) { if (r->sp++ < MAX_STYLE) r->stack[r->sp - 1] = r->cur; }
static void style_pop(R *r)  { if (r->sp > 0 && --r->sp < MAX_STYLE) r->cur = r->stack[r->sp]; }

/* commit the pending line (even if empty) as a Doc line, then reset it */
static void line_commit(R *r) {
    Doc *d = r->doc;
    if (d->nline == d->cap) {
        size_t nc = d->cap ? d->cap * 2 : 64;
        Line *p = realloc(d->lines, nc * sizeof(Line));
        if (!p) return;
        d->lines = p; d->cap = nc;
    }
    Line *L = &d->lines[d->nline++];
    L->runs = r->line; L->nrun = r->line_n; L->cap = r->line_cap;
    L->cols = r->line_cols;
    L->source_line = r->line_src;   /* exact source line of this line's text, or 0 */
    L->heading = 0;
    L->fill = 0; L->fill_bg = rgb(0, 0, 0);
    L->image = NULL; L->img_rows = 0;
    /* hand ownership of the run array to the line; start a fresh one */
    r->line = NULL; r->line_n = 0; r->line_cap = 0;
    r->line_cols = 0; r->line_has = 0;
    r->line_src = 0;                /* next line re-derives its own source line */
}

/* Wrap a heading line's runs in a one-cell coloured pad on each side, so the
 * background reads as a chip — [ text ] — rather than a full-width bar. The
 * heading's own runs (and their separator spaces) already carry the bg. */
static void heading_pad(Line *L, RGB bg) {
    if (L->cols <= 0) return;                 /* skip an empty heading line */
    Run *nr = realloc(L->runs, (L->nrun + 2) * sizeof *L->runs);
    if (!nr) return;
    L->runs = nr;
    memmove(&L->runs[1], &L->runs[0], L->nrun * sizeof *L->runs);
    Style ps; memset(&ps, 0, sizeof ps); ps.has_bg = 1; ps.bg = bg;
    char *lead = malloc(2), *trail = malloc(2);
    if (lead)  { lead[0] = ' '; lead[1] = '\0'; }
    if (trail) { trail[0] = ' '; trail[1] = '\0'; }
    L->runs[0].text = lead;  L->runs[0].len = lead ? 1 : 0;
    L->runs[0].st = ps;      L->runs[0].link = NULL;
    L->runs[L->nrun + 1].text = trail; L->runs[L->nrun + 1].len = trail ? 1 : 0;
    L->runs[L->nrun + 1].st = ps;      L->runs[L->nrun + 1].link = NULL;
    L->nrun += 2;
    L->cols += 2;
}

/* Add (text,len) to the pending line in style st, linked to `link` when not NULL. */
static void line_run(R *r, const char *text, size_t len, Style st, const char *link) {
    if (runs_push(&r->line, &r->line_n, &r->line_cap, text, len, st) != 0) return;
    if (link) r->line[r->line_n - 1].link = strdup(link);
    r->line_cols += u8_display_width(text, len);
}

/* Push `k` spaces (plain style) onto the current line. */
static void push_spaces(R *r, int k) {
    char buf[64];
    memset(buf, ' ', sizeof buf);
    Style plain; memset(&plain, 0, sizeof plain);
    for (; k > 0; k -= (int)sizeof buf)
        line_run(r, buf, k < (int)sizeof buf ? (size_t)k : sizeof buf, plain, NULL);
}

/* ensure the current line has its block indentation + quote bar prepended */
static void line_start_indent(R *r) {
    int pad = r->list_depth * 2 + r->quote_depth * 2;
    if (pad > r->width / 2) pad = r->width / 2;    /* deep nesting leaves room for the text */
    push_spaces(r, pad);
    if (r->quote_depth > 0) {
        Style q; memset(&q, 0, sizeof q);
        q.has_fg = 1; q.fg = quote_fg(r->theme); q.dim = 1;
        line_run(r, "\xe2\x94\x82 ", 4, q, NULL);   /* "│ " */
    }
}

/* Place a run of a word too long for any line, breaking it where the line is full: after
 * its last space there (inline code holds spaces), else between two characters. */
static void break_run(R *r, const Run *w) {
    const char *s = w->text;
    size_t n = w->len, cut;
    while ((cut = u8_fit(s, n, r->width - r->line_cols, NULL)) < n) {
        size_t sp = cut;
        while (sp > 0 && s[sp-1] != ' ') sp--;
        if (sp) cut = sp;
        if (!cut && !r->line_has) {                /* narrower than one glyph: draw it anyway */
            int one = 1;
            while (!(cut = u8_fit(s, n, one, NULL))) one++;
        }
        if (cut) line_run(r, s, cut, w->st, w->link);
        s += cut; n -= cut;
        int src = r->line_src;
        line_commit(r);
        line_start_indent(r);
        r->line_src = src;
    }
    if (n) { line_run(r, s, n, w->st, w->link); r->line_has = 1; }
}

/* flush the pending word onto the current line, wrapping if it would overflow */
static void flush_word(R *r) {
    if (r->word_n == 0) return;
    int need = r->word_cols + (r->line_has ? 1 : 0);
    if (r->line_has && r->line_cols + need > r->width) {
        line_commit(r);
    }
    if (!r->line_has) {
        line_start_indent(r);
    } else {
        Style sep; memset(&sep, 0, sizeof sep);
        if (r->cur.has_bg) { sep.has_bg = 1; sep.bg = r->cur.bg; }  /* keep a bar continuous */
        line_run(r, " ", 1, sep, NULL);
    }
    if (r->line_src == 0) r->line_src = r->cur_src;   /* first word -> source line */
    int fits = r->line_cols + r->word_cols <= r->width;
    for (size_t i = 0; i < r->word_n; i++) {
        Run *w = &r->word[i];
        if (fits) line_run(r, w->text, w->len, w->st, w->link);
        else      break_run(r, w);
        free(w->text); free(w->link);
    }
    r->line_has = 1;
    r->word_n = 0;
    r->word_cols = 0;
}

/* push a styled run onto the pending word, tagging it with the active link */
static void word_run(R *r, const char *text, size_t len, Style st) {
    if (runs_push(&r->word, &r->word_n, &r->word_cap, text, len, st) != 0) return;
    if (r->cur_link) r->word[r->word_n - 1].link = strdup(r->cur_link);
    r->word_cols += u8_display_width(text, len);
}

/* feed normal inline text, splitting on whitespace into wrappable words */
static void feed_text(R *r, const char *s, size_t n) {
    size_t i = 0;
    while (i < n) {
        if (strchr(" \t\r\n", s[i])) {       /* a line break too: raw HTML may hold one */
            flush_word(r);
            i++;
            continue;
        }
        size_t start = i;
        while (i < n && !strchr(" \t\r\n", s[i])) i++;
        word_run(r, s + start, i - start, r->cur);
    }
}

/* Accumulate raw code-block bytes; split into lines on leave_block. */
static void code_buf_append(R *r, const char *s, size_t n) {
    if (r->code_len + n + 1 > r->code_cap) {
        size_t nc = r->code_cap ? r->code_cap : 256;
        while (r->code_len + n + 1 > nc) nc *= 2;
        char *p = realloc(r->code_buf, nc);
        if (!p) return;
        r->code_buf = p; r->code_cap = nc;
    }
    memcpy(r->code_buf + r->code_len, s, n);
    r->code_len += n;
}

/* Push one highlighted span of a code line: token colour over the code bg. */
static void hl_emit_run(void *ud, HLKind kind, const char *s, size_t len) {
    R *r = ud;
    if (len == 0) return;
    Style cs; memset(&cs, 0, sizeof cs);
    cs.has_fg = 1; cs.fg = hl_fg(kind, r->theme);
    cs.has_bg = 1; cs.bg = code_bg(r->theme);
    if (kind == HL_COMMENT) cs.dim = 1;
    while (len) {                                 /* a tab reaches the next stop, as in md4c */
        size_t t = 0;
        while (t < len && s[t] != '\t') t++;
        if (t) line_run(r, s, t, cs, NULL);
        if (t == len) return;
        do line_run(r, " ", 1, cs, NULL); while ((r->line_cols - r->code_col) % 4);
        s += t + 1; len -= t + 1;
    }
}

/* emit one code-block line: indent + (highlighted) text + bg fill to width */
static void code_line(R *r, const char *s, size_t n) {
    line_start_indent(r);
    Style cs; memset(&cs, 0, sizeof cs);
    cs.has_fg = 1; cs.fg = code_fg(r->theme);
    cs.has_bg = 1; cs.bg = code_bg(r->theme);
    /* leading space inside the box */
    line_run(r, " ", 1, cs, NULL);
    r->code_col = r->line_cols;
    hl_line(r->code_lang, &r->hl, s, n, hl_emit_run, r);
    /* mark the line for bg fill to the right edge */
    r->line_has = 1;
    if (r->code_line_src > 0) r->line_src = r->code_line_src++;  /* code is 1:1 with source */
    line_commit(r);
    Line *L = &r->doc->lines[r->doc->nline - 1];
    L->fill = 1; L->fill_bg = code_bg(r->theme);
}

/* ---- tables --------------------------------------------------------------- */
/* A table is buffered whole (its cells stream in as inline text), then emitted
 * as aligned, bordered Doc lines once md4c closes it — only then are all the
 * column widths known. Box-drawing pieces: */
#define BOX_H  "\xe2\x94\x80"  /* ─ */
#define BOX_V  "\xe2\x94\x82"  /* │ */
#define BOX_TL "\xe2\x94\x8c"  /* ┌ */
#define BOX_TM "\xe2\x94\xac"  /* ┬ */
#define BOX_TR "\xe2\x94\x90"  /* ┐ */
#define BOX_ML "\xe2\x94\x9c"  /* ├ */
#define BOX_MM "\xe2\x94\xbc"  /* ┼ */
#define BOX_MR "\xe2\x94\xa4"  /* ┤ */
#define BOX_BL "\xe2\x94\x94"  /* └ */
#define BOX_BM "\xe2\x94\xb4"  /* ┴ */
#define BOX_BR "\xe2\x94\x98"  /* ┘ */

/* Style for the table's box-drawing rules. */
static Style border_style(const Theme *t) {
    Style bs; memset(&bs, 0, sizeof bs);
    bs.has_fg = 1; bs.fg = rule_fg(t); bs.dim = 1;
    return bs;
}

/* The row currently being filled (grows the row array as needed), or NULL. */
static TRow *tbl_currow(R *r) {
    if (r->tbl_nrow >= r->tbl_rowcap) {
        int nc = r->tbl_rowcap ? r->tbl_rowcap * 2 : 8;
        TRow *p = realloc(r->tbl_rows, (size_t)nc * sizeof(TRow));
        if (!p) return NULL;
        r->tbl_rows = p; r->tbl_rowcap = nc;
    }
    return &r->tbl_rows[r->tbl_nrow];
}

/* Append a styled run to the current table cell, carrying any active link. */
static void cell_push(R *r, const char *s, size_t n, Style st) {
    if (r->tbl_nrow >= r->tbl_rowcap || r->tbl_col >= r->tbl_ncol || !r->tbl_rows[r->tbl_nrow].cells) return;
    Cell *cell = &r->tbl_rows[r->tbl_nrow].cells[r->tbl_col];
    if (runs_push(&cell->runs, &cell->nrun, &cell->cap, s, n, st) == 0) {
        if (r->cur_link) cell->runs[cell->nrun - 1].link = strdup(r->cur_link);
        cell->width += u8_display_width(s, n);
    }
}

/* Emit one horizontal rule: left corner, dashes per column, right corner. */
static void emit_border(R *r, const char *L, const char *M, const char *Rt,
                        const int *colw, int ncol) {
    line_start_indent(r);
    int vis = 1; for (int c = 0; c < ncol; c++) vis += colw[c] + 3;  /* 2 pad + 1 junction */
    char *buf = malloc((size_t)vis * 3 + 8);
    if (!buf) return;
    size_t p = 0;
    memcpy(buf + p, L, 3); p += 3;
    for (int c = 0; c < ncol; c++) {
        for (int k = 0; k < colw[c] + 2; k++) { memcpy(buf + p, BOX_H, 3); p += 3; }
        const char *j = (c == ncol - 1) ? Rt : M;
        memcpy(buf + p, j, 3); p += 3;
    }
    line_run(r, buf, p, border_style(r->theme), NULL);
    free(buf);
    r->line_has = 1;
    line_commit(r);
}

/* Emit one content row: vertical rules around each cell, padded per alignment. */
static void emit_row(R *r, TRow *row, const int *colw, int ncol) {
    line_start_indent(r);
    Style bs = border_style(r->theme);
    line_run(r, BOX_V, 3, bs, NULL);
    for (int c = 0; c < ncol; c++) {
        Cell *cell = (c < row->ncell) ? &row->cells[c] : NULL;
        int pad = colw[c] - (cell ? cell->width : 0); if (pad < 0) pad = 0;
        int lpad = 0, rpad = pad;
        if (r->tbl_align[c] == MD_ALIGN_RIGHT)       { lpad = pad; rpad = 0; }
        else if (r->tbl_align[c] == MD_ALIGN_CENTER) { lpad = pad / 2; rpad = pad - lpad; }
        push_spaces(r, 1);          /* left cell padding inside the rule */
        push_spaces(r, lpad);
        if (cell) for (size_t k = 0; k < cell->nrun; k++) {
            Run *rn = &cell->runs[k];
            line_run(r, rn->text, rn->len, rn->st, rn->link);
        }
        push_spaces(r, rpad);
        push_spaces(r, 1);
        line_run(r, BOX_V, 3, bs, NULL);
    }
    r->line_has = 1;
    line_commit(r);
}

/* Turn the buffered table into bordered, column-aligned Doc lines. */
static void table_emit(R *r) {
    int ncol = r->tbl_ncol;
    if (ncol <= 0 || ncol > MAX_COLS) return;
    int colw[MAX_COLS];
    for (int c = 0; c < ncol; c++) colw[c] = 1;   /* keep empty columns visible */
    for (int i = 0; i < r->tbl_nrow; i++) {
        TRow *row = &r->tbl_rows[i];
        for (int c = 0; c < ncol && c < row->ncell; c++)
            if (row->cells[c].width > colw[c]) colw[c] = row->cells[c].width;
    }
    emit_border(r, BOX_TL, BOX_TM, BOX_TR, colw, ncol);
    for (int i = 0; i < r->tbl_nrow; i++) {
        TRow *row = &r->tbl_rows[i];
        emit_row(r, row, colw, ncol);
        if (row->header && (i + 1 >= r->tbl_nrow || !r->tbl_rows[i + 1].header))
            emit_border(r, BOX_ML, BOX_MM, BOX_MR, colw, ncol);
    }
    emit_border(r, BOX_BL, BOX_BM, BOX_BR, colw, ncol);
}

/* Free every buffered cell/row and reset table state. */
static void table_free(R *r) {
    for (int i = 0; i < r->tbl_nrow; i++) {
        TRow *row = &r->tbl_rows[i];
        for (int c = 0; c < row->ncell; c++) {
            Cell *cell = &row->cells[c];
            for (size_t k = 0; k < cell->nrun; k++) { free(cell->runs[k].text); free(cell->runs[k].link); }
            free(cell->runs);
        }
        free(row->cells);
    }
    free(r->tbl_rows);
    r->tbl_rows = NULL;
    r->tbl_nrow = r->tbl_rowcap = r->tbl_ncol = r->tbl_col = 0;
    r->in_table = r->in_cell = r->tbl_header = 0;
}

/* Emit a pending list item's bullet ("•") or number ("N.") before its text. */
static void li_marker(R *r) {
    if (!r->li_pending) return;
    r->li_pending = 0;
    int d = r->list_depth - 1;
    char buf[32];
    Style ms; memset(&ms, 0, sizeof ms);
    ms.has_fg = 1; ms.fg = accent_fg(r->theme);
    if (d >= 0 && d < MAX_LIST && r->list_mark[d]) {
        snprintf(buf, sizeof buf, "%d.", r->ol_next[d]++);
        word_run(r, buf, strlen(buf), ms);
    } else {
        word_run(r, "\xe2\x80\xa2", 3, ms);   /* • */
    }
    Style plain; memset(&plain, 0, sizeof plain);
    word_run(r, " ", 1, plain);
}

/* ---- images --------------------------------------------------------------- */
/* An image renders as its own block: a placeholder line plus reserved rows the
 * TUI blits the decoded picture over (the CLI just shows the placeholder). */
#define IMG_ROWS 8

/* Reserve a row count matching the picture's aspect ratio (a terminal cell is
 * about twice as tall as wide, so a square image needs roughly half as many
 * rows as columns). Falls back to a default when the file can't be measured. */
static int image_rows(R *r, const char *src) {
    char *path = path_resolve(r->basedir, src);
    int rows = IMG_ROWS, iw, ih;
    if (path && img_pixel_size(path, &iw, &ih) && iw > 0 && ih > 0) {
        int target = r->width > 72 ? 72 : r->width;            /* cap display width */
        double rr = (double)ih / iw * target * 0.5 + 0.5;      /* 0.5 = cell w/h */
        rows = rr < 3 ? 3 : (rr > 20 ? 20 : (int)rr);
    }
    free(path);
    return rows;
}

/* Accumulate an image's alt text (it arrives as text events inside the span). */
static void img_alt_append(R *r, const char *s, size_t n) {
    if (r->img_alt_len + n + 1 > r->img_alt_cap) {
        size_t nc = r->img_alt_cap ? r->img_alt_cap : 64;
        while (r->img_alt_len + n + 1 > nc) nc *= 2;
        char *p = realloc(r->img_alt, nc);
        if (!p) return;
        r->img_alt = p; r->img_alt_cap = nc;
    }
    memcpy(r->img_alt + r->img_alt_len, s, n);
    r->img_alt_len += n;
}

/* Emit the placeholder (▦ alt, wrapped, linked to the source so Enter opens it) and
 * the reserved blank rows that give the picture somewhere to be drawn. In a table cell
 * there is no room to reserve: the label stands in the cell. */
static void emit_image(R *r) {
    Style is; memset(&is, 0, sizeof is);
    is.has_fg = 1; is.fg = link_fg(r->theme); is.underline = 1;
    const char *label = r->img_alt_len ? r->img_alt : (r->img_src ? r->img_src : "image");
    size_t ll = r->img_alt_len ? r->img_alt_len : strlen(label);
    char *outer = r->cur_link;                  /* the picture's own link, inside another */
    r->cur_link = r->img_src;
    if (r->in_cell) {
        cell_push(r, "\xe2\x96\xa6 ", 4, is);   /* ▦ */
        cell_push(r, label, ll, is);
        r->cur_link = outer;
        return;
    }
    li_marker(r);
    flush_word(r);
    if (r->line_has) line_commit(r);
    size_t first = r->doc->nline;
    Style around = r->cur;
    r->cur = is;
    word_run(r, "\xe2\x96\xa6 ", 4, is);
    feed_text(r, label, ll);
    flush_word(r);
    line_commit(r);
    r->cur = around;
    r->cur_link = outer;
    if (r->doc->nline <= first) return;         /* out of memory */
    Line *L = &r->doc->lines[first];
    L->image = r->img_src ? strdup(r->img_src) : NULL;
    L->img_rows = r->img_src ? image_rows(r, r->img_src) : IMG_ROWS;
    for (int left = L->img_rows - (int)(r->doc->nline - first); left > 0; left--)
        line_commit(r);                         /* reserved rows */
}

/* ---- md4c callbacks ------------------------------------------------------- */
/* md4c invokes enter/leave_block, enter/leave_span, and text in document order;
 * each one mutates the renderer state R and emits runs/lines. */

/* Finish the text above a new block: an item of a tight list has no paragraph around
 * its text, so nothing else ends it. A block that draws no first word of its own (a
 * list, code, a table, a rule) leaves the item's bullet on a line by itself. */
static void end_text(R *r, MD_BLOCKTYPE next) {
    if (next == MD_BLOCK_UL || next == MD_BLOCK_OL || next == MD_BLOCK_CODE ||
        next == MD_BLOCK_TABLE || next == MD_BLOCK_HR) li_marker(r);
    flush_word(r);
    if (r->line_has) line_commit(r);
}

/* Open a block: set up styling, indentation, list/quote nesting, or a rule. */
static int cb_enter_block(MD_BLOCKTYPE type, void *detail, void *ud) {
    R *r = ud;
    if (!r->in_table) end_text(r, type);
    switch (type) {
        case MD_BLOCK_DOC: break;
        case MD_BLOCK_H: {
            MD_BLOCK_H_DETAIL *d = detail;
            r->heading = (int)d->level;
            r->heading_start = (int)r->doc->nline;  /* first heading line index */
            r->cur_src = 0;         /* no text of its own yet: never the line of the block above */
            style_push(r);
            r->cur.bold = 1; r->cur.has_fg = 1;
            r->cur.fg = heading_fg(r->theme, r->heading);
            if (r->heading <= 2) {                  /* title/subtitle: coloured bar */
                r->cur.has_bg = 1;
                r->cur.bg = heading_bg(r->theme, r->heading);
                r->width -= 2;                      /* room for the bar's padding */
            }
            break;
        }
        case MD_BLOCK_P: break;
        case MD_BLOCK_QUOTE: r->quote_depth++; break;
        case MD_BLOCK_UL:
            if (r->list_depth < MAX_LIST) r->list_mark[r->list_depth] = 0;
            r->list_depth++;
            break;
        case MD_BLOCK_OL: {
            MD_BLOCK_OL_DETAIL *d = detail;
            if (r->list_depth < MAX_LIST) {
                r->list_mark[r->list_depth] = 1;
                r->ol_next[r->list_depth] = (int)d->start;
            }
            r->list_depth++;
            break;
        }
        case MD_BLOCK_LI: r->li_pending = 1; r->cur_src = 0; break;
        case MD_BLOCK_HR: {
            Style rs; memset(&rs, 0, sizeof rs);
            rs.has_fg = 1; rs.fg = rule_fg(r->theme); rs.dim = 1;
            char bar[3 * 256]; int w = r->width; if (w > 256) w = 256;
            int p = 0;
            for (int i = 0; i < w; i++) { memcpy(bar + p, "\xe2\x94\x80", 3); p += 3; }
            runs_push(&r->line, &r->line_n, &r->line_cap, bar, p, rs);
            r->line_cols = w; r->line_has = 1;
            line_commit(r);
            break;
        }
        case MD_BLOCK_HTML: r->in_html = 1; break;
        case MD_BLOCK_CODE: {
            MD_BLOCK_CODE_DETAIL *d = detail;
            r->in_code = 1; r->code_len = 0;
            r->code_line_src = 0;       /* set from the first code line's offset */
            memset(&r->hl, 0, sizeof r->hl);
            r->code_lang = (d && d->lang.text) ? hl_lang(d->lang.text, d->lang.size) : -1;
            break;
        }
        case MD_BLOCK_TABLE: {
            MD_BLOCK_TABLE_DETAIL *d = detail;
            r->in_table = 1; r->tbl_nrow = 0; r->tbl_col = 0;
            r->tbl_ncol = d ? (int)d->col_count : 0;
            if (r->tbl_ncol > MAX_COLS) r->tbl_ncol = MAX_COLS;
            for (int c = 0; c < MAX_COLS; c++) r->tbl_align[c] = MD_ALIGN_DEFAULT;
            break;
        }
        case MD_BLOCK_THEAD: r->tbl_header = 1; break;
        case MD_BLOCK_TBODY: r->tbl_header = 0; break;
        case MD_BLOCK_TR: {
            TRow *row = tbl_currow(r);
            if (row) *row = (TRow){ calloc((size_t)r->tbl_ncol + 1, sizeof(Cell)), 0, r->tbl_header };
            r->tbl_col = 0;
            break;
        }
        case MD_BLOCK_TH:
        case MD_BLOCK_TD: {
            MD_BLOCK_TD_DETAIL *d = detail;
            if (d && r->tbl_col >= 0 && r->tbl_col < MAX_COLS) r->tbl_align[r->tbl_col] = d->align;
            style_push(r);
            if (type == MD_BLOCK_TH) r->cur.bold = 1;
            r->in_cell = 1;
            break;
        }
        default: break;
    }
    return 0;
}

/* Close a block: flush its line(s) and add the trailing blank line / spacing. */
static int cb_leave_block(MD_BLOCKTYPE type, void *detail, void *ud) {
    R *r = ud;
    (void)detail;
    switch (type) {
        case MD_BLOCK_DOC: break;
        case MD_BLOCK_H:
            flush_word(r);
            style_pop(r);
            if (r->line_has) line_commit(r);
            if (r->heading <= 2) r->width += 2;
            /* tag the heading's first line so the TOC can find it; for a title/
             * subtitle, wrap each heading line's text in a one-cell coloured pad
             * so the background reads as a chip — [ text ] — not a full-width bar. */
            if (r->heading_start < (int)r->doc->nline) {
                r->doc->lines[r->heading_start].heading = r->heading;
                if (r->heading <= 2) {
                    RGB hbg = heading_bg(r->theme, r->heading);
                    for (int li = r->heading_start; li < (int)r->doc->nline; li++)
                        heading_pad(&r->doc->lines[li], hbg);
                }
            }
            line_commit(r);            /* blank line after heading */
            r->heading = 0;
            break;
        case MD_BLOCK_P:
            flush_word(r);
            if (r->line_has) line_commit(r);
            line_commit(r);            /* blank line after paragraph */
            break;
        case MD_BLOCK_QUOTE:
            if (r->quote_depth) r->quote_depth--;
            break;
        case MD_BLOCK_UL:
        case MD_BLOCK_OL:
            if (r->list_depth) r->list_depth--;
            if (r->list_depth == 0) line_commit(r);
            break;
        case MD_BLOCK_LI:
            li_marker(r);              /* an empty item still counts */
            flush_word(r);
            if (r->line_has) line_commit(r);
            break;
        case MD_BLOCK_HR: break;
        case MD_BLOCK_HTML:
            flush_word(r);
            if (r->line_has) line_commit(r);
            line_commit(r);            /* blank line after the HTML */
            r->in_html = 0;
            break;
        case MD_BLOCK_CODE: {
            size_t n = r->code_len;
            const char *b = r->code_buf ? r->code_buf : "";
            size_t start = 0;
            for (size_t i = 0; i < n; i++) {
                if (b[i] == '\n') { code_line(r, b + start, i - start); start = i + 1; }
            }
            if (start < n) code_line(r, b + start, n - start);
            r->in_code = 0;
            line_commit(r);            /* blank line after code block */
            break;
        }
        case MD_BLOCK_TH:
        case MD_BLOCK_TD:
            style_pop(r);
            r->in_cell = 0;
            if (r->tbl_nrow < r->tbl_rowcap && r->tbl_col < r->tbl_ncol && r->tbl_rows[r->tbl_nrow].cells)
                r->tbl_rows[r->tbl_nrow].ncell = r->tbl_col + 1;
            r->tbl_col++;
            break;
        case MD_BLOCK_THEAD:
        case MD_BLOCK_TBODY:
            break;
        case MD_BLOCK_TR:
            if (r->tbl_nrow < r->tbl_rowcap) r->tbl_nrow++;
            break;
        case MD_BLOCK_TABLE:
            table_emit(r);
            table_free(r);
            line_commit(r);            /* blank line after table */
            break;
        default: break;
    }
    return 0;
}

/* A link target or image source from md4c, with its character references decoded
 * (`?a=1&amp;b=2`), or NULL when it is empty. */
static char *attr_dup(const MD_ATTRIBUTE *a) {
    char *out = a->size ? malloc(a->size + 1) : NULL;
    size_t o = 0;
    for (int i = 0; out && a->substr_offsets[i] < a->size; i++) {
        const char *s = a->text + a->substr_offsets[i];
        size_t n = a->substr_offsets[i+1] - a->substr_offsets[i], got = 0;
        char dec[4];
        if (a->substr_types[i] == MD_TEXT_ENTITY) got = u8_entity(s, n, dec);
        memcpy(out + o, got ? dec : s, got ? got : n);
        o += got ? got : n;
    }
    if (out) out[o] = '\0';
    return out;
}

/* Open an inline span: push the style and apply the span's emphasis/colour. */
static int cb_enter_span(MD_SPANTYPE type, void *detail, void *ud) {
    R *r = ud;
    (void)detail;
    style_push(r);
    switch (type) {
        case MD_SPAN_STRONG: r->cur.bold = 1; break;
        case MD_SPAN_EM:     r->cur.italic = 1; break;
        case MD_SPAN_DEL:    r->cur.strike = 1; break;
        case MD_SPAN_U:      r->cur.underline = 1; break;
        case MD_SPAN_CODE:
            r->cur.has_fg = 1; r->cur.fg = code_fg(r->theme);
            r->cur.has_bg = 1; r->cur.bg = code_bg(r->theme);
            break;
        case MD_SPAN_A: {
            MD_SPAN_A_DETAIL *d = detail;
            free(r->cur_link);
            r->cur_link = attr_dup(&d->href);
            r->cur.underline = 1; r->cur.has_fg = 1; r->cur.fg = link_fg(r->theme);
            break;
        }
        case MD_SPAN_WIKILINK: {
            MD_SPAN_WIKILINK_DETAIL *d = detail;
            free(r->cur_link);
            r->cur_link = attr_dup(&d->target);
            r->cur.underline = 1; r->cur.has_fg = 1; r->cur.fg = link_fg(r->theme);
            break;
        }
        case MD_SPAN_IMG: {
            MD_SPAN_IMG_DETAIL *d = detail;
            free(r->img_src);
            r->img_src = attr_dup(&d->src);
            r->img_alt_len = 0;
            r->in_image = 1;        /* alt text now flows into img_alt, not the line */
            break;
        }
        default: break;
    }
    return 0;
}

/* Close an inline span: restore the style; clear the link when leaving one. */
static int cb_leave_span(MD_SPANTYPE type, void *detail, void *ud) {
    R *r = ud;
    (void)detail;
    if (type == MD_SPAN_A || type == MD_SPAN_WIKILINK) { free(r->cur_link); r->cur_link = NULL; }
    if (type == MD_SPAN_IMG) {
        emit_image(r);
        free(r->img_src); r->img_src = NULL;
        r->in_image = 0;
    }
    style_pop(r);
    return 0;
}

/* Raw HTML as written, muted: glance lays out no HTML, and hiding it would lose words
 * (`<name>`, the text of a <div>). In an HTML block each source line keeps its own. */
static void html_text(R *r, const char *s, size_t n) {
    style_push(r);
    r->cur.has_fg = 1; r->cur.fg = quote_fg(r->theme); r->cur.dim = 1;
    if (r->in_cell) cell_push(r, s, n, r->cur);
    else if (r->in_html && n == 1 && *s == '\n') { flush_word(r); line_commit(r); }
    else { li_marker(r); feed_text(r, s, n); }
    style_pop(r);
}

/* Handle a run of text: buffer code, wrap normal text, or break lines. */
static int cb_text(MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size, void *ud) {
    R *r = ud;
    if (type != MD_TEXT_BR && type != MD_TEXT_SOFTBR) {   /* source-backed text */
        int sl = src_line_at(r, text);
        if (sl) {
            r->cur_src = sl;
            if (r->in_code && r->code_line_src == 0) r->code_line_src = sl;
        }
    }
    char dec[4];
    size_t got = type == MD_TEXT_ENTITY ? u8_entity(text, size, dec) : 0;
    if (got) { text = dec; size = (MD_SIZE)got; }   /* an unknown name stays as typed */
    if (r->in_image) {   /* an image's alt text: collect it, don't lay it out */
        if (type == MD_TEXT_BR || type == MD_TEXT_SOFTBR) img_alt_append(r, " ", 1);
        else img_alt_append(r, text, size);
        return 0;
    }
    switch (type) {
        case MD_TEXT_CODE:
            if (r->in_code)      code_buf_append(r, text, size);
            else if (r->in_cell) cell_push(r, text, size, r->cur);
            else { li_marker(r); word_run(r, text, size, r->cur); }
            break;
        case MD_TEXT_NORMAL:
        case MD_TEXT_ENTITY:
            if (r->in_cell) cell_push(r, text, size, r->cur);
            else { li_marker(r); feed_text(r, text, size); }
            break;
        case MD_TEXT_HTML: html_text(r, text, size); break;
        case MD_TEXT_BR:
        case MD_TEXT_SOFTBR:
            if (r->in_cell) cell_push(r, " ", 1, r->cur);   /* cells don't wrap */
            else { flush_word(r); if (type == MD_TEXT_BR && r->line_has) line_commit(r); }
            break;
        default: break;
    }
    return 0;
}

/* ---- source-line attribution ---------------------------------------------- */
/* Each Line.source_line is filled exactly during the parse: md4c's text pointers
 * index into the preprocessed source, so cb_text turns the byte offset of the
 * first text on a line into its source line (see src_line_at, line_commit, and
 * code_line). This is exact wherever a source line maps to its own visual line;
 * lines md4c merges (consecutive lines of one paragraph, joined by a soft break)
 * share the first line's number — the inherent limit of a rendered preview. */

/* ---- entry / teardown ----------------------------------------------------- */

/* Show the lines of a frontmatter block of `fm` bytes as written, muted, and count
 * them so the text below keeps its source lines. */
static void frontmatter(R *r, const char *src, size_t fm) {
    Style st; memset(&st, 0, sizeof st);
    st.has_fg = 1; st.fg = quote_fg(r->theme); st.dim = 1;
    size_t pos = 0, n;
    const char *s;
    for (int line = 2; (s = frontmatter_line(src, fm, &pos, &n)); line++)
        do {
            size_t cut = frontmatter_cut(s, n, r->width);
            if (cut) runs_push(&r->line, &r->line_n, &r->line_cap, s, cut, st);
            r->line_cols = u8_display_width(s, cut);
            r->line_src = line;
            line_commit(r);
            s += cut; n -= cut;
        } while (n > 0);
    line_commit(r);                /* blank line before the note */
    for (size_t i = 0; i < fm; i++) r->skipped += src[i] == '\n';
}

/* render_doc with basedir = NULL; see render.h. */
Doc *render_doc(const char *src, size_t len, int width, int dark) {
    return render_doc_at(src, len, width, dark, NULL);
}

/* Shim: map the dark flag to the matching auto theme. See render.h. */
Doc *render_doc_at(const char *src, size_t len, int width, int dark, const char *basedir) {
    return render_doc_themed(src, len, width, theme_auto(dark), basedir);
}

/* Parse src with md4c (GFM dialect) and build the Doc with `theme`; see render.h. */
Doc *render_doc_themed(const char *src, size_t len, int width,
                       const Theme *theme, const char *basedir) {
    if (!theme) theme = theme_auto(1);
    Doc *doc = calloc(1, sizeof *doc);
    if (!doc) return NULL;
    doc->width = width > 0 ? width : 80;

    R r;
    memset(&r, 0, sizeof r);
    r.doc = doc;
    r.width = doc->width;
    r.theme = theme;
    r.basedir = basedir;

    /* Everything drawn comes from this copy, so no byte of a note reaches the terminal
     * as a command, stops the output short or makes a run undrawable. */
    char *clean = u8_clean(src, len, &len);
    if (!clean) { doc_free(doc); return NULL; }
    src = clean;

    size_t fm = frontmatter_len(src, len);
    if (fm) frontmatter(&r, src, fm);
    src += fm; len -= fm;

    MD_PARSER parser;
    memset(&parser, 0, sizeof parser);
    parser.abi_version = 0;
    parser.flags = MD_DIALECT_GITHUB | MD_FLAG_PERMISSIVEATXHEADERS | MD_FLAG_WIKILINKS;
    parser.enter_block = cb_enter_block;
    parser.leave_block = cb_leave_block;
    parser.enter_span  = cb_enter_span;
    parser.leave_span  = cb_leave_span;
    parser.text        = cb_text;

    /* Apply tolerant-Markdown fix-ups, then parse the result. The pp->src line
     * map plus a table of pp line starts let cb_text turn each text pointer into
     * an exact source line (filled into Line.source_line for the cursor sync). */
    size_t plen = len;
    int *map = NULL, nmap = 0;
    char *pre = preprocess_map(src, len, &plen, &map, &nmap);
    const char *pp = pre ? pre : src;
    size_t pp_len = pre ? plen : len;
    int nls = 1;
    for (size_t i = 0; i < pp_len; i++) if (pp[i] == '\n') nls++;
    size_t *ls = malloc((size_t)nls * sizeof(size_t));
    if (ls) {
        int k = 0; ls[k++] = 0;
        for (size_t i = 0; i < pp_len && k < nls; i++) if (pp[i] == '\n') ls[k++] = i + 1;
        r.pp = pp; r.pp_len = pp_len; r.ls = ls; r.nls = nls; r.map = map; r.nmap = nmap;
    }
    int rc = md_parse(pp, (MD_SIZE)pp_len, &parser, &r);
    free(pre); free(map); free(ls); free(clean);
    flush_word(&r);
    if (r.line_has || r.line_n > 0) line_commit(&r);

    /* free transient buffers */
    for (size_t i = 0; i < r.word_n; i++) { free(r.word[i].text); free(r.word[i].link); }
    free(r.word);
    free(r.line);
    free(r.code_buf);
    free(r.cur_link);
    free(r.img_src);
    free(r.img_alt);
    table_free(&r);            /* no-op unless a table was left unfinished */

    if (rc != 0) { doc_free(doc); return NULL; }
    return doc;   /* Line.source_line was filled exactly during the parse */
}
