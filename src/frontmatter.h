#ifndef GLANCE_FRONTMATTER_H
#define GLANCE_FRONTMATTER_H

#include <stddef.h>

/* frontmatter.h — recognise the YAML block at the top of a note, so that both
 * renderers show its lines as written instead of reading them as Markdown. */

/* Length of the frontmatter block of `src`, its closing `---` line included, or 0
 * when there is none. The block starts on the first line and holds `key: value`
 * lines (with their indented, list, comment or bracket lines), so a note that merely
 * opens with a rule is not taken for one. */
size_t frontmatter_len(const char *src, size_t len);

/* Give the next line inside the block of length `fm`, without its line ending, and
 * its length in *n. *pos is the caller's cursor, 0 to begin; NULL at the end. */
const char *frontmatter_line(const char *src, size_t fm, size_t *pos, size_t *n);

/* How many of the n bytes at s to put on one row of `width` columns: up to the last
 * space that fits, or as many characters as fit when a word is longer than the row. */
size_t frontmatter_cut(const char *s, size_t n, int width);

#endif /* GLANCE_FRONTMATTER_H */
