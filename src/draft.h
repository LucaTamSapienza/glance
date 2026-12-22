#ifndef GLANCE_DRAFT_H
#define GLANCE_DRAFT_H

#include <stddef.h>
#include <time.h>

/* Text typed and not saved yet, kept where a crash or a closed terminal cannot reach it:
 * one file per note and session in $XDG_STATE_HOME/glance/drafts (~/.local/state without
 * it), readable by its owner only and outside the vault, where agents would find it. It
 * holds the plain text of the note under <name>-<fingerprint of its path>-<session>.md. */

/* Keep `text` as what this session has unsaved of `note`, replacing what it kept before.
 * The draft stays locked while the session lives, which tells it from one left behind.
 * Returns 0, or -1 with errno set. */
int draft_keep(const char *note, const char *text, size_t len);

/* The text is saved, or thrown away on purpose: remove this session's draft, if any. */
void draft_drop(void);

/* A draft that a session which is gone left behind. */
typedef struct { char *file; char *text; size_t len; time_t when; } Draft;

/* Find the newest draft left behind for `note` whose text is not `now` (the ones that say
 * the same are removed). Returns 1 and fills *d, or 0. */
int draft_find(const char *note, const char *now, size_t nowlen, Draft *d);

/* Let go of d, removing its file as well when `forget`. */
void draft_free(Draft *d, int forget);

#endif
