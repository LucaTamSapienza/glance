/* doc_cols.c — character and screen columns of a rendered line (see doc_cols.h). */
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
