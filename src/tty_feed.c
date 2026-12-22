/* tty_feed.c — backpressure between the terminal and notcurses (see tty_feed.h). */
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700        /* posix_openpt and friends on Linux */
#endif
#define _DEFAULT_SOURCE
#include "tty_feed.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#define FEED_CHUNK 256           /* bytes per chunk; one byte is at most one event */

/* Forward one chunk from the terminal to notcurses; -1 when the terminal is gone. */
static int forward(Feed *f) {
    char buf[FEED_CHUNK];
    ssize_t n = read(f->tty, buf, sizeof buf);
    if (n < 0 && (errno == EINTR || errno == EAGAIN)) return 0;
    if (n <= 0) return -1;
    for (ssize_t off = 0; off < n; ) {
        ssize_t w = write(f->in, buf + off, (size_t)(n - off));
        if (w < 0 && errno != EINTR) return -1;
        if (w > 0) off += w;
    }
    return 0;
}

/* The start-up thread: forward everything until told to stop. */
static void *forward_all(void *arg) {
    Feed *f = arg;
    while (!__atomic_load_n(&f->stop, __ATOMIC_ACQUIRE)) {
        struct pollfd p = { .fd = f->tty, .events = POLLIN };
        if (poll(&p, 1, 10) > 0 && forward(f) != 0) break;
    }
    return NULL;
}

int feed_open(Feed *f) {
    f->tty = f->in = f->out = -1;
    f->stop = 0;
    int in = posix_openpt(O_RDWR | O_NOCTTY);
    if (in < 0) return -1;
    const char *name = grantpt(in) == 0 && unlockpt(in) == 0 ? ptsname(in) : NULL;
    int out = name ? open(name, O_RDWR | O_NOCTTY) : -1;
    int tty = fcntl(STDIN_FILENO, F_DUPFD_CLOEXEC, 3);
    struct termios raw;
    if (out < 0 || tty < 0 || tcgetattr(out, &raw) != 0) goto fail;
    cfmakeraw(&raw);                         /* the bytes must arrive as they came */
    struct winsize ws;
    if (tcsetattr(out, TCSANOW, &raw) != 0) goto fail;
    if (ioctl(tty, TIOCGWINSZ, &ws) == 0) ioctl(out, TIOCSWINSZ, &ws);
    fcntl(in, F_SETFD, FD_CLOEXEC);
    fcntl(out, F_SETFD, FD_CLOEXEC);
    f->tty = tty; f->in = in; f->out = out;
    if (dup2(out, STDIN_FILENO) < 0) { f->tty = -1; goto fail; }

    sigset_t all, old;                       /* signals belong to the main thread */
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &old);
    int err = pthread_create(&f->boot, NULL, forward_all, f);
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    if (err == 0) return 0;
    dup2(tty, STDIN_FILENO);
    f->tty = f->in = f->out = -1;
fail:
    close(in);
    if (out >= 0) close(out);
    if (tty >= 0) close(tty);
    return -1;
}

void feed_throttle(Feed *f) {
    if (f->tty < 0 || f->stop) return;
    __atomic_store_n(&f->stop, 1, __ATOMIC_RELEASE);
    pthread_join(f->boot, NULL);
}

int feed_taken(const Feed *f) {
    int unread = 0;
    return f->tty < 0 || ioctl(f->out, FIONREAD, &unread) != 0 || unread == 0;
}

int feed_pump(Feed *f) { return f->tty < 0 ? 0 : forward(f); }

void feed_close(Feed *f) {
    if (f->tty < 0) return;
    feed_throttle(f);
    dup2(f->tty, STDIN_FILENO);
    close(f->tty); close(f->in); close(f->out);
    f->tty = f->in = f->out = -1;
}
