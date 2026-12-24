#ifndef GLANCE_EXTRACT_H
#define GLANCE_EXTRACT_H

#include "bm25.h"

#include <stddef.h>
#include <stdio.h>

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
} Extract;

/* List the passages of a note, the `len` bytes at `src`, in their order: every line with text is
 * in one, and a `#` heading is one by itself. Only text, len and under are filled in. Returns how
 * many, in *out (owned by the caller). */
int extract_all(const char *src, size_t len, Extract **out);

/* Make a passage ready to be shown: cut to the piece that answers best when it is too long, and
 * with its lines, `first` being the line of the note that `src` starts on. */
void extract_ready(const Ask *a, const char *src, int first, Extract *e);

/* Write to f the n bytes at s as a reader sees them: a link as its label, without its address. */
void extract_words(FILE *f, const char *s, size_t n);

/* Find in the `len` bytes at `src` the piece of one line, `most` bytes at the most, that has most
 * of the question's words: a match shown in one line. Headings and table rules are passed over.
 * Returns its length, 0 when there is no text, and where it starts in *at. */
size_t extract_line(const Ask *a, const char *src, size_t len, size_t most, const char **at);

#endif /* GLANCE_EXTRACT_H */
