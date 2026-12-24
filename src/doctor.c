/* doctor.c — vault hygiene facts (see doctor.h). */
#include "doctor.h"
#include "assets.h"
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

/* Whether the doctor answers for link `l`: every [[wikilink]] and embed, and a Markdown
 * link only when it is a relative .md path. A web address, data:, mailto: or an anchor in
 * the page is never missing, and a plain link to another kind of file is not ours. */
static int is_ours(const VLink *l) {
    const char *t = l->target;
    size_t n = strcspn(t, "#");
    if (!n || strstr(t, "://") || !strncmp(t, "//", 2) || !strncasecmp(t, "data:", 5)) return 0;
    if (l->wiki) return 1;
    return !strchr(t, ':') && (l->embed || (n > 3 && !strncasecmp(t + n - 3, ".md", 3)));
}

/* Whether link `l` in node `from`, which leads to no note, leads to a file: only when
 * the link is an image or names one, which takes an extension in a [[wikilink]]. */
static int leads_to_file(const char *root, const Graph *g, int from, const VLink *l, Assets *files) {
    if (l->wiki && !memchr(l->target, '.', strcspn(l->target, "#"))) return 0;
    return assets_have(files, root, g, from, l);
}

/* All the notes, for the links that lead to one .gitignore leaves out: it is there for whoever
 * wrote the link. `from[i]` is the last note, counted from 1, known to link to note i. */
typedef struct { Graph g; int *from; } Every;

/* Whether link `l` in node `i`, which leads to no node, leads to such a note; it then counts
 * among those `dn` links to. */
static int leads_to_ignored(const char *root, const Graph *g, int i, const VLink *l, Every *all, DoctorNote *dn) {
    if (!g->ignored || vlink_is_file(l)) return 0;
    if (!all->from) {
        graph_names(root, &all->g, NOTES_ALL);
        if (!(all->from = calloc((size_t)all->g.nn + 1, sizeof *all->from))) return 0;
    }
    char path[8192];
    snprintf(path, sizeof path, "%s/%s", root, g->node[i]);
    int at = graph_at(&all->g, path), to = at < 0 ? -1 : graph_resolve(&all->g, at, l->target, NULL);
    if (to < 0) return 0;
    if (all->from[to] != i + 1) dn->outbound++;
    all->from[to] = i + 1;
    return 1;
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
    graph_build(root, &g, NOTES_SHARED);
    if (g.cut) { graph_free(&g); return 2; }
    if (g.nn == 0) { graph_free(&g); return 0; }

    out->v = calloc((size_t)g.nn, sizeof *out->v);
    if (!out->v) { graph_free(&g); return 1; }
    out->n = g.nn;
    Assets files = {0};
    Every all = {0};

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
         * the graph only records links that resolved. */
        VLinks links = {0};
        vault_links(src, len, &links);
        for (int l = 0; l < links.n; l++) {
            const VLink *v = &links.v[l];
            if (!is_ours(v)) continue;
            int same = 0, to = vlink_is_file(v) ? -1 : graph_resolve(&g, i, v->target, &same);
            if (to >= 0 && same > 1) push_unclear(dn, v->target, g.node[to], same);
            if (to < 0 && !leads_to_ignored(root, &g, i, v, &all, dn) && !leads_to_file(root, &g, i, v, &files))
                push_dangling(dn, v->target);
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
    assets_free(&files);
    graph_free(&all.g);
    free(all.from);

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
