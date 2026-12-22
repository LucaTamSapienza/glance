#ifndef GLANCE_VAULT_H
#define GLANCE_VAULT_H

#include <stddef.h>

/* Vault = a folder of Markdown files connected by links. This module extracts
 * the connections so both the navigator (follow links, backlinks) and the
 * agent-facing JSON exports can share one source of truth. Link extraction goes
 * straight through md4c (with wikilinks enabled), independent of the renderer. */

typedef struct {
    char *target;   /* href or image source, or the page name for [[wiki]] */
    int   wiki;     /* 1 if this came from a [[wikilink]] or an ![[embed]], else 0 */
    int   embed;    /* 1 if it shows its target in place: ![[embed]] or ![image](src) */
} VLink;

typedef struct { VLink *v; int n, cap; } VLinks;

/* Collect every link in `src` (Markdown links and images, [[wikilinks]] and
 * ![[embeds]]) into `out` (cleared first). A picture written out as a data: URI leads
 * nowhere and is left out. */
void vault_links(const char *src, size_t len, VLinks *out);

/* Whether `l` shows a file and not a note: an image, unless its source is a .md, or an
 * ![[embed]] of a format Obsidian plays or draws. Such a link never leads to a note, not
 * even to one called "plan.png.md". */
int vlink_is_file(const VLink *l);

void vlinks_free(VLinks *out);

/* "Nowhere in the source", for the offsets below. */
#define VAULT_NO_POS ((size_t)-1)

/* Byte offset in `src` of the k-th link vault_links finds there (from 0): of its text,
 * or of its target when it has none. VAULT_NO_POS if there is no telling. */
size_t vault_link_pos(const char *src, size_t len, int k);

/* Call fn with each piece of text in `src` that is not code, inline or in a block. */
void vault_text(const char *src, size_t len, void (*fn)(const char *, size_t, void *), void *ud);

/* Write the "stem" of a file or link name into out: drop any directory part, a
 * "#heading" anchor, and a trailing ".md". Used to match a [[wikilink]] or
 * relative path to a file. The stem of a URL is empty: it names no note. */
void vault_stem(const char *name, char *out, size_t cap);

/* How well note `rel` (a path in the vault) answers to `name`: 0 when the stems
 * differ, 1 for the stem alone, more when `name` has folders and they agree too.
 * Among notes with one stem the best match is meant, the first one on a tie. */
int vault_match(const char *rel, const char *name);

/* Write into out the vault path, as vault_match compares them, that the relative link
 * `target` in note `note` points at. */
void vault_join(const char *note, const char *target, char *out, size_t cap);

/* Copy link target `t` into out with its %XX escapes decoded (`my%20note.md`).
 * Returns 1 if there were any and the result fits. */
int vault_decode(const char *t, char *out, size_t cap);

/* Read root/rel (or just `rel` when root is NULL) into a NUL-terminated buffer the
 * caller frees; *len gets the byte length. NULL if it cannot be read to its end. */
char *vault_read(const char *root, const char *rel, size_t *len);

/* A list of file paths relative to a vault root. */
typedef struct {
    char **v;
    int n, cap;
    long seen;      /* entries looked at */
    int cut;        /* there was more than a vault may hold: the list is not whole */
} VFiles;

/* Recursively collect every *.md file under `root` (skipping dot-directories).
 * Paths are stored relative to `root`. `out` is cleared first. */
void vault_scan(const char *root, VFiles *out);

/* The same walk for every file that is not a note; a symlink to one is listed too. */
void vault_scan_files(const char *root, VFiles *out);

void vfiles_free(VFiles *out);

/* Find the vault root for `path`: walk up to the nearest ancestor containing a
 * `.git` or `.obsidian` entry; if none, use the file's own directory. The root
 * is written to `out`. */
void vault_root(const char *path, char *out, size_t cap);

/* Resolve a [[wikilink]] name to the file under `root` that matches it best (see
 * vault_match), searching the whole tree. Returns an owned absolute-ish path (root/rel), or
 * NULL if no file matches. */
char *vault_find(const char *root, const char *name);

/* The path of the note that link target `u`, found in `note`, names: owned, or NULL when
 * there is none. A bare name is looked up across the vault. A path is taken from the
 * note's folder, as written and then with %XX decoded; without ".md" it is a wikilink,
 * which Obsidian writes from the vault's root, so it is tried from there too. */
char *vault_link(const char *note, const char *u);

#endif /* GLANCE_VAULT_H */
