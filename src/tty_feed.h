#ifndef GLANCE_TTY_FEED_H
#define GLANCE_TTY_FEED_H

#include <pthread.h>

/* Hands the terminal's input to notcurses no faster than glance consumes it.
 *
 * notcurses' input thread reads the terminal as fast as it can into a queue of
 * BUFSIZ events (1024 on macOS) and drops whatever does not fit, so a paste longer
 * than that lost most of its text. Here stdin becomes our own pseudo-terminal, and
 * the real terminal's bytes go into it one small chunk at a time; the rest wait in
 * the kernel, which makes the terminal wait in turn. */
typedef struct {
    int tty;            /* the real terminal, or -1: no feed, stdin is untouched */
    int in, out;        /* our pseudo-terminal: we write `in`, notcurses reads `out` */
    int stop;           /* tells the start-up thread to finish */
    pthread_t boot;     /* forwards everything until feed_throttle */
    char held[32];      /* the start of a key whose other bytes are still in the terminal */
    int nheld;
} Feed;

/* Put the feed between the terminal on stdin and notcurses. Call it before
 * notcurses_init; until feed_throttle a thread forwards everything, because
 * notcurses_init waits for the terminal's answers. Returns 0, or -1 when stdin was
 * left as it was. */
int feed_open(Feed *f);

/* Start-up is over: from now on input moves only through feed_pump. */
void feed_throttle(Feed *f);

/* True when notcurses has read every byte fed so far. */
int feed_taken(const Feed *f);

/* Move one chunk of waiting input. Call it only once feed_taken() was true and,
 * after that, the event queue was seen empty: at most two chunks are then on their
 * way, which always fits the queue. Returns -1 when the terminal is gone. */
int feed_pump(Feed *f);

/* Give stdin back to the real terminal. */
void feed_close(Feed *f);

#endif /* GLANCE_TTY_FEED_H */
