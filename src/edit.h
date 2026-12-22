#ifndef GLANCE_EDIT_H
#define GLANCE_EDIT_H

#include "json.h"

#include <stddef.h>

/* edit.c — surgical, structure-addressed edits on raw Markdown source.
 *
 * The agent declares intent + location (a heading anchor, or a frontmatter key);
 * these functions return a NEW document string with the change applied and all
 * other formatting preserved. They work on the raw source — not the rendered
 * Doc — so the round-trip is exact. Writing the result to disk atomically is the
 * caller's job (agent.c -> atomic_write). */

typedef enum { EDIT_APPEND, EDIT_INSERT, EDIT_REPLACE, EDIT_BEFORE } EditOp;

/* Where an anchor resolved: how many headings match it, the 1-based source lines of the
 * first of them, and why there is no edit when it is not for that number. */
#define EDIT_MATCH_LINES 8
typedef struct { int n; int lines[EDIT_MATCH_LINES]; const char *why; } EditMatch;

/* Apply `op` to the section under heading `anchor` (matched by text or slug) in
 * the `len`-byte Markdown `src`, with `text` as the payload:
 *   EDIT_APPEND  — add `text` at the end of the section (before the next heading)
 *   EDIT_INSERT  — add `text` right after the heading line
 *   EDIT_REPLACE — replace the section body (keeping the heading and the blank lines
 *                  around the body) with `text`, which may start with the heading as it
 *                  is in the note: a section read and written back changes nothing
 *   EDIT_BEFORE  — add `text` immediately above the heading line (the way to
 *                  insert a new sibling section into a dated, ordered log)
 * The anchor matches the headings glance shows (`--outline`), so a `#` line inside a code block or an HTML comment is
 * not a heading. A section ends where the next heading of its level or above starts; one
 * in a quote or a list item belongs to the section around it and is not edited itself.
 * `text` gets the document's line endings. Returns a malloc'd new
 * document of *out_len bytes (caller frees; it may hold NUL bytes the source had) only
 * when exactly one heading matches; NULL otherwise and on OOM, with the reason in *m. */
char *edit_section(const char *src, size_t len, const char *anchor, EditOp op, const char *text,
                   size_t *out_len, EditMatch *m);

/* Set YAML frontmatter key `key` to `value` in `src`, a string, a number, a boolean or a
 * list of these (written as [a, b]). A string on its own goes in as YAML would read it, so
 * "5" and "true" become a number and a boolean; in a list it is quoted to stay text. Update the key if present,
 * add it to an existing leading `---` block, or create a new frontmatter block
 * at the top. The old value goes whole, the lines it continues on included. Returns a
 * malloc'd new document of *out_len bytes (caller frees), or NULL with the reason, a
 * key or value YAML cannot hold on one line, or OOM, in *why. */
char *edit_frontmatter(const char *src, size_t len, const char *key, const Json *value,
                       size_t *out_len, const char **why);

#endif /* GLANCE_EDIT_H */
