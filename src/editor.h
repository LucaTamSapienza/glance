#ifndef GLANCE_EDITOR_H
#define GLANCE_EDITOR_H

#include <stddef.h>

/* A minimal line-array text buffer — glance's replacement for bubbles/textarea.
 * The document is an array of lines (raw UTF-8 bytes, no trailing newline).
 * The cursor is a (line, byte-offset) pair; movement is rune-aware. This holds
 * no terminal state: tui.c draws it and maps cursor/scroll to cells.
 */

typedef struct {
    char  *b;
    size_t len, cap;
    int    cr;           /* the line ends in CRLF: the '\r' is kept here, out of the text */
} ELine;

/* One change that undo takes back whole: lines [at, at+nnew) stand where the nold lines
 * in `old` were. Undoing it swaps the two, so redoing it is the same operation. */
typedef struct {
    int    at, nold, nnew;
    ELine *old;
    int    cy0, cx0, cy1, cx1;   /* the cursor before the change and after it */
    int    kind;
} Step;

typedef struct {
    ELine *lines;
    size_t n, cap;
    int    cy, cx;       /* cursor: line index, byte offset within the line */
    int    top, sub;     /* scroll: first visible line, and its first visible wrapped row */
    int    goal_col;     /* desired display col for vertical moves; -1 = recompute */
    Step  *step;         /* the changes, oldest first; those from `done` on are undone */
    int    nstep, done;
    int    saved;        /* the value of `done` when the text was the file's, or -1 */
    int    open;         /* the next edit may still belong to the last step */
    int    burst;        /* set by the caller: keys come as fast as a paste, one step for all */
    size_t kept;         /* bytes the steps hold */
    long   changes;      /* counts every change of the text, undoing included */
} Editor;

void  editor_init(Editor *e, const char *src, size_t len);
void  editor_free(Editor *e);

/* Serialize the buffer back to a single string (lines joined with '\n').
 * Returns an owned, NUL-terminated buffer; sets *out_len to its byte length. */
char *editor_source(const Editor *e, size_t *out_len);

/* Whether the text differs from the file's. */
int  editor_dirty(const Editor *e);

/* The text is now what the file holds (on_disk), or the file holds something else that
 * no undo leads to (!on_disk). */
void editor_saved(Editor *e, int on_disk);

/* Take a whole new text as one step that undo takes back; with `join`, as part of the
 * one before it when that was such a step too. The cursor stays, as far as the text goes.
 * Returns 0 when memory ran out, with the text as it was. */
int editor_adopt(Editor *e, const char *src, size_t len, int join);

/* Take back the last step, or do again the last one taken back, with the cursor where it
 * happened. A step is a word typed, a run of deletions, a line break or a paste. Returns
 * 0 when there is none. The oldest steps are forgotten past UNDO_BYTES. */
#define UNDO_BYTES (32u << 20)
int editor_undo(Editor *e);
int editor_redo(Editor *e);

/* editing (s for editor_insert must contain no '\n') */
void editor_insert(Editor *e, const char *s, size_t n);
void editor_insert_after(Editor *e, char c);   /* the cursor stays before c */
void editor_newline(Editor *e);
void editor_backspace(Editor *e);
void editor_delete(Editor *e);

/* movement */
void editor_left(Editor *e);
void editor_right(Editor *e);
void editor_up(Editor *e);
void editor_down(Editor *e);
void editor_home(Editor *e);
void editor_end(Editor *e);
void editor_word_left(Editor *e);
void editor_word_right(Editor *e);

/* column of the cursor within its line, counted in characters */
int editor_cursor_col(const Editor *e);

/* character column <-> byte offset in a raw line */
int    ed_byte_to_col(const char *b, size_t byte);
size_t ed_col_to_byte(const char *b, size_t len, int col);

/* ---- soft wrapping, in terminal columns ---- */

#define ED_TAB 8         /* a tab reaches the next multiple of this many columns */

/* End of the wrapped row that starts at byte `from` of the len-byte line b, `width`
 * columns wide: at least one character, never half a wide one. *cols gets its width. */
size_t ed_row_end(const char *b, size_t len, size_t from, int width, int *cols);

/* Rows line L takes at `width` columns, at least one. A last row that is exactly full
 * is followed by an empty one, where the cursor goes at the end of the line. */
int ed_rows(const ELine *L, int width);

/* The wrapped row and the column where byte `at` of line L is drawn. */
void ed_locate(const ELine *L, size_t at, int width, int *row, int *col);

/* The bytes [from, to) of b as they are drawn: tabs become spaces, and what a terminal
 * cannot show (control characters, invalid UTF-8) becomes U+FFFD. Owned, or NULL. */
char *ed_visible(const char *b, size_t from, size_t to);

#endif /* GLANCE_EDITOR_H */
