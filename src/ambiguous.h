#ifndef GLANCE_AMBIGUOUS_H
#define GLANCE_AMBIGUOUS_H

#include "graph.h"

#include <stddef.h>

/* ambiguous.c — the answers that refuse to guess: what was asked for means several things,
 * so they are listed, each by a name that means it alone. They print
 * {ok:false,error,matches,candidates} and return the exit status, 1; `matches` counts them
 * all, `candidates` holds as many as an answer should cost. */

/* How many candidates are listed at most. */
#define AMBIGUOUS_SHOWN 20

/* The `matches` headings of the note `src` that `anchor` names; `lines` says where each
 * of those listed is in the file. */
int ambiguous_heading(const char *src, size_t len, const char *anchor);

/* The notes of g that `name` stands for: `matches` of them, the first ones in `node`. */
int ambiguous_note(const Graph *g, const char *name, const int *node, int matches);

#endif /* GLANCE_AMBIGUOUS_H */
