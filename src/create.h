#ifndef GLANCE_CREATE_H
#define GLANCE_CREATE_H

#include <stddef.h>

/* create.c — a new note, which never takes the place of a file that is there. */

/* Create the note `path` holding `len` bytes of `data`, and the folders on the way that
 * are missing. It appears whole or not at all, and of two who create the same one at once
 * one is told it exists. Returns NULL, or why there is no new note, with nothing left
 * behind; the reason stays valid until the next call. The caller has checked with
 * fence_allows that `path` may be reached. */
const char *note_create(const char *path, const char *data, size_t len);

#endif /* GLANCE_CREATE_H */
