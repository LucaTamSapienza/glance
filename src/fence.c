/* fence.c — the one folder a server lets its tools reach (see fence.h). */
#include "fence.h"
#include "fs_save.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char *g_root;              /* its real path, for messages */
static struct stat g_id;          /* folders are told apart by identity, not by spelling */

/* Keep to `dir` from now on; see fence.h. */
int fence_set(const char *dir) {
    struct stat st;
    char *real = realpath(dir, NULL);
    if (!real || stat(real, &st) != 0) { free(real); return -1; }
    free(g_root);
    g_root = real;
    g_id = st;
    return 0;
}

/* The real path of the folder, or NULL. */
const char *fence_root(void) { return g_root; }

/* Whether `path` lies in the folder; see fence.h. */
int fence_allows(const char *path) {
    if (!g_root) return 1;
    char at[PATH_MAX];
    if ((size_t)snprintf(at, sizeof at, "%s", path) >= sizeof at || !*path) return 0;
    char *real;
    while (!(real = note_real(at)) && errno == ENOENT) {
        char *slash = strrchr(at, '/');
        if (!strcmp(at, ".")) return 0;            /* the folder itself is gone */
        if (slash && slash != at) *slash = '\0';
        else snprintf(at, sizeof at, "%s", slash ? "/" : ".");
    }
    int in = 0;
    struct stat st;
    for (char *slash = real; slash && !in; ) {
        in = stat(*real ? real : "/", &st) == 0 && st.st_ino == g_id.st_ino && st.st_dev == g_id.st_dev;
        if ((slash = strrchr(real, '/'))) *slash = '\0';
    }
    free(real);
    return in;
}
