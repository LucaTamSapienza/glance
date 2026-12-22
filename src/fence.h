#ifndef GLANCE_FENCE_H
#define GLANCE_FENCE_H

/* fence.c — the one folder a server lets its tools reach. Without a fence, as on the
 * command line and in the TUI, every path is allowed. */

/* Keep to the folder `dir` from now on. Returns 0, or -1 with errno set. */
int fence_set(const char *dir);

/* The real path of that folder, or NULL when there is none. */
const char *fence_root(void);

/* Whether `path`, with its links followed, is that folder or lies in it. For one that does
 * not exist its nearest folder that does decides; one that cannot be resolved is out. */
int fence_allows(const char *path);

#endif /* GLANCE_FENCE_H */
