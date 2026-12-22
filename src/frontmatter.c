/* frontmatter.c — the YAML block at the top of a note (see frontmatter.h). */
#include "frontmatter.h"
#include "util.h"

#include <string.h>

/* The line at `pos`, without its line ending; its length in *n and the start of the
 * next line in *next. */
static const char *line_at(const char *src, size_t len, size_t pos, size_t *n, size_t *next) {
    const char *nl = memchr(src + pos, '\n', len - pos);
    size_t end = nl ? (size_t)(nl - src) : len;
    *next = nl ? end + 1 : len;
    if (end > pos && src[end-1] == '\r') end--;
    *n = end - pos;
    return src + pos;
}

/* Is the line a `---` fence, spaces after it allowed? */
static int is_fence(const char *s, size_t n) {
    while (n > 3 && (s[n-1] == ' ' || s[n-1] == '\t')) n--;
    return n == 3 && !memcmp(s, "---", 3);
}

/* Can the line stand in a YAML mapping: a key, or something that belongs to one? */
static int is_yaml(const char *s, size_t n) {
    if (n == 0 || strchr(" \t#-]}", s[0])) return 1;
    for (size_t i = 0; i < n; i++)
        if (s[i] == ':' && (i + 1 == n || s[i+1] == ' ' || s[i+1] == '\t')) return 1;
    return 0;
}

size_t frontmatter_len(const char *src, size_t len) {
    size_t n, next, keys = 0;
    if (!src || !len) return 0;
    const char *s = line_at(src, len, 0, &n, &next);
    if (!is_fence(s, n)) return 0;
    while (next < len) {
        s = line_at(src, len, next, &n, &next);
        if (is_fence(s, n)) return keys ? next : 0;
        if (!is_yaml(s, n) || (!keys && n == 0)) return 0;
        keys += n && !strchr(" \t#-]}", s[0]);
    }
    return 0;
}

const char *frontmatter_line(const char *src, size_t fm, size_t *pos, size_t *n) {
    if (*pos == 0) line_at(src, fm, 0, n, pos);        /* step over the opening fence */
    if (*pos >= fm) return NULL;
    const char *s = line_at(src, fm, *pos, n, pos);
    return *pos >= fm ? NULL : s;                      /* the last line is the closing fence */
}

size_t frontmatter_cut(const char *s, size_t n, int width) {
    size_t fit = 0, space = 0, i = 0;
    for (int col = 0; i < n && col < width; col++) {
        i += (size_t)u8_runelen((unsigned char)s[i]);
        if (i > n) i = n;
        fit = i;
        if (s[i-1] == ' ') space = i;
    }
    if (fit == n) return n;
    if (s[fit] == ' ') return fit;
    return space && strspn(s, " ") < space ? space : fit;
}
