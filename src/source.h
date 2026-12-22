#ifndef GLANCE_SOURCE_H
#define GLANCE_SOURCE_H

#include <stddef.h>

struct MD_PARSER;    /* md4c.h, for the files that hand in callbacks */

/* source.c — the one reading of a note. Everything that shows a note or changes a part
 * of it (Reader, agent reads, HTML export, edits) prepares and parses it here, so a
 * heading is the same heading, on the same line, for all of them. */

/* A heading, in document order. */
typedef struct {
    int   level;        /* 1..6 */
    int   depth;        /* how many quotes and list items hold it; 0 = of the note itself */
    int   up;           /* the heading right above it in the outline, or -1; one without text is none */
    int   line, span;   /* its first source line, from 1 (0: unknown), and how many it takes */
    int   last;         /* the last source line of the section it opens */
    char *title;        /* its text as drawn, "" when it has none */
    char *raw;          /* its text as typed, without the # marks */
    int   row, row_end; /* filled by render.c: its Doc line, and the line past the quote or
                         * list item that holds it (0: none does) */
} Head;

typedef struct {
    char   *clean;                 /* the note without bytes no sink can draw */
    size_t  front;                 /* length of the frontmatter block it starts with, or 0 */
    char   *text; size_t len;      /* what the parser reads: the rest, after the fix-ups */
    size_t *start; int *from; int nline;   /* per line of `text`: its offset, its source line, */
    int    *began;                 /* and 0 when it goes on with the paragraph above; */
    int    *held;                  /* the quotes and list items around it that go on in it */
    Head   *head; int nhead;
} Source;

/* Prepare `len` bytes of Markdown and find the headings. Returns 0, or -1 when memory
 * ran out. Close it in both cases. */
int source_open(Source *s, const char *src, size_t len);

/* Run the parser over the text in glance's dialect, with the callbacks of `p` (its flags
 * are set here). Returns 0, or what stopped it. */
int source_parse(const Source *s, struct MD_PARSER *p, void *ud);

/* The source line, from 1, of a text pointer the parser handed out, or 0 when the text
 * is not from the note (an entity or a line break the parser made up). */
int source_line(const Source *s, const char *t);

void source_close(Source *s);
void heads_free(Head *h, int n);

/* The index of the heading that ends the section of heading i, or n: the next one of its
 * level or above that stands outside whatever holds less than i. A heading in a quote or
 * a list is text of the section around it. */
int heads_next(const Head *h, int n, int i);

/* Lines `first` to *last of the note `src`, from 1, as they are: every byte, line endings
 * included, only not the byte order mark a note may start with. Returns where they start in
 * `src`, their bytes in *n; *last comes down to the note's last line. */
const char *source_lines(const char *src, size_t len, int first, int *last, size_t *n);

#endif /* GLANCE_SOURCE_H */
