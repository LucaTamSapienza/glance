#ifndef GLANCE_GRAPH_RANK_H
#define GLANCE_GRAPH_RANK_H

#include "graph.h"

/* A vault's link graph as an agent is told it: the most connected notes first, and each
 * pair of notes once however many links join them. The Graph itself does not change. */

typedef struct {
    int   *node;            /* the nodes of the graph, most connected first */
    int   *place;           /* where each node stands in `node` */
    GEdge *edge;            /* from and to are places; wiki if any of the links is a [[wikilink]] */
    int    ne;
} GRank;

/* Rank `g` into `r`. The edges between the first k notes come before every other one, for
 * any k. A note's connections are the notes it links to plus those that link to it, itself
 * excluded; a tie goes by path. Returns 0, or -1 when out of memory. */
int graph_rank(const Graph *g, GRank *r);

void graph_rank_free(GRank *r);

#endif /* GLANCE_GRAPH_RANK_H */
