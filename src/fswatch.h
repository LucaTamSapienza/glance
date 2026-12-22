#ifndef GLANCE_FSWATCH_H
#define GLANCE_FSWATCH_H

/* Watch a file for external changes via kqueue (inotify on Linux). The *parent
 * directory* is watched because an atomic save replaces the file with a rename,
 * which leaves a watch on the file itself stale. inotify also reports writes inside
 * the directory's files; kqueue does not, so there the file is watched too, and
 * looked up again after every event.
 * The returned fd can be poll()ed alongside the terminal input fd. */

typedef struct { int kq, dir, file; char *path; } Watch;   /* file, path: kqueue only */

/* Begin watching the directory containing `path`. Returns the kqueue/inotify fd
 * to poll (>= 0), or -1 if it couldn't be set up (e.g. path is NULL for stdin). */
int  watch_open(Watch *w, const char *path);

/* Consume pending events after the fd polls readable, and wait (at most a third of
 * a second) for the writer to pause: rewriting a file in place empties it first, and
 * reading it then would show a blank note and lose the reader's place. */
void watch_drain(Watch *w);

void watch_close(Watch *w);

/* What to do when the watched file changed on disk. Pure decision, split out so
 * it can be unit-tested without a terminal:
 *   RELOAD_NONE     — content is identical (e.g. our own save); do nothing
 *   RELOAD_APPLY    — adopt the disk version (no unsaved edits to lose)
 *   RELOAD_CONFLICT — disk and buffer both changed; ask the user which to keep */
typedef enum { RELOAD_NONE, RELOAD_APPLY, RELOAD_CONFLICT } ReloadAction;
ReloadAction watch_reload_action(int content_differs, int dirty);

#endif /* GLANCE_FSWATCH_H */
