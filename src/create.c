/* create.c — a new note, which never takes the place of a file that is there (see create.h). */
#include "create.h"
#include "fs_save.h"
#include "util.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* Why glance would not find a note at `path`, or could be led astray by it; NULL when it
 * is fine. Names that start with a dot are skipped by the vault scan. `at` is a copy to
 * work on. */
static const char *bad_path(const char *path, char *at) {
    const char *name = path_base(path);
    size_t n = strlen(name);
    if (n < 4 || strcasecmp(name + n - 3, ".md") != 0) return "the name of a new note must end in .md";
    if (*name == '.') return "the name of a new note cannot start with a dot";
    for (const char *p = path; *p; p++)
        if ((unsigned char)*p < 0x20 || *p == 0x7f) return "the name of a new note cannot hold control characters";

    int missing = 0;
    for (char *c = at, *s; (s = strchr(c, '/')); c = s + 1) {
        size_t k = (size_t)(s - c);
        struct stat st;
        if (k == 0 || (k == 1 && *c == '.')) continue;
        *s = '\0';
        if (!missing) missing = lstat(at, &st) != 0 && errno == ENOENT;
        *s = '/';
        /* Making the folder first would let the .. after it climb out of the fence. */
        if (missing && k == 2 && !strncmp(c, "..", 2)) return "the path goes up (..) from a folder that does not exist";
        if (missing && *c == '.') return "the name of a new folder cannot start with a dot";
    }
    return NULL;
}

/* Make the folders of `at` that are missing from `c` on, then the note. On failure the
 * folders made here go again, unless somebody has put something in them. Returns 0, or
 * -1 with errno set. */
static int build(char *at, char *c, const char *data, size_t len) {
    struct stat st;
    char *s = strchr(c, '/');
    if (!s) return atomic_create(at, data, len);
    if (s == at) return build(at, s + 1, data, len);
    *s = '\0';
    int made = lstat(at, &st) != 0 && errno == ENOENT ? mkdir(at, 0777) == 0 ? 1 : -1 : 0;
    int rc = made < 0 && errno != EEXIST ? -1 : 0;
    *s = '/';
    if (rc == 0) rc = build(at, s + 1, data, len);
    if (rc != 0 && made > 0) {
        int err = errno;
        *s = '\0';
        rmdir(at);
        *s = '/';
        errno = err;
    }
    return rc;
}

const char *note_create(const char *path, const char *data, size_t len) {
    static char why[160];
    char at[PATH_MAX];
    if ((size_t)snprintf(at, sizeof at, "%s", path) >= sizeof at) return "the path is too long";
    const char *bad = bad_path(path, at);
    if (bad) return bad;
    if (build(at, at, data, len) == 0) return NULL;
    if (errno == EEXIST) return "the note already exists";
    snprintf(why, sizeof why, "cannot create the note: %s", strerror(errno));
    return why;
}
