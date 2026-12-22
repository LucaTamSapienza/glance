#ifndef GLANCE_DOC_COLS_H
#define GLANCE_DOC_COLS_H

#include "render.h"

/* Characters on a rendered line. Reader columns (cursor, selection, search hits)
 * count codepoints; line_screen_col maps them to the screen. */
int line_chars(const Line *L);

/* Screen column where codepoint `col` of the line is drawn, measured as
 * draw_doc_line lays runs out. A codepoint that takes no column of its own (a
 * mark, the rest of an emoji sequence) maps onto the glyph it belongs to; a
 * column past the end continues one cell per step. */
int line_screen_col(const Line *L, int col);

/* Map a line index proportionally, for a Doc that carries no source lines (see
 * doc_src_line). from in [0,nfrom), result in [0,nto). */
int map_line(int from, int nfrom, int nto);

/* 0-based source line a rendered Doc line came from (nearest tagged line at or
 * above it), or -1 if the Doc carries no source tags. render.c fills the tags. */
int doc_src_line(const Doc *d, int line);

/* Rendered Doc line for a 0-based source line: the last line tagged at or before
 * it (tags are monotonic). -1 if the Doc carries no tags. The exact inverse map
 * for editor->reader. */
int src_doc_line(const Doc *d, int srcline);

/* Where line `line` of `from` is in `to`, the same source at another width: the
 * rendered line of the same source line, as far into it as before. */
int same_place(const Doc *from, int line, const Doc *to);

#endif /* GLANCE_DOC_COLS_H */
