#ifndef GLANCE_RENDER_H
#define GLANCE_RENDER_H

#include <stddef.h>
#include <stdint.h>
#include "source.h"

/* The structured render model. glance's renderer turns Markdown into a Doc:
 * a list of visual Lines, each a sequence of styled Runs. This is the model
 * both sinks consume — the ANSI serializer (doc_to_ansi, for the CLI) and the
 * notcurses blitter in tui.c, which writes Runs straight to cells. Because we build the cells ourselves there is no ANSI to strip or
 * re-inject for search/cursor work later.
 */

typedef struct { uint8_t r, g, b; } RGB;

/* A color palette; defined in theme.h. Forward-declared here (rather than
 * including theme.h) so theme.h can include render.h for RGB without a cycle. */
typedef struct Theme Theme;

typedef struct {
    unsigned bold      : 1;
    unsigned italic    : 1;
    unsigned underline : 1;
    unsigned strike    : 1;
    unsigned dim       : 1;
    unsigned has_fg    : 1;
    unsigned has_bg    : 1;
    RGB fg;
    RGB bg;
} Style;

typedef struct {
    char  *text;   /* UTF-8, owned */
    size_t len;
    Style  st;
    char  *link;   /* target URL if this run is part of a link, else NULL (owned) */
} Run;

typedef struct {
    Run   *runs;
    size_t nrun, cap;
    int    cols;         /* visible width used by the runs */
    int    source_line;  /* 1-based source line, or 0 if unknown (filled later) */
    int    fill;         /* 1 = pad rest of width with fill_bg (code blocks) */
    RGB    fill_bg;
    char  *image;        /* image src if this line opens an image block, else NULL (owned) */
    int    img_rows;     /* reserved height of the image block (only on the image line) */
} Line;

typedef struct {
    Line  *lines;
    size_t nline, cap;
    int    width;
    Head  *heads;        /* the note's headings, with the Lines they are on (owned) */
    int    nhead;
} Doc;

/* Parse + render `src` (UTF-8, `len` bytes) at `width` columns for a dark
 * (dark=1) or light (dark=0) terminal. Returns an owned Doc, or NULL on OOM.
 */
Doc *render_doc(const char *src, size_t len, int width, int dark);

/* The width of a projection for an agent: nothing wraps, and a picture, which nobody will
 * draw, is neither looked for nor given room. */
#define RENDER_TEXT_WIDTH 100000

/* Like render_doc, but `basedir` is the document's directory, used to find
 * local images so an image block can be sized to the picture's aspect ratio.
 * render_doc is this with basedir = NULL. */
Doc *render_doc_at(const char *src, size_t len, int width, int dark, const char *basedir);

/* The full-control entry: render with an explicit `theme`. render_doc and
 * render_doc_at are thin shims over this, mapping their `dark` flag to the
 * matching auto theme. */
Doc *render_doc_themed(const char *src, size_t len, int width,
                       const Theme *theme, const char *basedir);

void doc_free(Doc *d);

/* Concatenate a line's run text into a newly malloc'd, NUL-terminated string
 * (caller frees), or NULL on OOM. This is the plain text behind the styling —
 * what search and the table of contents match against. */
char *line_text(const Line *L);

/* Plain text of the inclusive charwise range between (line0,col0) and
 * (line1,col1), where the cols are display columns; the endpoints may be given
 * in either order, and the char under the higher endpoint is included. Lines are
 * joined with '\n'. Returns a malloc'd NUL-terminated string (caller frees), or
 * NULL on an empty doc / OOM. Used by the reader's charwise visual yank. */
char *doc_range_text(const Doc *d, int line0, int col0, int line1, int col1);

/* Serialize a Doc to a newly malloc'd, NUL-terminated ANSI string (caller
 * frees). Used by the render-only CLI. */
char *doc_to_ansi(const Doc *d);

#endif /* GLANCE_RENDER_H */
