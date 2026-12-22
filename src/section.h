#ifndef GLANCE_SECTION_H
#define GLANCE_SECTION_H

#include "render.h"

/* Section addressing: extract a single heading's subtree from a rendered Doc.
 * A "section" is a heading line plus everything beneath it, up to the next
 * heading of the same or higher level (or the end of the document). A heading in a
 * quote or a list item is text of the section around it, and its own section ends
 * there. This is the
 * read primitive behind `glance --section "Note#Heading"`: an agent fetches just
 * the relevant subtree instead of the whole file. */

typedef struct {
    int start;   /* first Doc line of the section (the heading line) */
    int end;     /* one past the last Doc line of the section */
    int first, last; /* its first and last line in the note, from 1 (see source_lines) */
    int level;   /* heading level 1..6 of the matched heading (0 = whole doc) */
    int found;   /* how many headings match: 0 is none, and with more than 1 these are the first's */
} Section;

/* Locate the section under the heading that `anchor` means (see heads_match): its text,
 * trimmed and ASCII case-insensitive, or its GitHub-style slug, so both "Some Heading" and
 * "some-heading" resolve, or a path, "Parent > Child". A NULL or empty anchor selects the
 * whole document (start=0, end=nline, first=1, last=INT_MAX, level=0,
 * found=1). */
Section section_find(const Doc *d, const char *anchor);

/* Concatenate the plain text of Doc lines [start,end), one line per '\n', into
 * a newly malloc'd NUL-terminated string (caller frees), or NULL on OOM. The
 * range is clamped to the document bounds. */
char *section_text(const Doc *d, int start, int end);

/* How a heading matches `anchor`, by its text as drawn (`title`) or as typed (`raw`): 2 by
 * trimmed, ASCII case-insensitive text, 1 only by GitHub-style slug, 0 not at all. A match
 * by text outranks one by slug. An anchor may leave the title's punctuation out, but not
 * add any. Shared with the write API. */
int section_matches(const char *title, const char *raw, const char *anchor);

/* The "abstract" of a section [start,end): its heading line plus the first
 * non-empty paragraph beneath it (or just the heading if there is no body).
 * This is the cheap, low-resolution projection the budget planner falls back to
 * when the full section will not fit. Same ownership as section_text. */
char *section_abstract(const Doc *d, int start, int end);

#endif /* GLANCE_SECTION_H */
