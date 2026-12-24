/* main.c — glance TUI entry point.
 *
 *   glance [file.md]      open a file in the Reader/Insert TUI
 *   glance file.md --ui  open a read-only native preview window
 *   cat x.md | glance     piped stdin, no file: render to stdout (a rendered cat)
 *   glance --help         full usage and key bindings
 *   glance --keys         diagnostic: print raw key events (see tui_keyprobe)
 *   glance --outline FILE  JSON heading tree   (agent-facing)
 *   glance --links FILE    JSON outbound links (agent-facing)
 *   glance --graph DIR     JSON vault link graph
 */
#include "tui.h"
#include "agent.h"
#include "json.h"
#include "limit.h"
#include "mcp.h"
#include "render.h"
#include "theme.h"
#include "export.h"
#include "preview.h"
#include "user_config.h"
#include "util.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libgen.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/stat.h>

/* Print the full usage: invocation forms, subcommands, and every key binding,
 * so `glance --help` is the single place that documents the whole program. */
static void print_help(void) {
    fputs(
"glance — a terminal Markdown reader & editor.\n"
"\n"
"USAGE\n"
"  glance [FILE]            open FILE in the TUI (a missing path starts a new,\n"
"                           empty file, created on first save)\n"
"  glance FILE --ui        open a read-only native preview window (also --ui FILE)\n"
"  cat FILE | glance        render the piped Markdown to stdout (like glance-render)\n"
"  glance --keys            diagnostic: print raw key events, Esc to quit\n"
"  glance --outline FILE    print the heading tree as JSON (--depth N, --abstract)\n"
"  glance --section F#H     print the section under heading H as JSON: its lines as\n"
"                           they are in F, their numbers and a token receipt;\n"
"                           H is its text, its slug, or its path: \"Parent > Child\"\n"
"  glance --context \"Q\" DIR  search the notes under DIR: the best passages in\n"
"                           full, the next matches in one line each (--budget N\n"
"                           caps tokens, default 1200, 0 = no cap);\n"
"                           --json gives a program every detail (default 4000)\n"
"                           Only some notes: --in FOLDER of the vault,\n"
"                           --where KEY=VALUE in the frontmatter (repeat it: all must\n"
"                           hold; a list has each of its items), --since YYYY-MM-DD\n"
"                           (frontmatter date or updated, else the file's own time)\n"
"  glance --links FILE      print the file's outbound links and embeds as JSON\n"
"  glance --backlinks N DIR notes linking to N as JSON (--context adds the line)\n"
"  glance --neighbors N DIR link-graph neighbourhood of note N (--depth H hops);\n"
"                           for both, N is a note's name or its path in DIR\n"
"  glance --since TS DIR    notes in DIR modified after Unix time TS, as JSON\n"
"  glance --graph DIR       print the vault's link graph as JSON\n"
"  glance --doctor [DIR]    vault hygiene report as JSON: oversized (>150 lines)\n"
"                           or stale (>45 days) notes, orphans, unreadable notes,\n"
"                           links, embeds and images that lead nowhere,\n"
"                           TODO:/FIXME: markers — fix what it flags;\n"
"                           exit 0 clean, 2 findings, 1 unreadable DIR\n"
"  --limit N                with --outline, --links, --backlinks, --neighbors, --since,\n"
"                           --graph and --doctor: show the first N entries, what\n"
"                           matters most first (0 = all; default: what fits in about\n"
"                           4000 tokens); a cut answer has \"total\" and \"shown\"\n"
"  In all of these DIR is read without what .gitignore lists, unless DIR is itself\n"
"  a folder it lists. The TUI shows every note.\n"
"  glance --seed [DIR]      scaffold a memory vault (a \"brain\") for the repo\n"
"                           containing DIR: additively creates memory/ at the\n"
"                           repo root (index + status/decisions/lessons/history)\n"
"                           and prints repo facts + a fill plan as JSON;\n"
"                           --doctor going clean is the done-check\n"
"  glance --create F T      create the note F (a name ending in .md) with text T, and\n"
"                           its missing folders; a file that exists is refused\n"
"  glance --edit F OP H T   edit section H of file F (OP=append|insert|replace\n"
"                           |before, T=text), saved atomically; prints the new\n"
"                           section (before = insert T just above the heading;\n"
"                           replace takes a section as --section printed it)\n"
"                           a name or heading that means several things is refused\n"
"                           with the candidates to choose from\n"
"  glance --set-frontmatter F K V   set YAML frontmatter key K to value V in F;\n"
"                           with --json V is a JSON string, number, true, false\n"
"                           or list of these: '[\"a\",\"b\"]' --json\n"
"                           --edit and --set-frontmatter take --if-rev REV, the\n"
"                           \"rev\" that --section and every write print: if the\n"
"                           note has changed since, nothing is written\n"
"  glance --export F [OUT]   export F to HTML (or PDF if OUT ends in .pdf);\n"
"                           OUT defaults to F with a .html extension\n"
"  glance mcp [--root DIR]  serve the agent-memory tools over MCP (stdio JSON-RPC);\n"
"                           they reach nothing outside DIR (default: the folder\n"
"                           glance is started in; in / it must be given)\n"
"  glance --theme NAME      open using colour theme NAME (see --list-themes)\n"
"  glance --list-themes     list the available colour themes\n"
"  glance --help            show this help\n"
"  glance --version         print the version\n"
"\n"
"  glance-render [-w WIDTH] [-l] [--theme NAME] [--html] [FILE]   render to stdout\n"
"\n"
"KEYS — Reader\n"
"  h j k l / arrows     move the cursor          g / G        top / bottom\n"
"  Alt/Ctrl + arrows    jump word left / right   Cmd + arrows / Ctrl-A / Ctrl-E  line start / end\n"
"  Ctrl-D / Ctrl-U      half page down / up      PgDn / PgUp  page down / up\n"
"  i                    insert mode (edit)       e            split: edit + preview\n"
"  t                    table of contents        / n N        search, next, prev\n"
"  v / V                select chars / lines      y            yank selection to clipboard\n"
"  Enter                open link / follow [[wikilink]] under the cursor\n"
"  - / Ctrl-O           back to the previous file (after following a link)\n"
"  b                    backlinks panel          Ctrl-G       graph explorer\n"
"  Ctrl-P               fuzzy file switcher (type to filter, Enter opens)\n"
"  T                    theme picker             ?            toggle the help legend\n"
"  u / Ctrl-R           undo / redo              Ctrl-C       quit (refuses with unsaved edits)\n"
"  Ctrl-S               save\n"
"  :w :wq :q :q!        write / quit (vi-style)\n"
"\n"
"KEYS — Insert / Split\n"
"  Esc                  back to reader           Ctrl-S       save\n"
"  Ctrl-Z / Ctrl-Y      undo / redo\n"
"  Ctrl-V               paste a clipboard image into a <name>_media/ folder\n"
"  Alt/Ctrl + arrows    jump word left / right   Cmd + arrows / Ctrl-A / Ctrl-E  line start / end\n"
"\n"
"  If Option/Cmd + arrows type letters instead of moving, your terminal doesn't\n"
"  report those modifiers in legacy mode: set `keyboard = enhanced` in\n"
"  ~/.config/glance/config (kitty keyboard protocol; check with glance --keys).\n",
        stdout);
}

/* Read a whole file into a buffer; prints an error and returns NULL on failure. */
static char *load(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    char *s = f ? read_file(f, len) : NULL;
    if (!s) perror(path);
    if (f) fclose(f);
    return s;
}

/* The commands that take arguments: how many they need, and how they are called. */
static const struct { const char *name; int need; const char *usage; } COMMANDS[] = {
    { "--outline",         1, "FILE [--depth N] [--abstract] [--limit N]" },
    { "--section",         1, "FILE[#HEADING]" },
    { "--context",         1, "QUESTION [DIR] [--budget N] [--json] [--in FOLDER] [--where KEY=VALUE]... [--since DATE]" },
    { "--links",           1, "FILE [--limit N]" },
    { "--backlinks",       2, "NOTE DIR [--context] [--limit N]" },
    { "--neighbors",       2, "NOTE DIR [--depth N] [--limit N]" },
    { "--since",           2, "UNIX_TIME DIR [--limit N]" },
    { "--graph",           1, "DIR [--limit N]" },
    { "--doctor",          0, "[DIR] [--limit N]" },
    { "--seed",            0, "[DIR]" },
    { "--create",          2, "FILE TEXT" },
    { "--edit",            4, "FILE append|insert|replace|before HEADING TEXT [--if-rev REV]" },
    { "--set-frontmatter", 3, "FILE KEY VALUE [--json] [--if-rev REV]" },
    { "--export",          1, "FILE [OUT]" },
    { "--theme",           1, "NAME [FILE]" },
    { "--ui",              0, "FILE" },
};

/* Print how the command is called; returns 2, the exit status of a usage error. */
static int usage(const char *command) {
    for (size_t i = 0; i < sizeof COMMANDS / sizeof *COMMANDS; i++)
        if (!strcmp(command, COMMANDS[i].name))
            fprintf(stderr, "usage: glance %s %s\n", command, COMMANDS[i].usage);
    return 2;
}

/* Say that `arg` means nothing here; returns 2. */
static int unknown(const char *arg) {
    fprintf(stderr, "glance: unknown option %s (see glance --help)\n", arg);
    return 2;
}

/* Is argv[1], which starts with a dash, a command with all the arguments it needs?
 * Without this a mistyped command would open the TUI on a file of that name.
 * Returns 0, or 2 after saying what is wrong. */
static int check_command(int argc, char **argv) {
    for (size_t i = 0; i < sizeof COMMANDS / sizeof *COMMANDS; i++)
        if (!strcmp(argv[1], COMMANDS[i].name)) return argc - 2 < COMMANDS[i].need ? usage(argv[1]) : 0;
    return unknown(argv[1]);
}

/* Read the whole of `text` as a number of at least `least` into *out. Returns 0, or
 * -1 after naming `what` on stderr. */
static int number(const char *what, const char *text, long least, long *out) {
    char *end = NULL;
    errno = 0;
    *out = text ? strtol(text, &end, 10) : 0;
    if (text && *text && !*end && !errno && *out >= least) return 0;
    fprintf(stderr, "glance: %s needs a whole number%s, not %s\n", what,
            least == 0 ? ", 0 or more" : "", text && *text ? text : "nothing");
    return -1;
}

/* Take the value of `option`, given once and not left out, into *out. Returns 0, or -1
 * after saying what is wrong. */
static int text(const char *option, const char *value, const char **out) {
    if (value && !*out) { *out = value; return 0; }
    fprintf(stderr, "glance: %s %s\n", option, value ? "is given twice" : "needs a value");
    return -1;
}

/* Read what may follow the arguments of a write, from argv[i] on: --if-rev REV, and --json
 * where `json` is not NULL. Returns 0, or -1 after saying what is wrong: a guard that was
 * mistyped must not be a guard that is not there. */
static int write_options(int argc, char **argv, int i, const char **if_rev, int *json) {
    for (; i < argc; i++) {
        if (json && !strcmp(argv[i], "--json")) *json = 1;
        else if (strcmp(argv[i], "--if-rev")) { unknown(argv[i]); return -1; }
        else if (!(*if_rev = argv[++i])) { usage(argv[1]); return -1; }
    }
    return 0;
}

/* Read the option at argv[*i], which can only be --limit N, into *limit and step over its
 * number. Returns 0, or 2 after saying what is wrong. */
static int limit_option(char **argv, int *i, long *limit) {
    if (strcmp(argv[*i], "--limit")) return unknown(argv[*i]);
    return number("--limit", argv[++*i], 0, limit) != 0 ? 2 : 0;
}

/* A --depth value, cut to what an int holds. */
static int as_depth(long n) { return n > INT_MAX ? INT_MAX : (int)n; }

/* Run --context QUERY [DIR] with its options, from argv[3] on. Returns the exit status. */
static int context_command(int argc, char **argv) {
    const char *dir = ".";
    long budget = -1;
    int json = 0, rc = 0;
    NoteFilter only = { .where = calloc((size_t)argc, sizeof *only.where) };
    if (!only.where) { fputs("glance: out of memory\n", stderr); return 1; }
    for (int i = 3; i < argc && !rc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--json")) json = 1;
        else if (!strcmp(a, "--in"))     rc = text(a, argv[++i], &only.in);
        else if (!strcmp(a, "--since"))  rc = text(a, argv[++i], &only.since);
        else if (!strcmp(a, "--where"))  rc = text(a, argv[++i], &only.where[only.nwhere++]);
        else if (!strcmp(a, "--budget")) rc = number(a, argv[++i], 0, &budget);
        else if (a[0] == '-') rc = unknown(a);
        else dir = a;
    }
    if (budget < 0) budget = json ? CONTEXT_DEFAULT_BUDGET_JSON : CONTEXT_DEFAULT_BUDGET;
    rc = rc ? 2 : agent_context(dir, argv[2], (size_t)budget, &only, json);
    free(only.where);
    return rc;
}

/* Where the anchor of a --section FILE#HEADING argument starts, or NULL if it is all
 * a file name. Both may hold a '#': the file is the shortest part that exists. */
static char *find_anchor(char *arg) {
    if (access(arg, F_OK) == 0) return NULL;
    for (char *hash = strchr(arg, '#'); hash; hash = strchr(hash + 1, '#')) {
        *hash = '\0';
        int found = access(arg, F_OK) == 0;
        *hash = '#';
        if (found) return hash;
    }
    return strchr(arg, '#');
}

/* Remove "--theme NAME" from argv if present and return NAME, else NULL, so the
 * rest of the argument handling stays positional. */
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

/* Load a file (or stdin) and run the TUI on it. The status-bar title is the
 * file's base name, or "stdin". Non-interactive subcommands print JSON & exit. */
int main(int argc, char **argv) {
    const char *theme_name = pull_theme(&argc, argv);
    if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
        print_help();
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--version")) {
        puts("glance " GLANCE_VERSION);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--list-themes")) {
        user_config_load();               /* so custom themes show too */
        for (int i = 0; i < theme_count(); i++) printf("%s\n", theme_at(i)->name);
        return 0;
    }
    if (argc > 1 && (!strcmp(argv[1], "-k") || !strcmp(argv[1], "--keys")))
        return tui_keyprobe();
    if (argc > 1 && !strcmp(argv[1], "mcp")) {
        if (argc == 2) return mcp_serve(NULL);
        if (argc == 4 && !strcmp(argv[2], "--root")) return mcp_serve(argv[3]);
        fputs("usage: glance mcp [--root DIR]\n", stderr);
        return 2;
    }
    if (argc > 1 && argv[1][0] == '-' && check_command(argc, argv) != 0) return 2;
    if (argc > 2 && !strcmp(argv[1], "--outline")) {
        /* glance --outline FILE [--depth N] [--abstract] [--limit N] */
        const char *fpath = argv[2];
        long depth = 0, limit = LIMIT_DEFAULT;
        int abstract = 0;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--abstract")) abstract = 1;
            else if (!strcmp(argv[i], "--depth")) { if (number("--depth", argv[++i], 0, &depth) != 0) return 2; }
            else if (limit_option(argv, &i, &limit) != 0) return 2;
        }
        size_t l; char *s = load(fpath, &l);
        if (!s) return 1;
        agent_outline_ex(s, l, as_depth(depth), abstract, limit);
        free(s);
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "--neighbors")) {
        /* glance --neighbors "Note" DIR [--depth N] [--limit N] */
        const char *note = argv[2], *dir = argv[3];
        long depth = 1, limit = LIMIT_DEFAULT;
        for (int i = 4; i < argc; i++) {
            if (!strcmp(argv[i], "--depth")) { if (number("--depth", argv[++i], 0, &depth) != 0) return 2; }
            else if (limit_option(argv, &i, &limit) != 0) return 2;
        }
        return agent_neighbors(dir, note, as_depth(depth), limit);
    }
    if (argc > 2 && !strcmp(argv[1], "--links")) {
        /* glance --links FILE [--limit N] */
        long limit = LIMIT_DEFAULT;
        for (int i = 3; i < argc; i++) if (limit_option(argv, &i, &limit) != 0) return 2;
        size_t l; char *s = load(argv[2], &l);
        if (!s) return 1;
        agent_links(s, l, limit);
        free(s);
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "--backlinks")) {
        /* glance --backlinks "Note" DIR [--context] [--limit N] */
        const char *note = argv[2], *dir = argv[3];
        int want_context = 0;
        long limit = LIMIT_DEFAULT;
        for (int i = 4; i < argc; i++) {
            if (!strcmp(argv[i], "--context")) want_context = 1;
            else if (limit_option(argv, &i, &limit) != 0) return 2;
        }
        return agent_backlinks(dir, note, want_context, limit);
    }
    if (argc > 3 && !strcmp(argv[1], "--since")) {
        /* glance --since TIMESTAMP DIR [--limit N] */
        long ts, limit = LIMIT_DEFAULT;
        if (number("--since", argv[2], LONG_MIN, &ts) != 0) return 2;
        for (int i = 4; i < argc; i++) if (limit_option(argv, &i, &limit) != 0) return 2;
        return agent_since(argv[3], ts, limit);
    }
    if (argc > 3 && !strcmp(argv[1], "--create")) {
        /* glance --create FILE "text" */
        return argc > 4 ? unknown(argv[4]) : agent_create(argv[2], argv[3]);
    }
    if (argc > 5 && !strcmp(argv[1], "--edit")) {
        /* glance --edit FILE OP "Heading" "text" [--if-rev REV]  (OP = append|insert|replace|before) */
        const char *if_rev = NULL;
        if (write_options(argc, argv, 6, &if_rev, NULL) != 0) return 2;
        const char *file = argv[2], *opname = argv[3], *anchor = argv[4], *text = argv[5];
        int op;
        if (!strcmp(opname, "append")) op = 0;
        else if (!strcmp(opname, "insert")) op = 1;
        else if (!strcmp(opname, "replace")) op = 2;
        else if (!strcmp(opname, "before")) op = 3;
        else { fprintf(stderr, "glance --edit: OP must be append, insert, replace, or before\n"); return 2; }
        return agent_edit(file, anchor, op, text, if_rev);
    }
    if (argc > 4 && !strcmp(argv[1], "--set-frontmatter")) {
        /* glance --set-frontmatter FILE KEY VALUE [--json] [--if-rev REV] */
        const char *if_rev = NULL;
        int is_json = 0;
        if (write_options(argc, argv, 5, &if_rev, &is_json) != 0) return 2;
        Json text = { .type = JSON_STR, .str = argv[4] }, *read = is_json ? json_parse(argv[4]) : NULL;
        if (is_json && !read) { fprintf(stderr, "glance: --json needs a JSON value, not %s\n", argv[4]); return 2; }
        int rc = agent_frontmatter(argv[2], argv[3], is_json ? read : &text, if_rev);
        json_free(read);
        return rc;
    }
    if (argc > 2 && !strcmp(argv[1], "--export")) {
        /* glance --export FILE [OUT]; OUT extension picks HTML/PDF, default .html */
        const char *in = argv[2];
        char outbuf[1100];
        const char *out = (argc > 3) ? argv[3] : NULL;
        if (!out) {                          /* default OUT = FILE with .html */
            char tmp[1024]; snprintf(tmp, sizeof tmp, "%s", in);
            char *dot = strrchr(tmp, '.'), *slash = strrchr(tmp, '/');
            if (dot && (!slash || dot > slash)) *dot = '\0';   /* drop the extension */
            snprintf(outbuf, sizeof outbuf, "%s.html", tmp);
            out = outbuf;
        }
        return export_file(in, out, user_theme(theme_name, 1));
    }
    if (argc > 2 && !strcmp(argv[1], "--graph")) {
        /* glance --graph DIR [--limit N] */
        long limit = LIMIT_DEFAULT;
        for (int i = 3; i < argc; i++) if (limit_option(argv, &i, &limit) != 0) return 2;
        return agent_graph(argv[2], limit);
    }
    if (argc > 1 && !strcmp(argv[1], "--doctor")) {
        /* glance --doctor [DIR] [--limit N] — vault hygiene report; DIR defaults to ".". */
        int i = argc > 2 && argv[2][0] != '-' ? 3 : 2;
        const char *dir = i == 3 ? argv[2] : ".";
        long limit = LIMIT_DEFAULT;
        for (; i < argc; i++) if (limit_option(argv, &i, &limit) != 0) return 2;
        return agent_doctor(dir, (long)time(NULL), limit);
    }
    if (argc > 1 && !strcmp(argv[1], "--seed")) {
        /* glance --seed [DIR] — scaffold a brain for the repo containing DIR. */
        return agent_seed(argc > 2 ? argv[2] : ".", (long)time(NULL));
    }
    if (argc > 2 && !strcmp(argv[1], "--section")) {
        /* Argument is "FILE#anchor"; a bare "FILE" selects the whole document. */
        char *hash = find_anchor(argv[2]);
        const char *anchor = hash ? hash + 1 : NULL;
        if (hash) *hash = '\0';
        size_t l; char *s = load(argv[2], &l);
        if (!s) return 1;
        int rc = agent_section(s, l, anchor);
        free(s);
        return rc;
    }
    if (argc > 2 && !strcmp(argv[1], "--context")) {
        /* glance --context "QUERY" [DIR] [--budget N] [--json] and filters; DIR = ".". */
        return context_command(argc, argv);
    }

    const char *preview_path = NULL;
    int ui = preview_args(argc, argv, &preview_path);
    if (ui < 0) {
        fprintf(stderr, "usage: glance FILE --ui [--theme NAME] (macOS and Linux)\n");
        return 2;
    }
    if (ui) return preview_open(preview_path, theme_name);
    if (argc > 2 && argv[2][0] == '-') return !strcmp(argv[2], "--theme") ? usage(argv[2]) : unknown(argv[2]);

    /* Piped stdin with no file argument: act as a filter — render the document
     * to stdout, like glance-render — instead of opening the TUI. A pipe can't
     * drive the interactive UI, and `cat notes.md | glance` should read as a
     * rendered `cat`. A file argument still opens the TUI. */
    if (argc <= 1 && !isatty(STDIN_FILENO)) {
        size_t slen = 0;
        char *ssrc = read_file(stdin, &slen);
        if (!ssrc) { fprintf(stderr, "read failed\n"); return 1; }
        struct winsize ws;
        int width = (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0)
                        ? ws.ws_col : 80;
        /* a pipe can't report the terminal's polarity: dark */
        Doc *doc = render_doc_themed(ssrc, slen, width, user_theme(theme_name, 1), NULL);
        free(ssrc);
        if (!doc) { fprintf(stderr, "render failed\n"); return 1; }
        char *out = doc_to_ansi(doc);
        doc_free(doc);
        if (!out) { fprintf(stderr, "serialize failed\n"); return 1; }
        fputs(out, stdout);
        free(out);
        return 0;
    }

    char title[256] = "stdin";
    const char *path = argc > 1 ? argv[1] : NULL;
    char *src = NULL;
    size_t len = 0;

    if (path) {
        char tmp[1024];
        snprintf(tmp, sizeof tmp, "%s", path);
        snprintf(title, sizeof title, "%s", basename(tmp));
        /* A missing path is not an error: open an empty buffer and keep the name, so
         * the first :w / Ctrl-S creates the file (like vim). Any other failure
         * (permissions, a directory) is fatal. */
        struct stat st;
        if (stat(path, &st) != 0 && errno == ENOENT) src = calloc(1, 1);
        else if (!(src = load(path, &len))) return 1;
    } else src = read_file(stdin, &len);
    if (!src) { fprintf(stderr, "read failed\n"); return 1; }

    int rc = tui_run(src, len, path, title, theme_name);
    free(src);
    return rc;
}
