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

#endif /* GLANCE_DOC_COLS_H */
