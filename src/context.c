/* context.c — pure budget planner for `glance --context --json` (see context.h). */
#include "context.h"

#include <stdlib.h>

/* The candidates being sorted: qsort takes no argument for them, and glance has one thread. */
static const CtxCand *g_cand;

/* Order candidate indices by score, best first, then by index. */
static int by_score(const void *a, const void *b) {
    int ia = *(const int *)a, ib = *(const int *)b;
    double sa = g_cand[ia].score, sb = g_cand[ib].score;
    if (sa < sb) return 1;
    if (sa > sb) return -1;
    return ia - ib;
}

CtxPlan context_plan(const CtxCand *cand, int n, size_t budget) {
    CtxPlan p = {0};
    if (n <= 0) return p;

    int unlimited = (budget == 0);
    int *order = malloc((size_t)n * sizeof *order);
    char *taken = calloc((size_t)n, 1);
    p.pick = malloc((size_t)n * sizeof *p.pick);
    p.trunc = malloc((size_t)n * sizeof *p.trunc);
    if (!order || !taken || !p.pick || !p.trunc) {
        free(order); free(taken); free(p.pick); free(p.trunc);
        CtxPlan empty = {0};
        return empty;
    }
    for (int i = 0; i < n; i++) order[i] = i;
    g_cand = cand;
    qsort(order, (size_t)n, sizeof *order, by_score);

    int notes = 0;
    for (int i = 0; i < n; i++) if (cand[i].note_id >= notes) notes = cand[i].note_id + 1;
    double *worth = malloc((size_t)(notes ? notes : 1) * sizeof *worth);
    for (int i = 0; worth && i < notes; i++) worth[i] = 1.0;

    /* Take the best that fits, again and again. Each section taken from a note makes the
     * others in it worth less, so that several notes are heard, but a note that answers
     * much better than the rest is heard first. Without a budget everything is taken. */
    while (worth) {
        int best = -1;
        double top = 0.0;
        for (int k = 0; k < n; k++) {
            int i = order[k];
            if (cand[i].score <= top) break;             /* sorted: none after it is worth more */
            double w = cand[i].score * worth[cand[i].note_id];
            if (taken[i] || w <= top || (!unlimited && cand[i].tokens > budget - p.used_tokens)) continue;
            best = i; top = w;
            if (unlimited) break;
        }
        if (best < 0) break;
        p.pick[p.npick++] = best;
        p.used_tokens += cand[best].tokens;
        taken[best] = 1;
        worth[cand[best].note_id] *= CTX_REPEAT;
    }
    free(worth);

    /* Truncation manifest — everything not taken, in score order. */
    for (int k = 0; k < n; k++) if (!taken[order[k]]) p.trunc[p.ntrunc++] = order[k];

    free(order);
    free(taken);
    return p;
}

void context_plan_free(CtxPlan *p) {
    if (!p) return;
    free(p->pick);
    free(p->trunc);
    *p = (CtxPlan){0};
}
