/* graph_rank.c — the link graph in the order an agent needs it (see graph_rank.h). */
#include "graph_rank.h"
#include "limit.h"

#include <stdlib.h>
#include <string.h>

/* Order edges by the later of their two ends, then by the earlier, then by where they start. */
static int by_ends(const void *a, const void *b) {
    const GEdge *x = a, *y = b;
    int xhi = x->from > x->to ? x->from : x->to, yhi = y->from > y->to ? y->from : y->to;
    int xlo = x->from + x->to - xhi, ylo = y->from + y->to - yhi;
    if (xhi != yhi) return xhi < yhi ? -1 : 1;
    if (xlo != ylo) return xlo < ylo ? -1 : 1;
    return (x->from > y->from) - (x->from < y->from);
}

int graph_rank(const Graph *g, GRank *r) {
    size_t nn = (size_t)(g->nn ? g->nn : 1), ne = (size_t)(g->ne ? g->ne : 1);
    r->node  = malloc(nn * sizeof *r->node);
    r->place = malloc(nn * sizeof *r->place);
    r->edge  = malloc(ne * sizeof *r->edge);
    r->ne = 0;
    Ranked *v = malloc(nn * sizeof *v);
    if (!r->node || !r->place || !r->edge || !v) { free(v); graph_rank_free(r); return -1; }

    if (g->ne) memcpy(r->edge, g->edge, (size_t)g->ne * sizeof *r->edge);
    qsort(r->edge, (size_t)g->ne, sizeof *r->edge, by_ends);      /* the same edge is now in one run */
    for (int e = 0; e < g->ne; e++) {
        GEdge *last = r->ne ? &r->edge[r->ne - 1] : NULL, now = r->edge[e];
        if (last && last->from == now.from && last->to == now.to) { last->wiki |= now.wiki; last->embed |= now.embed; }
        else r->edge[r->ne++] = now;
    }

    for (int i = 0; i < g->nn; i++) v[i] = (Ranked){ 0, g->node[i], i };
    for (int e = 0; e < r->ne; e++)
        if (r->edge[e].from != r->edge[e].to) { v[r->edge[e].from].key--; v[r->edge[e].to].key--; }
    rank_sort(v, g->nn);
    for (int k = 0; k < g->nn; k++) { r->node[k] = v[k].i; r->place[v[k].i] = k; }
    free(v);

    for (int e = 0; e < r->ne; e++) {
        r->edge[e].from = r->place[r->edge[e].from];
        r->edge[e].to   = r->place[r->edge[e].to];
    }
    qsort(r->edge, (size_t)r->ne, sizeof *r->edge, by_ends);
    return 0;
}

void graph_rank_free(GRank *r) {
    free(r->node);
    free(r->place);
    free(r->edge);
    memset(r, 0, sizeof *r);
}
