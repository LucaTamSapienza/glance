/* doc_cols.c — places in a rendered document: columns, lines, source lines (see doc_cols.h). */
#include "doc_cols.h"
#include "util.h"

int line_chars(const Line *L) {
    int n = 0;
    for (size_t j = 0; j < L->nrun; j++) n += u8_width(L->runs[j].text, L->runs[j].len);
    return n;
}

int line_screen_col(const Line *L, int col) {
    int x = 0;
    for (size_t j = 0; j < L->nrun; j++) {
        const char *t = L->runs[j].text;
        size_t len = L->runs[j].len;
        int n = u8_width(t, len);
        if (col >= n) { col -= n; x += u8_display_width(t, len); continue; }
        size_t b = 0;
        int at = 0;                     /* start of the glyph holding `col` */
        for (int k = 0; b < len; k++) {
            int before = u8_display_width(t, b);
            b += (size_t)u8_runelen((unsigned char)t[b]);
            if (b > len) b = len;
            if (u8_display_width(t, b) > before) at = before;
            if (k == col) break;
        }
        return x + at;
    }
    return x + col;
}

int map_line(int from, int nfrom, int nto) {
    if (nfrom <= 1 || nto <= 1) return 0;
    int r = (from * (nto - 1)) / (nfrom - 1);
    if (r < 0) r = 0;
    if (r >= nto) r = nto - 1;
    return r;
}

int doc_src_line(const Doc *d, int line) {
    if (d->nline == 0) return -1;                       /* empty doc (new file) */
    if (line >= (int)d->nline) line = (int)d->nline - 1;
    if (line < 0) line = 0;
    for (int i = line; i >= 0; i--) if (d->lines[i].source_line > 0) return d->lines[i].source_line - 1;
    for (int i = line + 1; i < (int)d->nline; i++) if (d->lines[i].source_line > 0) return d->lines[i].source_line - 1;
    return -1;
}

int src_doc_line(const Doc *d, int srcline) {
    int best = -1, tagged = 0;
    for (int i = 0; i < (int)d->nline; i++) {
        int s = d->lines[i].source_line;
        if (s > 0) { tagged = 1; if (s - 1 <= srcline) best = i; else break; }
    }
    return tagged ? (best < 0 ? 0 : best) : -1;
}

int same_place(const Doc *from, int line, const Doc *to) {
    int src = doc_src_line(from, line), lo = line, hi = line, first = -1, last = -1;
    if (src < 0) return map_line(line, (int)from->nline, (int)to->nline);
    while (lo > 0 && doc_src_line(from, lo - 1) == src) lo--;
    while (hi + 1 < (int)from->nline && doc_src_line(from, hi + 1) == src) hi++;
    for (int i = 0; i < (int)to->nline; i++)
        if (doc_src_line(to, i) == src) { last = i; if (first < 0) first = i; }
    if (first < 0) return map_line(line, (int)from->nline, (int)to->nline);
    return first + (line - lo) * (last - first + 1) / (hi - lo + 1);
}
