/* fs_save.c — atomic file writes (temp + rename), see fs_save.h. */
#include "fs_save.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef __APPLE__
#include <copyfile.h>
#endif

/* Write the whole buffer to fd, retrying short writes. Returns 0 on success. */
static int write_all(int fd, const char *data, size_t len) {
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

int atomic_write(const char *path, const char *data, size_t len) {
    char target[PATH_MAX], tmp[PATH_MAX + 32];
    if (follow_links(path, target) != 0) return -1;
    struct stat st;
    int exists = stat(target, &st) == 0;
    /* rename() would replace a file the person made read-only */
    if (exists && access(target, W_OK) != 0) return -1;

    /* A temp file alongside the target, so rename() stays on one filesystem; its name
     * is short because the target's may already be as long as a name can be. */
    char *slash = strrchr(target, '/');
    int dir = slash ? (int)(slash - target) + 1 : 0;
    snprintf(tmp, sizeof tmp, "%.*s.glance-XXXXXX", dir, target);
    int fd = mkstemp(tmp);
    if (fd < 0) return -1;

    int bad = write_all(fd, data, len) != 0;
    if (!bad) copy_metadata(target, exists ? &st : NULL, fd);
    /* A disk can report here that it did not keep the data; some filesystems cannot sync. */
    if (!bad && fsync(fd) != 0) bad = errno != EINVAL && errno != ENOTSUP;
    if (close(fd) != 0) bad = 1;
    if (bad || rename(tmp, target) != 0) {
        int err = errno;
        unlink(tmp);
        errno = err;
        return -1;
    }
    return 0;
}
