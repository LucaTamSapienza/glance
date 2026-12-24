/* graph.c — build a vault's link graph from its files (see graph.h). */
#include "graph.h"
#include "names.h"
#include "util.h"
#include "vault.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* Bucket of the file name of `path`, ignoring ASCII case. */
static int stem_bucket(const Graph *g, const char *path) {
    char stem[1024]; name_stem(path, stem, sizeof stem);
    unsigned h = 2166136261u;
    for (const char *p = stem; *p; p++)
        h = (h ^ (unsigned char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p)) * 16777619u;
    return (int)(h % (unsigned)g->nn);
}

/* The notes that answer best to `target` in note `from` (see name_rank): returns how many,
 * with their rank in *rank and the first `cap`, nearest to `from` first, in out. */
static int best_named(const Graph *g, const char *from, const char *target, int *rank, int *out, int cap) {
    int n = 0;
    *rank = NAME_NO;
    for (int i = g->nn ? g->first[stem_bucket(g, target)] : -1; i >= 0; i = g->next[i]) {
        int how = name_rank(g->root, g->node[i], from, target);
        if (how > *rank) { *rank = how; n = 0; }
        if (how == NAME_NO || how < *rank) continue;
        int k = n < cap ? n : cap;                 /* sorted in; the farthest one falls out */
        while (k > 0 && name_nearer(from, g->node[i], g->node[out[k-1]]) < 0) { if (k < cap) out[k] = out[k-1]; k--; }
        if (k < cap) out[k] = i;
        n++;
    }
    return n;
}

/* Copy the note a link names into out: `target` without its "#heading", as written or,
 * when `decode` is set, with %XX decoded. Returns 0 when that leaves nothing to look up. */
static int note_part(const char *target, int decode, char *out, size_t cap) {
    char raw[4096];
    size_t n = strcspn(target, "#");
    if (!n || n >= sizeof raw || n >= cap || strstr(target, "://")) return 0;
    memcpy(raw, target, n);
    raw[n] = '\0';
    if (decode) return vault_decode(raw, out, cap);
    memcpy(out, raw, n + 1);
    return 1;
}

int graph_at(const Graph *g, const char *path) {
    char *real = g->nn ? realpath(path, NULL) : NULL;
    size_t r = strcmp(g->root ? g->root : "/", "/") ? strlen(g->root) : 0;
    int hit = -1;
    for (int i = 0; real && i < g->nn && hit < 0; i++)
        if (!strncmp(real, g->root, r) && real[r] == '/' && !strcmp(real + r + 1, g->node[i])) hit = i;
    free(real);
    return hit;
}

int graph_named(const Graph *g, const char *name, int *out, int cap) {
    char target[4096];
    int rank, at = graph_at(g, name);
    if (at >= 0 && cap > 0) { out[0] = at; return 1; }
    if (!note_part(name, 0, target, sizeof target)) return 0;
    int n = best_named(g, NULL, target, &rank, out, cap);
    return rank == NAME_ASTRAY ? 0 : n;            /* a note in another folder is another note */
}

/* graph_resolve for a link in the note at path `from` of the vault, listed there or not. */
static int resolve_from(const Graph *g, const char *from, const char *target, int decode, int *rivals) {
    char name[4096];
    int hit, rank;
    if (!note_part(target, decode, name, sizeof name) || name_outside(g->root, from, name)) return -1;
    int n = best_named(g, from, name, &rank, &hit, 1);
    if (!n || (rank == NAME_ASTRAY && n > 1)) return -1;   /* the path is wrong, and nothing says which */
    if (rivals) *rivals = n;
    return hit;
}

int graph_resolve(const Graph *g, int from, const char *target, int *rivals) {
    int hit = -1;
    if (rivals) *rivals = 0;
    for (int decode = 0; g->nn && decode < 2 && hit < 0; decode++)
        hit = resolve_from(g, g->node[from], target, decode, rivals);
    return hit;
}

int graph_same_name(const char *target, const char *name) {
    char link[4096], want[4096];
    if (!note_part(name, 0, want, sizeof want)) return 0;
    for (int decode = 0; decode < 2; decode++)
        if (note_part(target, decode, link, sizeof link) &&
            (name_rank("", link, NULL, want) > NAME_ASTRAY || name_rank("", want, NULL, link) > NAME_ASTRAY)) return 1;
    return 0;
}

/* The file that `target`, a path from `dir`, names, with its ".md" left out or not: owned,
 * or NULL when there is none. */
static char *file_at(const char *dir, const char *target, int md) {
    char name[4100];
    snprintf(name, sizeof name, "%s%s", target, md ? "" : ".md");
    char *full = path_resolve(dir, name);
    if (full && access(full, F_OK) != 0) { free(full); full = NULL; }
    return full;
}

char *graph_follow(const char *note, const char *u, int *rivals) {
    *rivals = 1;
    char root[4096], dir[4096], name[4096], target[4096], *full = NULL;
    size_t take = strcspn(u, "|");                 /* [[note\|x]] in a table */
    if (take >= sizeof target) return NULL;
    memcpy(target, u, take);
    target[take] = '\0';
    const char *slash = strrchr(note, '/');
    vault_root(note, root, sizeof root);
    snprintf(dir, sizeof dir, "%.*s", slash ? (int)(slash - note) + 1 : 1, slash ? note : ".");
    Graph g;
    graph_names(root, &g, NOTES_ALL);
    char *real = realpath(dir, NULL), from[4096] = "";     /* where the note stands in the vault */
    size_t r = g.root && strcmp(g.root, "/") ? strlen(g.root) : 0;
    if (real && g.root && !strncmp(real, g.root, r) && real[r] == '/' && real[r+1])
        snprintf(from, sizeof from, "%s/", real + r + 1);
    free(real);
    for (int decode = 0; decode < 2 && !full; decode++) {
        if (!note_part(target, decode, name, sizeof name)) continue;
        size_t n = strlen(name);
        int md = n > 3 && !strcasecmp(name + n - 3, ".md");
        int folders = strchr(name, '/') != NULL, dotted = !strncmp(name, "./", 2) || !strncmp(name, "../", 3);
        if (md || folders) full = file_at(md || dotted ? dir : root, name, md);   /* as name_rank has it */
        if (!full && folders && !dotted) full = file_at(md ? root : dir, name, md);
        int hit = full || !g.nn ? -1 : resolve_from(&g, from, target, decode, rivals);
        if (hit < 0) continue;
        size_t need = strlen(root) + strlen(g.node[hit]) + 2;
        full = malloc(need);
        if (full) snprintf(full, need, "%s/%s", root, g.node[hit]);
    }
    graph_free(&g);
    return full;
}

/* Append an edge, growing the array geometrically (doubling) so building a
 * densely-linked vault's graph stays linear rather than O(edges squared). */
static void edge_push(Graph *g, int from, int to, const VLink *l) {
    if (g->ne == g->ecap) {
        int nc = g->ecap ? g->ecap * 2 : 64;
        GEdge *p = realloc(g->edge, (size_t)nc * sizeof(GEdge));
        if (!p) return;
        g->edge = p; g->ecap = nc;
    }
    g->edge[g->ne++] = (GEdge){ from, to, l->wiki, l->embed };
}

void graph_names(const char *root, Graph *g, int which) {
    memset(g, 0, sizeof *g);

    VFiles f = {0};
    vault_scan(root, &f, which);
    g->node = f.v;                                 /* the graph owns the names now */
    g->nn = f.n;
    g->cut = f.cut;
    g->ignored = f.ignored;
    g->root = realpath(root, NULL);
    g->first = malloc(sizeof(int) * (size_t)(f.n ? f.n : 1));
    g->next  = malloc(sizeof(int) * (size_t)(f.n ? f.n : 1));
    if (!g->first || !g->next || !g->root) { graph_free(g); return; }
    for (int i = 0; i < g->nn; i++) g->first[i] = -1;
    for (int i = g->nn - 1; i >= 0; i--) {         /* backwards: chains run in node order */
        int b = stem_bucket(g, g->node[i]);
        g->next[i] = g->first[b];
        g->first[b] = i;
    }
}

void graph_build(const char *root, Graph *g, int which) {
    graph_names(root, g, which);
    for (int i = 0; i < g->nn && !g->cut; i++) {
        size_t len;
        char *src = vault_read(root, g->node[i], &len);
        if (!src) continue;
        VLinks l = {0};
        vault_links(src, len, &l);
        for (int k = 0; k < l.n; k++) {
            int j = vlink_is_file(&l.v[k]) ? -1 : graph_resolve(g, i, l.v[k].target, NULL);
            if (j >= 0) edge_push(g, i, j, &l.v[k]);
        }
        vlinks_free(&l);
        free(src);
    }
}

void graph_free(Graph *g) {
    for (int i = 0; i < g->nn; i++) free(g->node[i]);
    free(g->node);
    free(g->root);
    free(g->first);
    free(g->next);
    free(g->edge);
    memset(g, 0, sizeof *g);
}
