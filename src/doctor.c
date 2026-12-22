/* doctor.c — vault hygiene facts (see doctor.h). */
#include "doctor.h"
#include "fence.h"
#include "vault.h"
#include "graph.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <sys/stat.h>

/* Count the source lines of `s`: newline count, plus one for a trailing
 * unterminated line. An empty note has 0 lines. */
static int count_lines(const char *s) {
    int n = 0, tail = 0;
    for (; *s; s++) {
        if (*s == '\n') { n++; tail = 0; }
        else tail = 1;
    }
    return n + tail;
}

/* Count the TODO / FIXME markers in a piece of text into *ud. A marker is the whole word
 * right before a ':' or '(' — "TODO:", "TODO(seed):", "FIXME:" — so prose that merely
 * mentions TODO markers, or a word that ends in one, doesn't count. */
static void count_markers(const char *t, size_t size, void *ud) {
    static const char *const words[] = { "TODO", "FIXME" };
    for (size_t i = 0; i < size; i++)
        for (int w = 0; w < 2; w++) {
            size_t n = strlen(words[w]);
            if (i + n < size && !memcmp(t + i, words[w], n) && (t[i+n] == ':' || t[i+n] == '(') &&
                (i == 0 || (!isalnum((unsigned char)t[i-1]) && !u8_cont((unsigned char)t[i-1])))) ++*(int *)ud;
        }
}

/* True if link target `t` in node `from` (as written, possibly "note#heading"), which leads
 * to no note, still leads to something: the note itself, or — when the target carries an
 * extension, e.g. an image embed — a file relative to the linking note's directory or to
 * the vault root. */
static int leads_to_file(const char *root, const Graph *g, int from, const char *t) {
    char clean[512], decoded[512];
    snprintf(clean, sizeof clean, "%.*s", (int)strcspn(t, "#"), t);
    if (!clean[0]) return 1;             /* a pure in-page anchor */
    if (!strchr(clean, '.')) return 0;   /* bare note name: the stem search decided */
    struct stat st;
    char path[4096];
    const char *note = g->node[from], *slash = strrchr(note, '/');
    for (int pass = 0; pass < 2; pass++) {
        if (pass && !vault_decode(clean, decoded, sizeof decoded)) break;
        const char *c = pass ? decoded : clean;
        if (slash) {                     /* relative to the note's directory */
            snprintf(path, sizeof path, "%s/%.*s/%s", root, (int)(slash - note), note, c);
            if (!fence_allows(path) || stat(path, &st) == 0) return 1;   /* outside: not ours to tell */
        }
        snprintf(path, sizeof path, "%s/%s", root, c);   /* or to the root */
        if (!fence_allows(path) || stat(path, &st) == 0) return 1;
    }
    return 0;
}

/* Append `name` to the note's dangling list unless already recorded. */
static void push_dangling(DoctorNote *dn, const char *name) {
    for (int i = 0; i < dn->ndangling; i++)
        if (!strcmp(dn->dangling[i], name)) return;
    char **grown = realloc(dn->dangling, (size_t)(dn->ndangling + 1) * sizeof *grown);
    if (!grown) return;
    dn->dangling = grown;
    dn->dangling[dn->ndangling] = strdup(name);
    if (dn->dangling[dn->ndangling]) dn->ndangling++;
}

/* Record that link `name` could mean any of `notes` notes, unless that is already known. */
static void push_unclear(DoctorNote *dn, const char *name, const char *leads_to, int notes) {
    for (int i = 0; i < dn->nunclear; i++)
        if (!strcmp(dn->unclear[i].link, name)) return;
    DoctorUnclear *grown = realloc(dn->unclear, (size_t)(dn->nunclear + 1) * sizeof *grown);
    if (!grown) return;
    dn->unclear = grown;
    DoctorUnclear u = { strdup(name), strdup(leads_to), notes };
    if (u.link && u.leads_to) dn->unclear[dn->nunclear++] = u;
    else { free(u.link); free(u.leads_to); }
}

/* Deterministic report order: sort by note path. */
static int note_cmp(const void *a, const void *b) {
    return strcmp(((const DoctorNote *)a)->note, ((const DoctorNote *)b)->note);
}

int doctor_scan(const char *root, DoctorReport *out) {
    out->v = NULL;
    out->n = 0;
    DIR *probe = opendir(root);
    if (!probe) return 1;
    closedir(probe);

    /* The graph's nodes are the vault scan; its edges are the resolved links,
     * so inbound/outbound counts fall straight out of it. */
    Graph g;
    graph_build(root, &g);
    if (g.cut) { graph_free(&g); return 2; }
    if (g.nn == 0) { graph_free(&g); return 0; }

    out->v = calloc((size_t)g.nn, sizeof *out->v);
    if (!out->v) { graph_free(&g); return 1; }
    out->n = g.nn;

    for (int i = 0; i < g.nn; i++) {
        DoctorNote *dn = &out->v[i];
        dn->note = strdup(g.node[i]);

        char path[4096];
        snprintf(path, sizeof path, "%s/%s", root, g.node[i]);
        struct stat st;
        dn->mtime = (stat(path, &st) == 0) ? (long)st.st_mtime : 0;

        size_t len = 0;
        char *src = vault_read(root, g.node[i], &len);
        if (!src) { dn->unreadable = 1; continue; }
        dn->lines = count_lines(src);
        vault_text(src, len, count_markers, &dn->todos);

        /* Dangling links: extracted here rather than from the graph, because
         * the graph only records links that resolved. Every [[wikilink]] is
         * checked; a Markdown link only when it is a vault-relative .md path
         * (URLs, mailto:, pure anchors and non-note assets are not ours). */
        VLinks links = {0};
        vault_links(src, len, &links);
        for (int l = 0; l < links.n; l++) {
            const char *t = links.v[l].target;
            if (!links.v[l].wiki) {
                if (strchr(t, ':') || t[0] == '#') continue;
                char base[512];
                snprintf(base, sizeof base, "%s", t);
                char *h = strchr(base, '#');
                if (h) *h = '\0';
                size_t bn = strlen(base);
                if (bn < 4 || strcasecmp(base + bn - 3, ".md") != 0) continue;
            }
            int same, to = graph_resolve(&g, i, t, &same);
            if (to >= 0 && same > 1) push_unclear(dn, t, g.node[to], same);
            if (to < 0 && !leads_to_file(root, &g, i, t)) push_dangling(dn, t);
        }
        vlinks_free(&links);
        free(src);
    }

    /* Degree counts distinct pairs once. A note's edges stand together in the graph, so
     * it is enough to remember who linked to each note last. */
    int *last = calloc((size_t)g.nn, sizeof *last);
    for (int e = 0; last && e < g.ne; e++) {
        if (g.edge[e].from == g.edge[e].to) continue;   /* self-links say nothing */
        if (last[g.edge[e].to] == g.edge[e].from + 1) continue;
        last[g.edge[e].to] = g.edge[e].from + 1;
        out->v[g.edge[e].from].outbound++;
        out->v[g.edge[e].to].inbound++;
    }

    free(last);

    if (out->n) qsort(out->v, (size_t)out->n, sizeof *out->v, note_cmp);
    graph_free(&g);
    return 0;
}

void doctor_free(DoctorReport *out) {
    for (int i = 0; i < out->n; i++) {
        free(out->v[i].note);
        for (int d = 0; d < out->v[i].ndangling; d++) free(out->v[i].dangling[d]);
        free(out->v[i].dangling);
        for (int u = 0; u < out->v[i].nunclear; u++) { free(out->v[i].unclear[u].link); free(out->v[i].unclear[u].leads_to); }
        free(out->v[i].unclear);
    }
    free(out->v);
    out->v = NULL;
    out->n = 0;
}
