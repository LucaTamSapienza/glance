#ifndef GLANCE_FS_SAVE_H
#define GLANCE_FS_SAVE_H

#include <stddef.h>

/* Write `len` bytes to `path` atomically: data goes to a temp file in the same
 * directory, is flushed, then renamed over the file (rename is atomic on the same
 * filesystem, so a reader never sees a half-written file). A symlink is followed,
 * so the note it names changes and the link stays. An existing file keeps its
 * permissions, group and, on macOS, extended attributes; one that is read-only is
 * refused. Returns 0 on success, -1 on error (errno set), the file untouched.
 */
int atomic_write(const char *path, const char *data, size_t len);

#endif /* GLANCE_FS_SAVE_H */
