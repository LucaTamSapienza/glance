#ifndef GLANCE_TOC_H
#define GLANCE_TOC_H

#include "render.h"

/* Table of contents: the headings of a Doc that show and have text, with the section
 * each one opens. Lines index into Doc.lines, for jumping and for cutting out text. */

typedef struct {
    int   level;       /* 1..6 */
    int   line, end;   /* the section: its heading's Doc line, and one past its last */
    int   first, last; /* the same section in the note: its first and last source line, from 1 */
    const char *title; /* heading text as drawn; it and `raw`, the text as typed, are the Doc's */
    const char *raw;
} TOCItem;

typedef struct { TOCItem *v; int n; } TOC;

/* Build the TOC of d into out. It holds text of d, so d must outlive it. */
void toc_build(const Doc *d, TOC *out);

void toc_free(TOC *out);

#endif /* GLANCE_TOC_H */
