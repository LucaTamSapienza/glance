/* limit.c — the lists in an agent's answer: order and size (see limit.h). */
#include "limit.h"
#include "receipt.h"

#include <stdlib.h>
#include <string.h>

/* What a list may cost by default: 4,000 tokens, less some for what stands around it. */
#define LIMIT_TOKENS 3900

void list_open(List *l, long limit) {
    memset(l, 0, sizeof *l);
    l->limit = limit;
    l->f = open_memstream(&l->text, &l->len);
    if (!l->f) { l->lost = 1; l->f = fopen("/dev/null", "w"); }
}

FILE *list_entry(List *l) {
    if (!l->lost) fseeko(l->f, (off_t)l->end, SEEK_SET);      /* over one that was left out */
    if (l->shown) fputc(',', l->f);
    return l->f;
}

void list_done(List *l) {
    l->total++;
    if (l->cut || l->lost) return;
    off_t now = ftello(l->f);
    if (fflush(l->f) != 0 || ferror(l->f) || now < 0) { l->lost = 1; return; }
    size_t cost = receipt_estimate_tokens(l->text + l->end, (size_t)now - l->end);
    /* By default the first entry is shown whatever it costs: none would look like nothing. */
    if (l->limit < 0 ? l->used && l->used + cost > LIMIT_TOKENS : l->limit && l->shown >= l->limit) {
        l->cut = 1;
        l->used = LIMIT_TOKENS;
        return;
    }
    l->used += cost;
    l->end = (size_t)now;
    l->shown++;
}

const char *list_text(List *l) {
    if (l->f && fclose(l->f) != 0) l->lost = 1;
    l->f = NULL;
    if (l->lost) l->shown = 0;
    if (!l->shown) return "";
    l->text[l->end] = '\0';
    return l->text;
}

void list_free(List *l) {
    if (l->f) fclose(l->f);
    free(l->text);
    memset(l, 0, sizeof *l);
}

void list_print(List *l, const char *name) {
    const char *text = list_text(l);
    if (l->shown < l->total) printf("\"total\":%d,\"shown\":%d,", l->total, l->shown);
    printf("\"%s\":[%s]", name, text);
    list_free(l);
}

void list_print_alone(List *l, const char *name) {
    const char *text = list_text(l);
    if (l->shown < l->total) {
        putchar('{');
        list_print(l, name);
        puts("}");
        return;
    }
    printf("[%s]\n", text);
    list_free(l);
}

/* Order for rank_sort. */
static int by_key(const void *a, const void *b) {
    const Ranked *x = a, *y = b;
    if (x->key != y->key) return x->key < y->key ? -1 : 1;
    return strcmp(x->name, y->name);
}

void rank_sort(Ranked *v, int n) { if (n > 0) qsort(v, (size_t)n, sizeof *v, by_key); }
