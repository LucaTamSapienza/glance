/* tui.c — notcurses front-end. Slice 2 added Reader mode; slice 3 adds Insert.
 *
 * Two modes share one standard plane:
 *   Reader  — the rendered Doc, scrollable (slice 2).
 *   Insert  — the raw Markdown in our line-array editor, with a live cursor.
 * 'e' enters Insert, Esc returns to Reader and re-renders from the edited text.
 * The app owns a mutable copy of the source; the editor syncs back into it on
 * exit from Insert. Runs blit to cells directly — no ANSI round-trip.
 */
#include "tui.h"
#include "render.h"
#include "editor.h"
#include "search.h"
#include "toc.h"
#include "fs_save.h"
#include "fswatch.h"
#include "tty_feed.h"
#include "clipboard.h"
#include "completion.h"
#include "vault.h"
#include "fuzzy.h"
#include "graph.h"
#include "legend.h"
#include "progress.h"
#include "theme.h"
#include "util.h"
#include "doc_cols.h"
#include "image_size.h"

#include <notcurses/notcurses.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <errno.h>
#include <termios.h>
#include <poll.h>
#include <signal.h>
#include <fcntl.h>
#include <time.h>
#include <libgen.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>

/* First effective codepoint of a key. notcurses < 3.0.8 has no eff_text, so
 * fall back to the key's own id when it is a Unicode scalar (not an NCKEY_*). */
#ifdef NCINPUT_MAX_EFF_TEXT_CODEPOINTS
#define NI_EFF0(ni) ((ni)->eff_text[0])
#else
#define NI_EFF0(ni) ((ni)->id <= 0x10FFFF ? (ni)->id : 0)
#endif

enum { MODE_READER, MODE_INSERT, MODE_SPLIT };

typedef struct {
    struct notcurses *nc;
    struct ncplane   *plane;
    char  *src; size_t srclen;   /* owned, mutable copy of the document */
    char   title[256];           /* status-bar name (file base name or "stdin") */
    Doc   *doc;
    int    top;                  /* Reader: first visible doc line */
    int    rcur_line, rcur_col;  /* Reader: block-cursor position (doc coords) */
    int    rcur_goal;            /* desired column for vertical cursor moves */
    int    rows, cols;
    int    dark;
    int    mode;
    Editor ed;
    int    cmdmode;              /* vi command line (':') active */
    char   cmdbuf[64];
    int    cmdlen;
    int    searchmode;           /* '/' search prompt active */
    char   searchbuf[128];
    int    searchlen;
    Hits   hits;                 /* current search matches */
    int    cur_hit;              /* index of the focused match, or -1 */
    int    tocmode;              /* table-of-contents panel open */
    TOC    toc;
    int    toc_sel;              /* selected TOC entry */
    char  *path;                 /* current file (owned), or NULL for stdin */
    char  *back[64];             /* navigation back-stack of file paths (owned) */
    int    nback;
    Watch  watch;                /* file watcher for the current file's dir */
    int    wfd;                  /* watcher kqueue fd, or -1 */
    Feed   feed;                 /* paces the terminal's input (see tty_feed.h) */
    int    dirty;                /* unsaved changes since the last write */
    int    reload_pending;       /* a disk change awaits an [r]eload/[k]eep choice */
    char  *pending_src;          /* the disk bytes of the conflict, kept after "keep yours"
                                  * so the same version is not asked about twice */
    size_t pending_len;          /* length of pending_src */
    long long last_key_ms;       /* when the last key, or the conflict prompt, arrived */
    int    deleted;              /* the note was on disk and is gone: only we have the text */
    int    on_disk;              /* the note has been read from, or written to, a.path */
    char   msg[160];             /* transient status message (one keypress) */
    Doc   *preview;              /* Split mode: live render of the editor text */
    int    preview_old;          /* the editor text changed since that render */
    int    preview_top;          /* Split mode: preview's first visible line (scroll) */
    int    helpmode;             /* help overlay open (narrow-terminal fallback) */
    int    legend;               /* Reader keybinding sidebar open (reflows text) */
    int       spin_frame;        /* dots-ring spinner frame (scroll-progress HUD) */
    long long spin_until_ms;     /* monotonic ms until the scroll spin-down ends */
    const Theme *theme;          /* active colour theme (chrome + document) */
    int    themepick;            /* theme picker panel open */
    int    theme_sel;            /* highlighted theme index in the picker */
    const Theme *theme_saved;    /* theme to restore if the picker is cancelled */
    int    visualmode;           /* vi visual selection active */
    int    visual_char;          /* 1 = charwise (v), 0 = linewise (V) */
    int    visual_anchor;        /* line where the selection started */
    int    visual_anchor_col;    /* column where a charwise selection started */
    int    blmode;               /* backlinks panel open */
    char  *bl[256];              /* file names that link here (owned) */
    int    nbl, bl_sel;
    int    fuzzymode;            /* fuzzy file-open palette open */
    VFiles fuzzy_files;          /* every vault file (paths relative to fuzzy_root) */
    char   fuzzy_root[4096];     /* vault root the file list is relative to */
    char   fuzzy_query[128];     /* the live filter text */
    int    fuzzy_qlen;
    int   *fuzzy_filt;           /* ranked indices into fuzzy_files passing the filter */
    int    fuzzy_nfilt;
    int    fuzzy_sel;            /* selected row within fuzzy_filt */
    int    graphmode;            /* interactive graph explorer open */
    Graph  graph;                /* the vault link graph */
    char   graph_root[4096];     /* vault root the graph was built from */
    int    graph_focus;          /* node at the centre */
    int    graph_sel;            /* selected neighbour (backlinks then outbound) */
    struct ncplane *imgpl[16];   /* planes the reader blits decoded images onto */
    int    nimgpl;
    int    pixel;                /* terminal supports pixel graphics (sixel/kitty/iterm) */
} App;

#define TOC_W 30                 /* table-of-contents panel width */

/* Rows available for content: every terminal row except the bottom status bar. */
static int content_rows(App *a) { return a->rows - 1; }

/* Columns available to the document: full width, or width minus the legend
 * panel while it is open. The reader's Doc is rendered to this width. */
static int content_cols(App *a) {
    return legend_content_cols(a->cols, a->legend, LEGEND_W);
}

#define SCROLL_STEP     1     /* lines moved per trackpad/wheel scroll event */
#define SPIN_FRAME_MS  80     /* spin-down frame interval */
#define SPIN_SETTLE_MS 320    /* how long the spinner keeps spinning after a scroll */
#define ANSWER_PAUSE_MS 300   /* a conflict answer comes after this long without typing */

/* Monotonic milliseconds, for the scroll spin-down timing. */
static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* True if the event is Ctrl-<c> (c a lowercase letter). Terminals encode such a
 * chord in three ways and we accept all: the raw control code (Ctrl-V = 0x16),
 * or the letter plus a ctrl modifier — and the letter may arrive lower- or
 * UPPER-case (some terminals, e.g. the user's, report Ctrl-V as 'V'+ctrl). */
static int ctrl_is(uint32_t id, const ncinput *ni, char c) {
    uint32_t lower = (uint32_t)c, upper = lower - 32, raw = lower - 'a' + 1;
    return id == raw || ((id == lower || id == upper) && ncinput_ctrl_p(ni));
}

static int map_line(int from, int nfrom, int nto);        /* defined below */
static const char *doc_dir(App *a, char *buf, size_t cap);/* defined below */
static int doc_src_line(const Doc *d, int line);          /* defined below */
static int src_doc_line(const Doc *d, int srcline);       /* defined below */
static void open_graph(App *a);                           /* defined below */
static void open_toc(App *a);                             /* defined below */
static void resolve_reload_conflict(App *a, int reload);  /* defined below */
static void ask_reload(App *a);                           /* defined below */
static void load_theme_config(void);                      /* defined below */

/* ---- terminal teardown (kitty keyboard protocol, see slice-2 fix) --------- */

static struct notcurses *g_nc = NULL;

/* We own SIGWINCH ourselves (NCOPTION_NO_WINCH_SIGHANDLER) rather than consuming
 * notcurses' NCKEY_RESIZE: that event is only surfaced when notcurses' input
 * thread next wakes, which is unreliable behind our external poll() loop and can
 * miss a resize entirely (so the reader never reflows on a window resize or a
 * Cmd +/- font zoom). This self-pipe is the classic fix: the handler just writes
 * one byte (async-signal-safe); the poll loop drains it and re-queries geometry. */
static int g_winch_w = -1;                   /* self-pipe write end, or -1 */
static volatile sig_atomic_t g_hangup;       /* SIGHUP arrived: leave, restoring the terminal */
static void on_signal(int sig) {
    if (sig == SIGHUP) g_hangup = 1;
    if (g_winch_w >= 0) { char b = 1; ssize_t n = write(g_winch_w, &b, 1); (void)n; }
}

/* Disable enhanced keyboard input modes. CSI < u pops the kitty keyboard stack;
 * CSI = 0 u forces all its flags off; CSI > 4 ; 0 m clears xterm modifyOtherKeys.
 * We call this right after notcurses_init (notcurses 3.0.17 enables the kitty
 * protocol but does not reliably disable it on iTerm2, leaking CSI-u sequences
 * to the shell). Running the whole session in legacy input mode sidesteps that:
 * the terminal delivers final composed characters directly, which is all an
 * editor needs. Also used at teardown as a belt-and-suspenders. Non-supporting
 * terminals ignore the unknown CSI.
 *
 * `keyboard = enhanced` in the config (or GLANCE_KEYBOARD=enhanced) skips the
 * init-time resets and keeps the kitty protocol active for the session, so
 * Option/Cmd + arrow chords arrive with real modifier bits on terminals that
 * speak it (see kbd_enhanced). Teardown still pops the protocol either way.
 *
 * The pop carries a count (CSI < 64 u): a session can push more than one
 * kitty-stack entry (observed on iTerm2 — leftover pushes survived two plain
 * pops and CSI-u reports kept streaming into the shell after exit), and a
 * counted pop clears the whole stack in one write. Popping an empty stack is
 * a no-op, so over-popping is safe. */
static void term_kbd_reset(void) {
    const char *seq = "\033[<64u\033[=0u\033[>4;0m";
    ssize_t w = write(STDOUT_FILENO, seq, strlen(seq));
    (void)w;
}

/* True when the user opted into the enhanced (kitty) keyboard protocol, via
 * `keyboard = enhanced` in ~/.config/glance/config or GLANCE_KEYBOARD=enhanced
 * (the env var wins). Legacy stays the default: some terminals leaked protocol
 * sequences on exit — the reason term_kbd_reset exists — so enhanced is opt-in
 * until it has seen more field testing. Callers must load the config first. */
static int kbd_enhanced(void) {
    const char *env = getenv("GLANCE_KEYBOARD");
    const char *want = (env && *env) ? env : theme_config_keyboard();
    return want && strcasecmp(want, "enhanced") == 0;
}

/* Swallow terminal query responses (OSC colour reports and the like) that can
 * land a few milliseconds after notcurses initialises. If they reach the input
 * loop they are misread as a burst of keystrokes — e.g. the ':' in an
 * "rgb:ffff/d7d7/8787" report opens the command line and the rest fills it. A
 * brief drain at startup keeps the first frame clean; the user has not typed
 * anything yet, so no real key is lost. */
static void drain_startup_responses(struct notcurses *nc) {
    struct timespec deadline;
    if (clock_gettime(CLOCK_MONOTONIC, &deadline) != 0) return;
    deadline.tv_nsec += 50L * 1000000L;            /* ~50ms from now */
    if (deadline.tv_nsec >= 1000000000L) { deadline.tv_sec++; deadline.tv_nsec -= 1000000000L; }
    ncinput ni;
    for (;;) {
        uint32_t id = notcurses_get(nc, &deadline, &ni);
        if (id == 0 || id == (uint32_t)-1) break;  /* 0 = deadline reached, nothing pending */
    }
}
/* Decide dark vs light from the terminal's reported background colour. Falls
 * back to dark when the terminal doesn't tell us (the common, safe default). */
static int detect_dark(struct notcurses *nc) {
    uint32_t bg;
    if (notcurses_default_background(nc, &bg) != 0) return 1;
    int r = (bg >> 16) & 0xff, g = (bg >> 8) & 0xff, b = bg & 0xff;
    int luma = (299 * r + 587 * g + 114 * b) / 1000;   /* perceived brightness */
    return luma < 128;
}

/* notcurses leaves XON/XOFF flow control and line signals on, so Ctrl-S would
 * freeze or do nothing and Ctrl-C would kill us, unsaved edits included, instead of
 * arriving as keys. Turn both off; notcurses_stop restores the termios. */
static void tty_keys_raw(struct notcurses *nc, int tty) {
    notcurses_linesigs_disable(nc);
    struct termios t;
    if (tcgetattr(tty, &t) == 0) {
        t.c_iflag &= ~(tcflag_t)IXON;
        tcsetattr(tty, TCSANOW, &t);
    }
}

/* Tear down notcurses and restore the terminal's keyboard state. */
static void shutdown_tui(void) {
    if (g_nc) { notcurses_mice_disable(g_nc); notcurses_stop(g_nc); g_nc = NULL; }
    term_kbd_reset();
}

/* ---- shared helpers ------------------------------------------------------- */

/* Apply a Style to plane p: emphasis flags plus fg/bg (default when unset). */
static void apply_style(struct ncplane *p, const Style *st) {
    unsigned s = 0;
    if (st->bold)      s |= NCSTYLE_BOLD;
    if (st->italic)    s |= NCSTYLE_ITALIC;
    if (st->underline) s |= NCSTYLE_UNDERLINE;
    if (st->strike)    s |= NCSTYLE_STRUCK;
    ncplane_set_styles(p, s);
    if (st->has_fg) ncplane_set_fg_rgb8(p, st->fg.r, st->fg.g, st->fg.b);
    else            ncplane_set_fg_default(p);
    if (st->has_bg) ncplane_set_bg_rgb8(p, st->bg.r, st->bg.g, st->bg.b);
    else            ncplane_set_bg_default(p);
}

/* Draw `text` on the bottom row as a highlighted status bar. */
static void status_bar(App *a, const char *text) {
    struct ncplane *p = a->plane;
    RGB fg = a->theme->status_fg, bg = a->theme->status_bg;
    ncplane_set_styles(p, NCSTYLE_BOLD);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, bg.r, bg.g, bg.b);
    for (int x = 0; x < a->cols; x++) ncplane_putchar_yx(p, a->rows - 1, x, ' ');
    ncplane_putstr_yx(p, a->rows - 1, 0, text);
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
}

/* ---- Reader mode ---------------------------------------------------------- */

/* Keep the scroll offset within [0, last full page]. */
static void clamp_top(App *a) {
    int max = (int)a->doc->nline - content_rows(a);
    if (max < 0) max = 0;
    if (a->top > max) a->top = max;
    if (a->top < 0) a->top = 0;
}

/* keep the Reader cursor in range of the document and its line width */
static void reader_clamp_cursor(App *a) {
    if (a->doc->nline == 0) { a->rcur_line = a->rcur_col = 0; return; }
    if (a->rcur_line < 0) a->rcur_line = 0;
    if (a->rcur_line >= (int)a->doc->nline) a->rcur_line = (int)a->doc->nline - 1;
    int w = line_chars(&a->doc->lines[a->rcur_line]);
    if (a->rcur_col < 0) a->rcur_col = 0;
    if (a->rcur_col > w) a->rcur_col = w;
}

/* Move the Reader's block cursor to the end of the next word (dir > 0) or the
 * start of the previous one (dir < 0) on the current visual line — the same
 * word/separator classes as the editor's word motion (alnum, '_', and any
 * non-ASCII byte are word characters). Columns count codepoints. At a line edge
 * the cursor steps to the neighbouring line. */
static void reader_word_jump(App *a, int dir) {
    Doc *d = a->doc;
    if (!d || d->nline == 0) return;
    if (a->rcur_line < 0 || a->rcur_line >= (int)d->nline) return;
    char *t = line_text(&d->lines[a->rcur_line]);
    if (!t) return;
    size_t n = 0;                       /* one class flag per codepoint */
    for (const char *p = t; *p; p++)
        if (((unsigned char)*p & 0xC0) != 0x80) n++;
    unsigned char *cls = malloc(n ? n : 1);
    if (!cls) { free(t); return; }
    size_t k = 0;
    for (const char *p = t; *p; p++) {
        unsigned char b = (unsigned char)*p;
        if ((b & 0xC0) != 0x80)
            cls[k++] = (b >= 0x80 || isalnum(b) || b == '_');
    }
    int c = a->rcur_col;
    if (c < 0) c = 0;
    if (c > (int)n) c = (int)n;
    if (dir > 0) {
        if (c >= (int)n) {              /* at the end: wrap to the next line */
            if (a->rcur_line < (int)d->nline - 1) { a->rcur_line++; a->rcur_col = 0; }
        } else {
            while (c < (int)n && !cls[c]) c++;
            while (c < (int)n && cls[c])  c++;
            a->rcur_col = c;
        }
    } else {
        if (c <= 0) {                   /* at the start: wrap to the previous line end */
            if (a->rcur_line > 0) {
                a->rcur_line--;
                a->rcur_col = line_chars(&a->doc->lines[a->rcur_line]);
            }
        } else {
            while (c > 0 && !cls[c - 1]) c--;
            while (c > 0 && cls[c - 1])  c--;
            a->rcur_col = c;
        }
    }
    a->rcur_goal = a->rcur_col;
    free(cls);
    free(t);
}

/* scroll the viewport so the Reader cursor line stays visible */
static void reader_scroll(App *a) {
    int body = content_rows(a);
    if (a->rcur_line < a->top) a->top = a->rcur_line;
    if (a->rcur_line >= a->top + body) a->top = a->rcur_line - body + 1;
    clamp_top(a);
}

/* Recolour the cell at screen (y,x) to fg-on-bg, preserving its glyph. Used to
 * overlay the block cursor and search highlights on top of rendered content.
 * The right half of a wide glyph recolours the whole glyph. */
static void overlay_cell(struct ncplane *p, int y, int x, RGB fg, RGB bg) {
    nccell cell = NCCELL_TRIVIAL_INITIALIZER;
    if (x > 0 && ncplane_at_yx_cell(p, y, x, &cell) >= 0 && nccell_wide_right_p(&cell)) x--;
    nccell_release(p, &cell);
    uint16_t sm; uint64_t ch;
    char *egc = ncplane_at_yx(p, y, x, &sm, &ch);
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, bg.r, bg.g, bg.b);
    ncplane_putstr_yx(p, y, x, (egc && egc[0] && egc[0] != ' ') ? egc : " ");
    free(egc);
}

/* Tint the visual selection: whole lines for linewise (V), or the inclusive
 * character range between the anchor and the cursor for charwise (v). */
static void draw_selection(App *a) {
    if (!a->visualmode) return;
    RGB selfg = a->theme->sel_fg, selbg = a->theme->sel_bg;
    int body = content_rows(a);

    if (!a->visual_char) {                         /* linewise: tint full lines */
        int lo = a->visual_anchor, hi = a->rcur_line;
        if (lo > hi) { int t = lo; lo = hi; hi = t; }
        for (int li = lo; li <= hi; li++) {
            int y = li - a->top;
            if (y < 0 || y >= body) continue;
            for (int x = 0; x < content_cols(a); x++) overlay_cell(a->plane, y, x, selfg, selbg);
        }
        return;
    }

    /* charwise: order the two (line, col) endpoints, then tint the span */
    int lol, loc, hil, hic;
    if (a->visual_anchor < a->rcur_line ||
        (a->visual_anchor == a->rcur_line && a->visual_anchor_col <= a->rcur_col)) {
        lol = a->visual_anchor; loc = a->visual_anchor_col; hil = a->rcur_line; hic = a->rcur_col;
    } else {
        lol = a->rcur_line; loc = a->rcur_col; hil = a->visual_anchor; hic = a->visual_anchor_col;
    }
    for (int li = lol; li <= hil; li++) {
        int y = li - a->top;
        if (y < 0 || y >= body || li >= (int)a->doc->nline) continue;
        const Line *L = &a->doc->lines[li];
        int xs = (li == lol) ? line_screen_col(L, loc) : 0;
        int xe = (li == hil) ? line_screen_col(L, hic) : content_cols(a) - 1;   /* inclusive */
        for (int x = xs; x <= xe && x < content_cols(a); x++) overlay_cell(a->plane, y, x, selfg, selbg);
    }
}

/* Highlight every visible search hit (yellow), brighter for the focused one. */
static void draw_hits(App *a) {
    int body = content_rows(a);
    RGB black = a->theme->hit_fg, yellow = a->theme->hit_bg, amber = a->theme->hit_focus;
    for (int i = 0; i < a->hits.n; i++) {
        Hit *h = &a->hits.v[i];
        int y = h->line - a->top;
        if (y < 0 || y >= body || h->line >= (int)a->doc->nline) continue;
        RGB bg = (i == a->cur_hit) ? amber : yellow;
        const Line *L = &a->doc->lines[h->line];
        int end = line_screen_col(L, h->col + h->width);
        for (int x = line_screen_col(L, h->col); x < end && x < content_cols(a); x++)
            overlay_cell(a->plane, y, x, black, bg);
    }
}

/* Draw the bottom row as a plain prompt line (for ':' and '/'). */
static void prompt_line(App *a, char lead, const char *text) {
    struct ncplane *p = a->plane;
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
    for (int x = 0; x < a->cols; x++) ncplane_putchar_yx(p, a->rows - 1, x, ' ');
    char line[160];
    snprintf(line, sizeof line, "%c%s", lead, text);
    ncplane_putstr_yx(p, a->rows - 1, 0, line);
}

/* Draw the bottom line: an active ':'/'/' prompt, a transient message, else the
 * Reader status. */
static void reader_bottom(App *a) {
    if (a->cmdmode)    { prompt_line(a, ':', a->cmdbuf); return; }
    if (a->searchmode) { prompt_line(a, '/', a->searchbuf); return; }
    if (a->themepick)  { status_bar(a, " THEME  j/k move · Enter keep · Esc revert"); return; }
    if (a->msg[0])     { status_bar(a, a->msg); return; }
    if (a->visualmode) {
        char vs[160];
        if (a->visual_char) {
            snprintf(vs, sizeof vs, " VISUAL  chars  —  h/j/k/l extend   y yank   Esc cancel");
        } else {
            int n = abs(a->rcur_line - a->visual_anchor) + 1;
            snprintf(vs, sizeof vs, " VISUAL  %d line%s  —  j/k extend   y yank   Esc cancel",
                     n, n == 1 ? "" : "s");
        }
        status_bar(a, vs);
        return;
    }
    char status[320];
    if (a->hits.n > 0) {
        snprintf(status, sizeof status,
                 " READER  %s  —  match %d/%d for \"%s\"   n/N next/prev   Esc clear",
                 a->title, a->cur_hit + 1, a->hits.n, a->searchbuf);
    } else {
        snprintf(status, sizeof status,
                 " READER  %s  —  Ln %d/%d   i insert  e split  / search  t toc  T theme  ? keys  :q quit",
                 a->title, a->rcur_line + 1, (int)a->doc->nline);
    }
    status_bar(a, status);
}

/* Draw the table-of-contents panel over the left edge of the view. */
static void draw_toc(App *a) {
    struct ncplane *p = a->plane;
    int h = content_rows(a);
    RGB panel = a->theme->panel_bg;
    RGB fg    = a->theme->panel_fg;
    int first = a->toc_sel - h / 2 + 1;        /* scroll so the selection shows */
    if (first > a->toc.n - (h - 1)) first = a->toc.n - (h - 1);
    if (first < 0) first = 0;

    ncplane_set_styles(p, NCSTYLE_BOLD);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b);
    for (int x = 0; x < TOC_W; x++) ncplane_putchar_yx(p, 0, x, ' ');
    ncplane_putstr_yx(p, 0, 1, "Contents");

    for (int row = 1; row < h; row++) {
        int idx = first + row - 1;
        int sel = (idx >= 0 && idx < a->toc.n && idx == a->toc_sel);
        /* Set this row's colours before the fill so the selection bar covers the
         * whole row and no stale background bleeds onto the next one. */
        ncplane_set_styles(p, sel ? NCSTYLE_BOLD : NCSTYLE_NONE);
        if (sel) { ncplane_set_fg_rgb8(p, 0, 0, 0); ncplane_set_bg_rgb8(p, 255, 200, 90); }
        else     { ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b); ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b); }
        for (int x = 0; x < TOC_W; x++) ncplane_putchar_yx(p, row, x, ' ');
        if (idx < 0 || idx >= a->toc.n) continue;
        TOCItem *it = &a->toc.v[idx];
        char buf[TOC_W * 4];
        int indent = (it->level - 1) * 2;
        snprintf(buf, sizeof buf, "%*s%s", indent + 1, "", it->title);
        size_t cut = ed_col_to_byte(buf, strlen(buf), TOC_W - 1);   /* clip to panel */
        buf[cut] = '\0';
        ncplane_putstr_yx(p, row, 0, buf);
    }
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
}

/* Draw one rendered Doc line at screen (row, x0): a code/quote background fill
 * across `width`, then the styled runs. The Doc must have been rendered at the
 * pane width, so runs already fit and need no clipping. */
static void draw_doc_line(struct ncplane *p, const Line *L, int row, int x0, int width) {
    if (L->fill) {
        ncplane_set_fg_default(p);
        ncplane_set_bg_rgb8(p, L->fill_bg.r, L->fill_bg.g, L->fill_bg.b);
        ncplane_set_styles(p, NCSTYLE_NONE);
        for (int x = 0; x < width; x++) ncplane_putchar_yx(p, row, x0 + x, ' ');
    }
    int x = 0;
    for (size_t j = 0; j < L->nrun && x < width; j++) {
        apply_style(p, &L->runs[j].st);
        int rw = u8_display_width(L->runs[j].text, L->runs[j].len);
        if (x + rw <= width) {                         /* whole run fits */
            ncplane_putstr_yx(p, row, x0 + x, L->runs[j].text);
            x += rw;
        } else {                                       /* clip to the pane edge */
            int remaining = width - x;
            const char *t = L->runs[j].text;
            size_t b = 0, len = L->runs[j].len;
            while (b < len) {
                size_t next = b + (size_t)u8_runelen((unsigned char)t[b]);
                if (next > len || u8_display_width(t, next) > remaining) break;
                b = next;
            }
            ncplane_putnstr_yx(p, row, x0 + x, b, t);  /* at most b bytes */
            x = width;
        }
    }
}

/* Draw the backlinks panel: files that link to the current one. */
static void draw_backlinks(App *a) {
    struct ncplane *p = a->plane;
    int h = content_rows(a);
    RGB panel = a->theme->panel_bg;
    RGB fg    = a->theme->panel_fg;
    ncplane_set_styles(p, NCSTYLE_BOLD);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b);
    for (int x = 0; x < TOC_W; x++) ncplane_putchar_yx(p, 0, x, ' ');
    ncplane_putstr_yx(p, 0, 1, "Backlinks");
    for (int row = 1; row < h; row++) {
        int idx = row - 1;
        int sel = (idx < a->nbl && idx == a->bl_sel);
        /* Colours first, then the fill: keeps the selection bar full-width and
         * stops it bleeding onto the row below. */
        ncplane_set_styles(p, sel ? NCSTYLE_BOLD : NCSTYLE_NONE);
        if (sel) { ncplane_set_fg_rgb8(p, 0, 0, 0); ncplane_set_bg_rgb8(p, 255, 200, 90); }
        else     { ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b); ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b); }
        for (int x = 0; x < TOC_W; x++) ncplane_putchar_yx(p, row, x, ' ');
        if (idx >= a->nbl) continue;
        const char *slash = strrchr(a->bl[idx], '/');   /* show the base name */
        char buf[TOC_W * 4];
        snprintf(buf, sizeof buf, " %s", slash ? slash + 1 : a->bl[idx]);
        size_t cut = ed_col_to_byte(buf, strlen(buf), TOC_W - 1);
        buf[cut] = '\0';
        ncplane_putstr_yx(p, row, 0, buf);
    }
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
}

#define FUZZY_W 64               /* file-switcher palette width (clamped to cols) */

/* Draw the fuzzy file-open palette: a left panel with the live query on the
 * header row and the ranked matches below, the selection on a bar. */
static void draw_fuzzy(App *a) {
    struct ncplane *p = a->plane;
    int h = content_rows(a);
    int w = a->cols < FUZZY_W ? a->cols : FUZZY_W;
    RGB panel = a->theme->panel_bg, fg = a->theme->panel_fg;

    int first = a->fuzzy_sel - (h - 2) / 2;          /* scroll to keep sel visible */
    if (first > a->fuzzy_nfilt - (h - 1)) first = a->fuzzy_nfilt - (h - 1);
    if (first < 0) first = 0;

    /* Header row: the prompt + the typed query. */
    ncplane_set_styles(p, NCSTYLE_BOLD);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b);
    for (int x = 0; x < w; x++) ncplane_putchar_yx(p, 0, x, ' ');
    char head[FUZZY_W * 4];
    snprintf(head, sizeof head, " Open ▸ %s", a->fuzzy_query);
    size_t hcut = ed_col_to_byte(head, strlen(head), w - 1);
    head[hcut] = '\0';
    ncplane_putstr_yx(p, 0, 0, head);

    for (int row = 1; row < h; row++) {
        int idx = first + row - 1;
        int sel = (idx >= 0 && idx < a->fuzzy_nfilt && idx == a->fuzzy_sel);
        ncplane_set_styles(p, sel ? NCSTYLE_BOLD : NCSTYLE_NONE);
        if (sel) { ncplane_set_fg_rgb8(p, 0, 0, 0); ncplane_set_bg_rgb8(p, 255, 200, 90); }
        else     { ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b); ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b); }
        for (int x = 0; x < w; x++) ncplane_putchar_yx(p, row, x, ' ');
        if (idx < 0 || idx >= a->fuzzy_nfilt) continue;
        const char *rel = a->fuzzy_files.v[a->fuzzy_filt[idx]];
        const char *slash = strrchr(rel, '/');
        char buf[FUZZY_W * 4];
        if (slash) snprintf(buf, sizeof buf, " %s  (%.*s)", slash + 1, (int)(slash - rel), rel);
        else       snprintf(buf, sizeof buf, " %s", rel);
        size_t cut = ed_col_to_byte(buf, strlen(buf), w - 1);
        buf[cut] = '\0';
        ncplane_putstr_yx(p, row, 0, buf);
    }
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
}

/* The base name of a node's relative path. */
static const char *node_base(const char *rel) {
    const char *s = strrchr(rel, '/');
    return s ? s + 1 : rel;
}

/* Collect the deduplicated backlink and outbound neighbours of the focus node. */
static void graph_neighbors(App *a, int *back, int *nb, int *out, int *no) {
    *nb = *no = 0;
    int f = a->graph_focus;
    for (int e = 0; e < a->graph.ne; e++) {
        GEdge *ed = &a->graph.edge[e];
        if (ed->from == f && ed->to != f) {
            int dup = 0; for (int i = 0; i < *no; i++) if (out[i] == ed->to) dup = 1;
            if (!dup && *no < 256) out[(*no)++] = ed->to;
        }
        if (ed->to == f && ed->from != f) {
            int dup = 0; for (int i = 0; i < *nb; i++) if (back[i] == ed->from) dup = 1;
            if (!dup && *nb < 256) back[(*nb)++] = ed->from;
        }
    }
}

/* Draw one neighbour name, highlighting it when selected. */
static void graph_name(App *a, int y, int x, const char *name, int selected) {
    struct ncplane *p = a->plane;
    if (selected) { ncplane_set_styles(p, NCSTYLE_BOLD); ncplane_set_fg_rgb8(p, 0, 0, 0); ncplane_set_bg_rgb8(p, 255, 200, 90); }
    else { ncplane_set_styles(p, NCSTYLE_NONE); ncplane_set_fg_rgb8(p, 200, 200, 200); ncplane_set_bg_default(p); }
    ncplane_putstr_yx(p, y, x, name);
}

/* The interactive graph explorer: the focused note in the centre, the notes
 * that link to it on the left, the notes it links to on the right. */
static void draw_graph(App *a) {
    struct ncplane *p = a->plane;
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p); ncplane_set_bg_default(p);
    ncplane_erase(p);

    int back[256], out[256], nb, no;
    graph_neighbors(a, back, &nb, out, &no);

    int midy = a->rows / 2;
    int leftx = 2, rightx = a->cols * 2 / 3;
    int centerx = a->cols / 3 + 2;

    /* backlinks down the left, each with an arrow pointing at the focus */
    for (int i = 0; i < nb; i++) {
        int y = midy - nb / 2 + i;
        if (y < 1 || y >= a->rows - 1) continue;
        graph_name(a, y, leftx, node_base(a->graph.node[back[i]]), a->graph_sel == i);
        ncplane_set_styles(p, NCSTYLE_NONE);
        ncplane_set_fg_rgb8(p, 110, 110, 110); ncplane_set_bg_default(p);
        ncplane_putstr_yx(p, y, centerx - 4, "──→");
    }
    /* outbound on the right, the focus pointing at each */
    for (int i = 0; i < no; i++) {
        int y = midy - no / 2 + i;
        if (y < 1 || y >= a->rows - 1) continue;
        ncplane_set_styles(p, NCSTYLE_NONE);
        ncplane_set_fg_rgb8(p, 110, 110, 110); ncplane_set_bg_default(p);
        ncplane_putstr_yx(p, y, centerx + 14, "──→");
        graph_name(a, y, rightx, node_base(a->graph.node[out[i]]), a->graph_sel == nb + i);
    }
    /* the focus node, boxed in the centre */
    ncplane_set_styles(p, NCSTYLE_BOLD);
    ncplane_set_fg_rgb8(p, 20, 20, 20);
    ncplane_set_bg_rgb8(p, 120, 200, 255);
    char box[64];
    snprintf(box, sizeof box, " %s ", node_base(a->graph.node[a->graph_focus]));
    ncplane_putstr_yx(p, midy, centerx, box);

    if (nb == 0 && no == 0) {
        ncplane_set_styles(p, NCSTYLE_NONE);
        ncplane_set_fg_rgb8(p, 150, 150, 150); ncplane_set_bg_default(p);
        ncplane_putstr_yx(p, midy + 2, centerx, "(this note has no links)");
    }

    char title[256];
    snprintf(title, sizeof title,
             " GRAPH  %d in / %d out   —  arrows/hjkl move   Enter open   Space recenter   Esc close",
             nb, no);
    status_bar(a, title);
    notcurses_render(a->nc);
}

/* Render the visible Doc lines, overlay the block cursor, and the status. */
/* Destroy the image planes from the previous frame. */
static void clear_images(App *a) {
    for (int i = 0; i < a->nimgpl; i++) ncplane_destroy(a->imgpl[i]);
    a->nimgpl = 0;
}

/* Blit an image onto a child plane covering the reserved rows. The visual is
 * decoded fresh each frame: reusing one ncvisual across frames confuses
 * notcurses' pixel-sprite bookkeeping and leaks escape sequences to the screen.
 * Anything that can't be drawn (a URL, a missing file, a terminal without image
 * support) silently leaves the ▦ placeholder text the renderer already drew.
 *
 * The plane is sized to the picture's own aspect ratio — width in cells derived
 * from its pixel dimensions, given that a terminal cell is roughly twice as tall
 * as it is wide — and the picture is STRETCHed to fill it exactly. That leaves no
 * letterbox margin, which matters for NCBLIT_PIXEL: blank margin cells under a
 * pixel sprixel get "annihilated" and would punch holes in the surrounding text.
 * With a tight plane the crisp pixel blitter is safe on terminals that support
 * it; elsewhere we fall back to the cell blitter (quadrants/sextants). */
static void blit_image(App *a, const char *src, int row, int rows) {
    if (a->nimgpl >= (int)(sizeof a->imgpl / sizeof a->imgpl[0])) return;
    int body = content_rows(a);
    int h = rows; if (row + h > body) h = body - row;
    if (h < 1 || content_cols(a) < 2) return;
    char dirbuf[4096];
    char *path = path_resolve(doc_dir(a, dirbuf, sizeof dirbuf), src);
    if (!path) return;

    int iw = 0, ih = 0, w = content_cols(a);
    if (img_pixel_size(path, &iw, &ih) == 1 && iw > 0 && ih > 0) {
        w = (int)((double)iw / ih * h * 2.0 + 0.5);   /* cells ≈ 2:1 tall:wide */
        if (w > content_cols(a)) w = content_cols(a);
        if (w < 2) w = 2;
    }
    int x = (content_cols(a) - w) / 2;                  /* centre horizontally */

    struct ncvisual *v = ncvisual_from_file(path);
    free(path);
    if (!v) return;

    /* Wipe the placeholder text from the reserved rows so nothing peeks beside
     * the centred picture. (The base plane is redrawn every frame anyway.) */
    ncplane_set_fg_default(a->plane);
    ncplane_set_bg_default(a->plane);
    for (int ry = row; ry < row + h; ry++)
        for (int rx = 0; rx < content_cols(a); rx++) ncplane_putchar_yx(a->plane, ry, rx, ' ');

    struct ncplane_options no; memset(&no, 0, sizeof no);
    no.y = row; no.x = x; no.rows = (unsigned)h; no.cols = (unsigned)w;
    struct ncplane *ip = ncplane_create(a->plane, &no);
    if (!ip) { ncvisual_destroy(v); return; }
    struct ncvisual_options vo; memset(&vo, 0, sizeof vo);
    vo.n = ip; vo.scaling = NCSCALE_STRETCH;
    vo.blitter = a->pixel ? NCBLIT_PIXEL : NCBLIT_DEFAULT;
    if (ncvisual_blit(a->nc, v, &vo) == NULL) ncplane_destroy(ip);
    else a->imgpl[a->nimgpl++] = ip;
    ncvisual_destroy(v);
}

/* The hidable keybinding sidebar: a rounded panel on the right edge that the
 * document has already reflowed to make room for. Drawn last so it sits on top.
 * Pure layout (the width split, row formatting) lives in legend.c. */
static void draw_legend(App *a) {
    struct ncplane *p = a->plane;
    int W = LEGEND_W;
    int x0 = content_cols(a);          /* panel fills [x0, x0+W) — the right edge */
    int body = content_rows(a);        /* rows above the status bar */
    if (W < 4 || body < 2) return;
    int inner = W - 2, bot = body - 1;

    RGB border = a->theme->panel_border;
    RGB bg     = a->theme->panel_bg;
    RGB fg     = a->theme->panel_fg;
    RGB keyfg  = a->theme->panel_key;
    RGB hdrfg  = a->theme->panel_header;

    /* paint the panel background */
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, bg.r, bg.g, bg.b);
    for (int y = 0; y < body; y++)
        for (int x = 0; x < W; x++) ncplane_putchar_yx(p, y, x0 + x, ' ');

    /* rounded frame */
    ncplane_set_fg_rgb8(p, border.r, border.g, border.b);
    ncplane_putegc_yx(p, 0,   x0,         "\xe2\x95\xad", NULL);   /* ╭ */
    ncplane_putegc_yx(p, 0,   x0 + W - 1, "\xe2\x95\xae", NULL);   /* ╮ */
    ncplane_putegc_yx(p, bot, x0,         "\xe2\x95\xb0", NULL);   /* ╰ */
    ncplane_putegc_yx(p, bot, x0 + W - 1, "\xe2\x95\xaf", NULL);   /* ╯ */
    for (int x = 1; x < W - 1; x++) {
        ncplane_putegc_yx(p, 0,   x0 + x, "\xe2\x94\x80", NULL);   /* ─ */
        ncplane_putegc_yx(p, bot, x0 + x, "\xe2\x94\x80", NULL);
    }
    for (int y = 1; y < bot; y++) {
        ncplane_putegc_yx(p, y, x0,         "\xe2\x94\x82", NULL); /* │ */
        ncplane_putegc_yx(p, y, x0 + W - 1, "\xe2\x94\x82", NULL);
    }

    /* title in the top edge; persistent close hint in the bottom edge */
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_putstr_yx(p, 0,   x0 + 2, " keys ");
    ncplane_putstr_yx(p, bot, x0 + 2, " Esc \xc2\xb7 ? close ");

    /* one LegendRow per content row, between the frame */
    char line[64];
    int rows_avail = bot - 1;          /* content rows: y in [1, bot) */
    for (int i = 0; i < LEGEND_READER_N && i < rows_avail; i++) {
        const LegendRow *r = &LEGEND_READER[i];
        legend_format_row(line, sizeof line, r, inner, LEGEND_KEYCOL);
        int y = 1 + i;
        if (r->key) {
            ncplane_set_styles(p, NCSTYLE_NONE);
            ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
            ncplane_putstr_yx(p, y, x0 + 1, line);
            ncplane_set_fg_rgb8(p, keyfg.r, keyfg.g, keyfg.b);
            ncplane_putstr_yx(p, y, x0 + 2, r->key);   /* accent the key chord */
        } else if (r->action && r->action[0]) {
            ncplane_set_styles(p, NCSTYLE_BOLD);
            ncplane_set_fg_rgb8(p, hdrfg.r, hdrfg.g, hdrfg.b);
            ncplane_putstr_yx(p, y, x0 + 1, line);
            ncplane_set_styles(p, NCSTYLE_NONE);
        }
        /* spacer rows: background only */
    }

    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
}

/* Thin reading-progress HUD in the top-right of the document area: the dots-ring
 * spinner (animating while the spin-down is live, else a neutral glyph) and the
 * percentage. Drawn on top; skipped when the whole document already fits. */
static void draw_progress(App *a) {
    int body = content_rows(a);
    int nline = (int)a->doc->nline;
    if (nline <= body) return;                  /* nothing to scroll: no HUD */
    int pct = progress_percent(a->rcur_line, nline);
    const char *glyph = (a->spin_until_ms > now_ms())
                        ? progress_spinner(a->spin_frame) : PROGRESS_REST;
    char buf[16];
    snprintf(buf, sizeof buf, "%s %d%%", glyph, pct);
    int width = 1 + 1 + (pct >= 100 ? 3 : pct >= 10 ? 2 : 1) + 1;  /* glyph ' ' NN '%' */
    int x = content_cols(a) - width;
    if (x < 0) return;
    struct ncplane *p = a->plane;
    RGB fg = a->theme->progress;
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_default(p);
    ncplane_putstr_yx(p, 0, x, buf);
    ncplane_set_fg_default(p);
}

/* The theme picker: a left panel listing every theme, the highlighted one
 * (previewed live in the reader) inverted, the on-disk default marked '*'. */
static void draw_themepick(App *a) {
    struct ncplane *p = a->plane;
    int h = content_rows(a), n = theme_count();
    RGB panel = a->theme->panel_bg, fg = a->theme->panel_fg;
    int first = a->theme_sel - h / 2 + 1;
    if (first > n - (h - 1)) first = n - (h - 1);
    if (first < 0) first = 0;

    ncplane_set_styles(p, NCSTYLE_BOLD);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b);
    for (int x = 0; x < TOC_W; x++) ncplane_putchar_yx(p, 0, x, ' ');
    ncplane_putstr_yx(p, 0, 1, "Themes");

    const char *deflt = theme_default_name();
    for (int row = 1; row < h; row++) {
        int idx = first + row - 1;
        int sel = (idx >= 0 && idx < n && idx == a->theme_sel);
        /* Colours before the fill so the highlight spans the whole row and the
         * orange does not bleed onto the line beneath it. */
        ncplane_set_styles(p, sel ? NCSTYLE_BOLD : NCSTYLE_NONE);
        if (sel) { ncplane_set_fg_rgb8(p, 0, 0, 0); ncplane_set_bg_rgb8(p, 255, 200, 90); }
        else     { ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b); ncplane_set_bg_rgb8(p, panel.r, panel.g, panel.b); }
        for (int x = 0; x < TOC_W; x++) ncplane_putchar_yx(p, row, x, ' ');
        if (idx < 0 || idx >= n) continue;
        const Theme *t = theme_at(idx);
        char buf[TOC_W * 4];
        snprintf(buf, sizeof buf, " %s%s", t->name,
                 (deflt && !strcmp(t->name, deflt)) ? "  *" : "");
        size_t cut = ed_col_to_byte(buf, strlen(buf), TOC_W - 1);
        buf[cut] = '\0';
        ncplane_putstr_yx(p, row, 0, buf);
    }
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
}

/* Draw the Reader screen: the visible Doc lines, selection and search overlays,
 * the block cursor, any inline images, plus the TOC/backlinks panel and status
 * bar. The whole frame is composed here and pushed with one notcurses_render. */
static void draw_reader(App *a) {
    notcurses_cursor_disable(a->nc);
    reader_scroll(a);
    ncplane_erase(a->plane);

    int body = content_rows(a);
    for (int row = 0; row < body; row++) {
        int li = a->top + row;
        if (li >= (int)a->doc->nline) break;
        draw_doc_line(a->plane, &a->doc->lines[li], row, 0, content_cols(a));
    }

    draw_selection(a);
    draw_hits(a);

    /* block cursor on top (hidden while typing a command/search/panel) */
    if (!a->cmdmode && !a->searchmode && !a->tocmode && !a->blmode && !a->themepick && !a->fuzzymode) {
        int cy = a->rcur_line - a->top;
        RGB cfg = a->theme->cursor_fg, cbg = a->theme->cursor_bg;
        if (cy >= 0 && cy < body && a->rcur_line < (int)a->doc->nline) {
            int cx = line_screen_col(&a->doc->lines[a->rcur_line], a->rcur_col);
            if (cx < content_cols(a)) overlay_cell(a->plane, cy, cx, cfg, cbg);
        }
    }

    /* Blit any visible images over their reserved rows (not while a panel or
     * prompt is open, which would draw over the picture). */
    if (!a->tocmode && !a->blmode && !a->helpmode && !a->cmdmode && !a->searchmode && !a->themepick && !a->fuzzymode) {
        for (int row = 0; row < body; row++) {
            int li = a->top + row;
            if (li >= (int)a->doc->nline) break;
            Line *L = &a->doc->lines[li];
            if (L->image && L->img_rows > 0) blit_image(a, L->image, row, L->img_rows);
        }
    }

    if (a->legend) draw_legend(a);
    draw_progress(a);
    if (a->themepick) draw_themepick(a);
    if (a->tocmode) draw_toc(a);
    if (a->blmode)  draw_backlinks(a);
    if (a->fuzzymode) draw_fuzzy(a);
    reader_bottom(a);
    notcurses_render(a->nc);
}

/* ---- Insert / Split editing ---------------------------------------------- */

/* Visual rows a logical line occupies when soft-wrapped to `width` columns
 * (always at least one, so an empty line still takes a row). */
static int eline_rows(const ELine *L, int width) {
    if (width < 1) width = 1;
    return ed_byte_to_col(L->b ? L->b : "", L->len) / width + 1;
}

/* The cursor's visual position relative to the first visible line `top` in a
 * pane `width` columns wide: how many wrapped rows down, and the column within. */
static void editor_vcursor(Editor *e, int top, int width, int *vrow, int *vcol) {
    if (width < 1) width = 1;
    int r = 0;
    for (int li = top; li < e->cy; li++) r += eline_rows(&e->lines[li], width);
    int ccol = editor_cursor_col(e);
    *vrow = r + ccol / width;
    *vcol = ccol % width;
}

/* Keep the editor cursor visible in a pane `width` columns wide. Lines soft-wrap
 * (no horizontal scroll), so scrolling counts wrapped visual rows: advance the
 * top line until the cursor's visual row fits within the body. */
static void editor_scroll(App *a, int width) {
    int body = content_rows(a);
    Editor *e = &a->ed;
    e->xoff = 0;                       /* wrapping replaces horizontal scroll */
    if (e->cy < e->top) e->top = e->cy;
    if (e->top < 0) e->top = 0;
    for (;;) {
        int vrow, vcol;
        editor_vcursor(e, e->top, width, &vrow, &vcol);
        if (vrow < body || e->top >= e->cy) break;
        e->top++;
    }
}

/* Draw the editor's visible lines into a pane at x0, soft-wrapped to `width`:
 * each logical line is laid out across as many rows as it needs, so long lines
 * stay within the pane instead of scrolling off the edge. */
static void draw_editor_pane(App *a, int x0, int width) {
    struct ncplane *p = a->plane;
    Editor *e = &a->ed;
    int body = content_rows(a);
    if (width < 1) width = 1;
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
    int row = 0;
    for (size_t li = (size_t)e->top; li < e->n && row < body; li++) {
        ELine *L = &e->lines[li];
        int nrows = eline_rows(L, width);
        for (int sub = 0; sub < nrows && row < body; sub++, row++) {
            if (!L->b || L->len == 0) continue;                 /* empty: blank row */
            size_t s  = ed_col_to_byte(L->b, L->len, sub * width);
            size_t en = ed_col_to_byte(L->b, L->len, (sub + 1) * width);
            if (en <= s) continue;
            char save = L->b[en]; L->b[en] = '\0';              /* clip one row in place */
            ncplane_putstr_yx(p, row, x0, L->b + s);
            L->b[en] = save;
        }
    }
}

/* Full-screen editor (Insert mode): pane + status + hardware cursor. */
static void draw_editor(App *a) {
    Editor *e = &a->ed;
    editor_scroll(a, a->cols);
    ncplane_erase(a->plane);
    draw_editor_pane(a, 0, a->cols);

    char status[320];
    if (a->msg[0]) snprintf(status, sizeof status, " %s", a->msg);
    else snprintf(status, sizeof status,
                  " INSERT  %s%s  —  Ln %d, Col %d   Esc reader   ^S save",
                  a->title, e->dirty ? " *" : "",
                  e->cy + 1, editor_cursor_col(e) + 1);
    status_bar(a, status);

    int vrow, vcol; editor_vcursor(e, e->top, a->cols, &vrow, &vcol);
    notcurses_cursor_enable(a->nc, vrow, vcol);
    notcurses_render(a->nc);
}

/* The document's directory (for resolving relative image paths), into buf, or
 * NULL for stdin input that has no path. */
static const char *doc_dir(App *a, char *buf, size_t cap) {
    if (!a->path) return NULL;
    snprintf(buf, cap, "%s", a->path);
    return dirname(buf);
}

/* Re-render the live preview from the editor text at the right-pane width. */
static void render_preview(App *a) {
    a->preview_old = 0;
    if (a->preview) { doc_free(a->preview); a->preview = NULL; }
    int rw = a->cols - a->cols / 2 - 1;
    if (rw < 4) rw = 4;
    char dirbuf[4096];
    const char *base = doc_dir(a, dirbuf, sizeof dirbuf);
    size_t nlen; char *s = editor_source(&a->ed, &nlen);
    if (s) { a->preview = render_doc_themed(s, nlen, rw, a->theme, base); free(s); }
}

/* Split mode: editor on the left, a live preview on the right, a divider
 * between. The preview scrolls to keep the editor's current line centred. */
static void draw_split(App *a) {
    struct ncplane *p = a->plane;
    Editor *e = &a->ed;
    int leftw = a->cols / 2, rightw = a->cols - leftw - 1, body = content_rows(a);
    if (a->preview_old || !a->preview) render_preview(a);
    editor_scroll(a, leftw);
    ncplane_erase(p);
    draw_editor_pane(a, 0, leftw);

    /* divider */
    RGB d = a->theme->divider;
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_rgb8(p, d.r, d.g, d.b);
    ncplane_set_bg_default(p);
    for (int row = 0; row < body; row++) ncplane_putstr_yx(p, row, leftw, "\xe2\x94\x82");

    /* Preview as its own viewport: keep the line that matches the editor cursor
     * visible, scrolling only when it would fall off the top or bottom edge — the
     * same edge-triggered model the editor pane uses. Because the preview holds
     * its own scroll position (a->preview_top) it stays put while the focus line
     * is on screen, so it neither re-centres on every keystroke nor jitters when
     * editor and preview lines don't line up one-to-one. */
    if (a->preview) {
        int focus = src_doc_line(a->preview, e->cy);
        if (focus < 0) focus = map_line(e->cy, (int)e->n, (int)a->preview->nline);
        if (focus < a->preview_top)            a->preview_top = focus;
        if (focus >= a->preview_top + body)    a->preview_top = focus - body + 1;
        if (a->preview_top > (int)a->preview->nline - body) a->preview_top = (int)a->preview->nline - body;
        if (a->preview_top < 0) a->preview_top = 0;
        int ptop = a->preview_top;
        for (int row = 0; row < body; row++) {
            int pli = ptop + row;
            if (pli >= (int)a->preview->nline) break;
            draw_doc_line(p, &a->preview->lines[pli], row, leftw + 1, rightw);
        }
    }

    char status[320];
    if (a->msg[0]) snprintf(status, sizeof status, " %s", a->msg);
    else snprintf(status, sizeof status,
                  " SPLIT  %s%s  —  edit left, preview right   Esc reader   ^S save",
                  a->title, e->dirty ? " *" : "");
    status_bar(a, status);

    int vrow, vcol; editor_vcursor(e, e->top, leftw, &vrow, &vcol);
    notcurses_cursor_enable(a->nc, vrow, vcol);
    notcurses_render(a->nc);
}

/* ---- mode transitions ----------------------------------------------------- */

/* Refresh the cached terminal size from the plane. */
static void update_dims(App *a) {
    unsigned r, c;
    ncplane_dim_yx(a->plane, &r, &c);
    a->rows = (int)r; a->cols = (int)c;
}

/* Re-render the document at the current width (after edits or a resize). Any
 * live search is recomputed, since hit line indices refer to the old Doc. */
static int rerender(App *a) {
    update_dims(a);
    /* If the window shrank too far to reflow beside the panel, close it. */
    if (a->legend && legend_should_overlay(a->cols, LEGEND_W, LEGEND_MIN_CONTENT))
        a->legend = 0;
    if (a->doc) doc_free(a->doc);
    char dirbuf[4096];
    const char *base = doc_dir(a, dirbuf, sizeof dirbuf);
    a->doc = render_doc_themed(a->src, a->srclen, content_cols(a), a->theme, base);
    if (!a->doc) return -1;
    if (a->searchbuf[0]) {
        search_doc(a->doc, a->searchbuf, &a->hits);
        if (a->cur_hit >= a->hits.n) a->cur_hit = a->hits.n - 1;
    }
    if (a->tocmode) {                       /* the panel lists lines of the old Doc */
        int sel = a->toc_sel;
        a->tocmode = 0;
        open_toc(a);
        if (sel < a->toc.n) a->toc_sel = sel;
    }
    int last = a->doc->nline ? (int)a->doc->nline - 1 : 0;
    if (a->visual_anchor > last) a->visual_anchor = last;
    reader_clamp_cursor(a);
    clamp_top(a);
    return 0;
}

/* Where line `line` of `from` is in `to`, the same source at another width: the
 * rendered line of the same source line, as far into it as before. */
static int same_place(const Doc *from, int line, const Doc *to) {
    int src = doc_src_line(from, line), lo = line, hi = line, first = -1, last = -1;
    if (src < 0) return map_line(line, (int)from->nline, (int)to->nline);
    while (lo > 0 && doc_src_line(from, lo - 1) == src) lo--;
    while (hi + 1 < (int)from->nline && doc_src_line(from, hi + 1) == src) hi++;
    for (int i = 0; i < (int)to->nline; i++)
        if (doc_src_line(to, i) == src) { last = i; if (first < 0) first = i; }
    if (first < 0) return map_line(line, (int)from->nline, (int)to->nline);
    return first + (line - lo) * (last - first + 1) / (hi - lo + 1);
}

/* Re-render the unchanged source at a new width, leaving the cursor, a selection
 * and the scroll offset on the text they were on. */
static void reflow(App *a) {
    Doc *old = a->doc;
    int row = a->rcur_line - a->top, line = a->rcur_line, anchor = a->visual_anchor;
    a->doc = NULL;
    if (rerender(a) != 0) { a->doc = old; return; }
    a->rcur_line = same_place(old, line, a->doc);
    a->visual_anchor = same_place(old, anchor, a->doc);
    a->top = a->rcur_line - row;
    reader_clamp_cursor(a);
    doc_free(old);
}

/* Map a line index between the rendered Doc and the source proportionally.
 * md4c exposes no source offsets, so an exact rendered<->source line map isn't
 * available yet; this keeps the cursor roughly in place across mode switches
 * (the same approach the Go app uses). from in [0,nfrom), result in [0,nto). */
static int map_line(int from, int nfrom, int nto) {
    if (nfrom <= 1 || nto <= 1) return 0;
    int r = (from * (nto - 1)) / (nfrom - 1);
    if (r < 0) r = 0;
    if (r >= nto) r = nto - 1;
    return r;
}

/* 0-based source line a rendered Doc line came from (nearest tagged line at or
 * above it), or -1 if the Doc carries no source tags. render.c fills the tags
 * by content matching; this turns them into an exact reader->editor map. */
static int doc_src_line(const Doc *d, int line) {
    if (d->nline == 0) return -1;                       /* empty doc (new file) */
    if (line >= (int)d->nline) line = (int)d->nline - 1;
    if (line < 0) line = 0;
    for (int i = line; i >= 0; i--) if (d->lines[i].source_line > 0) return d->lines[i].source_line - 1;
    for (int i = line + 1; i < (int)d->nline; i++) if (d->lines[i].source_line > 0) return d->lines[i].source_line - 1;
    return -1;
}

/* Rendered Doc line for a 0-based source line: the last line tagged at or before
 * it (tags are monotonic). -1 if the Doc carries no tags. The exact inverse map
 * for editor->reader. */
static int src_doc_line(const Doc *d, int srcline) {
    int best = -1, tagged = 0;
    for (int i = 0; i < (int)d->nline; i++) {
        int s = d->lines[i].source_line;
        if (s > 0) { tagged = 1; if (s - 1 <= srcline) best = i; else break; }
    }
    return tagged ? (best < 0 ? 0 : best) : -1;
}

/* Seed the editor from the current source, mapping the Reader cursor onto it. */
static void seed_editor(App *a) {
    editor_init(&a->ed, a->src, a->srclen);
    int sl = doc_src_line(a->doc, a->rcur_line);
    if (sl < 0) sl = map_line(a->rcur_line, (int)a->doc->nline, (int)a->ed.n);
    if (sl >= (int)a->ed.n) sl = (int)a->ed.n - 1;
    if (sl < 0) sl = 0;
    a->ed.cy = sl;
    ELine *L = &a->ed.lines[sl];
    a->ed.cx = (int)ed_col_to_byte(L->b ? L->b : "", L->len, a->rcur_col);
    a->ed.goal_col = -1;
}

/* Enter Insert mode (full-screen editor). */
static void enter_insert(App *a) { seed_editor(a); a->mode = MODE_INSERT; }

/* Enter Split mode (editor + live preview). */
static void enter_split(App *a) { seed_editor(a); a->mode = MODE_SPLIT; a->preview_top = 0; }

/* Copy the editor's buffer back into the app source (editor stays alive). */
static void sync_source(App *a) {
    size_t nlen; char *ns = editor_source(&a->ed, &nlen);
    if (ns) { free(a->src); a->src = ns; a->srclen = nlen; }
    if (a->ed.dirty) a->dirty = 1;
}

/* Leave Insert/Split back to Reader: sync the buffer into the source, re-render,
 * and map the editor cursor back onto the rendered view. */
static void leave_editor(App *a) {
    int src_cy = a->ed.cy, src_n = (int)a->ed.n;
    int rcol = editor_cursor_col(&a->ed);
    sync_source(a);
    editor_free(&a->ed);
    if (a->preview) { doc_free(a->preview); a->preview = NULL; }
    a->mode = MODE_READER;
    rerender(a);
    int rl = src_doc_line(a->doc, src_cy);
    a->rcur_line = (rl >= 0) ? rl : map_line(src_cy, src_n, (int)a->doc->nline);
    a->rcur_col = rcol;
    a->rcur_goal = rcol;
    reader_clamp_cursor(a);
}

/* Draw the help overlay: a centered list of key bindings. */
static void draw_help(App *a) {
    static const char *lines[] = {
        "  glance — key bindings",
        "",
        "  Reader",
        "    h j k l / arrows    move cursor",
        "    g / G               top / bottom",
        "    Ctrl-D / Ctrl-U     half page down / up",
        "    PgDn / PgUp         page down / up",
        "    i                   insert mode (edit)",
        "    e                   split: editor + live preview",
        "    t                   table of contents",
        "    /                   search    (n / N next / prev)",
        "    v / V               select chars / lines   (y yanks)",
        "    Ctrl-S              save",
        "    :w :wq :q :q!       write / quit",
        "    ?                   toggle this help",
        "",
        "  Vault (linked notes)",
        "    Enter               follow link / [[wikilink]] under cursor",
        "    -  / Ctrl-O         back to the previous file",
        "    b                   backlinks (files that link here)",
        "    Ctrl-G              graph explorer (links in / out)",
        "",
        "  Insert / Split",
        "    Esc                 back to reader",
        "    Ctrl-S              save",
        "    Ctrl-V              paste a clipboard image",
        "    Alt/Ctrl + arrows   jump word left / right",
        "    Cmd + arrows        line start / end  (also Ctrl-A / Ctrl-E)",
        "",
        "  press any key to close",
    };
    int n = (int)(sizeof lines / sizeof lines[0]);
    struct ncplane *p = a->plane;
    RGB bg = a->theme->panel_bg;
    RGB fg = a->theme->panel_fg;
    int top = (a->rows - n) / 2; if (top < 0) top = 0;
    ncplane_set_styles(p, NCSTYLE_NONE);
    ncplane_set_fg_rgb8(p, fg.r, fg.g, fg.b);
    ncplane_set_bg_rgb8(p, bg.r, bg.g, bg.b);
    for (int i = 0; i < n && top + i < a->rows; i++) {
        for (int x = 0; x < a->cols; x++) ncplane_putchar_yx(p, top + i, x, ' ');
        ncplane_putstr_yx(p, top + i, 0, lines[i]);
    }
    ncplane_set_fg_default(p);
    ncplane_set_bg_default(p);
}

/* Draw whichever mode is active, plus the help overlay when open. */
static void redraw(App *a) {
    clear_images(a);                /* drop last frame's image planes */
    if (a->graphmode)               draw_graph(a);
    else if (a->mode == MODE_READER)     draw_reader(a);
    else if (a->mode == MODE_SPLIT) draw_split(a);
    else                            draw_editor(a);
    if (a->helpmode) { draw_help(a); notcurses_render(a->nc); }
}

/* Adopt a new terminal geometry after a SIGWINCH (window resize or a Cmd +/- font
 * zoom, which changes only the pixel-per-cell geometry). notcurses_refresh
 * re-queries the size (TIOCGWINSZ) and resizes the standard plane, so the reflow
 * below reads the new dimensions instead of the stale ones a plain rerender would
 * see (notcurses only resizes the plane during a render, i.e. after we'd already
 * laid out). The caller redraws once, so a burst of resizes coalesces to one. */
static void handle_resize(App *a) {
    notcurses_refresh(a->nc, NULL, NULL);
    if (a->mode == MODE_READER) reflow(a);
    else update_dims(a);
    a->preview_old = 1;             /* Split: the preview wraps at the new width */
}

/* ---- input ---------------------------------------------------------------- */

/* Insert the key's effective text — the character the user actually meant,
 * with layout/modifier composition applied. notcurses reports the physical key
 * in id/utf8 and the composed result in eff_text (e.g. '#' for Option+à on an
 * Italian layout), so eff_text is the preferred source; fall back to utf8 when
 * it is empty. Ctrl-chords are commands, not text. Returns 1 if it inserted. */
static int try_insert_text(Editor *e, const ncinput *ni) {
    if (ncinput_ctrl_p(ni)) return 0;
#ifdef NCINPUT_MAX_EFF_TEXT_CODEPOINTS
    char buf[NCINPUT_MAX_EFF_TEXT_CODEPOINTS * 4];
    int len = 0;
    for (int i = 0; i < NCINPUT_MAX_EFF_TEXT_CODEPOINTS && ni->eff_text[i]; i++) {
        uint32_t cp = ni->eff_text[i];
        if (cp < 0x20 || cp == 0x7f || cp > 0x10FFFF) continue;
        len += u8_encode(cp, buf + len);
    }
#else
    char buf[sizeof ni->utf8];
    int len = 0;
#endif
    if (len == 0 && ni->utf8[0] && (unsigned char)ni->utf8[0] >= 0x20 &&
        (unsigned char)ni->utf8[0] != 0x7f && ni->id <= 0x10FFFF) {
        len = (int)strlen(ni->utf8);
        memcpy(buf, ni->utf8, len);
    }
    if (len == 0) return 0;
    editor_insert(e, buf, len);
    return 1;
}

/* Write the current source to disk atomically, updating the status message and
 * the dirty flag. Returns 0 on success. */
static int save_file(App *a) {
    if (!a->path) { snprintf(a->msg, sizeof a->msg, "no file name — can't write (reading stdin)"); return -1; }
    if (a->reload_pending) return -1;       /* saving would drop the disk version unasked */
    if (atomic_write(a->path, a->src, a->srclen) != 0) {
        snprintf(a->msg, sizeof a->msg, "write failed: %s", strerror(errno));
        return -1;
    }
    a->dirty = 0;
    a->ed.dirty = 0;                /* or leaving the editor would mark the note unsaved again */
    a->on_disk = 1; a->deleted = 0;
    free(a->pending_src); a->pending_src = NULL; a->pending_len = 0;
    snprintf(a->msg, sizeof a->msg, "\"%s\" %zuB written", a->title, a->srclen);
    return 0;
}

/* Quit unless edits would be lost: 0 to quit, 1 to stay with a message. In
 * Insert/Split the latest edits are only in the editor buffer. */
static int try_quit(App *a) {
    if (!a->dirty && !a->deleted && !(a->mode != MODE_READER && a->ed.dirty)) return 0;
    snprintf(a->msg, sizeof a->msg, "%s — %s:w to save or :q! to discard",
             a->deleted ? "file deleted on disk" : "unsaved changes",
             a->mode == MODE_READER ? "" : "Esc, then ");
    return 1;
}

/* Execute a typed ':' command. Returns 0 to quit, 1 to keep running. */
static int run_command(App *a) {
    const char *c = a->cmdbuf;
    a->cmdmode = 0;
    int ret = 1;
    if (!strcmp(c, "q") || !strcmp(c, "quit")) {
        ret = try_quit(a);
    } else if (!strcmp(c, "q!")) {
        ret = 0;
    } else if (!strcmp(c, "w")) {
        save_file(a);
    } else if (!strcmp(c, "wq") || !strcmp(c, "x")) {
        if (save_file(a) == 0) ret = 0;
    } else if (!strcmp(c, "graph")) {
        open_graph(a);
    } else if (c[0]) {
        snprintf(a->msg, sizeof a->msg, "not a command: :%s", c);
    }
    a->cmdbuf[0] = '\0'; a->cmdlen = 0;
    return ret;
}

/* Edit the ':' command line: type, backspace, Enter to run, Esc to cancel. */
static int handle_command(App *a, uint32_t id, const ncinput *ni) {
    if (id == NCKEY_ESC) { a->cmdmode = 0; a->cmdbuf[0] = '\0'; a->cmdlen = 0; return 1; }
    if (id == NCKEY_ENTER || id == '\r' || id == '\n') return run_command(a);
    if (id == NCKEY_BACKSPACE || id == 0x08 || id == 0x7f) {
        if (a->cmdlen > 0) a->cmdbuf[--a->cmdlen] = '\0';
        else a->cmdmode = 0;            /* backspace past ':' exits command mode */
        return 1;
    }
    /* command text is ASCII (q, w, ...); take the effective codepoint */
    uint32_t cp = NI_EFF0(ni) ? NI_EFF0(ni) : id;
    if (!ncinput_ctrl_p(ni) && cp >= 0x20 && cp < 0x7f &&
        a->cmdlen < (int)sizeof(a->cmdbuf) - 1) {
        a->cmdbuf[a->cmdlen++] = (char)cp;
        a->cmdbuf[a->cmdlen] = '\0';
    }
    return 1;
}

/* Move the block cursor onto search hit `idx` (wrapping handled by caller). */
static void focus_hit(App *a, int idx) {
    if (a->hits.n == 0) return;
    a->cur_hit = (idx % a->hits.n + a->hits.n) % a->hits.n;
    a->rcur_line = a->hits.v[a->cur_hit].line;
    a->rcur_col = a->hits.v[a->cur_hit].col;
    a->rcur_goal = a->rcur_col;
    reader_clamp_cursor(a);
}

/* Run the typed query, populate hits, and jump to the first one. */
static void run_search(App *a) {
    a->searchmode = 0;                       /* searchbuf stays as the query */
    search_doc(a->doc, a->searchbuf, &a->hits);
    a->cur_hit = -1;
    if (a->hits.n > 0) focus_hit(a, 0);
    else if (a->searchbuf[0]) snprintf(a->msg, sizeof a->msg, "no results for \"%s\"", a->searchbuf);
}

/* Clear the active search and its highlights. */
static void clear_search(App *a) {
    hits_free(&a->hits);
    a->cur_hit = -1;
    a->searchbuf[0] = '\0';
    a->searchlen = 0;
}

/* Edit the '/' search prompt: type, backspace, Enter to run, Esc to cancel. */
static int handle_search(App *a, uint32_t id, const ncinput *ni) {
    if (id == NCKEY_ESC) { a->searchmode = 0; a->searchbuf[0] = '\0'; a->searchlen = 0; return 1; }
    if (id == NCKEY_ENTER || id == '\r' || id == '\n') { run_search(a); return 1; }
    if (id == NCKEY_BACKSPACE || id == 0x08 || id == 0x7f) {
        if (a->searchlen > 0) a->searchbuf[--a->searchlen] = '\0';
        else a->searchmode = 0;
        return 1;
    }
    if (!ncinput_ctrl_p(ni) && NI_EFF0(ni) >= 0x20) {
        char buf[8]; int k = u8_encode(NI_EFF0(ni), buf);
        if (a->searchlen + k < (int)sizeof(a->searchbuf) - 1) {
            memcpy(a->searchbuf + a->searchlen, buf, k);
            a->searchlen += k; a->searchbuf[a->searchlen] = '\0';
        }
    }
    return 1;
}

/* Open the TOC panel, selecting the heading at or before the cursor line. */
static void open_toc(App *a) {
    toc_free(&a->toc);                       /* rebuild fresh from the current Doc */
    toc_build(a->doc, &a->toc);
    if (a->toc.n == 0) return;
    a->toc_sel = 0;
    for (int i = 0; i < a->toc.n; i++)
        if (a->toc.v[i].line <= a->rcur_line) a->toc_sel = i;
    a->tocmode = 1;
}

/* TOC-panel keys: move the selection, Enter jumps, t/Esc/q close. */
static int handle_toc(App *a, uint32_t id, const ncinput *ni) {
    if (id == 'j' || id == NCKEY_DOWN)      { if (a->toc_sel + 1 < a->toc.n) a->toc_sel++; }
    else if (id == 'k' || id == NCKEY_UP)   { if (a->toc_sel > 0) a->toc_sel--; }
    else if (id == 'g' || id == NCKEY_HOME) a->toc_sel = 0;
    else if (id == 'G' || id == NCKEY_END)  a->toc_sel = a->toc.n - 1;
    else if (id == NCKEY_ENTER || id == '\r' || id == '\n') {
        a->rcur_line = a->toc.v[a->toc_sel].line;
        a->rcur_col = 0; a->rcur_goal = 0;
        reader_clamp_cursor(a);
        a->tocmode = 0;
    } else if (id == 't' || id == NCKEY_ESC || id == 'q' ||
               (ctrl_is(id, ni, 'c'))) {
        a->tocmode = 0;
    }
    return 1;
}

/* Yank the linewise selection (whole lines, joined by newlines) to the clipboard. */
static void yank_lines(App *a, int lo, int hi) {
    size_t cap = 0;
    for (int li = lo; li <= hi; li++) {
        for (size_t j = 0; j < a->doc->lines[li].nrun; j++) cap += a->doc->lines[li].runs[j].len;
        cap += 1;
    }
    char *buf = malloc(cap + 1);
    if (!buf) return;
    size_t p = 0;
    for (int li = lo; li <= hi; li++) {
        Line *L = &a->doc->lines[li];
        for (size_t j = 0; j < L->nrun; j++) { memcpy(buf + p, L->runs[j].text, L->runs[j].len); p += L->runs[j].len; }
        buf[p++] = '\n';
    }
    int ok = clip_copy(buf, p) == 0;
    snprintf(a->msg, sizeof a->msg, ok ? "%d line%s yanked to clipboard" : "clipboard unavailable",
             hi - lo + 1, hi - lo ? "s" : "");
    free(buf);
}

/* Yank the inclusive charwise selection (anchor..cursor) to the clipboard. */
static void yank_chars(App *a) {
    char *t = doc_range_text(a->doc, a->visual_anchor, a->visual_anchor_col,
                             a->rcur_line, a->rcur_col);
    if (!t) return;
    int ok = clip_copy(t, strlen(t)) == 0;
    snprintf(a->msg, sizeof a->msg, ok ? "selection yanked to clipboard" : "clipboard unavailable");
    free(t);
}

/* Yank the active visual selection (charwise or linewise) to the system clipboard. */
static void yank_selection(App *a) {
    if (a->doc->nline == 0) { a->visualmode = 0; return; }   /* nothing to yank (empty doc) */
    if (a->visual_char) {
        yank_chars(a);
    } else {
        int lo = a->visual_anchor, hi = a->rcur_line;
        if (lo > hi) { int t = lo; lo = hi; hi = t; }
        yank_lines(a, lo, hi);
    }
    a->visualmode = 0;
}

/* Visual-mode keys: extend the selection (h/j/k/l for charwise, j/k for
 * linewise), y yanks, v/V/Esc cancel. */
static int handle_visual(App *a, uint32_t id, const ncinput *ni) {
    int body = content_rows(a);
    if (id == 'j' || id == NCKEY_DOWN)        { a->rcur_line++; a->rcur_col = a->rcur_goal; }
    else if (id == 'k' || id == NCKEY_UP)     { a->rcur_line--; a->rcur_col = a->rcur_goal; }
    else if (id == 'h' || id == NCKEY_LEFT)   { a->rcur_col--; a->rcur_goal = a->rcur_col; }
    else if (id == 'l' || id == NCKEY_RIGHT)  { a->rcur_col++; a->rcur_goal = a->rcur_col; }
    else if (id == 'g' || id == NCKEY_HOME)   a->rcur_line = 0;
    else if (id == 'G' || id == NCKEY_END)    a->rcur_line = (int)a->doc->nline - 1;
    else if (id == NCKEY_PGDOWN)              a->rcur_line += body;
    else if (id == NCKEY_PGUP)                a->rcur_line -= body;
    else if (id == 'y')                       yank_selection(a);
    else if (id == 'v' || id == 'V' || id == NCKEY_ESC ||
             (ctrl_is(id, ni, 'c'))) a->visualmode = 0;
    reader_clamp_cursor(a);
    return 1;
}

/* Return the link target of the run under the Reader cursor, or NULL. */
static const char *link_at_cursor(App *a) {
    if (a->rcur_line >= (int)a->doc->nline) return NULL;
    Line *L = &a->doc->lines[a->rcur_line];
    int x = 0;
    for (size_t j = 0; j < L->nrun; j++) {
        int w = u8_width(L->runs[j].text, L->runs[j].len);
        if (a->rcur_col >= x && a->rcur_col < x + w) return L->runs[j].link;
        x += w;
    }
    return NULL;
}

/* ---- cross-file navigation (wikilinks / relative .md links) --------------- */

/* Set the status title to a file's base name, or "stdin". */
static void set_title(App *a, const char *path) {
    if (!path) { snprintf(a->title, sizeof a->title, "stdin"); return; }
    char tmp[1024]; snprintf(tmp, sizeof tmp, "%s", path);
    snprintf(a->title, sizeof a->title, "%s", basename(tmp));
}

/* Resolve `rel` against the directory of `base`; returns an owned path. */
static char *resolve_path(const char *base, const char *rel) {
    if (rel[0] == '/' || !base) return strdup(rel);
    char tmp[1024], out[2048];
    snprintf(tmp, sizeof tmp, "%s", base);
    snprintf(out, sizeof out, "%s/%s", dirname(tmp), rel);
    return strdup(out);
}

/* Point the file watcher at the current file's directory. */
static void rewatch(App *a) {
    watch_close(&a->watch);
    a->wfd = watch_open(&a->watch, a->path);
}

/* Load `path` into the app: swap in its content, re-render, reset the view, and
 * rewatch its directory. Returns 0 on success, -1 if it can't be read. */
static int load_into(App *a, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(a->msg, sizeof a->msg, "can't open %s", path); return -1; }
    size_t nlen; char *ns = read_file(f, &nlen);
    int bad = ferror(f);
    fclose(f);
    if (!ns || bad) { free(ns); snprintf(a->msg, sizeof a->msg, "can't read %s", path); return -1; }
    free(a->pending_src); a->pending_src = NULL; a->pending_len = 0;
    a->on_disk = 1; a->deleted = 0;
    free(a->src); a->src = ns; a->srclen = nlen;
    free(a->path); a->path = strdup(path);
    set_title(a, a->path);
    a->dirty = 0;
    clear_search(a);
    a->rcur_line = a->rcur_col = a->rcur_goal = a->top = 0;
    rerender(a);
    rewatch(a);
    return 0;
}

/* An external URL we open with the system handler rather than inside glance. */
static int is_external(const char *u) {
    return strncmp(u, "http://", 7) == 0 || strncmp(u, "https://", 8) == 0 ||
           strncmp(u, "mailto:", 7) == 0 || strncmp(u, "ftp://", 6) == 0;
}

/* Load `full` into the app, pushing the current file onto the back-stack. */
static void navigate_to(App *a, const char *full) {
    char *cur = a->path ? strdup(a->path) : NULL;
    if (load_into(a, full) == 0) {
        if (cur && a->nback < 64) a->back[a->nback++] = cur; else free(cur);
        snprintf(a->msg, sizeof a->msg, "→ %s", a->title);
    } else {
        free(cur);
    }
}

/* Follow a link: external URLs open in the browser; a relative .md path resolves
 * against the current file; a bare [[wikilink]] name is searched across the
 * whole vault (recursively) — the way Obsidian resolves links. */
static void open_link_target(App *a, const char *u) {
    if (is_external(u)) { open_url(u); snprintf(a->msg, sizeof a->msg, "opening %s", u); return; }
    if (!a->path) { snprintf(a->msg, sizeof a->msg, "can't follow links from stdin"); return; }
    if (a->dirty) { snprintf(a->msg, sizeof a->msg, "unsaved changes — :w before following links"); return; }

    size_t ul = strlen(u);
    int is_md = ul > 3 && strcasecmp(u + ul - 3, ".md") == 0;
    if (strchr(u, '/') || is_md) {                 /* a path: resolve relatively */
        char file[1024];
        snprintf(file, sizeof file, is_md ? "%s" : "%s.md", u);
        char *full = resolve_path(a->path, file);
        navigate_to(a, full);
        free(full);
    } else {                                        /* a wikilink name: vault-wide */
        char root[4096]; vault_root(a->path, root, sizeof root);
        char *full = vault_find(root, u);
        if (!full) { snprintf(a->msg, sizeof a->msg, "not found in vault: [[%s]]", u); return; }
        navigate_to(a, full);
        free(full);
    }
}

/* Return to the previously viewed file. */
static void go_back(App *a) {
    if (a->nback == 0) { snprintf(a->msg, sizeof a->msg, "no file to go back to"); return; }
    if (a->dirty) { snprintf(a->msg, sizeof a->msg, "unsaved changes — :w first"); return; }
    char *prev = a->back[--a->nback];
    if (load_into(a, prev) == 0) snprintf(a->msg, sizeof a->msg, "← %s", a->title);
    free(prev);
}

/* Scan the whole vault (recursively) for .md files that link to the current
 * one, and open the backlinks panel listing them. */
static void open_backlinks(App *a) {
    for (int i = 0; i < a->nbl; i++) free(a->bl[i]);
    a->nbl = a->bl_sel = 0;
    if (!a->path) { snprintf(a->msg, sizeof a->msg, "no vault (reading stdin)"); return; }

    char root[4096]; vault_root(a->path, root, sizeof root);
    char self[256]; vault_stem(a->path, self, sizeof self);
    char selfreal[4096]; if (!realpath(a->path, selfreal)) selfreal[0] = '\0';

    VFiles files = {0};
    vault_scan(root, &files);
    for (int i = 0; i < files.n && a->nbl < 256; i++) {
        char full[8192];
        snprintf(full, sizeof full, "%s/%s", root, files.v[i]);
        char freal[4096];
        if (realpath(full, freal) && selfreal[0] && strcmp(freal, selfreal) == 0)
            continue;                                        /* skip the file itself */
        FILE *f = fopen(full, "rb"); if (!f) continue;
        size_t len; char *s = read_file(f, &len); fclose(f); if (!s) continue;
        VLinks vl = {0}; vault_links(s, len, &vl);
        for (int k = 0; k < vl.n; k++) {
            char t[256]; vault_stem(vl.v[k].target, t, sizeof t);
            if (strcasecmp(t, self) == 0) { a->bl[a->nbl++] = strdup(full); break; }
        }
        vlinks_free(&vl);
        free(s);
    }
    vfiles_free(&files);
    if (a->nbl == 0) { snprintf(a->msg, sizeof a->msg, "no backlinks to %s", a->title); return; }
    a->blmode = 1;
}

/* Build the vault graph and open the explorer centred on the current file. */
static void open_graph(App *a) {
    if (!a->path) { snprintf(a->msg, sizeof a->msg, "no vault (reading stdin)"); return; }
    vault_root(a->path, a->graph_root, sizeof a->graph_root);
    graph_free(&a->graph);
    graph_build(a->graph_root, &a->graph);
    a->graph_focus = graph_find(&a->graph, a->path);
    if (a->graph_focus < 0) { snprintf(a->msg, sizeof a->msg, "current file is not in the vault"); return; }
    a->graph_sel = 0;
    a->graphmode = 1;
}

/* Graph-explorer keys: j/k select a neighbour, Enter opens it, Space re-centres
 * the graph on it, Esc/q/Ctrl-G close. */
static int handle_graph(App *a, uint32_t id, const ncinput *ni) {
    int back[256], out[256], nb, no;
    graph_neighbors(a, back, &nb, out, &no);
    int total = nb + no;

    if (id == 'j' || id == NCKEY_DOWN)      { if (a->graph_sel + 1 < total) a->graph_sel++; }
    else if (id == 'k' || id == NCKEY_UP)   { if (a->graph_sel > 0) a->graph_sel--; }
    else if (id == 'h' || id == NCKEY_LEFT) {       /* outbound column -> backlinks */
        if (a->graph_sel >= nb && nb > 0) { int row = a->graph_sel - nb; a->graph_sel = row < nb ? row : nb - 1; }
    }
    else if (id == 'l' || id == NCKEY_RIGHT) {      /* backlinks column -> outbound */
        if (a->graph_sel < nb && no > 0) { a->graph_sel = nb + (a->graph_sel < no ? a->graph_sel : no - 1); }
    }
    else if (total && (id == NCKEY_ENTER || id == '\r' || id == '\n')) {
        int node = a->graph_sel < nb ? back[a->graph_sel] : out[a->graph_sel - nb];
        char full[8192];
        snprintf(full, sizeof full, "%s/%s", a->graph_root, a->graph.node[node]);
        a->graphmode = 0;
        if (!a->dirty) navigate_to(a, full);
        else snprintf(a->msg, sizeof a->msg, "unsaved changes — :w first");
    } else if (total && id == ' ') {                 /* re-centre on the selection */
        a->graph_focus = a->graph_sel < nb ? back[a->graph_sel] : out[a->graph_sel - nb];
        a->graph_sel = 0;
    } else if (id == NCKEY_ESC || id == 'q' ||
               ctrl_is(id, ni, 'g') || ctrl_is(id, ni, 'c')) {
        a->graphmode = 0;
    }
    return 1;
}

/* Backlinks-panel keys: move the selection, Enter opens, b/Esc/q close. */
static int handle_backlinks(App *a, uint32_t id, const ncinput *ni) {
    if (id == 'j' || id == NCKEY_DOWN)      { if (a->bl_sel + 1 < a->nbl) a->bl_sel++; }
    else if (id == 'k' || id == NCKEY_UP)   { if (a->bl_sel > 0) a->bl_sel--; }
    else if (id == NCKEY_ENTER || id == '\r' || id == '\n') {
        a->blmode = 0;
        if (a->nbl && !a->dirty) navigate_to(a, a->bl[a->bl_sel]);
        else if (a->dirty) snprintf(a->msg, sizeof a->msg, "unsaved changes — :w first");
    } else if (id == 'b' || id == NCKEY_ESC || id == 'q' ||
               (ctrl_is(id, ni, 'c'))) {
        a->blmode = 0;
    }
    return 1;
}

/* Re-rank the vault file list against the current query and clamp the selection. */
static void fuzzy_refilter(App *a) {
    a->fuzzy_nfilt = fuzzy_rank(a->fuzzy_query,
                                (const char *const *)a->fuzzy_files.v,
                                a->fuzzy_files.n, a->fuzzy_filt);
    if (a->fuzzy_sel >= a->fuzzy_nfilt) a->fuzzy_sel = a->fuzzy_nfilt - 1;
    if (a->fuzzy_sel < 0) a->fuzzy_sel = 0;
}

/* Scan the vault and open the fuzzy file-open palette. */
static void open_fuzzy(App *a) {
    if (!a->path) { snprintf(a->msg, sizeof a->msg, "no vault (reading stdin)"); return; }
    vault_root(a->path, a->fuzzy_root, sizeof a->fuzzy_root);
    vfiles_free(&a->fuzzy_files);
    vault_scan(a->fuzzy_root, &a->fuzzy_files);
    if (a->fuzzy_files.n == 0) { snprintf(a->msg, sizeof a->msg, "no files in vault"); return; }
    free(a->fuzzy_filt);
    a->fuzzy_filt = malloc((size_t)a->fuzzy_files.n * sizeof(int));
    if (!a->fuzzy_filt) { vfiles_free(&a->fuzzy_files); return; }
    a->fuzzy_query[0] = '\0'; a->fuzzy_qlen = 0; a->fuzzy_sel = 0;
    fuzzy_refilter(a);
    a->fuzzymode = 1;
}

/* File-switcher keys: type to filter, Up/Down or Ctrl-N/Ctrl-P move, Enter opens
 * the selection, Esc/Ctrl-C close. */
static int handle_fuzzy(App *a, uint32_t id, const ncinput *ni) {
    if (id == NCKEY_ESC || ctrl_is(id, ni, 'c')) { a->fuzzymode = 0; return 1; }
    if (id == NCKEY_DOWN || ctrl_is(id, ni, 'n')) { if (a->fuzzy_sel + 1 < a->fuzzy_nfilt) a->fuzzy_sel++; return 1; }
    if (id == NCKEY_UP   || ctrl_is(id, ni, 'p')) { if (a->fuzzy_sel > 0) a->fuzzy_sel--; return 1; }
    if (id == NCKEY_ENTER || id == '\r' || id == '\n') {
        a->fuzzymode = 0;
        if (a->fuzzy_nfilt <= 0) return 1;
        if (a->dirty) { snprintf(a->msg, sizeof a->msg, "unsaved changes — :w first"); return 1; }
        char full[8192];
        snprintf(full, sizeof full, "%s/%s", a->fuzzy_root, a->fuzzy_files.v[a->fuzzy_filt[a->fuzzy_sel]]);
        navigate_to(a, full);
        return 1;
    }
    if (id == NCKEY_BACKSPACE || id == 0x08 || id == 0x7f) {
        if (a->fuzzy_qlen > 0) { a->fuzzy_query[--a->fuzzy_qlen] = '\0'; fuzzy_refilter(a); }
        else a->fuzzymode = 0;
        return 1;
    }
    if (!ncinput_ctrl_p(ni) && NI_EFF0(ni) >= 0x20) {
        char buf[8]; int k = u8_encode(NI_EFF0(ni), buf);
        if (a->fuzzy_qlen + k < (int)sizeof(a->fuzzy_query) - 1) {
            memcpy(a->fuzzy_query + a->fuzzy_qlen, buf, k);
            a->fuzzy_qlen += k; a->fuzzy_query[a->fuzzy_qlen] = '\0';
            a->fuzzy_sel = 0;
            fuzzy_refilter(a);
        }
    }
    return 1;
}

/* Open or close the Reader sidebar, re-wrapping the document to the new width
 * and keeping the cursor on the same text across the reflow. */
static void toggle_legend(App *a) {
    a->legend = !a->legend;
    reflow(a);
}

/* Persist `name` as the default theme in ~/.config/glance/config, preserving the
 * rest of the file. Best-effort: returns 0 on success, -1 on failure. */
static int save_default_theme(const char *name) {
    const char *home = getenv("HOME");
    if (!home) return -1;
    char base[3072], dir[4096], path[4096];
    snprintf(base, sizeof base, "%s/.config", home);
    snprintf(dir, sizeof dir, "%s/glance", base);
    snprintf(path, sizeof path, "%s/config", dir);
    mkdir(base, 0755); mkdir(dir, 0755);   /* ignore EEXIST */

    char *existing = NULL; size_t elen = 0;
    FILE *f = fopen(path, "rb");
    if (f) { existing = read_file(f, &elen); fclose(f); }
    char out[8192];
    int n = theme_config_set_default(existing ? existing : "", name, out, sizeof out);
    free(existing);
    if (n < 0) return -1;
    return atomic_write(path, out, (size_t)n);
}

/* Open the theme picker, remembering the current theme so Esc can revert. */
static void open_themepick(App *a) {
    a->theme_saved = a->theme;
    a->theme_sel = theme_index_of(a->theme->name);
    a->themepick = 1;
}

/* Theme-picker keys: move to preview live, Enter keeps + persists, Esc reverts. */
static int handle_themepick(App *a, uint32_t id, const ncinput *ni) {
    int n = theme_count();
    if (id == 'j' || id == NCKEY_DOWN)      { if (a->theme_sel + 1 < n) a->theme_sel++; }
    else if (id == 'k' || id == NCKEY_UP)   { if (a->theme_sel > 0) a->theme_sel--; }
    else if (id == 'g' || id == NCKEY_HOME) a->theme_sel = 0;
    else if (id == 'G' || id == NCKEY_END)  a->theme_sel = n - 1;
    else if (id == NCKEY_ENTER || id == '\r' || id == '\n') {
        a->themepick = 0;
        int ok = save_default_theme(a->theme->name) == 0;
        snprintf(a->msg, sizeof a->msg, "theme: %s%s", a->theme->name,
                 ok ? " (saved as default)" : " (could not save default)");
        return 1;
    } else if (id == NCKEY_ESC || id == 'q' || id == 'T' || ctrl_is(id, ni, 'c')) {
        a->theme = a->theme_saved; a->dark = a->theme->dark;
        a->themepick = 0;
        rerender(a);
        return 1;
    } else {
        return 1;                       /* ignore other keys while picking */
    }
    a->theme = theme_at(a->theme_sel);  /* preview the highlighted theme live */
    a->dark = a->theme->dark;
    rerender(a);
    return 1;
}

/* Reader-mode keys: move the block cursor, search, enter Insert/command, quit. */
static int handle_reader(App *a, uint32_t id, const ncinput *ni) {
    int body = content_rows(a);
    if (id == ':')                          { a->cmdmode = 1; a->cmdbuf[0] = '\0'; a->cmdlen = 0; }
    else if (id == '/')                          { a->searchmode = 1; a->searchbuf[0] = '\0'; a->searchlen = 0; }
    else if (id == 't')                          open_toc(a);
    else if (id == 'b')                          open_backlinks(a);
    else if (ctrl_is(id, ni, 'g')) open_graph(a);   /* graph explorer */
    else if (ctrl_is(id, ni, 'p')) open_fuzzy(a);   /* fuzzy file switcher */
    else if (id == '?') {                        /* toggle the sidebar, or overlay if too narrow */
        if (legend_should_overlay(a->cols, LEGEND_W, LEGEND_MIN_CONTENT)) a->helpmode = 1;
        else toggle_legend(a);
    }
    else if (id == 'T')                          open_themepick(a);
    else if (ctrl_is(id, ni, 's'))    save_file(a);
    else if (id == 'n' && a->hits.n)             focus_hit(a, a->cur_hit + 1);
    else if (id == 'N' && a->hits.n)             focus_hit(a, a->cur_hit - 1);
    else if (id == NCKEY_ESC)                    { if (a->legend) toggle_legend(a); else clear_search(a); }
    else if (id == 'i')                          enter_insert(a);  /* vi-style */
    else if (id == 'e')                          enter_split(a);   /* editor + preview */
    else if (id == 'v') { a->visualmode = 1; a->visual_char = 1;   /* charwise from the cursor */
                          a->visual_anchor = a->rcur_line; a->visual_anchor_col = a->rcur_col; }
    else if (id == 'V') { a->visualmode = 1; a->visual_char = 0;   /* linewise */
                          a->visual_anchor = a->rcur_line; }
    else if (id == NCKEY_ENTER || id == '\r' || id == '\n') {
        const char *u = link_at_cursor(a);
        if (u) open_link_target(a, u);
        else snprintf(a->msg, sizeof a->msg, "no link under cursor");
    }
    else if (id == '-' || (ctrl_is(id, ni, 'o')))  go_back(a);
    else if ((id == NCKEY_LEFT || id == NCKEY_RIGHT) &&
             (ncinput_alt_p(ni) || ncinput_meta_p(ni) || ncinput_ctrl_p(ni)))
        reader_word_jump(a, id == NCKEY_RIGHT ? 1 : -1);   /* Option/Ctrl+arrow: word */
    else if (ctrl_is(id, ni, 'a') || (id == NCKEY_LEFT && ncinput_super_p(ni)))
        { a->rcur_col = 0; a->rcur_goal = 0; }             /* Cmd+Left / Ctrl-A: line start */
    else if (ctrl_is(id, ni, 'e') || (id == NCKEY_RIGHT && ncinput_super_p(ni))) {
        if (a->doc->nline) {                               /* Cmd+Right / Ctrl-E: line end */
            a->rcur_col = line_chars(&a->doc->lines[a->rcur_line < (int)a->doc->nline ? a->rcur_line : 0]);
            a->rcur_goal = a->rcur_col;
        }
    }
    else if (id == 'j' || id == NCKEY_DOWN)      { a->rcur_line++; a->rcur_col = a->rcur_goal; }
    else if (id == 'k' || id == NCKEY_UP)        { a->rcur_line--; a->rcur_col = a->rcur_goal; }
    else if (id == 'h' || id == NCKEY_LEFT)      { a->rcur_col--; a->rcur_goal = a->rcur_col; }
    else if (id == 'l' || id == NCKEY_RIGHT)     { a->rcur_col++; a->rcur_goal = a->rcur_col; }
    else if (id == NCKEY_PGDOWN || (ctrl_is(id, ni, 'f'))) { a->rcur_line += body; a->rcur_col = a->rcur_goal; }
    else if (id == NCKEY_PGUP   || (ctrl_is(id, ni, 'b'))) { a->rcur_line -= body; a->rcur_col = a->rcur_goal; }
    else if (ctrl_is(id, ni, 'd'))    { a->rcur_line += body / 2; a->rcur_col = a->rcur_goal; }
    else if (ctrl_is(id, ni, 'u'))    { a->rcur_line -= body / 2; a->rcur_col = a->rcur_goal; }
    else if (id == 'g' || id == NCKEY_HOME)      a->rcur_line = 0;
    else if (id == 'G' || id == NCKEY_END)       a->rcur_line = (int)a->doc->nline - 1;
    else if (id == NCKEY_SCROLL_UP || id == NCKEY_SCROLL_DOWN) {
        int dir = (id == NCKEY_SCROLL_DOWN) ? SCROLL_STEP : -SCROLL_STEP;
        progress_scroll(&a->top, &a->rcur_line, dir, (int)a->doc->nline, content_rows(a));
        a->rcur_goal = a->rcur_col;             /* keep the goal column sensible */
        a->spin_frame++;                        /* advance the dots-ring */
        a->spin_until_ms = now_ms() + SPIN_SETTLE_MS;
    }
    reader_clamp_cursor(a);
    if (id == 'h' || id == 'l' || id == NCKEY_LEFT || id == NCKEY_RIGHT)
        a->rcur_goal = a->rcur_col;     /* horizontal move resets the goal col */
    return 1;
}

/* Insert text with bracket auto-pairing: an opener adds its closer (cursor in
 * between), and typing a closer that already sits at the cursor steps over it. */
static void insert_with_pairing(Editor *e, uint32_t id, const ncinput *ni) {
    uint32_t cp = NI_EFF0(ni) ? NI_EFF0(ni) : id;
    ELine *L = &e->lines[e->cy];
    char next = (size_t)e->cx < L->len ? L->b[e->cx] : 0;
    if (pair_should_skip(cp, next)) { editor_right(e); return; }
    if (!try_insert_text(e, ni)) return;
    char close = pair_closer(cp);
    if (close) { editor_insert(e, &close, 1); editor_left(e); }
}

/* Fast cursor motion from modifier chords, mapping the several encodings macOS
 * terminals use. Returns 1 if it handled the key.
 *   - Ctrl-A / Ctrl-E  -> line start / end. This is the readline convention, and
 *     several terminals (incl. the default macOS one) send exactly these for
 *     Cmd+Left / Cmd+Right, so this is what makes Cmd+arrows work.
 *   - Cmd (super) + Left/Right -> line start / end, for terminals that report the
 *     super modifier directly.
 *   - Alt/Meta/Ctrl + Left/Right, and Meta-b / Meta-f -> previous / next word.
 * Caveat: some terminals send Option+Left/Right as a *bare* 'b'/'f' with no
 * modifier bit (verified with `glance --keys`), which is indistinguishable from
 * typing those letters — so word-jump on Option+arrows can't be done here and
 * needs a terminal-side key binding instead. */
static int try_nav_key(Editor *e, uint32_t id, const ncinput *ni) {
    int meta = ncinput_alt_p(ni) || ncinput_meta_p(ni);   /* Option, either bit */
    int word = meta || ncinput_ctrl_p(ni);
    if (ctrl_is(id, ni, 'a')) { editor_home(e); return 1; }
    if (ctrl_is(id, ni, 'e')) { editor_end(e);  return 1; }
    if (id == NCKEY_LEFT  && ncinput_super_p(ni)) { editor_home(e); return 1; }
    if (id == NCKEY_RIGHT && ncinput_super_p(ni)) { editor_end(e);  return 1; }
    if ((id == NCKEY_LEFT  && word) || (meta && (id == 'b' || id == 'B'))) { editor_word_left(e);  return 1; }
    if ((id == NCKEY_RIGHT && word) || (meta && (id == 'f' || id == 'F'))) { editor_word_right(e); return 1; }
    return 0;
}

/* Apply one editing key (motion, structural edit, or text entry) to e. */
static void apply_edit_key(Editor *e, uint32_t id, const ncinput *ni) {
    if (try_nav_key(e, id, ni)) return;
    if (id == NCKEY_ENTER || id == '\r' || id == '\n') editor_newline(e);
    else if (id == NCKEY_BACKSPACE || id == 0x08 || id == 0x7f) editor_backspace(e);
    else if (id == NCKEY_DEL)   editor_delete(e);
    else if (id == NCKEY_LEFT)  editor_left(e);
    else if (id == NCKEY_RIGHT) editor_right(e);
    else if (id == NCKEY_UP)    editor_up(e);
    else if (id == NCKEY_DOWN)  editor_down(e);
    else if (id == NCKEY_HOME)  editor_home(e);
    else if (id == NCKEY_END)   editor_end(e);
    else if (id == NCKEY_TAB || id == '\t') editor_insert(e, "    ", 4);
    else insert_with_pairing(e, id, ni);
}

/* Paste an image from the system clipboard: save it into a per-document folder
 * (<stem>_media/ beside the file, so the document's directory stays clean) and
 * insert a Markdown reference at the cursor. Bound to Ctrl-V because the terminal
 * consumes Cmd-V and only ever delivers clipboard text, never image bytes. Needs
 * a saved file, so the image has a folder to live in. */
static void paste_image(App *a) {
    if (!a->path) { snprintf(a->msg, sizeof a->msg, "save the file first to paste an image"); return; }

    char dirbuf[4096];
    const char *d = doc_dir(a, dirbuf, sizeof dirbuf);
    char dir[4096]; snprintf(dir, sizeof dir, "%s", d ? d : ".");

    char basebuf[4096]; snprintf(basebuf, sizeof basebuf, "%s", a->path);
    char stem[256]; snprintf(stem, sizeof stem, "%s", basename(basebuf));
    char *dot = strrchr(stem, '.'); if (dot && dot != stem) *dot = '\0';
    for (char *p = stem; *p; p++) if (*p == ' ') *p = '-';   /* keep the link space-free */

    char media[4400];
    snprintf(media, sizeof media, "%s/%s_media", dir, stem);
    if (mkdir(media, 0755) != 0 && errno != EEXIST) {
        snprintf(a->msg, sizeof a->msg, "can't create %s_media", stem);
        return;
    }

    char rel[400], full[4900];                     /* rel is relative to the document */
    for (int n = 1; ; n++) {                        /* first free <stem>_media/image-N.png */
        snprintf(rel, sizeof rel, "%s_media/image-%d.png", stem, n);
        snprintf(full, sizeof full, "%s/%s", dir, rel);
        if (access(full, F_OK) != 0) break;
        if (n >= 9999) { snprintf(a->msg, sizeof a->msg, "too many pasted images"); return; }
    }

    if (clip_image_save(full)) {
        char ref[420];
        int rn = snprintf(ref, sizeof ref, "![](%s)", rel);
        editor_insert(&a->ed, ref, (size_t)rn);
        a->ed.dirty = a->dirty = 1;
        snprintf(a->msg, sizeof a->msg, "pasted image -> %s", rel);
    } else {
        snprintf(a->msg, sizeof a->msg, "no image in clipboard");
    }
}

/* Insert-mode keys: Esc leaves, Ctrl-S saves, Ctrl-V pastes an image, else edits. */
static int handle_insert(App *a, uint32_t id, const ncinput *ni) {
    if (id == NCKEY_ESC) leave_editor(a);
    else if (ctrl_is(id, ni, 's')) { sync_source(a); save_file(a); }
    else if (ctrl_is(id, ni, 'v')) paste_image(a);
    else if (id == NCKEY_SCROLL_UP)   editor_up(&a->ed);     /* trackpad/wheel: the */
    else if (id == NCKEY_SCROLL_DOWN) editor_down(&a->ed);   /* viewport follows the cursor */
    else apply_edit_key(&a->ed, id, ni);
    return 1;
}

/* Split-mode keys: same editing as Insert, and the next frame refreshes the preview:
 * rendering it here, once per key, made a paste crawl. */
static int handle_split(App *a, uint32_t id, const ncinput *ni) {
    if (id == NCKEY_ESC) leave_editor(a);
    else if (ctrl_is(id, ni, 's')) { sync_source(a); save_file(a); }
    else if (ctrl_is(id, ni, 'v')) { paste_image(a); a->preview_old = 1; }
    else if (id == NCKEY_SCROLL_UP)   editor_up(&a->ed);     /* trackpad/wheel: pure motion, */
    else if (id == NCKEY_SCROLL_DOWN) editor_down(&a->ed);   /* no preview re-render needed */
    else { apply_edit_key(&a->ed, id, ni); a->preview_old = 1; }
    return 1;
}

/* Diagnostic loop printing each key's raw fields; see tui.h. */
int tui_keyprobe(void) {
    load_theme_config();           /* the keyboard= config key decides the mode */
    int enh = kbd_enhanced();
    if (!enh) term_kbd_reset();
    notcurses_options opts;
    memset(&opts, 0, sizeof opts);
    opts.flags = NCOPTION_SUPPRESS_BANNERS;
    struct notcurses *nc = notcurses_init(&opts, NULL);
    if (!nc) return 1;
    g_nc = nc;
    tty_keys_raw(nc, STDIN_FILENO);
    if (!enh) term_kbd_reset();    /* legacy keyboard mode (see term_kbd_reset) */
    atexit(term_kbd_reset);        /* either way, leave the shell clean on exit */

    struct ncplane *p = notcurses_stdplane(nc);
    unsigned rows, cols; ncplane_dim_yx(p, &rows, &cols);
    const char *hdr = enh ? " key probe (enhanced keyboard) — press keys.  Esc to quit "
                          : " key probe (legacy keyboard) — press keys (try Option+3).  Esc to quit ";
    ncplane_erase(p);
    ncplane_putstr_yx(p, 0, 0, hdr);
    notcurses_render(nc);

    int line = 2;
    ncinput ni; uint32_t id;
    while ((id = notcurses_get_blocking(nc, &ni)) != (uint32_t)-1) {
        if (ni.evtype == NCTYPE_RELEASE) continue;
        /* Esc, or Ctrl+C delivered as a key (raw mode swallows the signal),
         * quits through the normal clean path — no flow-control traps. */
        if (id == NCKEY_ESC || ctrl_is(id, &ni, 'c')) break;

        char hex[64] = {0};
        int hp = 0;
        for (int i = 0; ni.utf8[i] && i < 4; i++)
            hp += snprintf(hex + hp, sizeof hex - hp, "%02x ", (unsigned char)ni.utf8[i]);

        char eff[64] = {0};
#ifdef NCINPUT_MAX_EFF_TEXT_CODEPOINTS
        int ep = 0;
        for (int i = 0; i < NCINPUT_MAX_EFF_TEXT_CODEPOINTS && ni.eff_text[i]; i++)
            ep += snprintf(eff + ep, sizeof eff - ep, "U+%04X ", ni.eff_text[i]);
#endif

        char buf[256];
        snprintf(buf, sizeof buf,
                 "id=0x%06X  utf8=\"%s\"  hex=[%s]  eff=[%s]  alt=%d meta=%d super=%d shift=%d ctrl=%d",
                 id, ni.utf8, hex, eff,
                 ncinput_alt_p(&ni) ? 1 : 0, ncinput_meta_p(&ni) ? 1 : 0,
                 ncinput_super_p(&ni) ? 1 : 0, ncinput_shift_p(&ni) ? 1 : 0,
                 ncinput_ctrl_p(&ni) ? 1 : 0);

        if (line >= (int)rows - 1) {
            line = 2;
            ncplane_erase(p);
            ncplane_putstr_yx(p, 0, 0, hdr);
        }
        ncplane_putstr_yx(p, line++, 0, buf);
        notcurses_render(nc);
    }

    ncinput d; uint32_t dd;
    while ((dd = notcurses_get_nblock(nc, &d)) != 0 && dd != (uint32_t)-1) { }
    shutdown_tui();
    return 0;
}

/* Handle one input event; returns 0 to quit, 1 to keep running. */
static int dispatch_key(App *a, uint32_t id, ncinput *ni) {
    if (ni->evtype == NCTYPE_RELEASE) return 1;
    a->msg[0] = '\0';                            /* clear the transient message */
    long long now = now_ms(), pause = now - a->last_key_ms;
    a->last_key_ms = now;
    if (a->reload_pending) {
        /* Only r, k and Esc answer, and only after a pause: in the middle of a word they
         * are the word. Any other key does its job and leaves the question open. */
        int keep = id == 'k' || id == 'K' || id == NCKEY_ESC;
        if (pause >= ANSWER_PAUSE_MS && (keep || id == 'r' || id == 'R')) { resolve_reload_conflict(a, !keep); return 1; }
        ask_reload(a);
    }
    if (a->helpmode) { a->helpmode = 0; return 1; }   /* any key closes help */
    if (id == NCKEY_RESIZE) { handle_resize(a); return 1; }  /* if notcurses still emits it */
    if (ctrl_is(id, ni, 'c')) {                  /* leaves a prompt or panel first, then glance */
        if (!(a->cmdmode || a->searchmode || a->themepick || a->tocmode || a->blmode ||
              a->fuzzymode || a->graphmode || a->visualmode)) return try_quit(a);
        id = NCKEY_ESC;
    }
    if (a->cmdmode)    return handle_command(a, id, ni);
    if (a->searchmode) return handle_search(a, id, ni);
    if (a->themepick)  return handle_themepick(a, id, ni);
    if (a->tocmode)    return handle_toc(a, id, ni);
    if (a->blmode)     return handle_backlinks(a, id, ni);
    if (a->fuzzymode)  return handle_fuzzy(a, id, ni);
    if (a->graphmode)  return handle_graph(a, id, ni);
    if (a->visualmode) return handle_visual(a, id, ni);
    if (a->mode == MODE_READER) return handle_reader(a, id, ni);
    if (a->mode == MODE_SPLIT)  return handle_split(a, id, ni);
    return handle_insert(a, id, ni);
}

/* Re-init the editor buffer from the (just-replaced) source, keeping the cursor
 * where it was, clamped into the new text. Used when a clean editor-mode buffer
 * adopts an external change. */
static void editor_reseed_clamped(App *a) {
    int cy = a->ed.cy, cx = a->ed.cx;
    editor_free(&a->ed);
    editor_init(&a->ed, a->src, a->srclen);
    if (cy >= (int)a->ed.n) cy = (int)a->ed.n - 1;
    if (cy < 0) cy = 0;
    a->ed.cy = cy;
    ELine *L = &a->ed.lines[cy];
    if (cx > (int)L->len) cx = (int)L->len;
    a->ed.cx = cx;
    a->ed.goal_col = -1;
    a->ed.dirty = 0;                 /* the buffer now matches disk */
}

/* Adopt the current a->src everywhere the active mode displays it. */
static void apply_reloaded_source(App *a) {
    if (a->mode == MODE_INSERT || a->mode == MODE_SPLIT) {
        editor_reseed_clamped(a);
        a->preview_old = 1;
    } else {
        rerender(a);
        reader_clamp_cursor(a);
    }
    a->dirty = 0;
    snprintf(a->msg, sizeof a->msg, "reloaded from disk");
}

/* Put the conflict question in the status bar. */
static void ask_reload(App *a) {
    snprintf(a->msg, sizeof a->msg, "file changed on disk — r: reload (lose your edits)   k: keep yours");
}

/* Resolve an open reload conflict: 'r' adopts the disk version, 'k' keeps the local
 * edits. */
static void resolve_reload_conflict(App *a, int reload) {
    if (reload) {
        free(a->src); a->src = a->pending_src; a->srclen = a->pending_len;
        a->pending_src = NULL; a->pending_len = 0;
        a->reload_pending = 0;
        apply_reloaded_source(a);
    } else {
        a->reload_pending = 0;
        snprintf(a->msg, sizeof a->msg, "kept your version (disk change ignored)");
    }
}

/* Re-read the file after an external change. With no unsaved edits the disk
 * version is adopted live — in any mode, so a second session's edits show up
 * here (cross-session sync). With unsaved edits, a conflict prompt is raised
 * (r: reload / k: keep) rather than silently dropping either side. Identical
 * content (e.g. our own save) is ignored. */
static void reload_file(App *a) {
    if (!a->path) return;
    FILE *f = fopen(a->path, "rb");
    if (!f) {
        if (errno == ENOENT && a->on_disk && !a->deleted) {
            a->deleted = 1;
            snprintf(a->msg, sizeof a->msg, "file deleted on disk — :w writes it back");
        }
        return;
    }
    size_t nlen; char *ns = read_file(f, &nlen);
    int bad = ferror(f);                    /* a folder there now, or an I/O error */
    fclose(f);
    if (!ns || bad) { free(ns); return; }
    if (a->deleted) a->msg[0] = '\0';        /* it is back */
    a->on_disk = 1; a->deleted = 0;
    int differs = !(nlen == a->srclen && memcmp(ns, a->src, nlen) == 0);
    /* In Insert/Split the live edits live in the editor buffer; a->dirty is only
     * synced on leave/save, so fold in ed.dirty or a clean-looking reload would
     * clobber an in-progress edit instead of prompting. */
    int dirty = a->dirty ||
                ((a->mode == MODE_INSERT || a->mode == MODE_SPLIT) && a->ed.dirty);
    switch (watch_reload_action(differs, dirty)) {
        case RELOAD_NONE:
            free(ns);
            if (a->reload_pending) { a->reload_pending = 0; a->msg[0] = '\0'; }
            return;
        case RELOAD_CONFLICT:
            if (a->pending_src && nlen == a->pending_len && memcmp(ns, a->pending_src, nlen) == 0) {
                free(ns);                   /* already asked about this very version */
                return;
            }
            free(a->pending_src);
            a->pending_src = ns; a->pending_len = nlen;
            a->reload_pending = 1;
            a->last_key_ms = now_ms();      /* a key already on its way is not an answer */
            ask_reload(a);
            return;
        case RELOAD_APPLY:
            free(a->src); a->src = ns; a->srclen = nlen;
            apply_reloaded_source(a);
            return;
    }
}

/* Load ~/.config/glance/config (if present) into the theme registry. */
static void load_theme_config(void) {
    const char *home = getenv("HOME");
    if (!home) return;
    char path[4096];
    snprintf(path, sizeof path, "%s/.config/glance/config", home);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    size_t n; char *buf = read_file(f, &n);
    fclose(f);
    if (buf) { theme_load_config(buf); free(buf); }
}

/* Resolve the active theme: an explicit name (CLI / config default) or "auto"
 * (terminal-detected polarity). Unknown names fall back to auto. */
static const Theme *resolve_theme(const char *want, int detected_dark) {
    if (!want || !*want || !strcmp(want, "auto")) return theme_auto(detected_dark);
    const Theme *t = theme_by_name(want);
    return t ? t : theme_auto(detected_dark);
}

/* Bring up notcurses, then loop: wait for terminal input or a file change,
 * dispatch, redraw. See tui.h. Owns a mutable copy of the source. */
int tui_run(const char *src, unsigned long len, const char *path, const char *title,
            const char *theme_name) {
    load_theme_config();           /* needed first: the keyboard= key picks the mode */
    int enh = kbd_enhanced();

    notcurses_options opts;
    memset(&opts, 0, sizeof opts);
    /* Own SIGWINCH ourselves (see on_signal); notcurses still owns quit-signal
     * cleanup. Banners suppressed. */
    opts.flags = NCOPTION_SUPPRESS_BANNERS | NCOPTION_NO_WINCH_SIGHANDLER;

    App a;
    memset(&a, 0, sizeof a);
    a.mode = MODE_READER;
    a.path = path ? strdup(path) : NULL;
    a.on_disk = path && access(path, F_OK) == 0;
    snprintf(a.title, sizeof a.title, "%s", title ? title : "stdin");
    a.src = malloc(len + 1);
    if (!a.src) { free(a.path); return 1; }
    memcpy(a.src, src, len); a.src[len] = '\0'; a.srclen = len;

    if (!isatty(STDIN_FILENO)) {   /* a file was named and stdin is a pipe: read the keys elsewhere */
        const char *dev = ttyname(STDOUT_FILENO);      /* macOS cannot poll /dev/tty itself */
        int tty = dev ? open(dev, O_RDWR | O_CLOEXEC) : -1;
        if (tty < 0 || dup2(tty, STDIN_FILENO) < 0) {
            fprintf(stderr, "glance: no terminal to open %s in\n", a.title);
            free(a.src); free(a.path);
            return 1;
        }
        close(tty);
    }
    if (!enh) term_kbd_reset();    /* normalize before notcurses probes (slice-2 fix) */
    feed_open(&a.feed);
    a.nc = notcurses_init(&opts, NULL);
    if (!a.nc) { feed_close(&a.feed); free(a.src); free(a.path); return 1; }
    tty_keys_raw(a.nc, a.feed.tty >= 0 ? a.feed.tty : STDIN_FILENO);
    a.plane = notcurses_stdplane(a.nc);
    a.dark = detect_dark(a.nc);   /* terminal background polarity */
    /* CLI flag wins, else the config default, else "auto" (detected polarity). */
    a.theme = resolve_theme(theme_name ? theme_name : theme_default_name(), a.dark);
    a.dark = a.theme->dark;       /* keep dark in sync for any niche colour */
    a.pixel = notcurses_check_pixel_support(a.nc) != NCPIXEL_NONE;   /* crisp images? */
    /* Trackpad/wheel scrolling: button events carry NCKEY_SCROLL_UP/DOWN. Mice
     * are disabled again in shutdown_tui so no tracking sequences leak out. */
    notcurses_mice_enable(a.nc, NCMICE_BUTTON_EVENT);

    g_nc = a.nc;
    if (!enh) term_kbd_reset();    /* default: run in legacy keyboard mode (see above) */
    atexit(term_kbd_reset);        /* either way, restore/pop on any normal exit path */

    if (rerender(&a) != 0) { shutdown_tui(); feed_close(&a.feed); free(a.src); return 1; }
    redraw(&a);
    drain_startup_responses(a.nc);   /* discard stray terminal query replies */
    feed_throttle(&a.feed);

    /* Watch the file for external edits, and poll it alongside terminal input.
     * The watcher fd lives in the App so cross-file navigation can re-point it. */
    a.watch.kq = a.watch.dir = -1;
    a.wfd = watch_open(&a.watch, a.path);
    int infd = notcurses_inputready_fd(a.nc);

    /* Own SIGWINCH via a self-pipe polled alongside input (see on_signal). */
    int winchfd = -1, winch_wpipe = -1;
    { int wp[2];
      if (pipe(wp) == 0) {
          for (int k = 0; k < 2; k++) {
              fcntl(wp[k], F_SETFL, fcntl(wp[k], F_GETFL) | O_NONBLOCK);
              fcntl(wp[k], F_SETFD, fcntl(wp[k], F_GETFD) | FD_CLOEXEC);
          }
          winchfd = wp[0]; winch_wpipe = wp[1]; g_winch_w = wp[1];
          struct sigaction sa; memset(&sa, 0, sizeof sa);
          sa.sa_handler = on_signal; sigemptyset(&sa.sa_mask); sa.sa_flags = SA_RESTART;
          sigaction(SIGWINCH, &sa, NULL);
          struct sigaction hup;             /* notcurses cleans up after the others */
          if (sigaction(SIGHUP, NULL, &hup) == 0 && hup.sa_handler != SIG_IGN) sigaction(SIGHUP, &sa, NULL);
      } }

    int running = 1, reload = 0, stale = 0;  /* stale: the screen lags behind the state */
    long long drawn = now_ms();
    ncinput ni; uint32_t id;
    for (;;) {
        /* In this order: feed_pump may only follow "all read", then "queue empty". */
        int taken = feed_taken(&a.feed);
        while (running && (id = notcurses_get_nblock(a.nc, &ni)) != 0 && id != (uint32_t)-1) {
            running = id != NCKEY_EOF && dispatch_key(&a, id, &ni);   /* EOF repeats for ever */
            stale = 1;
        }
        if (!running || g_hangup) break;
        if (reload && taken && poll(&(struct pollfd){ .fd = a.feed.tty, .events = POLLIN }, 1, 0) == 0) {
            reload_file(&a);
            reload = 0; stale = 1;
        }

        enum { IN, TTY, WATCH, WINCH, NFDS };    /* poll skips an fd of -1 */
        struct pollfd fds[NFDS] = {
            [IN]    = { .fd = infd,                       .events = POLLIN },
            [TTY]   = { .fd = taken ? a.feed.tty : -1,    .events = POLLIN },
            [WATCH] = { .fd = a.wfd,                      .events = POLLIN },
            [WINCH] = { .fd = winchfd,                    .events = POLLIN },
        };
        /* Draw once the waiting input is consumed, or every 100 ms of a long paste. */
        if (stale && (now_ms() - drawn > 100 || (taken && poll(&fds[TTY], 1, 0) == 0))) {
            redraw(&a);
            stale = 0; drawn = now_ms();
        }
        /* While the scroll spinner is settling, poll with a short timeout so we
         * can tick its frames; otherwise block until input or a file event. */
        int timeout = -1;
        long long rem = a.spin_until_ms - now_ms();
        if (rem > 0) timeout = rem < SPIN_FRAME_MS ? (int)rem : SPIN_FRAME_MS;
        if (stale || reload || !taken) timeout = 1;
        int pr = poll(fds, NFDS, timeout);
        if (pr < 0) { if (errno == EINTR) continue; break; }
        if (pr == 0 && !stale && !reload && taken) {        /* spin-down tick: advance and redraw */
            a.spin_frame++;
            stale = 1;
        }
        if (fds[TTY].revents && feed_pump(&a.feed) != 0) break;   /* the terminal is gone */
        if (fds[WINCH].revents & POLLIN) {       /* terminal resized */
            char drainw[64]; while (read(winchfd, drainw, sizeof drainw) > 0) { }
            handle_resize(&a);
            stale = 1;
        }
        if (fds[WATCH].revents & POLLIN) {
            watch_drain(&a.watch);
            reload = 1;                          /* once the keys typed meanwhile are in */
        }
    }
    watch_close(&a.watch);
    /* Stop the handler before closing the pipe so it can't write to a reused fd. */
    signal(SIGWINCH, SIG_IGN);
    g_winch_w = -1;
    if (winchfd >= 0) close(winchfd);
    if (winch_wpipe >= 0) close(winch_wpipe);

    /* drain anything the terminal already queued so leftover bytes don't spill
     * onto the shell prompt after we exit */
    ncinput drain; uint32_t d;
    while ((d = notcurses_get_nblock(a.nc, &drain)) != 0 && d != (uint32_t)-1) { }

    if (a.mode == MODE_INSERT || a.mode == MODE_SPLIT) editor_free(&a.ed);
    free(a.pending_src);
    if (a.preview) doc_free(a.preview);
    hits_free(&a.hits);
    toc_free(&a.toc);
    doc_free(a.doc);
    shutdown_tui();
    feed_close(&a.feed);
    for (int i = 0; i < a.nbl; i++) free(a.bl[i]);
    for (int i = 0; i < a.nback; i++) free(a.back[i]);
    graph_free(&a.graph);
    vfiles_free(&a.fuzzy_files);
    free(a.fuzzy_filt);
    free(a.path);
    free(a.src);
    if (g_hangup) { signal(SIGHUP, SIG_DFL); raise(SIGHUP); }
    return 0;
}
