/* graph.c — build a vault's link graph from its files (see graph.h). */
#include "graph.h"
#include "vault.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* Bucket of the stem of `name`, ignoring ASCII case. */
static int stem_bucket(const Graph *g, const char *name) {
    char stem[256]; vault_stem(name, stem, sizeof stem);
    unsigned h = 2166136261u;
    for (const char *p = stem; *p; p++)
        h = (h ^ (unsigned char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p)) * 16777619u;
    return (int)(h % (unsigned)g->nn);
}

/* Index of the node that matches `target` best (see vault_match), or -1. */
static int find_name(const Graph *g, const char *target) {
    int hit = -1, best = 0;
    for (int i = g->first[stem_bucket(g, target)]; i >= 0; i = g->next[i]) {
        int how = vault_match(g->node[i], target);
        if (how > best) { best = how; hit = i; }
    }
    return hit;
}

int graph_find(const Graph *g, const char *target) {
    if (!g->nn) return -1;
    size_t n = strlen(target), r = g->root ? strlen(g->root) : 0;
    char *real = n > 3 && !strcasecmp(target + n - 3, ".md") ? realpath(target, NULL) : NULL;
    int hit = -1;
    for (int i = 0; r && real && i < g->nn && hit < 0; i++)      /* a file, not a name */
        if (!strncmp(real, g->root, r) && real[r] == '/' && !strcmp(real + r + 1, g->node[i])) hit = i;
    free(real);
    return hit >= 0 ? hit : find_name(g, target);
}

int graph_resolve(const Graph *g, int from, const char *target, int wiki) {
    char path[4096], decoded[4096];
    if (!g->nn || strstr(target, "://")) return -1;
    for (int pass = 0; pass < 2; pass++) {
        if (pass && !vault_decode(target, decoded, sizeof decoded)) break;
        const char *t = pass ? decoded : target;
        if (!wiki && *t && *t != '/' && *t != '#') {   /* first the file it points at */
            vault_join(g->node[from], t, path, sizeof path);
            for (int i = g->first[stem_bucket(g, path)]; i >= 0; i = g->next[i]) {
                char have[4096];
                vault_join("", g->node[i], have, sizeof have);
                if (!strcmp(have, path)) return i;
            }
        }
        int hit = find_name(g, t);
        if (hit >= 0) return hit;
    }
    return -1;
}

/* Append an edge, growing the array geometrically (doubling) so building a
 * densely-linked vault's graph stays linear rather than O(edges squared). */
static void edge_push(Graph *g, int from, int to, int wiki) {
    if (g->ne == g->ecap) {
        int nc = g->ecap ? g->ecap * 2 : 64;
        GEdge *p = realloc(g->edge, (size_t)nc * sizeof(GEdge));
        if (!p) return;
        g->edge = p; g->ecap = nc;
    }
    g->edge[g->ne].from = from; g->edge[g->ne].to = to; g->edge[g->ne].wiki = wiki;
    g->ne++;
}

void graph_build(const char *root, Graph *g) {
    memset(g, 0, sizeof *g);

    VFiles f = {0};
    vault_scan(root, &f);
    g->node = f.v;                                 /* the graph owns the names now */
    g->nn = f.n;
    g->cut = f.cut;
    g->root = realpath(root, NULL);
    g->first = malloc(sizeof(int) * (size_t)(f.n ? f.n : 1));
    g->next  = malloc(sizeof(int) * (size_t)(f.n ? f.n : 1));
    if (!g->first || !g->next) { graph_free(g); return; }
    for (int i = 0; i < g->nn; i++) g->first[i] = -1;
    for (int i = g->nn - 1; i >= 0; i--) {         /* backwards: chains run in node order */
        int b = stem_bucket(g, g->node[i]);
        g->next[i] = g->first[b];
        g->first[b] = i;
    }

    for (int i = 0; i < g->nn && !g->cut; i++) {
        size_t len;
        char *src = vault_read(root, g->node[i], &len);
        if (!src) continue;
        VLinks l = {0};
        vault_links(src, len, &l);
        for (int k = 0; k < l.n; k++) {
            int j = graph_resolve(g, i, l.v[k].target, l.v[k].wiki);
            if (j >= 0) edge_push(g, i, j, l.v[k].wiki);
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
