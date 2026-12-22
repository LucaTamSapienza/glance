#ifndef GLANCE_FS_SAVE_H
#define GLANCE_FS_SAVE_H

#include <stddef.h>
#include <stdint.h>

/* Write `len` bytes to `path` atomically: data goes to a temp file in the same
 * directory, is flushed, then renamed over the file (rename is atomic on the same
 * filesystem, so a reader never sees a half-written file). A symlink is followed,
 * so the note it names changes and the link stays. An existing file keeps its
 * permissions, group and, on macOS, extended attributes; one that is read-only is
 * refused. Returns 0 on success, -1 on error (errno set), the file untouched.
 */
int atomic_write(const char *path, const char *data, size_t len);

/* Write a new file at `path` the same way, but only where nothing is, not even a symlink:
 * of two who do it at once one gets EEXIST. Returns 0, or -1 with errno set and nothing
 * left behind. */
int atomic_create(const char *path, const char *data, size_t len);

/* Take the lock that everything in glance holds from reading a note to saving it. Opens the
 * note `path` leads to, whose real path goes to *real (owned), and returns its descriptor;
 * closing it gives the lock up. With `wait` it waits as long as it takes, without it for
 * two seconds at most. Returns -1 with errno set: EWOULDBLOCK when somebody else still
 * holds the lock. A disk without locks gives none and says nothing. */
int note_lock(const char *path, int wait, char **real);

/* Save a note as everything in glance does: under its lock, and only over the version the
 * caller knows, whose fingerprint is *seen (NULL: the caller has seen no file there). A
 * missing note is created. Returns 0, 1 when the file holds another version and nothing was
 * written, or -1 with errno set as in note_lock and atomic_write. */
int note_save(const char *path, const uint64_t *seen, const char *data, size_t len);

/* Where `path` leads once links are followed, also when no file is there. Owned, or NULL. */
char *note_real(const char *path);

/* Write the whole buffer to fd, retrying short writes. Returns 0 on success. */
int write_all(int fd, const char *data, size_t len);

/* A 64-bit fingerprint of n bytes (FNV-1a), to tell one version of a text from another. */
uint64_t fingerprint(const char *s, size_t n);

/* The fingerprint of a note's n bytes as agents see it, its revision: 16 hex digits. */
#define NOTE_REV 17
void note_rev(const char *s, size_t n, char out[NOTE_REV]);

#endif /* GLANCE_FS_SAVE_H */
