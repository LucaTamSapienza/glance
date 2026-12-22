#ifndef GLANCE_HEADING_H
#define GLANCE_HEADING_H

#include "source.h"

/* heading.c — which heading of a note an anchor means. Reads and edits both ask here, so
 * what one of them finds, or refuses, the other does too. */

/* How many headings `anchor` means, the indexes of the first `cap` in out. An anchor is
 *   - a heading's text, or else its slug (see section_matches);
 *   - or else a path, "Parent > Child": each part names the heading right above the next
 *     one in the outline;
 *   - or else one of these with " @LINE" after it: only the heading on that line of the
 *     file, for two with the same text under the same parent.
 * The text of a heading that looks like a path itself therefore comes first. Headings
 * without text are never meant. */
int heads_match(const Head *h, int n, const char *anchor, int *out, int cap);

/* An anchor that means heading i alone, as short as its text allows. The caller frees it; NULL on
 * allocation failure. */
char *heads_name(const Head *h, int n, int i);

#endif /* GLANCE_HEADING_H */
