#ifndef GLANCE_META_H
#define GLANCE_META_H

#include <stddef.h>
#include <stdio.h>
#include <time.h>

/* meta.c — what the frontmatter of a note says about it: whether it still holds, when it
 * is from, and whether it passes the filters of a question. Keys are compared without case
 * and with `-`, `_` and space alike; values without case and accents, as search does. */

/* Which notes a question is about. Empty members ask for nothing; all the others must hold. */
typedef struct {
    const char  *in;         /* a folder of the vault, relative to it, with its subfolders */
    const char **where;      /* "key=value": the key has that value, or a list with it */
    int          nwhere;
    const char  *since;      /* YYYY-MM-DD: dated that day or later (see meta_since) */
} NoteFilter;

typedef struct {
    char *status;            /* `status` or `stato`, shortened when long; NULL without one */
    char *superseded_by;     /* likewise; NULL without one, or when it says there is none */
    int   date, updated;     /* `date` or `data`, and `updated`, as the number YYYYMMDD; 0 without one */
    int   replaced;          /* its status says superseded, archived..., or it has superseded_by */
} NoteMeta;

/* Read what the frontmatter of `src` says into *m. Free it with meta_free. */
void meta_read(const char *src, size_t len, NoteMeta *m);
void meta_free(NoteMeta *m);

/* Print it to f as JSON members, each with a comma before it, and nothing for what the
 * note does not say. */
void meta_json(FILE *f, const NoteMeta *m);

/* What is wrong with the filters as they are written, or NULL. */
const char *filter_wrong(const NoteFilter *q);

/* Whether the note with path `rel` lies in the folder asked for. */
int filter_in(const NoteFilter *q, const char *rel);

/* Whether the note has every value asked for. Marks in seen[i] that it has the key of
 * where[i], whatever its value, so that a key nobody uses can be told from a rare value. */
int filter_where(const NoteFilter *q, const char *src, size_t len, char *seen);

/* Whether the note is dated on the day asked for or later: by its frontmatter, the later
 * of the two dates there, and without any by `changed`, when its file was last written.
 * A copy or a clone writes files anew, so that time may let an old note pass; it hides
 * none changed since. */
int filter_since(const NoteFilter *q, const NoteMeta *m, time_t changed);

#endif /* GLANCE_META_H */
