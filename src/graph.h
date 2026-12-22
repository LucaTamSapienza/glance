#ifndef GLANCE_GRAPH_H
#define GLANCE_GRAPH_H

/* The link graph of a vault: nodes are .md files (paths relative to the vault
 * root), edges are resolved Markdown/[[wiki]] links and embeds between them. Built once and
 * shared by the JSON export (agent.c) and the in-terminal graph explorer
 * (tui.c). */

typedef struct { int from, to, wiki, embed; } GEdge;   /* wiki, embed: see VLink */

typedef struct {
    char  **node;   /* node names (relative paths), owned */
    int     nn;
    int     cut;            /* the vault was too large to read whole (see VFiles) */
    char   *root;           /* the vault's real path, owned */
    int    *first, *next;   /* nodes chained by a hash of their stem, for graph_find */
    GEdge  *edge;
    int     ne, ecap;
} Graph;

/* Build the graph by scanning `root` recursively; the links stay out when `cut` is set. `g` is zero-initialised by
 * the caller (or cleared here). */
void graph_build(const char *root, Graph *g);

void graph_free(Graph *g);

/* Index of the node that is the file `path_or_name`, or else matches it best by name
 * (see vault_match), or -1. */
int graph_find(const Graph *g, const char *path_or_name);

/* Index of the node that link `target` in node `from` leads to, or -1. A Markdown link
 * (`wiki` 0) means the file at that path from the note, percent-escapes decoded; when
 * there is none it is looked up by name, as a [[wikilink]] is. */
int graph_resolve(const Graph *g, int from, const char *target, int wiki);

#endif /* GLANCE_GRAPH_H */
