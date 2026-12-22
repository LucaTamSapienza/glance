/* ambiguous.c — refuse to guess, and say what to ask for instead (see ambiguous.h). */
#include "ambiguous.h"
#include "agent.h"     /* json_str */
#include "heading.h"
#include "source.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bytes after which no more candidates are listed: their names come from the vault. */
#define SHOWN_BYTES 4096

int ambiguous_heading(const char *src, size_t len, const char *anchor) {
    Source s;
    int at[AMBIGUOUS_SHOWN], shown = 0, n = 0;
    char *name[AMBIGUOUS_SHOWN];
    if (source_open(&s, src, len) == 0) n = heads_match(s.head, s.nhead, anchor, at, AMBIGUOUS_SHOWN);
    for (size_t size = 0; shown < n && shown < AMBIGUOUS_SHOWN && size < SHOWN_BYTES; shown++) {
        if (!(name[shown] = heads_name(s.head, s.nhead, at[shown]))) break;
        size += strlen(name[shown]);
    }
    printf("{\"ok\":false,\"error\":\"heading is ambiguous\",\"matches\":%d,\"lines\":[", n);
    for (int i = 0; i < shown; i++) printf("%s%d", i ? "," : "", s.head[at[i]].line);
    fputs("],\"candidates\":[", stdout);
    for (int i = 0; i < shown; i++) {
        if (i) putchar(',');
        json_str(name[i]);
        free(name[i]);
    }
    puts("]}");
    source_close(&s);
    return 1;
}

int ambiguous_note(const Graph *g, const char *name, const int *node, int matches) {
    fputs("{\"ok\":false,\"error\":\"several notes have this name\",\"note\":", stdout);
    json_str(name);
    printf(",\"matches\":%d,\"candidates\":[", matches);
    size_t size = 0;
    for (int i = 0; i < matches && i < AMBIGUOUS_SHOWN && size < SHOWN_BYTES; i++) {
        if (i) putchar(',');
        json_str(g->node[node[i]]);
        size += strlen(g->node[node[i]]);
    }
    puts("]}");
    return 1;
}
