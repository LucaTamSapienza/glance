#ifndef GLANCE_ASSETS_H
#define GLANCE_ASSETS_H

#include "graph.h"
#include "vault.h"

/* The files of a vault that are not notes: pictures, PDFs, recordings. A link names one
 * by its path or, as in Obsidian, by its name alone wherever it lies. */

typedef struct {
    VFiles files;   /* sorted by name; read from the disk at the first question */
    int    read;    /* that has happened */
} Assets;           /* start with {0} */

/* Whether link `l` in node `from` of the vault at `root` leads to a file: next to the
 * note, from the root, or anywhere under it by name. A place outside the folder a server
 * keeps to counts as found, so that the answer never tells what is there. */
int assets_have(Assets *a, const char *root, const Graph *g, int from, const VLink *l);

void assets_free(Assets *a);

#endif /* GLANCE_ASSETS_H */
