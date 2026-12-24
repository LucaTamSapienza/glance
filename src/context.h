#ifndef GLANCE_CONTEXT_H
#define GLANCE_CONTEXT_H

#include <stddef.h>

/* context.c — the pure budget planner behind `glance --context --json`. Given scored
 * sections, it decides which to include whole under a token budget:
 *
 *   - score order:    highest relevance first;
 *   - diversity:      each section taken from a note makes its others worth less, so
 *                     equal answers come from several notes, but a note that answers
 *                     much better than the rest may give several sections;
 *   - truncation:     everything left out is reported (the manifest), so the
 *                     agent knows there is more and can follow up — never a
 *                     silent drop.
 *
 * All I/O (scanning the vault, scoring, printing) lives in the caller; this
 * module is pure. */

/* What each section already taken from a note leaves of the worth of its others. Between
 * 0.6 and 0.9 the answers found were the same (2026-12-22, 24 questions on two real vaults). */
#define CTX_REPEAT 0.8

typedef struct {
    int    note_id;          /* groups candidates from the same note */
    double score;            /* final relevance */
    size_t tokens;           /* what the whole section costs */
} CtxCand;

typedef struct {
    int   *pick;             /* candidate indices taken, best first */
    int    npick;
    int   *trunc;            /* candidate indices left out, in score order */
    int    ntrunc;
    size_t used_tokens;      /* sum of the picks' tokens */
} CtxPlan;

/* Plan which of `n` candidates to include under `budget` tokens (0 = no cap).
 * Deterministic; ties broken by ascending candidate index. The returned arrays
 * are owned by the caller and freed with context_plan_free. */
CtxPlan context_plan(const CtxCand *cand, int n, size_t budget);

void context_plan_free(CtxPlan *p);

#endif /* GLANCE_CONTEXT_H */
