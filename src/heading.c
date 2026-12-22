/* heading.c — which heading of a note an anchor means (see heading.h). */
#include "heading.h"
#include "section.h"   /* section_matches */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STEP " > "

#define PATH_MOST 4096      /* longer anchors, or with more steps, are no path: they come from outside */
#define CUTS_MOST 64

/* How the path `anchor` leads to heading i: 0 not at all, 1 by some slug, 2 by text alone.
 * It is cut up from its end, and a ">" that belongs to a title is no cut. */
static int path_leads(const Head *h, int i, const char *anchor) {
    int best = 0, up = h[i].up, cuts = 0;
    char path[PATH_MOST];
    size_t at = strlen(anchor);
    if (up < 0 || at >= sizeof path) return 0;
    memcpy(path, anchor, at + 1);
    for (; at > 0 && best < 2 && cuts < CUTS_MOST; at--) {
        if (strncmp(path + at - 1, STEP, 3)) continue;
        cuts++;
        int how = section_matches(h[i].title, h[i].raw, path + at + 2);
        if (!how) continue;
        path[at - 1] = '\0';                           /* what is left names the heading above */
        int above = section_matches(h[up].title, h[up].raw, path), more = path_leads(h, up, path);
        path[at - 1] = STEP[0];
        if (more > above) above = more;
        if (above < how) how = above;
        if (how > best) best = how;
    }
    return best;
}

/* heads_match for an anchor without a line, among the headings on `line` (0: all). */
static int match(const Head *h, int n, const char *anchor, int line, int *out, int cap) {
    int best = 0, found = 0;
    for (int whole = 1; whole >= 0 && !found; whole--)
        for (int i = 0; i < n; i++) {
            if (!h[i].title[0] || (line && h[i].line != line)) continue;
            int how = whole ? section_matches(h[i].title, h[i].raw, anchor) : path_leads(h, i, anchor);
            if (how > best) { best = how; found = 0; }
            if (!how || how < best) continue;
            if (found < cap) out[found] = i;
            found++;
        }
    return found;
}

int heads_match(const Head *h, int n, const char *anchor, int *out, int cap) {
    int found = match(h, n, anchor, 0, out, cap);
    const char *at = strrchr(anchor, '@');
    if (found || !at || at - anchor < 2 || at[-1] != ' ' || !at[1] || strspn(at + 1, "0123456789") != strlen(at + 1)) return found;
    long line = strtol(at + 1, NULL, 10);
    char *text = line > 0 && line < INT_MAX ? strndup(anchor, (size_t)(at - anchor - 1)) : NULL;
    if (text) found = match(h, n, text, (int)line, out, cap);
    free(text);
    return found;
}

char *heads_name(const Head *h, int n, int i) {
    char *name = strdup(h[i].title), *longer;
    int hit;
    for (int up = h[i].up; name && (heads_match(h, n, name, &hit, 1) != 1 || hit != i); up = h[up].up) {
        /* a title that looks like a path itself makes no readable step, and many are slow to try */
        int line = up < 0 || strstr(h[up].title, STEP) || strstr(h[i].title, STEP);
        size_t size = strlen(name) + strlen(line ? h[i].title : h[up].title) + 32;
        if ((longer = malloc(size))) {
            if (line) snprintf(longer, size, "%s @%d", h[i].title, h[i].line);
            else snprintf(longer, size, "%s" STEP "%s", h[up].title, name);
        }
        free(name);
        name = longer;
        if (line) break;
    }
    return name;
}
