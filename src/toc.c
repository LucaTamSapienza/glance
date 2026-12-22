/* toc.c — the table of contents, from the headings of a Doc. */
#include "toc.h"

#include <stdlib.h>

void toc_build(const Doc *d, TOC *out) {
    out->n = 0;
    out->v = d->nhead ? malloc((size_t)d->nhead * sizeof *out->v) : NULL;
    for (int i = 0; out->v && i < d->nhead; i++) {
        const Head *h = &d->heads[i];
        if (!h->title[0]) continue;
        int next = heads_next(d->heads, d->nhead, i);
        int end = next < d->nhead ? d->heads[next].row : (int)d->nline;
        if (h->row_end && h->row_end < end) end = h->row_end;
        out->v[out->n++] = (TOCItem){ h->level, h->row, end, h->line, h->last, h->title, h->raw };
    }
}

void toc_free(TOC *out) {
    free(out->v);
    out->v = NULL; out->n = 0;
}
