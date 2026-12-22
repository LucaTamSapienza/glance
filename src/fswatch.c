/* fswatch.c — watch a file for changes by other programs (kqueue on macOS,
 * inotify on Linux); see fswatch.h. */
#include "fswatch.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <libgen.h>
#include <poll.h>
#include <stdlib.h>

/* A writer is done when no event arrives for WRITE_PAUSE_MS; stop waiting for one
 * that never pauses after WRITE_PAUSE_MS * WRITE_PAUSES. */
#define WRITE_PAUSE_MS 40
#define WRITE_PAUSES   8

/* Wait up to WRITE_PAUSE_MS for another event on fd; true if one arrived. */
static int more_events(int fd) {
    struct pollfd p = { .fd = fd, .events = POLLIN };
    return poll(&p, 1, WRITE_PAUSE_MS) > 0;
}

#ifdef __linux__
#include <sys/inotify.h>

/* Begin watching the directory containing `path` with inotify; `kq` holds the
 * inotify fd to poll and `dir` the watch descriptor. */
int watch_open(Watch *w, const char *path) {
    w->kq = w->dir = -1;
    if (!path) return -1;

    char buf[4096];
    snprintf(buf, sizeof buf, "%s", path);
    int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd < 0) return -1;

    int wd = inotify_add_watch(fd, dirname(buf),   /* dirname may rewrite buf */
                               IN_MODIFY | IN_ATTRIB | IN_CLOSE_WRITE | IN_CREATE |
                               IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO);
    if (wd < 0) { close(fd); return -1; }

    w->kq = fd; w->dir = wd;
    return fd;
}

/* Consume pending inotify events after the fd polls readable. */
void watch_drain(Watch *w) {
    if (w->kq < 0) return;
    char buf[4096];
    for (int i = 0; i < WRITE_PAUSES; i++) {
        while (read(w->kq, buf, sizeof buf) > 0) { /* discard */ }
        if (!more_events(w->kq)) break;
    }
}

/* Stop watching; closing the inotify fd drops its watch descriptor too. */
void watch_close(Watch *w) {
    if (w->kq >= 0) close(w->kq);
    w->kq = w->dir = -1;
}

#else
#include <sys/event.h>

#ifndef O_EVTONLY
#define O_EVTONLY O_RDONLY
#endif

/* Watch the file now at w->path, dropping the watch on the one that was there. No
 * file is fine: the directory reports it when it appears. */
static void watch_file(Watch *w) {
    if (w->file >= 0) close(w->file);                  /* its kevent goes with it */
    w->file = w->path ? open(w->path, O_EVTONLY | O_NONBLOCK | O_CLOEXEC) : -1;
    if (w->file < 0) return;
    struct kevent ev;
    EV_SET(&ev, w->file, EVFILT_VNODE, EV_ADD | EV_CLEAR, NOTE_WRITE | NOTE_EXTEND, 0, NULL);
    if (kevent(w->kq, &ev, 1, NULL, 0, NULL) < 0) { close(w->file); w->file = -1; }
}

int watch_open(Watch *w, const char *path) {
    w->kq = w->dir = w->file = -1;
    w->path = NULL;
    if (!path) return -1;

    char buf[4096];
    snprintf(buf, sizeof buf, "%s", path);
    int dfd = open(dirname(buf), O_RDONLY);   /* dirname may rewrite buf */
    if (dfd < 0) return -1;

    int kq = kqueue();
    if (kq < 0) { close(dfd); return -1; }

    struct kevent ev;
    EV_SET(&ev, dfd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
           NOTE_WRITE | NOTE_DELETE | NOTE_RENAME | NOTE_EXTEND | NOTE_ATTRIB, 0, NULL);
    if (kevent(kq, &ev, 1, NULL, 0, NULL) < 0) { close(dfd); close(kq); return -1; }

    w->kq = kq; w->dir = dfd;
    w->path = strdup(path);
    watch_file(w);
    return kq;
}

void watch_drain(Watch *w) {
    if (w->kq < 0) return;
    struct kevent ev;
    struct timespec zero = {0, 0};
    for (int i = 0; i < WRITE_PAUSES; i++) {
        while (kevent(w->kq, NULL, 0, &ev, 1, &zero) > 0) { /* discard */ }
        watch_file(w);                                 /* an atomic save put a new file there */
        if (!more_events(w->kq)) break;
    }
}

void watch_close(Watch *w) {
    if (w->file >= 0) close(w->file);
    if (w->dir >= 0) close(w->dir);
    if (w->kq >= 0) close(w->kq);
    free(w->path);
    w->kq = w->dir = w->file = -1;
    w->path = NULL;
}
#endif

ReloadAction watch_reload_action(int content_differs, int dirty) {
    if (!content_differs) return RELOAD_NONE;   /* identical (often our own save) */
    if (!dirty) return RELOAD_APPLY;            /* nothing local to lose: live-sync */
    return RELOAD_CONFLICT;                      /* both sides changed: ask the user */
}
