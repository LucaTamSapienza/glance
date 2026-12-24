/* ignore.c — .gitignore rules for a scan (see ignore.h). */
#include "ignore.h"
#include "util.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <wctype.h>

#define IGNORE_MAX (1 << 18)        /* bytes of a .gitignore: each rule is tried on each file, and this is 100 times a long one */
#define IGNORE_PATH 8192

/* One line of a .gitignore. */
typedef struct {
    char *glob;                     /* its pattern, without the marks kept below (owned) */
    int   base;                     /* where the path below its folder starts in a full path */
    char  back;                     /* `!`: takes back what an earlier rule left out */
    char  folder;                   /* a slash at the end: only folders */
    char  whole;                    /* a slash elsewhere: for the whole path, not for a name */
    char  off;                      /* does not count, see spare() */
} Rule;

struct Ignore {
    char *root;                     /* real path of the folder scanned, "" for "/" */
    Rule *v;
    int   n, cap;
};

/* ---- one pattern ---------------------------------------------------------- */

/* A letter as git compares it: on a Mac, whose disks do not tell cases apart, neither does git. */
static unsigned char fold(char c) {
#ifdef __APPLE__
    if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
#endif
    return (unsigned char)c;
}

/* Whether `c` is in the set that starts at *p, after its '['. Moves *p past the ']' that ends
 * it; -1 when nothing does. */
static int in_set(const char **p, char c) {
    const char *s = *p, *end;
    int not = *s == '!' || *s == '^', in = 0;
    s += not;
    for (int first = 1; *s && (first || *s != ']'); first = 0) {
        if (s[0] == '[' && s[1] == ':' && (end = strstr(s + 2, ":]")) && end - s < 16) {
            char name[16];
            snprintf(name, sizeof name, "%.*s", (int)(end - s - 2), s + 2);
            in |= (unsigned char)c < 128 && iswctype((wint_t)c, wctype(name)) != 0;
            s = end + 2;
            continue;
        }
        if (*s == '\\' && s[1]) s++;
        unsigned char lo = fold(*s++), hi = lo;
        if (*s == '-' && s[1] && s[1] != ']') {
            if (*++s == '\\' && s[1]) s++;
            hi = fold(*s++);
        }
        in |= fold(c) == lo || (lo <= fold(c) && fold(c) <= hi);
    }
    if (!*s) return -1;
    *p = s + 1;
    return in != not;
}

/* Whether pattern `g` fits all of `t`. A `*`, `?` or set stops at a slash; a `**` that stands
 * alone between slashes takes any number of folders, and so does one at the end of the plain
 * text a pattern starts with, because git takes that text off first. Only the last star of
 * each kind is tried again, which is enough, and keeps a pattern made to be slow from being it. */
static int fits(const char *g, const char *t) {
    const char *plain = g + strcspn(g, "*?[\\"), *star = NULL, *star_t = NULL, *deep = NULL, *deep_t = NULL;
    while (*t) {
        if (*g == '*') {
            const char *s = g + strspn(g, "*");
            int folders = s - g > 1 && (g == plain || g[-1] == '/') && (!*s || *s == '/');
            if (folders && !*s) return 1;
            if (folders) { deep = g = s + 1; deep_t = t; star = NULL; }
            else { star = g = s; star_t = t; }
            continue;
        }
        int hit = 0;
        const char *next = g + 1;
        if (*g == '[') {
            if ((hit = in_set(&next, *t)) < 0) return 0;
            hit = hit && *t != '/';
        } else if (*g == '?') {
            hit = *t != '/';
        } else if (*g) {
            if (*g == '\\' && !*next) return 0;
            hit = *g == '\\' ? fold(*next++) == fold(*t) : fold(*g) == fold(*t);
        }
        if (hit) { g = next; t++; }
        else if (star && *star_t != '/') { g = star; t = ++star_t; }
        else if (deep && (deep_t = strchr(deep_t, '/'))) { g = deep; t = ++deep_t; star = NULL; }
        else return 0;
    }
    return !g[strspn(g, "*")];
}

/* ---- the rules of a file --------------------------------------------------- */

/* Add the rule on `line`, if there is one, for what starts at `base` in a full path. */
static void add_rule(Ignore *ig, char *line, int base) {
    char *spaces = NULL;                           /* at the end, unless a \ keeps them */
    for (char *p = line; *p; p++) {
        if (*p == ' ') { if (!spaces) spaces = p; continue; }
        spaces = NULL;
        if (*p == '\\' && !*++p) break;
    }
    if (spaces) *spaces = '\0';
    if (*line == '#') return;

    Rule r = { .base = base, .back = *line == '!' };
    line += r.back;
    size_t n = strlen(line);
    if (n && line[n-1] == '/') { r.folder = 1; line[--n] = '\0'; }
    r.whole = strchr(line, '/') != NULL;
    line += *line == '/';
    if (!*line) return;
    if (ig->n == ig->cap) {
        int cap = ig->cap ? ig->cap * 2 : 32;
        Rule *v = realloc(ig->v, (size_t)cap * sizeof *v);
        if (!v) return;
        ig->v = v; ig->cap = cap;
    }
    if ((r.glob = strdup(line))) ig->v[ig->n++] = r;
}

/* Add the rules of the .gitignore in the folder `dir`, a full path. Only a plain file counts,
 * as for git: a pipe with that name would stop the scan, a link could lead anywhere. */
static void add_file(Ignore *ig, const char *dir) {
    char path[IGNORE_PATH];
    struct stat st;
    if ((size_t)snprintf(path, sizeof path, "%s/.gitignore", dir) >= sizeof path) return;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return;
    FILE *f = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size <= IGNORE_MAX ? fdopen(fd, "rb") : NULL;
    if (!f) { close(fd); return; }
    size_t len;
    char *s = read_file(f, &len), *next = s;
    fclose(f);
    if (s && !strncmp(s, "\xEF\xBB\xBF", 3)) next += 3;
    for (char *line; next && *(line = next); ) {
        size_t n = strcspn(line, "\n");
        next = line[n] ? line + n + 1 : NULL;
        if (n && line[n-1] == '\r') n--;
        line[n] = '\0';
        add_rule(ig, line, (int)strlen(dir) + 1);
    }
    free(s);
}

/* The rule that decides about `at`, a full path: the last that fits it, NULL without one. */
static Rule *decides(const Ignore *ig, const char *at, int dir) {
    const char *name = strrchr(at, '/') + 1;
    for (int i = ig->n - 1; i >= 0; i--) {
        Rule *r = &ig->v[i];
        if (!r->off && (dir || !r->folder) && fits(r->glob, r->whole ? at + r->base : name)) return r;
    }
    return NULL;
}

/* Switch off every rule that would leave out `at`. */
static void spare(Ignore *ig, const char *at, int dir) {
    for (Rule *r; (r = decides(ig, at, dir)) && !r->back; ) r->off = 1;
}

/* ---- the scan -------------------------------------------------------------- */

Ignore *ignore_open(const char *root) {
    Ignore *ig = calloc(1, sizeof *ig);
    char at[IGNORE_PATH], probe[IGNORE_PATH + 16];
    struct stat st;
    if (!ig || !(ig->root = realpath(root, NULL)) || strlen(ig->root) >= sizeof at) { ignore_free(ig); return NULL; }
    if (!strcmp(ig->root, "/")) *ig->root = '\0';

    /* The folder that holds .git: rules above it are not for this repository. */
    size_t len = strlen(ig->root), top = len;
    for (size_t n = len; ; ) {
        snprintf(probe, sizeof probe, "%.*s/.git", (int)n, ig->root);
        if (lstat(probe, &st) == 0) { top = n; break; }
        if (!n) break;
        while (ig->root[--n] != '/') {}
    }
    for (size_t n = top; n <= len; n++) {
        if (n < len && ig->root[n] != '/') continue;
        snprintf(at, sizeof at, "%.*s", (int)n, ig->root);
        if (n > top) spare(ig, at, 1);
        add_file(ig, at);
    }
    snprintf(probe, sizeof probe, "%s/\1\1\1.md", ig->root);     /* a name that no rule means */
    spare(ig, probe, 0);
    return ig;
}

int ignore_enter(Ignore *ig, const char *rel) {
    if (!ig) return 0;
    char dir[IGNORE_PATH];
    int mark = ig->n;
    if ((size_t)snprintf(dir, sizeof dir, "%s/%s", ig->root, rel) < sizeof dir) add_file(ig, dir);
    return mark;
}

void ignore_leave(Ignore *ig, int mark) {
    while (ig && ig->n > mark) free(ig->v[--ig->n].glob);
}

int ignore_has(const Ignore *ig, const char *rel, int dir) {
    if (!ig || !ig->n) return 0;
    char at[IGNORE_PATH];
    if ((size_t)snprintf(at, sizeof at, "%s/%s", ig->root, rel) >= sizeof at) return 0;
    const Rule *r = decides(ig, at, dir);
    return r && !r->back;
}

void ignore_free(Ignore *ig) {
    if (!ig) return;
    ignore_leave(ig, 0);
    free(ig->v);
    free(ig->root);
    free(ig);
}
