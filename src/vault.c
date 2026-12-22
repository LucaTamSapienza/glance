/* vault.c — the files of a vault and the links in them, via md4c (Markdown links + wikilinks). */
#include "vault.h"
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
static void vlinks_push(VLinks *l, const char *target, size_t len, int wiki) {
    if (l->n == l->cap) {
        int nc = l->cap ? l->cap * 2 : 16;
        VLink *p = realloc(l->v, nc * sizeof(VLink));
        if (!p) return;
        l->v = p; l->cap = nc;
    }
    char *t = malloc(len + 1);
    if (!t) return;
    memcpy(t, target, len); t[len] = '\0';
    l->v[l->n].target = t; l->v[l->n].wiki = wiki;
    l->n++;
}

/* md4c span callback: record the target of each link span. */
static int on_enter_span(MD_SPANTYPE type, void *detail, void *ud) {
    VLinks *l = ud;
    if (type == MD_SPAN_A) {
        MD_SPAN_A_DETAIL *d = detail;
        if (d->href.size) vlinks_push(l, d->href.text, d->href.size, 0);
    } else if (type == MD_SPAN_WIKILINK) {
        MD_SPAN_WIKILINK_DETAIL *d = detail;
        if (d->target.size) vlinks_push(l, d->target.text, d->target.size, 1);
    }
    return 0;
}

/* No-op md4c callbacks: scanning for wikilinks only cares about span-enter
 * events, so block, span-leave, and text events are intentionally discarded. */
static int ignore_block(MD_BLOCKTYPE t, void *d, void *u) { (void)t; (void)d; (void)u; return 0; }
static int ignore_span(MD_SPANTYPE t, void *d, void *u)   { (void)t; (void)d; (void)u; return 0; }
static int ignore_text(MD_TEXTTYPE t, const MD_CHAR *x, MD_SIZE s, void *u) {
    (void)t; (void)x; (void)s; (void)u; return 0;
}

void vault_links(const char *src, size_t len, VLinks *out) {
    out->n = 0;
    MD_PARSER p;
    memset(&p, 0, sizeof p);
    p.flags = MD_DIALECT_GITHUB | MD_FLAG_WIKILINKS;
    p.enter_block = ignore_block;
    p.leave_block = ignore_block;
    p.enter_span  = on_enter_span;
    p.leave_span  = ignore_span;
    p.text        = ignore_text;
    md_parse(src, (MD_SIZE)len, &p, out);
}

void vlinks_free(VLinks *out) {
    for (int i = 0; i < out->n; i++) free(out->v[i].target);
    free(out->v);
    out->v = NULL; out->n = out->cap = 0;
}

/* ---- other passes over the source ------------------------------------------ */

/* Offset of `p` in the source, or VAULT_NO_POS when md4c made the text up. */
static size_t src_pos(const char *src, size_t len, const char *p) {
    return p >= src && p < src + len ? (size_t)(p - src) : VAULT_NO_POS;
}

/* A parser with the callbacks of a pass that skips what it does not name. */
static MD_PARSER pass(unsigned flags) {
    return (MD_PARSER){ .flags = flags, .enter_block = ignore_block, .leave_block = ignore_block,
                        .enter_span = ignore_span, .leave_span = ignore_span, .text = ignore_text };
}

/* The state of a search for the k-th link. */
typedef struct { const char *src; size_t len; int left, open; size_t pos; } LinkPos;

/* md4c span callback: count the links as vault_links does, down to the wanted one. */
static int link_enter(MD_SPANTYPE type, void *detail, void *ud) {
    LinkPos *s = ud;
    const MD_ATTRIBUTE *to = type == MD_SPAN_A ? &((MD_SPAN_A_DETAIL *)detail)->href
                           : type == MD_SPAN_WIKILINK ? &((MD_SPAN_WIKILINK_DETAIL *)detail)->target : NULL;
    if (!to || !to->size || s->left-- != 0) return 0;
    s->pos = src_pos(s->src, s->len, to->text);
    s->open = 1;
    return 0;
}

/* md4c span callback: past the end of the link, text is no longer its own. */
static int link_leave(MD_SPANTYPE type, void *detail, void *ud) {
    if (type == MD_SPAN_A || type == MD_SPAN_WIKILINK) ((LinkPos *)ud)->open = 0;
    return 0;
}

/* md4c text callback: the first text inside the link says where the link is, which its
 * target does not when it stands in a reference definition elsewhere. */
static int link_text(MD_TEXTTYPE type, const MD_CHAR *t, MD_SIZE size, void *ud) {
    LinkPos *s = ud;
    size_t pos = src_pos(s->src, s->len, t);
    if (s->open && pos != VAULT_NO_POS) { s->pos = pos; s->open = 0; }
    return 0;
}

size_t vault_link_pos(const char *src, size_t len, int k) {
    LinkPos s = { src, len, k, 0, VAULT_NO_POS };
    MD_PARSER p = pass(MD_DIALECT_GITHUB | MD_FLAG_WIKILINKS);
    p.enter_span = link_enter; p.leave_span = link_leave; p.text = link_text;
    md_parse(src, (MD_SIZE)len, &p, &s);
    return s.pos;
}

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

/* Recurse into root/rel, appending the .md files found (relative to root).
 * Uses lstat and skips symlinks, so a symlink cycle (e.g. loop -> ..) cannot
 * drive infinite recursion; an explicit depth cap bounds a genuinely deep real
 * tree, keeping the scan crash-free on arbitrary/hostile directories. */
static void scan_rec(const char *root, const char *rel, VFiles *out, int depth) {
    if (depth > VAULT_MAX_DEPTH) return;
    char dir[4096];
    if (rel[0]) snprintf(dir, sizeof dir, "%s/%s", root, rel);
    else        snprintf(dir, sizeof dir, "%s", root);
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    while (!out->cut && (e = readdir(dp))) {
        if (++out->seen > VAULT_MAX_SEEN || out->n >= VAULT_MAX_NOTES) out->cut = 1;
        if (e->d_name[0] == '.') continue;       /* skip ., .., and hidden */
        size_t l = strlen(e->d_name);
        int note = l > 3 && strcasecmp(e->d_name + l - 3, ".md") == 0;
        if (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN && !note) continue;
        char childrel[4096], childpath[8192];
        if (rel[0]) snprintf(childrel, sizeof childrel, "%s/%s", rel, e->d_name);
        else        snprintf(childrel, sizeof childrel, "%s", e->d_name);
        snprintf(childpath, sizeof childpath, "%s/%s", root, childrel);
        struct stat st;
        if (lstat(childpath, &st) != 0) continue; /* lstat: a symlink is S_ISLNK */
        if (S_ISDIR(st.st_mode)) {
            scan_rec(root, childrel, out, depth + 1);
        } else if (note && S_ISREG(st.st_mode)) {
            vfiles_push(out, childrel);
        }
    }
    closedir(dp);
}

void vault_scan(const char *root, VFiles *out) {
    out->n = out->cut = 0;
    out->seen = 0;
    scan_rec(root, "", out, 0);
}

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
