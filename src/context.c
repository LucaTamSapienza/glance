/* context.c — pure budget planner for `glance --context` (see context.h). */
#include "context.h"

#include <stdlib.h>

/* What each section already taken from a note leaves of the worth of its others. Between
 * 0.6 and 0.9 the answers found were the same (2026-12-22, 24 questions on two real vaults). */
#define CTX_REPEAT 0.8

/* Order candidate indices by score desc, breaking ties by index asc. Used with
 * qsort_r-free portability: the candidate array is passed through a file-static
 * pointer set just before the sort (single-threaded CLI path). */
static const CtxCand *g_cand;

static int by_score(const void *a, const void *b) {
    int ia = *(const int *)a, ib = *(const int *)b;
    double sa = g_cand[ia].score, sb = g_cand[ib].score;
    if (sa < sb) return 1;
    if (sa > sb) return -1;
    return ia - ib;   /* stable-ish: lower index first */
}

/* Token cost of taking candidate `i` whole, or 0 if it does not fit `remaining`
 * (budget 0 means unlimited). Writes the chosen granularity to *gran. Prefers
 * the full section; falls back to the abstract; returns 0 if neither fits. */
static size_t fit(const CtxCand *c, size_t remaining, int unlimited, int *gran) {
    if (unlimited || c->full_tokens <= remaining) { *gran = CTX_SECTION;  return c->full_tokens; }
    if (c->abstract_tokens <= remaining)          { *gran = CTX_ABSTRACT; return c->abstract_tokens; }
    return 0;
}

CtxPlan context_plan(const CtxCand *cand, int n, size_t budget) {
    CtxPlan p = {0};
    if (n <= 0) return p;

    int unlimited = (budget == 0);
    int *order = malloc((size_t)n * sizeof *order);
    char *taken = calloc((size_t)n, 1);
    p.picks = malloc((size_t)n * sizeof *p.picks);
    p.trunc = malloc((size_t)n * sizeof *p.trunc);
    if (!order || !taken || !p.picks || !p.trunc) {
        free(order); free(taken); free(p.picks); free(p.trunc);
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
    size_t remaining = budget;
    for (int more = worth != NULL; more; ) {
        int best = -1, best_gran = 0;
        size_t best_cost = 0;
        double top = 0.0;
        more = 0;
        for (int k = 0; k < n; k++) {
            int i = order[k], gran;
            if (cand[i].score <= top) break;             /* sorted: none after it is worth more */
            double w = cand[i].score * worth[cand[i].note_id];
            if (taken[i] || w <= top) continue;
            size_t cost = fit(&cand[i], remaining, unlimited, &gran);
            if (cost == 0 && !unlimited) continue;
            best = i; best_gran = gran; best_cost = cost; top = w;
            if (unlimited) break;
        }
        if (best < 0) break;
        p.picks[p.npick++] = (CtxPick){ best, best_gran, best_cost };
        taken[best] = 1;
        worth[cand[best].note_id] *= CTX_REPEAT;
        if (!unlimited) remaining -= best_cost;
        more = 1;
    }
    free(worth);

    /* Truncation manifest — everything not taken, in score order. */
    for (int k = 0; k < n; k++) {
        int i = order[k];
        if (!taken[i]) p.trunc[p.ntrunc++] = i;
    }

    for (int j = 0; j < p.npick; j++) p.used_tokens += p.picks[j].tokens;

    free(order);
    free(taken);
    return p;
}

void context_plan_free(CtxPlan *p) {
    if (!p) return;
    free(p->picks);
    free(p->trunc);
    p->picks = NULL;
    p->trunc = NULL;
    p->npick = p->ntrunc = 0;
}
