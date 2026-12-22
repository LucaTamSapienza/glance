/* fs_save.c — saving a note: the lock around it and the atomic write (temp + rename),
 * see fs_save.h. */
#include "fs_save.h"
#include "util.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <sys/file.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <copyfile.h>
#endif

int write_all(int fd, const char *data, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, data + off, len - off);
        if (w < 0) return -1;
        off += (size_t)w;
    }
    return 0;
}

/* Where a write to `path` must land: while it is a symlink, the file it names, so
 * the rename replaces that file and not the link. Returns 0, or -1 with errno set. */
static int follow_links(const char *path, char out[PATH_MAX]) {
    if (snprintf(out, PATH_MAX, "%s", path) >= PATH_MAX) { errno = ENAMETOOLONG; return -1; }
    for (int hops = 0; hops < 32; hops++) {
        char to[PATH_MAX];
        ssize_t n = readlink(out, to, sizeof to - 1);
        if (n < 0) return 0;                           /* not a link, or not there yet */
        to[n] = '\0';
        char *slash = strrchr(out, '/');
        size_t dir = to[0] == '/' || !slash ? 0 : (size_t)(slash - out) + 1;
        if (dir + (size_t)n >= PATH_MAX) { errno = ENAMETOOLONG; return -1; }
        memcpy(out + dir, to, (size_t)n + 1);
    }
    errno = ELOOP;
    return -1;
}

/* Give the temp file what the file it replaces has: group, owner (when allowed),
 * permissions and, on macOS, tags and other extended attributes. A new file gets
 * the permissions the umask allows. */
static void copy_metadata(const char *path, const struct stat *old, int fd) {
    if (!old) {
        mode_t mask = umask(0);
        umask(mask);
        fchmod(fd, 0666 & ~mask);
        return;
    }
#ifdef __APPLE__
    int from = open(path, O_RDONLY);
    if (from >= 0) { fcopyfile(from, fd, NULL, COPYFILE_ACL | COPYFILE_XATTR); close(from); }
#else
    (void)path;
#endif
    if (fchown(fd, old->st_uid, old->st_gid) != 0 && fchown(fd, (uid_t)-1, old->st_gid) != 0)
        errno = 0;                                     /* someone else's: keep our own */
    fchmod(fd, old->st_mode & 07777);
}

/* Put `len` bytes at `target`, whole or not at all: in place of the file that `old`
 * describes, or, when it is NULL and `fresh` is set, only where nothing is (EEXIST).
 * Returns 0, or -1 with errno set and the folder as it was. */
static int put_file(const char *target, const struct stat *old, int fresh, const char *data, size_t len) {
    char tmp[PATH_MAX + 32];
    /* A temp file alongside the target, so rename() stays on one filesystem; its name
     * is short because the target's may already be as long as a name can be. */
    char *slash = strrchr(target, '/');
    int dir = slash ? (int)(slash - target) + 1 : 0;
    snprintf(tmp, sizeof tmp, "%.*s.glance-XXXXXX", dir, target);
    int fd = mkstemp(tmp);
    if (fd < 0) return -1;

    int bad = write_all(fd, data, len) != 0;
    if (!bad) copy_metadata(target, old, fd);
    /* A disk can report here that it did not keep the data; some filesystems cannot sync. */
    if (!bad && fsync(fd) != 0) bad = errno != EINVAL && errno != ENOTSUP;
    if (close(fd) != 0) bad = 1;
    if (!bad) bad = (fresh ? link(tmp, target) : rename(tmp, target)) != 0;   /* link never replaces */
    if (bad || fresh) {
        int err = errno;
        unlink(tmp);
        errno = err;
    }
    return bad ? -1 : 0;
}

int atomic_write(const char *path, const char *data, size_t len) {
    char target[PATH_MAX];
    if (follow_links(path, target) != 0) return -1;
    struct stat st;
    int exists = stat(target, &st) == 0;
    /* rename() would replace a file the person made read-only */
    if (exists && access(target, W_OK) != 0) return -1;
    return put_file(target, exists ? &st : NULL, 0, data, len);
}

int atomic_create(const char *path, const char *data, size_t len) {
    struct stat st;
    if (lstat(path, &st) == 0) { errno = EEXIST; return -1; }
    if (put_file(path, NULL, 1, data, len) == 0) return 0;
    if (errno != EPERM && errno != ENOTSUP && errno != EOPNOTSUPP && errno != ENOSYS) return -1;
    int rc = note_save(path, NULL, data, len);         /* a disk without hard links */
    if (rc > 0) errno = EEXIST;
    return rc ? -1 : 0;
}

char *note_real(const char *path) {
    char at[PATH_MAX], out[2 * PATH_MAX];
    if (follow_links(path, at) != 0) return NULL;
    char *real = realpath(at, NULL);
    if (real || errno != ENOENT) return real;
    char *slash = strrchr(at, '/'), *name = slash ? slash + 1 : at;
    snprintf(out, sizeof out, "%.*s", slash ? (int)(slash - at) + 1 : 1, slash ? at : ".");
    if (!(real = realpath(out, NULL))) return NULL;
    snprintf(out, sizeof out, "%s/%s", strcmp(real, "/") ? real : "", name);
    free(real);
    return strdup(out);
}

/* note_lock, which also creates a missing note, empty, when `made` is given: only one of
 * two who do it at once can, and the other finds the file there. *made then says whether
 * the file that is locked now is the one created here. */
static int lock_note(const char *path, int wait, char **real, int *made) {
    struct stat mine = {0};
    *real = NULL;
    for (int tries = 0;;) {
        struct stat locked, now;
        free(*real);
        if (!(*real = note_real(path))) return -1;     /* again each time: a link may have moved */
        int fd = open(*real, O_RDONLY | O_CLOEXEC | O_NONBLOCK);     /* a pipe would block here */
        if (fd < 0 && errno == ENOENT && made) {
            fd = open(*real, O_RDONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
            if (fd < 0 && errno == EEXIST) continue;
            if (fd >= 0) fstat(fd, &mine);
        }
        if (fd < 0) return -1;
        if (fstat(fd, &locked) != 0 || !S_ISREG(locked.st_mode)) { close(fd); errno = EINVAL; return -1; }
        if (flock(fd, wait ? LOCK_EX : LOCK_EX | LOCK_NB) != 0) {
            int err = errno;
            int none = err == ENOTSUP || err == EOPNOTSUPP || err == ENOLCK || err == EINVAL;
            if (none && made) *made = fstat(fd, &locked) == 0 && mine.st_ino == locked.st_ino && mine.st_dev == locked.st_dev;
            if (none) return fd;                       /* no locks on this disk */
            close(fd);
            if (err == EINTR) continue;
            if (err != EWOULDBLOCK || ++tries > 40) { errno = err; return -1; }
            nanosleep(&(struct timespec){ .tv_nsec = 50 * 1000000L }, NULL);
            continue;
        }
        /* Saving swaps in a new file, so a lock on one that is no longer at the path is
         * worth nothing and is taken again. */
        int there = stat(path, &now) == 0, err = errno;
        if (!there && err != ENOENT) { close(fd); errno = err; return -1; }   /* note.md/ is no file */
        if (there && fstat(fd, &locked) == 0 &&
            locked.st_ino == now.st_ino && locked.st_dev == now.st_dev) {
            if (made) *made = mine.st_ino == locked.st_ino && mine.st_dev == locked.st_dev;
            return fd;
        }
        close(fd);
    }
}

int note_lock(const char *path, int wait, char **real) { return lock_note(path, wait, real, NULL); }

int note_save(const char *path, const uint64_t *seen, const char *data, size_t len) {
    char *real, *now = NULL;
    size_t n = 0;
    int made = 0, rc = -1, fd = lock_note(path, 0, &real, &made);
    FILE *f = fd >= 0 ? fopen(real, "rb") : NULL;
    if (f) { now = read_file(f, &n); fclose(f); }
    if (now) {
        int known = made ? n == 0 : seen && fingerprint(now, n) == *seen;
        rc = known ? atomic_write(real, data, len) : 1;
    }
    int err = errno;
    if (rc < 0 && made && now && n == 0) unlink(real);   /* ours, locked and still empty */
    if (fd >= 0) close(fd);
    free(now); free(real);
    errno = err;
    return rc;
}

uint64_t fingerprint(const char *s, size_t n) {
    uint64_t h = 14695981039346656037u;
    for (size_t i = 0; i < n; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211u;
    return h;
}

void note_rev(const char *s, size_t n, char out[NOTE_REV]) {
    snprintf(out, NOTE_REV, "%016llx", (unsigned long long)fingerprint(s, n));
}
