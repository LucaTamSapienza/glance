/* vault.c — the files of a vault and the links in them, via md4c (Markdown links + wikilinks). */
#include "vault.h"
#include "ignore.h"
#include "util.h"

#include <ctype.h>
#include <md4c.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

int vault_decode(const char *t, char *out, size_t cap) {
    int changed = 0;
    size_t o = 0;
    for (; *t && o + 1 < cap; t++) {
        char hex[3] = { t[1], t[1] ? t[2] : '\0', '\0' };
        if (*t == '%' && isxdigit((unsigned char)hex[0]) && isxdigit((unsigned char)hex[1]) && strcmp(hex, "00")) {
            out[o++] = (char)strtol(hex, NULL, 16);
            t += 2;
            changed = 1;
        } else out[o++] = *t;
    }
    out[o] = '\0';
    return changed && !*t;
}

char *vault_read(const char *root, const char *rel, size_t *len) {
    char path[8192];
    snprintf(path, sizeof path, "%s%s%s", root ? root : "", root ? "/" : "", rel);
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *s = read_file(f, len);
    fclose(f);
    return s;
}

/* Append a link (copying len bytes of target), growing the array as needed. */
static void vlinks_push(VLinks *l, const char *target, size_t len, int wiki, int embed) {
    if (l->n == l->cap) {
        int nc = l->cap ? l->cap * 2 : 16;
        VLink *p = realloc(l->v, nc * sizeof(VLink));
        if (!p) return;
        l->v = p; l->cap = nc;
    }
    char *t = malloc(len + 1);
    if (!t) return;
    memcpy(t, target, len); t[len] = '\0';
    l->v[l->n++] = (VLink){ t, wiki, embed };
}

/* No-op md4c callbacks: scanning for wikilinks only cares about span-enter
 * events, so block, span-leave, and text events are intentionally discarded. */
static int ignore_block(MD_BLOCKTYPE t, void *d, void *u) { (void)t; (void)d; (void)u; return 0; }
static int ignore_span(MD_SPANTYPE t, void *d, void *u)   { (void)t; (void)d; (void)u; return 0; }
static int ignore_text(MD_TEXTTYPE t, const MD_CHAR *x, MD_SIZE s, void *u) {
    (void)t; (void)x; (void)s; (void)u; return 0;
}

void vlinks_free(VLinks *out) {
    for (int i = 0; i < out->n; i++) free(out->v[i].target);
    free(out->v);
    out->v = NULL; out->n = out->cap = 0;
}

/* A parser with the callbacks of a pass that skips what it does not name. */
static MD_PARSER pass(unsigned flags) {
    return (MD_PARSER){ .flags = flags, .enter_block = ignore_block, .leave_block = ignore_block,
                        .enter_span = ignore_span, .leave_span = ignore_span, .text = ignore_text };
}

/* ---- links and embeds ------------------------------------------------------ */

/* md4c reads ![[x]] as plain text. It is parsed from a copy in which the '!' of each embed
 * is a comma: what is left is a wikilink, at the same offsets, and code stays code. */
#define EMBED_MARK ','

/* Whether an ![[embed]] starts at src[i]. ![[1] a](x.png) and ![[a]](x.png) are images whose
 * alt text has brackets, and \![[x]] is a link after an exclamation mark. */
static int embed_at(const char *src, size_t len, size_t i) {
    if (len - i < 6 || memcmp(src + i, "![[", 3)) return 0;
    size_t slashes = 0, e = i + 3;
    while (slashes < i && src[i - slashes - 1] == '\\') slashes++;
    while (e < len && !strchr("[]\n", src[e])) e++;
    return slashes % 2 == 0 && len - e >= 2 && src[e] == ']' && src[e+1] == ']' &&
           (e + 2 == len || src[e+2] != '(');
}

/* One pass over the links of a note: collecting them all, or looking for the k-th. */
typedef struct {
    const char *src, *copy;   /* the note, and the copy md4c reads (src itself without embeds) */
    size_t len, seen;         /* length of both, and the end of the last text */
    VLinks *out;              /* where the links go, or NULL */
    int left, open;           /* links before the wanted one; spans open inside it, itself included */
    size_t pos;               /* where the wanted one is */
} LinkPass;

/* Offset of `p` in the note, or VAULT_NO_POS when md4c made the text up. */
static size_t src_pos(const LinkPass *s, const char *p) {
    return p >= s->copy && p < s->copy + s->len ? (size_t)(p - s->copy) : VAULT_NO_POS;
}

/* md4c span callback: a link, an image or an embed is collected, or counted down to the
 * wanted one. */
static int link_enter(MD_SPANTYPE type, void *detail, void *ud) {
    LinkPass *s = ud;
    int wiki = type == MD_SPAN_WIKILINK, embed = type == MD_SPAN_IMG;
    const MD_ATTRIBUTE *to = type == MD_SPAN_A ? &((MD_SPAN_A_DETAIL *)detail)->href
                           : embed ? &((MD_SPAN_IMG_DETAIL *)detail)->src
                           : wiki ? &((MD_SPAN_WIKILINK_DETAIL *)detail)->target : NULL;
    size_t n = to ? to->size : 0;
    const char *bar = wiki && n ? memchr(to->text, '|', n) : NULL;   /* [[x\|y]], in a table */
    if (bar) n = (size_t)(bar - to->text);
    if (embed && n > 5 && !strncasecmp(to->text, "data:", 5)) n = 0;   /* the picture itself */
    if (s->open) s->open++;
    if (!n) return 0;
    if (wiki && s->seen) embed = s->copy[s->seen-1] != s->src[s->seen-1];
    size_t pos = src_pos(s, to->text);
    if (s->out) vlinks_push(s->out, pos == VAULT_NO_POS ? to->text : s->src + pos, n, wiki, embed);
    else if (s->left-- == 0) { s->pos = pos; s->open = 1; }
    return 0;
}

/* md4c span callback: past the end of the link, text is no longer its own. */
static int link_leave(MD_SPANTYPE type, void *detail, void *ud) {
    LinkPass *s = ud;
    if (s->open) s->open--;
    return 0;
}

/* md4c text callback: the first text inside the link says where the link is, which its
 * target does not when it stands in a reference definition elsewhere. */
static int link_text(MD_TEXTTYPE type, const MD_CHAR *t, MD_SIZE size, void *ud) {
    LinkPass *s = ud;
    size_t pos = src_pos(s, t);
    if (pos == VAULT_NO_POS) return 0;
    s->seen = pos + size;
    if (s->open) { s->pos = pos; s->open = 0; }
    return 0;
}

/* Run the pass `s` over `src`. */
static void link_pass(const char *src, size_t len, LinkPass *s) {
    char *copy = NULL;
    for (size_t i = 0; i < len; i++) {
        if (src[i] != '!' || !embed_at(src, len, i)) continue;
        if (!copy && !(copy = malloc(len))) break;
        if (!s->copy) s->copy = memcpy(copy, src, len);
        copy[i] = EMBED_MARK;
    }
    s->src = src; s->len = len;
    if (!copy) s->copy = src;
    MD_PARSER p = pass(MD_DIALECT_GITHUB | MD_FLAG_WIKILINKS);
    p.enter_span = link_enter; p.leave_span = link_leave; p.text = link_text;
    md_parse(s->copy, (MD_SIZE)len, &p, s);
    free(copy);
}

void vault_links(const char *src, size_t len, VLinks *out) {
    out->n = 0;
    LinkPass s = { .out = out };
    link_pass(src, len, &s);
}

size_t vault_link_pos(const char *src, size_t len, int k) {
    LinkPass s = { .left = k, .pos = VAULT_NO_POS };
    link_pass(src, len, &s);
    return s.pos;
}

int vlink_is_file(const VLink *l) {
    static const char *const kinds[] = {          /* the formats Obsidian embeds */
        "avif", "bmp", "gif", "jpeg", "jpg", "png", "svg", "webp", "pdf", "canvas", "base",
        "3gp", "flac", "m4a", "mp3", "ogg", "wav", "webm", "mkv", "mov", "mp4", "ogv" };
    size_t n = strcspn(l->target, l->wiki ? "#" : "#?"), dot = n;
    while (dot && l->target[dot-1] != '.' && l->target[dot-1] != '/') dot--;
    if (!l->embed) return 0;
    if (!dot || l->target[dot-1] != '.') return !l->wiki;
    if (!l->wiki) return n - dot != 2 || strncasecmp(l->target + dot, "md", 2);
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++)
        if (strlen(kinds[i]) == n - dot && !strncasecmp(l->target + dot, kinds[i], n - dot)) return 1;
    return 0;
}

/* ---- the text outside code -------------------------------------------------- */

/* The state of vault_text. */
typedef struct { void (*fn)(const char *, size_t, void *); void *ud; } TextPass;

/* md4c text callback: hand on what is not code. */
static int text_prose(MD_TEXTTYPE type, const MD_CHAR *t, MD_SIZE size, void *ud) {
    TextPass *s = ud;
    if (type != MD_TEXT_CODE) s->fn(t, size, s->ud);
    return 0;
}

void vault_text(const char *src, size_t len, void (*fn)(const char *, size_t, void *), void *ud) {
    TextPass s = { fn, ud };
    MD_PARSER p = pass(MD_DIALECT_GITHUB);
    p.text = text_prose;
    md_parse(src, (MD_SIZE)len, &p, &s);
}

/* ---- recursive vault scan ------------------------------------------------- */

static void vfiles_push(VFiles *f, const char *rel) {
    if (f->n == f->cap) {
        int nc = f->cap ? f->cap * 2 : 32;
        char **p = realloc(f->v, nc * sizeof(char *));
        if (!p) return;
        f->v = p; f->cap = nc;
    }
    char *dup = strdup(rel);
    if (dup) f->v[f->n++] = dup;                  /* drop on OOM, never store NULL */
}

#define VAULT_MAX_DEPTH 64          /* deep enough for any real notes tree */
#define VAULT_MAX_NOTES 100000
#define VAULT_MAX_SEEN  1000000     /* a home folder or a whole disk: minutes of reading */

/* Recurse into root/rel, appending the .md files found (relative to root), or with
 * `others` every file that is not one. What `ig` leaves out is skipped, folders whole.
 * Uses lstat and skips symlinks, so a symlink cycle (e.g. loop -> ..) cannot
 * drive infinite recursion; an explicit depth cap bounds a genuinely deep real
 * tree, keeping the scan crash-free on arbitrary/hostile directories. */
static void scan_rec(const char *root, const char *rel, VFiles *out, int others, int depth, Ignore *ig) {
    if (depth > VAULT_MAX_DEPTH) return;
    char dir[4096];
    if (rel[0]) snprintf(dir, sizeof dir, "%s/%s", root, rel);
    else        snprintf(dir, sizeof dir, "%s", root);
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while (!out->cut && (e = readdir(dp))) {
        if (++out->seen > VAULT_MAX_SEEN || (!others && out->n >= VAULT_MAX_NOTES)) out->cut = 1;
        if (e->d_name[0] == '.') continue;       /* skip ., .., and hidden */
        size_t l = strlen(e->d_name);
        int note = l > 3 && strcasecmp(e->d_name + l - 3, ".md") == 0;
        if (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN && note == others) continue;
        char childrel[4096], childpath[8192];
        if (rel[0]) snprintf(childrel, sizeof childrel, "%s/%s", rel, e->d_name);
        else        snprintf(childrel, sizeof childrel, "%s", e->d_name);
        snprintf(childpath, sizeof childpath, "%s/%s", root, childrel);
        struct stat st;
        if (lstat(childpath, &st) != 0) continue; /* lstat: a symlink is S_ISLNK */
        if ((S_ISDIR(st.st_mode) || note) && ignore_has(ig, childrel, S_ISDIR(st.st_mode))) {
            out->ignored = 1;
        } else if (S_ISDIR(st.st_mode)) {
            int mark = ignore_enter(ig, childrel);
            scan_rec(root, childrel, out, others, depth + 1, ig);
            ignore_leave(ig, mark);
        } else if (note != others && (S_ISREG(st.st_mode) || (others && S_ISLNK(st.st_mode)))) {
            vfiles_push(out, childrel);
        }
    }
    closedir(dp);
}

/* Fill `out` with the notes under `root`, or with everything else. */
static void scan(const char *root, VFiles *out, int others, int which) {
    out->n = out->cut = out->ignored = 0;
    out->seen = 0;
    Ignore *ig = which == NOTES_SHARED ? ignore_open(root) : NULL;
    scan_rec(root, "", out, others, 0, ig);
    ignore_free(ig);
}

void vault_scan(const char *root, VFiles *out, int which) { scan(root, out, 0, which); }

void vault_scan_files(const char *root, VFiles *out) { scan(root, out, 1, NOTES_ALL); }

void vfiles_free(VFiles *out) {
    for (int i = 0; i < out->n; i++) free(out->v[i]);
    free(out->v);
    out->v = NULL; out->n = out->cap = 0;
}

/* True if `dir` contains an entry named `name`. */
static int has_entry(const char *dir, const char *name) {
    char p[4096];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    struct stat st;
    return stat(p, &st) == 0;
}

void vault_root(const char *path, char *out, size_t cap) {
    /* start from the file's directory */
    char dir[4096];
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash) *slash = '\0'; else snprintf(dir, sizeof dir, ".");

    /* walk up looking for a vault marker; remember the starting dir as fallback. A
     * relative path names no folder above the current one, so walk the real path. */
    char start[4096], *real = realpath(slash == dir ? "/" : dir, NULL);
    snprintf(start, sizeof start, "%s", slash == dir ? "/" : dir);
    if (real) snprintf(dir, sizeof dir, "%s", real);
    free(real);
    for (;;) {
        if (has_entry(dir, ".git") || has_entry(dir, ".obsidian")) {
            snprintf(out, cap, "%s", dir);
            return;
        }
        char *up = strrchr(dir, '/');
        if (!up || up == dir) break;             /* reached "/" or a bare name */
        *up = '\0';
    }
    snprintf(out, cap, "%s", start);             /* no marker: the file's dir */
}
