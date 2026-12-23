#ifndef GLANCE_EXTRACT_H
#define GLANCE_EXTRACT_H

#include "bm25.h"

#include <stddef.h>

/* extract.c — the few lines of a section that answer a question best, for when the whole
 * section costs too much: a paragraph, a list item, a table or one of its rows. They are
 * the note's own bytes, never a summary. */

/* The words of a question, each worth more the fewer sections have it. */
typedef struct Ask Ask;

/* Read `question` against the index. Returns NULL on OOM; free with ask_free. */
Ask *ask_new(const Bm25 *ix, const char *question);
void ask_free(Ask *a);

typedef struct {
    const char *text;       /* inside the section's lines */
    size_t      len;
    int         line, last; /* its lines in the note, from 1 */
    int         cut;        /* it is a piece of a longer passage */
    const char *under;      /* what it cannot be read without: a table's header, the item or the "...:" above it */
    size_t      under_len;  /* 0 for none */
    double      score;      /* sum of the worth of the question's words it has */
} Extract;

/* Write the up to `most` best passages of the `len` bytes at `src`, whose first line is line
 * `first` of the note, into out, best first and with none that has no word of the question.
 * Headings alone are no passage. Returns how many. */
int extract_best(const Ask *a, const char *src, size_t len, int first, Extract *out, int most);

/* Find in the `len` bytes at `src` the piece of one line, `most` bytes at the most, that has most
 * of the question's words: a match shown in one line. Headings and table rules are passed over.
 * Returns its length, 0 when there is no text, and where it starts in *at. */
size_t extract_line(const Ask *a, const char *src, size_t len, size_t most, const char **at);

#endif /* GLANCE_EXTRACT_H */
