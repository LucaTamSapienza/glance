/* draft.c — unsaved text that survives its session, see draft.h. */
#include "draft.h"
#include "fs_save.h"
#include "util.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define NAME_BYTES 60                       /* of the note's name in the draft's */

static char own[PATH_MAX];                  /* this session's draft, or "" */
static int  own_fd = -1;                    /* the lock on it */
static time_t began;                        /* with the pid, what names this session */

/* The folder of the drafts, created if `make`. Returns 0, or -1 with errno set. */
static int drafts_dir(char out[PATH_MAX], int make) {
    const char *state = getenv("XDG_STATE_HOME"), *home = getenv("HOME");
    int n = state && state[0] == '/' ? snprintf(out, PATH_MAX, "%s/glance/drafts", state)
          : home ? snprintf(out, PATH_MAX, "%s/.local/state/glance/drafts", home) : PATH_MAX;
    if (n >= PATH_MAX) { errno = ENOENT; return -1; }
    for (char *p = out + 1; make && *p; p++) {
        if (*p != '/') continue;
        *p = '\0';
        mkdir(out, 0700);
        *p = '/';
    }
    return make && mkdir(out, 0700) != 0 && errno != EEXIST ? -1 : 0;
}

/* The start of the name every draft of `note` has, "<name>-<fingerprint>-". The note is
 * known by the path it really has, or would have if it were there. */
static int draft_prefix(const char *note, char *out, size_t cap) {
    char *full = note_real(note);
    if (!full) return -1;
    const char *name = strrchr(full, '/') + 1;
    size_t n = strlen(name);
    if (n > 3 && strcmp(name + n - 3, ".md") == 0) n -= 3;
    if (n > NAME_BYTES) for (n = NAME_BYTES; n && u8_cont((unsigned char)name[n]); n--) { }
    int k = snprintf(out, cap, "%.*s-%016llx-", (int)n, name,
                     (unsigned long long)fingerprint(full, strlen(full)));
    free(full);
    return k < (int)cap ? 0 : -1;
}

int draft_keep(const char *note, const char *text, size_t len) {
    char dir[PATH_MAX], prefix[NAME_MAX], path[PATH_MAX], tmp[PATH_MAX];
    if (drafts_dir(dir, 1) != 0 || draft_prefix(note, prefix, sizeof prefix) != 0) return -1;
    if (!began) began = time(NULL);
    if (snprintf(path, sizeof path, "%s/%s%ld-%lx.md", dir, prefix, (long)getpid(), (long)began) >= (int)sizeof path ||
        snprintf(tmp, sizeof tmp, "%s/.%ld.tmp", dir, (long)getpid()) >= (int)sizeof tmp) {
        errno = ENAMETOOLONG;
        return -1;
    }
    unlink(tmp);                            /* a dead session had our number */
    int fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return -1;
    flock(fd, LOCK_EX | LOCK_NB);           /* before it has its name: nobody sees it unlocked */
    if (write_all(fd, text, len) != 0 || (fsync(fd) != 0 && errno != EINVAL && errno != ENOTSUP) ||
        rename(tmp, path) != 0) {
        int err = errno;
        unlink(tmp);
        close(fd);
        errno = err;
        return -1;
    }
    if (strcmp(own, path) != 0) draft_drop();         /* the note has a new real path */
    if (own_fd >= 0) close(own_fd);
    own_fd = fd;
    strcpy(own, path);
    return 0;
}

void draft_drop(void) {
    if (own[0]) unlink(own);
    if (own_fd >= 0) close(own_fd);
    own[0] = '\0';
    own_fd = -1;
}

/* Read the draft at `path` into d if no session holds it. Returns 1 if it did. */
static int read_abandoned(const char *path, Draft *d) {
    struct stat st;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int held = flock(fileno(f), LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    if (!held && fstat(fileno(f), &st) == 0 && S_ISREG(st.st_mode) && (d->text = read_file(f, &d->len))) {
        d->when = st.st_mtime;
        d->file = strdup(path);
    }
    fclose(f);
    if (!d->file) { free(d->text); d->text = NULL; }
    return d->file != NULL;
}

int draft_find(const char *note, const char *now, size_t nowlen, Draft *d) {
    char dir[PATH_MAX], prefix[NAME_MAX], path[PATH_MAX];
    *d = (Draft){0};
    DIR *all;
    if (drafts_dir(dir, 0) != 0 || draft_prefix(note, prefix, sizeof prefix) != 0 || !(all = opendir(dir))) return 0;
    size_t n = strlen(prefix);
    for (struct dirent *e; (e = readdir(all));) {
        Draft one = {0};
        if (strncmp(e->d_name, prefix, n) != 0 ||
            snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path || !read_abandoned(path, &one)) continue;
        int same = one.len == nowlen && memcmp(one.text, now, nowlen) == 0;
        if (same || (d->file && one.when <= d->when)) { draft_free(&one, same); continue; }
        draft_free(d, 0);
        *d = one;
    }
    closedir(all);
    return d->file != NULL;
}

void draft_free(Draft *d, int forget) {
    if (forget && d->file) unlink(d->file);
    free(d->file);
    free(d->text);
    *d = (Draft){0};
}
