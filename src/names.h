#ifndef GLANCE_NAMES_H
#define GLANCE_NAMES_H

#include <stddef.h>

/* names.c — which note of a vault a name means. The one rule for every link, in the graph,
 * the doctor and the Reader alike, and for the notes an agent asks for by name. */

/* How well a note answers to a name, worst first; the exact letter case adds one to the
 * last three, for notes that differ in nothing else. */
enum {
    NAME_NO     = 0,
    NAME_ASTRAY = 2,    /* the file name agrees, the folders written before it do not */
    NAME_BARE   = 4,    /* a name without folders, and the note has it */
    NAME_TAIL   = 6,    /* the note's path ends with the folders and name written */
    NAME_BESIDE = 8,    /* a name without folders, of a note in the folder of the link */
    NAME_PATH   = 10,   /* a path that leads to the note, from the less likely start ... */
    NAME_EXACT  = 12    /* ... or from the likely one */
};

/* How note `rel` of the vault at real path `root` answers to `target`, which has no
 * "#heading" any more. `from` is the note that holds the link, or NULL when an agent names
 * a note. A target with ".md" is a path from the note's folder, as Markdown has it, or else
 * from the vault's root; one without is the other way round, as Obsidian writes it. */
int name_rank(const char *root, const char *rel, const char *from, const char *target);

/* Does `target`, a path from the note `from`, lead out of the vault at `root`? */
int name_outside(const char *root, const char *from, const char *target);

/* Order two notes by how near their folders are to the one of `from` (NULL: the root), the
 * one with fewer folders above it first, then by name: the same on every disk. */
int name_nearer(const char *from, const char *a, const char *b);

/* Copy the file name in `path` into out, without its ".md". */
void name_stem(const char *path, char *out, size_t cap);

#endif /* GLANCE_NAMES_H */
