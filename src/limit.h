#ifndef GLANCE_LIMIT_H
#define GLANCE_LIMIT_H

#include <stddef.h>
#include <stdio.h>

/* How much of a list an agent gets, and what comes first in it. Every command that answers
 * with a list builds it here, so that `limit` means one thing: N shows the first N entries,
 * 0 all of them, and LIMIT_DEFAULT as many as fit in about 4,000 tokens. An answer that was
 * cut says so with "total" and "shown"; one that has neither is whole. */

#define LIMIT_DEFAULT (-1L)

typedef struct {
    long   limit;
    size_t used;            /* estimated tokens of the entries shown */
    int    total, shown;
    int    cut;             /* an entry was left out: so are all that follow */
    int    lost;            /* no memory for the text: nothing can be shown */
    FILE  *f;
    char  *text;            /* the entries shown, comma separated: `end` bytes */
    size_t len, end;
} List;

/* Start an empty list. */
void list_open(List *l, long limit);

/* Begin the next entry, best first: write its JSON to the stream returned, then call
 * list_done, which keeps it or, past the limit, only counts it. */
FILE *list_entry(List *l);
void list_done(List *l);

/* End the list and return its entries, comma separated; list_free releases them. */
const char *list_text(List *l);
void list_free(List *l);

/* Print the list as the member "name" of an object, after "total" and "shown" if it was
 * cut, and free it. */
void list_print(List *l, const char *name);

/* Print the list as the whole answer, a bare array, and free it. One that was cut is an
 * object instead, {total,shown,name}, so that nobody takes it for all there is. */
void list_print_alone(List *l, const char *name);

/* An entry to put in order: lowest key first, then by name. `i` is the caller's. */
typedef struct { long long key; const char *name; int i; } Ranked;

void rank_sort(Ranked *v, int n);

#endif /* GLANCE_LIMIT_H */
