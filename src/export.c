/* export.c — export a Markdown file to HTML or PDF.
 *
 * HTML is produced in-process by the doc_html sink. PDF is best-effort: we
 * write the HTML to a temp folder and hand it to the first HTML->PDF converter we
 * can find on the system, spawned with an argv vector (never a shell), so a
 * path with shell metacharacters cannot inject a command. */
#include "export.h"
#include "doc_html.h"
#include "html_images.h"
#include "util.h"
#include "fs_save.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <libgen.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <signal.h>

int export_wants_pdf(const char *out) {
    if (!out) return 0;
    size_t n = strlen(out);
    return n >= 4 && strcasecmp(out + n - 4, ".pdf") == 0;
}

/* Is `cmd` an executable we can run? Absolute/relative paths are checked
 * directly; a bare name is searched on PATH. */
static int have_cmd(const char *cmd) {
    if (strchr(cmd, '/')) return access(cmd, X_OK) == 0;
    const char *path = getenv("PATH");
    if (!path) return 0;
    char buf[4096];
    while (*path) {
        const char *colon = strchr(path, ':');
        size_t n = colon ? (size_t)(colon - path) : strlen(path);
        if (n && n + 1 + strlen(cmd) + 1 < sizeof buf) {
            memcpy(buf, path, n);
            buf[n] = '/';
            snprintf(buf + n + 1, sizeof buf - n - 1, "%s", cmd);
            if (access(buf, X_OK) == 0) return 1;
        }
        if (!colon) break;
        path = colon + 1;
    }
    return 0;
}

/* Start argv with its output thrown away; returns its pid, or -1. */
static pid_t spawn_quiet(char *const argv[]) {
    pid_t pid = fork();
    if (pid == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) { dup2(dn, 1); dup2(dn, 2); close(dn); }
        execvp(argv[0], argv);
        _exit(127);
    }
    return pid;
}

/* Recursively remove a directory we created. The path is always our own mkdtemp
 * result, so the argv `rm -rf` is safe. */
static void rmrf(const char *dir) {
    char *argv[] = { "rm", "-rf", "--", (char *)dir, NULL };
    pid_t pid = spawn_quiet(argv);
    if (pid > 0) waitpid(pid, NULL, 0);
}

/* The size of the PDF at `path` when it is whole, or 0: it starts with the "%PDF"
 * signature and its last kilobyte holds the end marker, so neither an empty file
 * nor one still being written counts. */
static long pdf_size(const char *path) {
    char head[4] = {0}, tail[1025];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = fread(head, 1, sizeof head, f), n = 0;
    long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : 0;
    if (size > 0 && fseek(f, size > 1024 ? size - 1024 : 0, SEEK_SET) == 0) n = fread(tail, 1, 1024, f);
    fclose(f);
    if (got != 4 || memcmp(head, "%PDF", 4) != 0) return 0;
    for (size_t i = 0; i + 5 <= n; i++) if (!memcmp(tail + i, "%%EOF", 5)) return size;
    return 0;
}

/* Spawn argv and wait up to `timeout_s` for a whole PDF at `out`, which does not
 * exist yet. Returns 0 if there is one afterwards. Polling rather than a plain wait
 * is deliberate: headless Chrome writes the PDF promptly but can linger for tens of
 * seconds before exiting, so we stop as soon as the file is whole and has stopped
 * growing, and kill a lingering child; a genuinely stuck converter can't hang glance
 * forever either. Converters that exit promptly (weasyprint/wkhtmltopdf) are reaped
 * on the next poll. */
static int run_to_pdf(char *const argv[], const char *out, int timeout_s) {
    unlink(out);                                       /* what an earlier converter left */
    pid_t pid = spawn_quiet(argv);
    if (pid < 0) return 1;
    int reaped = 0;
    long last = 0;
    for (int i = 0; i < timeout_s * 5; i++) {          /* poll every 200ms */
        if (waitpid(pid, NULL, WNOHANG) == pid) { reaped = 1; break; }
        long size = pdf_size(out);
        if (size > 0 && size == last) break;
        last = size;
        usleep(200000);
    }
    if (!reaped) { kill(pid, SIGKILL); waitpid(pid, NULL, 0); }
    return pdf_size(out) > 0 ? 0 : 1;
}

/* Convert the HTML at `html_path` to a PDF at `out`, trying known converters in
 * turn. Returns 0 only when `out` is genuinely a PDF afterwards (validated by
 * run_to_pdf), so a converter that exits without producing one — e.g. headless
 * Chrome silently attaching to a running profile — is not mistaken for success. */
static int html_to_pdf(const char *html_path, const char *out) {
    /* weasyprint <in.html> <out.pdf> */
    if (have_cmd("weasyprint")) {
        char *argv[] = { "weasyprint", (char *)html_path, (char *)out, NULL };
        if (run_to_pdf(argv, out, 30) == 0) return 0;
    }
    /* wkhtmltopdf -q <in.html> <out.pdf> */
    if (have_cmd("wkhtmltopdf")) {
        char *argv[] = { "wkhtmltopdf", "-q", (char *)html_path, (char *)out, NULL };
        if (run_to_pdf(argv, out, 30) == 0) return 0;
    }
    /* Headless Chrome / Chromium: --print-to-pdf=<out> <in.html>. A dedicated,
     * throwaway --user-data-dir is essential: without it, when the user already
     * has Chrome open, the new process attaches to that profile and the headless
     * print silently no-ops (the cause behind "the PDF stayed HTML"). */
    static const char *chromes[] = {
        "google-chrome", "google-chrome-stable", "chromium", "chromium-browser",
        "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
        "/Applications/Chromium.app/Contents/MacOS/Chromium",
    };
    char profile[] = "/tmp/glance-chrome-XXXXXX";
    char *prof = mkdtemp(profile);
    int ok = 0;
    for (size_t i = 0; i < sizeof chromes / sizeof chromes[0] && !ok; i++) {
        if (!have_cmd(chromes[i])) continue;
        char pflag[4400], uflag[4400];
        snprintf(pflag, sizeof pflag, "--print-to-pdf=%s", out);
        snprintf(uflag, sizeof uflag, "--user-data-dir=%s", prof ? prof : "/tmp/glance-chrome");
        char *argv[] = { (char *)chromes[i], "--headless=new", "--disable-gpu",
                         "--no-first-run", "--no-default-browser-check",
                         "--no-pdf-header-footer", uflag, pflag, (char *)html_path, NULL };
        ok = (run_to_pdf(argv, out, 30) == 0);
    }
    if (prof) rmrf(prof);
    return ok ? 0 : 1;
}

/* Do both paths name the same existing file? */
static int same_file(const char *a, const char *b) {
    struct stat x, y;
    return stat(a, &x) == 0 && stat(b, &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

/* Write a finished page or PDF to `out` and say so, unless that is the note it was
 * made from. Returns 0 on success. */
static int put_output(const char *in, const char *out, const char *data, size_t len) {
    if (same_file(in, out)) {
        fprintf(stderr, "%s: not written, it is the note itself; name another output file\n", out);
        return 1;
    }
    if (atomic_write(out, data, len) != 0) {
        fprintf(stderr, "%s: write failed: %s\n", out, strerror(errno));
        return 1;
    }
    fprintf(stderr, "wrote %s\n", out);
    return 0;
}

/* Convert `html` to PDF in a fresh folder beside `out`, away from any file of the
 * person's, and return the PDF's bytes (owned; *len gets the count), or NULL. The
 * folder is beside `out` because a sandboxed converter may not see /tmp. */
static char *make_pdf(const char *html, const char *out, size_t *len) {
    char beside[4096], stage[4200], page[4300], pdf[4300];
    snprintf(beside, sizeof beside, "%s", out);
    const char *dir = dirname(beside);
    /* "./" keeps a folder that starts with a dash from reading as an option */
    snprintf(stage, sizeof stage, "%s%s/glance-export-XXXXXX", dir[0] == '-' ? "./" : "", dir);
    if (!mkdtemp(stage)) return NULL;
    snprintf(page, sizeof page, "%s/page.html", stage);
    snprintf(pdf, sizeof pdf, "%s/page.pdf", stage);

    char *data = NULL;
    FILE *f = atomic_write(page, html, strlen(html)) == 0 && html_to_pdf(page, pdf) == 0 ? fopen(pdf, "rb") : NULL;
    if (f) { data = read_file(f, len); fclose(f); }
    rmrf(stage);
    return data;
}

int export_file(const char *in, const char *out, const Theme *theme) {
    FILE *f = fopen(in, "rb");
    size_t len; char *src = f ? read_file(f, &len) : NULL;
    int unread = !src || ferror(f);                    /* a folder opens, but does not read */
    if (unread) perror(in);
    if (f) fclose(f);
    if (unread) { free(src); return 1; }

    char nb[1024]; snprintf(nb, sizeof nb, "%s", in);
    char *html = md_to_html(src, len, theme, basename(nb));
    free(src);
    char dir[4096]; snprintf(dir, sizeof dir, "%s", in);
    if (html) html = html_embed_images(html, dirname(dir));
    if (!html) { fprintf(stderr, "html render failed\n"); return 1; }

    int rc = 1;
    size_t pdf_len = 0;
    char *pdf = NULL;
    if (!export_wants_pdf(out)) {
        rc = put_output(in, out, html, strlen(html));
    } else if ((pdf = make_pdf(html, out, &pdf_len))) {
        rc = put_output(in, out, pdf, pdf_len);
    } else {
        /* Fall back to a sibling .html so the export is never empty-handed. */
        char alt[4200];
        snprintf(alt, sizeof alt, "%s.html", out);
        fprintf(stderr, "could not produce a PDF (no working converter — install "
                        "weasyprint / wkhtmltopdf, or close other Chrome windows); "
                        "writing HTML instead.\n");
        put_output(in, alt, html, strlen(html));
    }
    free(pdf);
    free(html);
    return rc;
}
