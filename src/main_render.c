/* main_render.c — the render-only CLI: turn a Markdown file (or stdin) into
 * ANSI for the terminal, or a self-contained HTML page, on stdout. It exercises
 * the renderer and the HTML sink in isolation, independent of the TUI.
 *
 *   glance-render [-w WIDTH] [-l] [--theme NAME] [--html] [file.md]
 *     -w WIDTH      wrap width (default: terminal width, or 80; ANSI only)
 *     -l            light theme (shortcut for --theme auto-light)
 *     --theme NAME  named colour theme (dracula, nord, …); default auto
 *     --html        emit a self-contained themed HTML page instead of ANSI
 */
#include "render.h"
#include "doc_html.h"
#include "html_images.h"
#include "theme.h"
#include "user_config.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <libgen.h>
#include <limits.h>
#include <sys/ioctl.h>

/* Width of the controlling terminal, or 80 when it can't be determined. */
static int term_width(void) {
    struct winsize ws;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0)
        return ws.ws_col;
    return 80;
}

/* Remove "--theme NAME" from argv (returns NAME or NULL) so getopt sees only its
 * own short flags. */
static const char *pull_theme(int *argc, char **argv) {
    for (int i = 1; i + 1 < *argc; i++) {
        if (!strcmp(argv[i], "--theme")) {
            const char *val = argv[i + 1];
            for (int j = i; j + 2 < *argc; j++) argv[j] = argv[j + 2];
            argv[*argc -= 2] = NULL;
            return val;
        }
    }
    return NULL;
}

/* Remove a bare flag like "--html" from argv; returns 1 if it was present. */
static int pull_flag(int *argc, char **argv, const char *flag) {
    for (int i = 1; i < *argc; i++) {
        if (!strcmp(argv[i], flag)) {
            for (int j = i; j + 1 < *argc; j++) argv[j] = argv[j + 1];
            (*argc)--;
            return 1;
        }
    }
    return 0;
}

/* Print the finished text; returns the exit status, 1 when not all of it was written. */
static int put_out(const char *text) {
    if (fputs(text, stdout) >= 0 && fflush(stdout) == 0) return 0;
    perror("glance-render: write failed");
    return 1;
}

/* Parse flags, render the input Markdown, and print the ANSI to stdout. */
int main(int argc, char **argv) {
    const char *theme_name = pull_theme(&argc, argv);
    int as_html = pull_flag(&argc, argv, "--html");
    int width = 0, dark = 1, opt;
    char *end;
    while ((opt = getopt(argc, argv, "w:lh")) != -1) {
        switch (opt) {
            case 'w': {
                long w = strtol(optarg, &end, 10);
                if (!*optarg || *end || w < 0) { fprintf(stderr, "%s: -w needs a whole number, not %s\n", argv[0], optarg); return 2; }
                width = w > INT_MAX ? INT_MAX : (int)w;
                break;
            }
            case 'l': dark = 0; break;
            case 'h':
                printf("usage: %s [-w width] [-l] [--theme name] [--html] [file.md]\n"
                       "  -w WIDTH  wrap width (default: terminal width, or 80)\n"
                       "  -l        light theme (default: dark)\n"
                       "  --html    emit a self-contained themed HTML page (not ANSI)\n"
                       "  reads stdin when no file is given; writes to stdout.\n"
                       "  for the interactive TUI and full key list, run: glance --help\n",
                       argv[0]);
                return 0;
            default:
                fprintf(stderr, "usage: %s [-w width] [-l] [--theme name] [--html] [file.md]\n", argv[0]);
                return 2;
        }
    }
    if (width <= 0) width = term_width();
    /* -l → auto-light; unknown → auto. A page looks like `glance --export`, in the
     * configured default theme; ANSI output stays on auto unless a theme is named. */
    const Theme *theme = user_theme(theme_name ? theme_name : as_html && dark ? NULL : "auto", dark);

    FILE *f = stdin;
    char dirbuf[4096]; const char *base = NULL;
    if (optind < argc) {
        f = fopen(argv[optind], "rb");
        if (!f) { perror(argv[optind]); return 1; }
        snprintf(dirbuf, sizeof dirbuf, "%s", argv[optind]);
        base = dirname(dirbuf);   /* resolve relative image paths */
    }

    size_t len = 0;
    char *src = read_file(f, &len);
    if (!src || ferror(f)) { perror(optind < argc ? argv[optind] : "stdin"); free(src); return 1; }
    if (f != stdin) fclose(f);

    if (as_html) {
        char tbuf[256]; const char *title = "glance";
        if (optind < argc) {
            char nb[1024]; snprintf(nb, sizeof nb, "%s", argv[optind]);
            snprintf(tbuf, sizeof tbuf, "%s", basename(nb));
            title = tbuf;
        }
        char *html = md_to_html(src, len, theme, title);
        free(src);
        if (html) html = html_embed_images(html, base);
        if (!html) { fprintf(stderr, "html render failed\n"); return 1; }
        int rc = put_out(html);
        free(html);
        return rc;
    }

    Doc *doc = render_doc_themed(src, len, width, theme, base);
    free(src);
    if (!doc) { fprintf(stderr, "render failed\n"); return 1; }

    char *out = doc_to_ansi(doc);
    doc_free(doc);
    if (!out) { fprintf(stderr, "serialize failed\n"); return 1; }

    int rc = put_out(out);
    free(out);
    return rc;
}
