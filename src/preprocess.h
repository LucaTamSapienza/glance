#ifndef GLANCE_PREPROCESS_H
#define GLANCE_PREPROCESS_H

#include <stddef.h>

/* "Tolerant Markdown" — small, opinionated fix-ups applied to the source before
 * it reaches the parser, ported from the Go app's preprocess.go:
 *
 *   - tighten bold delimiters: "** word **" renders bold like "**word**"
 *     (CommonMark, and md4c, require the delimiter to hug the text);
 *   - neutralize stray setext: a lone "---" line under a paragraph stays a
 *     rule instead of silently turning the text above into a heading. "===" does
 *     make one: nobody types it by accident. The same holds inside a quote.
 *
 * Inline code spans and fenced code blocks are preserved verbatim. Returns a
 * newly malloc'd, NUL-terminated buffer (caller frees); *out_len gets its
 * length. Returns NULL on allocation failure.
 *
 * *out_map, malloc'd with *out_n entries (caller frees), gives for each line of the
 * result the original (0-based) source line it came from: lines are only ever inserted,
 * and an inserted blank line has the same number as the line after it. *out_began, just
 * as long, says of each line whether it starts something new: 0 for one that goes on with
 * the paragraph above. *out_held, just as long, says how many of the quotes and list items
 * open above the line it goes on with: a block at depth d ends before the first line below
 * it with fewer than d.
 */
char *preprocess(const char *src, size_t len, size_t *out_len, int **out_map, int **out_began,
                 int **out_held, int *out_n);

#endif /* GLANCE_PREPROCESS_H */
