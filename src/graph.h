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
    int     ignored;        /* .gitignore left out some notes, or a folder */
    char   *root;           /* the vault's real path, owned */
    int    *first, *next;   /* nodes chained by a hash of their stem, for looking them up */
    GEdge  *edge;
    int     ne, ecap;
} Graph;

/* Find the notes under `root` recursively, without their links: NOTES_SHARED or NOTES_ALL of
 * them (vault.h). `g` is cleared here. */
void graph_names(const char *root, Graph *g, int which);

/* Build the graph: the notes and, unless `cut` is set, the links between them. */
void graph_build(const char *root, Graph *g, int which);

void graph_free(Graph *g);

/* Index of the node that is the file at `path`, or -1. */
int graph_at(const Graph *g, const char *path);

/* The notes that `name` means when somebody asks for one, by the rule of names.h: a file,
 * a path in the vault, the end of one, or a bare name. Returns how many there are and
 * writes the indexes of the first `cap`, those nearest to the root first, into out. */
int graph_named(const Graph *g, const char *name, int *out, int cap);

/* Index of the node that link `target` in node `from` leads to, or -1; it is tried as
 * written and then with its percent-escapes decoded. *rivals, when not NULL, gets how many
 * notes answer to it equally well: with more than one, the nearest to `from` is taken. */
int graph_resolve(const Graph *g, int from, const char *target, int *rivals);

/* Would link `target` lead to a note called `name`, if there were one? */
int graph_same_name(const char *target, const char *name);

/* The path of the note that link `u`, as the Reader finds it, found in the file `note`, leads to: owned, or
 * NULL when there is none. Like graph_resolve, over the vault around the note, but a path
 * also opens a file the vault does not list, such as one outside it. */
char *graph_follow(const char *note, const char *u, int *rivals);

#endif /* GLANCE_GRAPH_H */
