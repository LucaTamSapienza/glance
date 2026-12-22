/* doc_ansi.c — what every reader of a Doc shares (its plain text, freeing it), and
 * its serialization to an ANSI string for the render-only CLI. The TUI does not use
 * the serializer; it blits runs to notcurses cells directly, so the model has two
 * independent sinks and neither one is privileged.
 */
#include "render.h"
#include "util.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* A growable, NUL-terminated string builder. */
typedef struct { char *data; size_t len, cap; } SB;

/* Append n bytes of s to the builder, growing as needed. */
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

/* Append a NUL-terminated string. */
static void sb_puts(SB *sb, const char *s) { sb_putn(sb, s, strlen(s)); }

/* Emit the SGR escape for a Style (reset + flags + truecolor fg/bg). */
static void emit_sgr(SB *sb, const Style *st) {
    char buf[96];
    int p = snprintf(buf, sizeof buf, "\033[0");
    if (st->bold)      p += snprintf(buf + p, sizeof buf - p, ";1");
    if (st->dim)       p += snprintf(buf + p, sizeof buf - p, ";2");
    if (st->italic)    p += snprintf(buf + p, sizeof buf - p, ";3");
    if (st->underline) p += snprintf(buf + p, sizeof buf - p, ";4");
    if (st->strike)    p += snprintf(buf + p, sizeof buf - p, ";9");
    if (st->has_fg)
        p += snprintf(buf + p, sizeof buf - p, ";38;2;%u;%u;%u",
                      st->fg.r, st->fg.g, st->fg.b);
    if (st->has_bg)
        p += snprintf(buf + p, sizeof buf - p, ";48;2;%u;%u;%u",
                      st->bg.r, st->bg.g, st->bg.b);
    snprintf(buf + p, sizeof buf - p, "m");
    sb_puts(sb, buf);
}

/* Serialize a Doc to an ANSI string: per run, emit its SGR then text; pad
 * code-block lines with their background to the document width. See render.h. */
char *doc_to_ansi(const Doc *d) {
    SB sb; memset(&sb, 0, sizeof sb);
    for (size_t i = 0; i < d->nline; i++) {
        const Line *L = &d->lines[i];
        for (size_t j = 0; j < L->nrun; j++) {
            emit_sgr(&sb, &L->runs[j].st);
            sb_putn(&sb, L->runs[j].text, L->runs[j].len);
        }
        if (L->fill && L->cols < d->width) {
            char bg[48];
            snprintf(bg, sizeof bg, "\033[0;48;2;%u;%u;%um",
                     L->fill_bg.r, L->fill_bg.g, L->fill_bg.b);
            sb_puts(&sb, bg);
            for (int k = L->cols; k < d->width; k++) sb_puts(&sb, " ");
        }
        sb_puts(&sb, "\033[0m\n");
    }
    if (!sb.data) sb.data = calloc(1, 1);
    return sb.data;
}

/* ---- text and teardown ---------------------------------------------------- */

/* Concatenate a line's run text into a newly malloc'd, NUL-terminated string. */
char *line_text(const Line *L) {
    size_t len = 0;
    for (size_t j = 0; j < L->nrun; j++) len += L->runs[j].len;
    char *s = malloc(len + 1);
    if (!s) return NULL;
    size_t p = 0;
    for (size_t j = 0; j < L->nrun; j++) {
        memcpy(s + p, L->runs[j].text, L->runs[j].len);
        p += L->runs[j].len;
    }
    s[p] = '\0';
    return s;
}

/* Byte offset in UTF-8 string s (len bytes) at display column col, or len when
 * col is past the end; a negative col clamps to 0. One column per codepoint. */
static size_t byte_at_col(const char *s, size_t len, int col) {
    size_t i = 0; int c = 0;
    while (i < len && c < col) {
        int rl = u8_runelen((unsigned char)s[i]);
        if (i + (size_t)rl > len) rl = (int)(len - i);
        c += u8_width(s + i, (size_t)rl);
        i += (size_t)rl;
    }
    return i;
}

/* Plain text of the inclusive charwise range between two (line, col) endpoints. */
char *doc_range_text(const Doc *d, int line0, int col0, int line1, int col1) {
    if (d->nline == 0) return NULL;
    int lol, loc, hil, hic;                          /* order the endpoints */
    if (line0 < line1 || (line0 == line1 && col0 <= col1)) {
        lol = line0; loc = col0; hil = line1; hic = col1;
    } else {
        lol = line1; loc = col1; hil = line0; hic = col0;
    }
    if (lol < 0) lol = 0;
    if (hil >= (int)d->nline) hil = (int)d->nline - 1;

    char *buf = NULL; size_t cap = 0, p = 0;
    for (int li = lol; li <= hil; li++) {
        char *t = line_text(&d->lines[li]);
        if (!t) continue;
        size_t tl = strlen(t);
        size_t sb = (li == lol) ? byte_at_col(t, tl, loc) : 0;
        size_t eb = (li == hil) ? byte_at_col(t, tl, hic + 1) : tl;  /* +1: include cursor char */
        if (eb > tl) eb = tl;
        if (sb > eb) sb = eb;
        size_t need = (eb - sb) + 2;                                  /* slice + '\n' + NUL */
        if (p + need > cap) {
            cap = (p + need) * 2;
            char *np = realloc(buf, cap);
            if (!np) { free(t); free(buf); return NULL; }
            buf = np;
        }
        memcpy(buf + p, t + sb, eb - sb); p += eb - sb;
        if (li < hil) buf[p++] = '\n';
        free(t);
    }
    if (!buf) { buf = malloc(1); if (!buf) return NULL; }
    buf[p] = '\0';
    return buf;
}

/* Free a Doc and all the runs it owns. */
void doc_free(Doc *d) {
    if (!d) return;
    for (size_t i = 0; i < d->nline; i++) {
        Line *L = &d->lines[i];
        for (size_t j = 0; j < L->nrun; j++) { free(L->runs[j].text); free(L->runs[j].link); }
        free(L->runs);
        free(L->image);
    }
    free(d->lines);
    heads_free(d->heads, d->nhead);
    free(d);
}
