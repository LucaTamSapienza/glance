/* assets.c — find the file, not a note, that a link names (see assets.h). */
#include "assets.h"
#include "fence.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* The part of `path` after its last slash. */
static const char *base_of(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

/* Order two paths by file name, whatever the case. */
static int by_name(const void *a, const void *b) {
    return strcasecmp(base_of(*(char *const *)a), base_of(*(char *const *)b));
}

/* Whether dir + "/" + `path` is there, or is not ours to tell. */
static int is_there(const char *dir, const char *path) {
    char full[8192];
    struct stat st;
    snprintf(full, sizeof full, "%s%s%s", dir, *dir ? "/" : "", path);
    return !fence_allows(full) || stat(full, &st) == 0;
}

/* Whether a file anywhere under `root` has the name `want`, folders in it included:
 * "img/a.png" is found at "notes/img/a.png". */
static int is_named(Assets *a, const char *root, const char *want) {
    while (*want == '/') want++;
    if (!*want) return 0;
    if (!a->read) {
        vault_scan_files(root, &a->files);
        if (a->files.n) qsort(a->files.v, (size_t)a->files.n, sizeof *a->files.v, by_name);
        a->read = 1;
    }
    if (a->files.cut) return 1;                     /* not all of it was read: no telling */
    int lo = 0, hi = a->files.n;
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        if (by_name(&a->files.v[mid], &want) < 0) lo = mid + 1; else hi = mid;
    }
    size_t n = strlen(want);
    for (; lo < a->files.n && !by_name(&a->files.v[lo], &want); lo++) {
        const char *have = a->files.v[lo];
        size_t h = strlen(have);
        if (h >= n && !strcasecmp(have + h - n, want) && (h == n || have[h-n-1] == '/') &&
            is_there(root, have)) return 1;         /* a symlink may lead nowhere */
    }
    return 0;
}

int assets_have(Assets *a, const char *root, const Graph *g, int from, const VLink *l) {
    char name[4096], decoded[4096], dir[8192];
    const char *note = g->node[from], *slash = strrchr(note, '/');
    snprintf(dir, sizeof dir, "%s/%.*s", root, slash ? (int)(slash - note) : 0, note);
    snprintf(name, sizeof name, "%.*s", (int)strcspn(l->target, "#"), l->target);
    for (int pass = 0; pass < 4; pass++) {      /* as written, %XX decoded, then without ?query */
        char *query = strchr(name, '?');
        if (pass == 2) { if (!query || l->wiki) break; *query = '\0'; }
        if (pass % 2 && !vault_decode(name, decoded, sizeof decoded)) continue;
        const char *t = pass % 2 ? decoded : name;
        if (is_there(dir, t)) return 1;
        if (l->embed && *t == '/' && is_there("", t)) return 1;      /* as the Reader opens it */
        if (!strncmp(t, "./", 2) || !strncmp(t, "../", 3)) continue; /* from the note, nowhere else */
        if (is_there(root, t) || is_named(a, root, t)) return 1;
    }
    return 0;
}

void assets_free(Assets *a) {
    vfiles_free(&a->files);
    a->read = 0;
}
