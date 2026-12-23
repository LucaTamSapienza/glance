/* agent_context.c — `glance --context`: split a vault into sections, rank them for a
 * question and print the best under a token budget (see agent.h). */
#include "agent.h"
#include "agent_out.h"
#include "render.h"
#include "toc.h"
#include "section.h"
#include "receipt.h"
#include "context.h"
#include "bm25.h"
#include "extract.h"
#include "embed.h"
#include "vault.h"
#include "graph.h"
#include "meta.h"

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* One retrievable unit: a section of a note, with both projections precomputed. */
typedef struct {
    int    note;             /* file index (note_id for diversity) */
    char  *anchor;           /* heading text, or "" for the preamble (owned) */
    const char *full;        /* its own lines, inside the note's source */
    size_t full_len;
    int    line;             /* the first of them in the note, or 0 when that is not known */
    char  *plain;            /* the same as drawn, without link addresses: what is searched (owned) */
    char  *abstract;         /* abstract projection, as drawn (owned) */
    size_t full_tokens;
    size_t abstract_tokens;
    double score;            /* BM25 base, with the graph prior folded in */
} Sec;

/* Append a section unit to a growable array. Takes ownership of anchor/plain/abstract; the
 * note's source, which `full` points into, must outlive it. */
static void sec_push(Sec **v, int *n, int *cap, int note, char *anchor, const char *full,
                     size_t full_len, int line, char *plain, char *abstract) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 64; *v = realloc(*v, (size_t)*cap * sizeof **v); }
    Sec *s = &(*v)[(*n)++];
    if (!full_len) { full = plain; full_len = strlen(plain); line = 0; }   /* lines unknown: as drawn */
    s->note = note;
    s->anchor = anchor;
    s->full = full;
    s->full_len = full_len;
    s->line = line;
    s->plain = plain;
    s->abstract = abstract;
    s->full_tokens = receipt_estimate_tokens(full, full_len);
    s->abstract_tokens = receipt_estimate_tokens(abstract, strlen(abstract));
    s->score = 0.0;
}

/* Strength of the graph prior relative to a section's own BM25 score. */
#define CTX_GRAPH_ALPHA 0.25
/* What is left of the score of a section whose note says it was replaced. On ten invented
 * pairs of an old and a new decision (2026-12-22) 0.7 put the new one first in 9, no less
 * than 0.4, and still gave the old one first in 9 when only it had the answer. */
#define CTX_REPLACED 0.7
/* Embedding dimension and the weight of the semantic signal in the fused score. */
#define CTX_EMBED_DIM      256
#define CTX_SEMANTIC_LAMBDA 1.0

/* Share of a budget, as a divisor, that the list of left-out sections may take
 * from the sections that fit. */
#define CTX_MANIFEST_SHARE 12
/* How many of the best sections are searched for passages, and how many each may give. On 46
 * questions on two real vaults (2026-12-22) two found as many answers as three. */
#define CTX_LOOK     600
#define CTX_PASSAGES 2
/* What each part already taken from a note leaves of the worth of its passages. They are
 * short, so only equal ones are spread: at 0.8 three answers fewer of the 46 were found. */
#define PIECE_REPEAT 0.999
/* Cost of a part that could not be rendered: no budget takes it. */
#define CTX_NO_COST ((size_t)-1)

/* Close a stream opened on *out; returns *out, or NULL (freed) if a write failed. */
static char *stream_done(FILE *f, char **out) {
    int bad = ferror(f);
    if (fclose(f) != 0 || bad) { free(*out); *out = NULL; }
    return *out;
}

/* One retrieved section as a `chunks` element (its trailing comma included, so
 * the estimate of the parts never falls below the whole). Caller frees. */
static char *chunk_json(const char *note, const NoteMeta *m, const Sec *s, int abstract) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    fputs("{\"note\":", f);        json_str_to(f, note);
    fputs(",\"anchor\":", f);      json_str_to(f, s->anchor);
    meta_json(f, m);
    fprintf(f, ",\"granularity\":\"%s\",\"score\":%.3f,\"text\":", abstract ? "abstract" : "section", s->score);
    json_text(f, abstract ? s->abstract : s->full, abstract ? strlen(s->abstract) : s->full_len);
    fprintf(f, ",\"tokens\":%zu},", abstract ? s->abstract_tokens : s->full_tokens);
    return stream_done(f, &out);
}

/* A passage of candidate `cand`, the innermost section it is in, priced as it will be printed. */
typedef struct {
    int     cand, sec;
    int     whole;           /* it is nearly all of a short section, so the section is given instead */
    Extract x;
    double  score;
    size_t  cost;
} Piece;

/* One passage as a `chunks` element, with what its whole section costs, trailing comma
 * included. Caller frees. */
static char *piece_json(const char *note, const NoteMeta *m, const Sec *s, const Piece *p) {
    if (p->whole) return chunk_json(note, m, s, 0);
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    fputs("{\"note\":", f);        json_str_to(f, note);
    fputs(",\"anchor\":", f);      json_str_to(f, s->anchor);
    meta_json(f, m);
    fprintf(f, ",\"granularity\":\"extract\",\"score\":%.3f,\"start_line\":%d,\"end_line\":%d,", p->score, p->x.line, p->x.last);
    if (p->x.cut) fputs("\"cut\":true,", f);
    if (p->x.under_len) { fputs("\"under\":", f); json_text(f, p->x.under, p->x.under_len); fputc(',', f); }
    fputs("\"text\":", f);         json_text(f, p->x.text, p->x.len);
    fprintf(f, ",\"tokens\":%zu,\"section_tokens\":%zu},", receipt_estimate_tokens(p->x.text, p->x.len), s->full_tokens);
    return stream_done(f, &out);
}

/* One left-out section as a `truncated` element, trailing comma included. What its note
 * says of itself is there only when that is a reason not to ask for it. */
static char *left_out_json(const char *note, const NoteMeta *m, const Sec *s) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    fputs("{\"note\":", f);        json_str_to(f, note);
    fputs(",\"anchor\":", f);      json_str_to(f, s->anchor);
    if (m->replaced) meta_json(f, m);
    fprintf(f, ",\"score\":%.3f,\"tokens\":%zu},", s->score, s->full_tokens);
    return stream_done(f, &out);
}

/* Token cost of a rendered JSON part, which it frees. */
static size_t part_cost(char *part) {
    size_t n = part ? receipt_estimate_tokens(part, strlen(part)) : CTX_NO_COST;
    free(part);
    return n;
}

/* Append a rendered part to f, without its trailing comma when it is the last.
 * Returns 0, or -1 when the part could not be rendered. */
static int put_part(FILE *f, char *part, int last) {
    if (!part) return -1;
    fwrite(part, 1, strlen(part) - (last ? 1 : 0), f);
    free(part);
    return 0;
}

/* What the filters left: how many notes, -1 without filters, and when it is none, a key
 * asked for that no note has, or NULL. */
typedef struct { int notes; const char *no_key; } Kept;

/* Say why there are no chunks; `left` sections match and do not fit. Caller frees. */
static char *why_none(int left, Kept kept) {
    if (kept.notes || !kept.no_key)
        return strdup(kept.notes == 0 ? "no note passes the filters" : left ? "no result fits this budget; raise it" : "no results");
    char *say = NULL;
    size_t n = 0;
    FILE *m = open_memstream(&say, &n);
    if (!m) return NULL;
    fprintf(m, "no note passes the filters: none has the key %.*s", (int)strcspn(kept.no_key, "="), kept.no_key);
    fclose(m);
    return say;
}

/* Print why there are no chunks, as the `message` member. */
static void message_json(FILE *f, const CtxPlan *plan, Kept kept) {
    char *say = why_none(plan->ntrunc, kept);
    fputs("\"message\":", f);
    json_str_to(f, say ? say : "");
    fputc(',', f);
    free(say);
}

/* What an answer holds: whole sections and abstracts, then passages of others, then the
 * names of the best sections left out. */
typedef struct {
    CtxPlan plan;
    int    *piece;           /* indices of the passages taken, best section first (owned) */
    int     npiece;
    int     listed;          /* how many of the plan's left-out sections are named */
} Bundle;

/* Release a bundle. */
static void bundle_free(Bundle *b) {
    context_plan_free(&b->plan);
    free(b->piece);
    *b = (Bundle){0};
}

/* The whole answer as one JSON line. The left-out sections that are not named are only
 * counted. The caller frees it; NULL on allocation failure. */
static char *context_json(const char *query, size_t budget, int semantic, Kept kept, const VFiles *files,
                          const NoteMeta *meta, const Sec *sec, const int *cand2sec, const Piece *pieces, const Bundle *b,
                          const Receipt *r) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    const CtxPlan *plan = &b->plan;
    fputs("{\"query\":", f);
    json_str_to(f, query);
    fprintf(f, ",\"budget_tokens\":%zu,\"semantic\":%s,", budget, semantic ? "true" : "false");
    if (kept.notes >= 0) fprintf(f, "\"filtered_notes\":%d,", kept.notes);
    if (plan->npick + b->npiece == 0) message_json(f, plan, kept);
    int bad = 0;
    fputs("\"chunks\":[", f);
    for (int i = 0; i < plan->npick; i++) {
        const Sec *s = &sec[cand2sec[plan->picks[i].cand]];
        bad |= put_part(f, chunk_json(files->v[s->note], &meta[s->note], s, plan->picks[i].granularity == CTX_ABSTRACT),
                        i + 1 == plan->npick + b->npiece);
    }
    for (int i = 0; i < b->npiece; i++) {
        const Piece *p = &pieces[b->piece[i]];
        const Sec *s = &sec[p->sec];
        bad |= put_part(f, piece_json(files->v[s->note], &meta[s->note], s, p), i + 1 == b->npiece);
    }
    fputs("],\"truncated\":[", f);
    for (int i = 0; i < b->listed; i++) {
        const Sec *s = &sec[cand2sec[plan->trunc[i]]];
        bad |= put_part(f, left_out_json(files->v[s->note], &meta[s->note], s), i == b->listed - 1);
    }
    char rj[160];
    receipt_to_json(rj, sizeof rj, r);
    fprintf(f, "],\"truncated_more\":%d,\"receipt\":%s}\n", plan->ntrunc - b->listed, rj);
    if (!stream_done(f, &out) || !bad) return out;
    free(out);
    return NULL;
}

/* Whether the passage is in the lines of a section the plan takes whole. */
static int is_shown(const Piece *p, const Sec *sec, const int *cand2sec, const CtxPlan *plan) {
    for (int i = 0; i < plan->npick; i++) {
        const Sec *s = &sec[cand2sec[plan->picks[i].cand]];
        if (plan->picks[i].granularity == CTX_SECTION && p->x.text >= s->full && p->x.text < s->full + s->full_len) return 1;
    }
    return 0;
}

/* Fill b with the passages that fit `room` tokens and that no whole section shows, best
 * first, those of a note already heard worth less, as for sections. Returns their tokens. */
static size_t take_pieces(Bundle *b, const Piece *pieces, int npiece, const Sec *sec, const int *cand2sec, size_t room) {
    size_t used = 0;
    double *worth = malloc((size_t)(npiece ? npiece : 1) * sizeof *worth);       /* 0 once out */
    b->npiece = 0;
    for (int i = 0; i < npiece && worth; i++) {
        worth[i] = is_shown(&pieces[i], sec, cand2sec, &b->plan) ? 0.0 : pieces[i].score;
        for (int k = 0; k < b->plan.npick; k++)
            if (sec[cand2sec[b->plan.picks[k].cand]].note == sec[pieces[i].sec].note) worth[i] *= PIECE_REPEAT;
    }
    while (worth && b->piece) {
        int best = -1;
        for (int i = 0; i < npiece; i++)
            if (worth[i] > (best < 0 ? 0.0 : worth[best]) && used + pieces[i].cost <= room) best = i;
        if (best < 0) break;
        b->piece[b->npiece++] = best;
        used += pieces[best].cost;
        worth[best] = 0.0;
        for (int i = 0; i < npiece; i++)
            if (sec[pieces[i].sec].note == sec[pieces[best].sec].note) worth[i] *= PIECE_REPEAT;
    }
    free(worth);
    return used;
}

/* Take the sections a passage speaks for off the plan's left-out ones: the passage says
 * what they cost. */
static void drop_told(Bundle *b, const Piece *pieces) {
    int n = 0;
    for (int i = 0; i < b->plan.ntrunc; i++) {
        int told = 0;
        for (int k = 0; k < b->npiece && !told; k++) told = pieces[b->piece[k]].cand == b->plan.trunc[i];
        if (!told) b->plan.trunc[n++] = b->plan.trunc[i];
    }
    b->plan.ntrunc = n;
}

/* Pack the candidates into `avail` tokens (unlimited: take them all). When they do not all
 * fit, half goes to whole sections and half to passages of others, so that more notes are
 * heard; what one half leaves goes to the other. A share is set aside to name the best
 * sections left out; if it would leave no section, the sections come first, and if none
 * fits at all the names may use everything. list_cost[c] is the price of naming candidate c. */
static Bundle pack_bundle(const CtxCand *cand, int ncand, const size_t *list_cost, const Piece *pieces, int npiece,
                          const Sec *sec, const int *cand2sec, size_t avail, int unlimited) {
    Bundle b = {0};
    if (unlimited) { b.plan = context_plan(cand, ncand, 0); return b; }
    /* A planner budget of 0 means no cap, so a spent one is passed as 1. */
    b.plan = context_plan(cand, ncand, avail ? avail : 1);
    int whole = b.plan.ntrunc == 0;
    for (int i = 0; i < b.plan.npick; i++) whole = whole && b.plan.picks[i].granularity == CTX_SECTION;
    size_t share = avail / CTX_MANIFEST_SHARE, spent = 0;
    b.piece = malloc((size_t)(npiece ? npiece : 1) * sizeof *b.piece);
    for (int names = 1; names >= 0 && !whole; names--) {
        size_t room = names ? avail - share : avail, half = npiece ? room / 2 : room;
        for (int pass = 0; pass < 2; pass++) {         /* again, with what few passages left over */
            context_plan_free(&b.plan);
            b.plan = context_plan(cand, ncand, half ? half : 1);
            spent = take_pieces(&b, pieces, npiece, sec, cand2sec, room > b.plan.used_tokens ? room - b.plan.used_tokens : 0);
            if (room <= b.plan.used_tokens + spent) break;
            half = room - spent;
        }
        if (b.plan.npick + b.npiece > 0) break;
    }
    drop_told(&b, pieces);
    spent += b.plan.used_tokens;
    size_t left = avail > spent ? avail - spent : 0;
    if (b.plan.npick + b.npiece > 0 && left > share) left = share;
    while (b.listed < b.plan.ntrunc && list_cost[b.plan.trunc[b.listed]] <= left)
        left -= list_cost[b.plan.trunc[b.listed++]];
    return b;
}

/* The candidates being sorted by pieces_find. */
static const CtxCand *g_sorted;

/* Order candidate indices by score, best first, then by index. */
static int by_worth(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    double sx = g_sorted[x].score, sy = g_sorted[y].score;
    return sx < sy ? 1 : sx > sy ? -1 : x - y;
}

/* Find the best passages of the best sections, each once, though a section holds those of
 * the ones under it. Returns how many, in *out (owned). */
static int pieces_find(const Bm25 *ix, const char *query, const CtxCand *cand, int ncand, const int *cand2sec,
                       const Sec *sec, int nsec, const VFiles *files, const NoteMeta *meta, Piece **out) {
    int n = 0, *order = malloc((size_t)(ncand ? ncand : 1) * sizeof *order);
    int look = ncand < CTX_LOOK ? ncand : CTX_LOOK;
    Piece *v = malloc((size_t)(look ? look : 1) * CTX_PASSAGES * sizeof *v);
    Ask *ask = ask_new(ix, query);
    int *cand_of = malloc((size_t)(nsec ? nsec : 1) * sizeof *cand_of);
    for (int s = 0; cand_of && s < nsec; s++) cand_of[s] = -1;
    for (int c = 0; cand_of && c < ncand; c++) cand_of[cand2sec[c]] = c;
    for (int i = 0; order && i < ncand; i++) order[i] = i;
    g_sorted = cand;
    if (order) qsort(order, (size_t)ncand, sizeof *order, by_worth);
    for (int i = 0; order && v && ask && cand_of && i < look; i++) {
        Extract x[CTX_PASSAGES];
        const Sec *s = &sec[cand2sec[order[i]]];
        int found = s->line ? extract_best(ask, s->full, s->full_len, s->line, x, CTX_PASSAGES) : 0;
        for (int k = 0; k < found; k++) {
            int had = 0, in = cand2sec[order[i]];
            for (int j = 0; j < n && !had; j++)
                had = x[k].text < v[j].x.text + v[j].x.len && v[j].x.text < x[k].text + x[k].len;
            if (had) continue;
            for (int j = in + 1; j < nsec && sec[j].note == s->note; j++)      /* the innermost heading */
                if (sec[j].line && sec[j].full <= x[k].text && x[k].text < sec[j].full + sec[j].full_len) in = j;
            if (cand_of[in] < 0) continue;             /* found only in what is not shown, a link's address */
            int whole = !x[k].cut && x[k].len >= sec[in].full_len / 4 * 3;
            v[n] = (Piece){ cand_of[in], in, whole, x[k], cand[order[i]].score, 0 };
            v[n].cost = part_cost(piece_json(files->v[s->note], &meta[s->note], &sec[in], &v[n]));
            if (v[n].cost == CTX_NO_COST) continue;
            if (whole) { v[n].x.text = sec[in].full; v[n].x.len = sec[in].full_len; }     /* nothing else of it */
            n++;
        }
    }
    ask_free(ask);
    free(cand_of);
    free(order);
    *out = v;
    return v ? n : 0;
}

/* ---- the overview --------------------------------------------------------- */

/* Tokens of the bundle the overview is chosen from, so that a small answer has the same best
 * passages as a large one. */
#define VIEW_POOL 4000
/* Tokens kept for the one-line matches and the last line, how many matches, and their bytes. */
#define VIEW_LINES_ROOM 550
#define VIEW_LINES 10
#define VIEW_LINE_MOST 150

/* One match: a section, whole or as its abstract, or a passage of one. */
typedef struct { const Sec *s; const Piece *p; int abstract; double score; } Match;

/* Order matches by score, best first. */
static int by_match(const void *a, const void *b) {
    const Match *x = a, *y = b;
    if (x->score != y->score) return x->score < y->score ? 1 : -1;
    return x->s < y->s ? -1 : x->s > y->s;
}

/* Print n bytes of a note as text: without the control characters a terminal would obey. */
static void put_text(FILE *f, const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\r') continue;
        fputc((c < 32 && c != '\n' && c != '\t') || c == 127 ? ' ' : c, f);
    }
}

/* What a match shows: its text in *s, and the line of the note it starts at, 0 if unknown. */
static int match_text(const Match *m, const char **s, size_t *n) {
    if (m->p && !m->p->whole) { *s = m->p->x.text; *n = m->p->x.len; return m->p->x.line; }
    *s = m->abstract ? m->s->abstract : m->s->full;
    *n = m->abstract ? strlen(*s) : m->s->full_len;
    return m->abstract ? 0 : m->s->line;
}

/* Print where a match is: "NOTE:LINE-LAST > HEADING", and what its note says of itself when it
 * was replaced. */
static void put_where(FILE *f, const char *note, const NoteMeta *m, const char *anchor, int line, int last) {
    put_text(f, note, strlen(note));
    if (line) fprintf(f, last > line ? ":%d-%d" : ":%d", line, last);
    if (*anchor) { fputs(" > ", f); put_text(f, anchor, strlen(anchor)); }
    if (m->replaced) {
        fprintf(f, " (%s", m->superseded_by ? "replaced by " : "");
        const char *by = m->superseded_by ? m->superseded_by : m->status;
        put_text(f, by, strlen(by));
        fputc(')', f);
    }
}

/* A match in full, under its place, its date and, when it is only a part, the size of the whole
 * section. The heading is not said twice. Caller frees. */
static char *match_full(const Match *m, const char *note, const NoteMeta *meta) {
    char *out = NULL; size_t size = 0;
    FILE *f = open_memstream(&out, &size);
    if (!f) return NULL;
    const char *s;
    size_t n;
    int line = match_text(m, &s, &n), last = line, part = m->abstract || (m->p && !m->p->whole);
    int date = meta->updated ? meta->updated : meta->date;
    while (n && strchr("\r\n\t ", s[n-1])) n--;
    for (size_t i = 0; i < n; i++) last += s[i] == '\n';
    fputs("== ", f);
    put_where(f, note, meta, m->s->anchor, line, last);
    if (date) fprintf(f, " %04d-%02d-%02d", date / 10000, date / 100 % 100, date % 100);
    if (part) fprintf(f, " [%s of a section of %zu tokens]", m->abstract ? "start" : "part", m->s->full_tokens);
    fputc('\n', f);
    if (!part && *m->s->anchor && *s == '#') {
        const char *nl = memchr(s, '\n', n);
        size_t skip = nl ? (size_t)(nl - s) : n;
        while (skip < n && strchr("\r\n", s[skip])) skip++;
        s += skip; n -= skip;
    }
    if (part && !m->abstract && m->p->x.under_len) { put_text(f, m->p->x.under, m->p->x.under_len); fputc('\n', f); }
    put_text(f, s, n);
    fputs(part && !m->abstract && m->p->x.cut ? " [cut]\n\n" : "\n\n", f);
    return stream_done(f, &out);
}

/* A match in one line: its place and the piece of a line that answers best. Caller frees. */
static char *match_line(const Match *m, const char *note, const NoteMeta *meta, const Ask *ask) {
    char *out = NULL; size_t size = 0;
    FILE *f = open_memstream(&out, &size);
    if (!f) return NULL;
    const char *s, *at = NULL;
    size_t n;
    int line = match_text(m, &s, &n);
    size_t len = extract_line(ask, s, n, VIEW_LINE_MOST, &at);
    for (const char *p = s; line && at && p < at; p++) line += *p == '\n';
    put_where(f, note, meta, m->s->anchor, line, line);
    if (len) { fputs(": ", f); put_text(f, at, len); }
    fputc('\n', f);
    return stream_done(f, &out);
}

/* The overview of a bundle in `budget` tokens, 0 for all of it. Caller frees; NULL on OOM. */
static char *overview(const Ask *ask, size_t budget, Kept kept, const VFiles *files, const NoteMeta *meta, const Sec *sec,
                      const int *cand2sec, int ncand, const Piece *pieces, const Bundle *b, size_t raw_tokens) {
    int n = 0, shown = 0, lines = 0;
    char *body = NULL; size_t size = 0;
    Match *v = malloc((size_t)(b->plan.npick + b->npiece + 1) * sizeof *v);
    char *done = calloc((size_t)(b->plan.npick + b->npiece + 1), 1);
    FILE *f = open_memstream(&body, &size);
    if (!v || !done || !f) { free(v); free(done); if (f) fclose(f); free(body); return NULL; }
    for (int i = 0; i < b->plan.npick; i++) {
        const Sec *s = &sec[cand2sec[b->plan.picks[i].cand]];
        v[n++] = (Match){ s, NULL, b->plan.picks[i].granularity == CTX_ABSTRACT, s->score };
    }
    for (int i = 0; i < b->npiece; i++) v[n++] = (Match){ &sec[pieces[b->piece[i]].sec], &pieces[b->piece[i]], 0, pieces[b->piece[i]].score };
    qsort(v, (size_t)n, sizeof *v, by_match);

    size_t room = budget > 2 * VIEW_LINES_ROOM ? budget - VIEW_LINES_ROOM : budget * 55 / 100, used = 0, foot = 45;
    for (int i = 0; i < n; i++) {
        char *full = match_full(&v[i], files->v[v[i].s->note], &meta[v[i].s->note]);
        size_t cost = part_cost(full ? strdup(full) : NULL);
        /* The best passage may take most of the answer, if it needs to. */
        if (full && cost != CTX_NO_COST && (!budget || used + cost <= (used ? room : budget * 85 / 100) )) {
            fputs(full, f);
            used += cost; done[i] = 1; shown++;
        }
        free(full);
    }
    for (int i = 0; i < n && lines < VIEW_LINES; i++) {
        if (done[i]) continue;
        char *line = match_line(&v[i], files->v[v[i].s->note], &meta[v[i].s->note], ask);
        size_t cost = part_cost(line ? strdup(line) : NULL);
        if (line && cost != CTX_NO_COST && used + cost + foot <= budget) {
            if (!lines++) fputs(shown ? "Also, in one line each:\n" : "", f);
            fputs(line, f);
            used += cost; shown++;
        }
        free(line);
    }
    free(v); free(done);
    if (!stream_done(f, &body)) return NULL;

    char *why = shown ? NULL : why_none(ncand, kept), *out = NULL;
    size_t total = 0;
    for (;;) {                                         /* the last line counts itself */
        f = open_memstream(&out, &size);
        if (!f) break;
        fprintf(f, "%s%s", body, lines ? "\n" : "");
        if (why) fprintf(f, "%s. ", why);
        if (shown && ncand > shown) fprintf(f, "%d more sections match less well. ", ncand - shown);
        if (kept.notes > 0) fprintf(f, "%d notes pass the filters. ", kept.notes);
        if (kept.notes && (ncand > shown || !ncand)) fputs("Search again with other words if something is missing. ", f);
        fprintf(f, "(%zu of %zu tokens)\n", total, raw_tokens);
        if (!stream_done(f, &out)) break;
        size_t is = receipt_estimate_tokens(out, strlen(out));
        if (is <= total) break;
        total = is;
        free(out);
        out = NULL;
    }
    free(why); free(body);
    return out;
}

/* Index a section as document `id`: its text and what it stands under, the note's path and
 * the headings above heading `h` (-1 for none), because a section seldom repeats them. */
static void index_section(Bm25 *ix, int id, const char *note, const TOC *t, int h, const char *text) {
    char *all = NULL;
    size_t n = 0;
    FILE *f = text ? open_memstream(&all, &n) : NULL;
    if (!f) return;
    fprintf(f, "%.*s\n", (int)(strlen(note) - 3), note);          /* without its .md */
    for (int i = h - 1, level = h < 0 ? 0 : t->v[h].level; i >= 0; i--)
        if (t->v[i].level < level) { fprintf(f, "%s\n", t->v[i].title); level = t->v[i].level; }
    fputs(text, f);
    if (fclose(f) == 0) bm25_add(ix, id, all, n);
    free(all);
}

/* Whether the note dir/rel, whose text is src, passes the filters. `seen`: see filter_where. */
static int note_passes(const NoteFilter *q, const char *dir, const char *rel, const char *src, size_t len,
                       const NoteMeta *m, char *seen) {
    char path[4096];
    struct stat st;
    if (!filter_where(q, src, len, seen)) return 0;
    if (!q->since) return 1;
    snprintf(path, sizeof path, "%s/%s", dir, rel);
    return filter_since(q, m, stat(path, &st) == 0 ? st.st_mtime : time(NULL));
}

int agent_context(const char *dir, const char *query, size_t budget, int semantic, const NoteFilter *only, int json) {
    static const NoteFilter all = {0};
    if (!only) only = &all;
    int filtered = only->in || only->nwhere || only->since;
    const char *wrong = filter_wrong(only);
    if (wrong) { printf("{\"ok\":false,\"error\":\"%s\"}\n", wrong); return 1; }
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    VFiles files = {0};
    vault_scan(dir, &files);
    if (files.cut) { vfiles_free(&files); return too_large(); }
    int inside = !only->in;
    for (int k = 0; k < files.n && !inside; k++) inside = filter_in(only, files.v[k]);
    if (!inside) {                                 /* a mistyped folder must not pass for no answer */
        fputs("{\"ok\":false,\"error\":\"no notes in this folder of the vault\",\"in\":", stdout);
        json_str_to(stdout, only->in);
        puts("}");
        vfiles_free(&files);
        return 1;
    }
    NoteMeta *meta = calloc((size_t)(files.n ? files.n : 1), sizeof *meta);
    char *seen = calloc((size_t)only->nwhere + 1, 1);
    if (!meta || !seen) {
        free(meta); free(seen); vfiles_free(&files);
        puts("{\"error\":\"out of memory\"}");
        return 1;
    }
    Kept kept = { filtered ? 0 : -1, NULL };

    Sec   *sec = NULL;
    int    nsec = 0, cap = 0;
    size_t raw_tokens = 0;
    Bm25  *ix = bm25_new();
    char **srcs = calloc((size_t)(files.n ? files.n : 1), sizeof *srcs);

    /* Split every note into sections (preamble + each heading subtree) and index
     * each section's text as drawn for BM25. */
    for (int k = 0; srcs && k < files.n; k++) {
        size_t len, n;
        char *src = srcs[k] = filter_in(only, files.v[k]) ? vault_read(dir, files.v[k], &len) : NULL;
        if (!src) continue;
        meta_read(src, len, &meta[k]);
        if (filtered && !note_passes(only, dir, files.v[k], src, len, &meta[k], seen)) { free(src); srcs[k] = NULL; continue; }
        if (filtered) kept.notes++;
        raw_tokens += receipt_estimate_tokens(src, len);

        Doc *d = render_doc(src, len, RENDER_TEXT_WIDTH, 1);
        TOC t = {0};
        toc_build(d, &t);

        int first_h = (t.n > 0) ? t.v[0].line : (int)d->nline;
        if (first_h > 0) {   /* preamble before the first heading */
            char *plain = section_text(d, 0, first_h);
            char *abst = section_abstract(d, 0, first_h);
            int id = nsec, last = t.n > 0 ? t.v[0].first - 1 : INT_MAX;
            const char *full = source_lines(src, len, 1, &last, &n);
            sec_push(&sec, &nsec, &cap, k, strdup(""), full, n, 1, plain, abst);
            index_section(ix, id, files.v[k], &t, -1, plain);
        }
        for (int i = 0; i < t.n; i++) {
            char *plain = section_text(d, t.v[i].line, t.v[i].end);
            char *abst = section_abstract(d, t.v[i].line, t.v[i].end);
            int id = nsec;
            const char *full = source_lines(src, len, t.v[i].first, &t.v[i].last, &n);
            sec_push(&sec, &nsec, &cap, k, strdup(t.v[i].title), full, n, t.v[i].first, plain, abst);
            index_section(ix, id, files.v[k], &t, i, plain);
        }
        toc_free(&t);
        doc_free(d);
    }
    bm25_finalize(ix);
    for (int i = only->nwhere - 1; i >= 0; i--) if (!seen[i]) kept.no_key = only->where[i];

    /* BM25 base scores. */
    Bm25Hit *hits = malloc((size_t)(nsec ? nsec : 1) * sizeof *hits);
    int nhit = bm25_search(ix, query, hits, nsec);
    for (int h = 0; h < nhit; h++)
        if (hits[h].id >= 0 && hits[h].id < nsec) sec[hits[h].id].score = hits[h].score;
    free(hits);

    /* Optional semantic fusion: blend the lexical score (normalized to [0,1] by
     * the top BM25 score) with each section's embedding cosine to the query, so
     * notes a keyword search misses can still surface. Lexical-only is default. */
    if (semantic) {
        Embedder *emb = embedder_default(CTX_EMBED_DIM);
        if (emb) {
            int dim = emb->dim;
            float *qv = malloc((size_t)dim * sizeof *qv);
            float *sv = malloc((size_t)dim * sizeof *sv);
            if (qv && sv) {
                emb->embed(emb, query, strlen(query), qv);
                double maxb = 0.0;
                for (int s = 0; s < nsec; s++) if (sec[s].score > maxb) maxb = sec[s].score;
                for (int s = 0; s < nsec; s++) {
                    double bn = (maxb > 0.0) ? sec[s].score / maxb : 0.0;
                    emb->embed(emb, sec[s].plain, strlen(sec[s].plain), sv);
                    double cos = embed_cosine(qv, sv, dim);
                    if (cos < 0.0) cos = 0.0;
                    sec[s].score = bn + CTX_SEMANTIC_LAMBDA * cos;
                }
            }
            free(qv); free(sv);
            embedder_free(emb);
        }
    }

    /* Graph prior: a section is boosted by the best base score among sections in
     * its note's 1-hop neighbours, so notes linked to strong matches rank up. */
    Graph g;
    graph_build(dir, &g);
    double *file_best = calloc((size_t)(files.n ? files.n : 1), sizeof *file_best);
    int    *file2node = malloc((size_t)(files.n ? files.n : 1) * sizeof *file2node);
    int    *node2file = malloc((size_t)(g.nn ? g.nn : 1) * sizeof *node2file);
    for (int nidx = 0; nidx < g.nn; nidx++) node2file[nidx] = -1;
    for (int k = 0; k < files.n; k++) {
        file2node[k] = -1;
        for (int nidx = 0; nidx < g.nn; nidx++)
            if (!strcmp(g.node[nidx], files.v[k])) { file2node[k] = nidx; node2file[nidx] = k; break; }
    }
    for (int s = 0; s < nsec; s++)
        if (sec[s].score > file_best[sec[s].note]) file_best[sec[s].note] = sec[s].score;

    double *file_bonus = calloc((size_t)(files.n ? files.n : 1), sizeof *file_bonus);
    for (int k = 0; k < files.n; k++) {
        int nf = file2node[k];
        if (nf < 0) continue;
        double best = 0.0;
        for (int e = 0; e < g.ne; e++) {
            int other = -1;
            if (g.edge[e].from == nf) other = g.edge[e].to;
            else if (g.edge[e].to == nf) other = g.edge[e].from;
            if (other < 0) continue;
            int of = node2file[other];
            if (of >= 0 && file_best[of] > best) best = file_best[of];
        }
        file_bonus[k] = CTX_GRAPH_ALPHA * best;
    }
    for (int s = 0; s < nsec; s++)
        if (sec[s].score > 0.0) sec[s].score += file_bonus[sec[s].note];

    /* What was replaced stays findable, but below an equal answer that still holds. */
    for (int s = 0; s < nsec; s++)
        if (meta[sec[s].note].replaced) sec[s].score *= CTX_REPLACED;

    /* Candidates = sections with a positive score, priced as they will be printed. */
    size_t room = (size_t)(nsec ? nsec : 1);
    CtxCand *cand = malloc(room * sizeof *cand);
    int    *cand2sec = malloc(room * sizeof *cand2sec);
    size_t *list_cost = malloc(room * sizeof *list_cost);
    int     ncand = 0, ok = srcs && cand && cand2sec && list_cost;
    for (int s = 0; s < nsec && ok; s++) {
        if (sec[s].score <= 0.0) continue;
        const char *note = files.v[sec[s].note];
        const NoteMeta *m = &meta[sec[s].note];
        cand2sec[ncand] = s;
        list_cost[ncand] = part_cost(left_out_json(note, m, &sec[s]));
        cand[ncand++] = (CtxCand){ sec[s].note, sec[s].score, part_cost(chunk_json(note, m, &sec[s], 0)),
                                   part_cost(chunk_json(note, m, &sec[s], 1)) };
        ok = list_cost[ncand-1] != CTX_NO_COST && cand[ncand-1].full_tokens != CTX_NO_COST &&
             cand[ncand-1].abstract_tokens != CTX_NO_COST;
    }

    /* The budget pays for the whole printed line, frame included, so the room for
     * its parts is found by measuring: try all of it, then halve the gap between the
     * largest room that fitted and the smallest that did not. With no room at all
     * the answer has no sections, and is printed whatever it costs. */
    Piece *pieces = NULL;
    int npiece = ok && budget ? pieces_find(ix, query, cand, ncand, cand2sec, sec, nsec, &files, meta, &pieces) : 0;
    /* A passage with the words asked for says more than the opening lines of its section. */
    for (int c = 0; c < ncand; c++)
        for (int p = 0; p < npiece; p++)
            if (pieces[p].x.text >= sec[cand2sec[c]].full && pieces[p].x.text < sec[cand2sec[c]].full + sec[cand2sec[c]].full_len)
                { cand[c].abstract_tokens = CTX_NO_COST; break; }
    char *line = NULL;
    Bundle bundle = {0};
    size_t fits = 0, over = budget + 1, avail = budget;
    if (ok && !json) {
        Ask *ask = ask_new(ix, query);
        bundle = pack_bundle(cand, ncand, list_cost, pieces, npiece, sec, cand2sec, budget > VIEW_POOL ? budget : VIEW_POOL, budget == 0);
        if (ask) line = overview(ask, budget, kept, &files, meta, sec, cand2sec, ncand, pieces, &bundle, raw_tokens);
        ask_free(ask);
    }
    while (ok && json) {
        bundle = pack_bundle(cand, ncand, list_cost, pieces, npiece, sec, cand2sec, avail, budget == 0);
        /* The receipt counts the line it is part of: render until its digits agree.
         * A higher bill never shortens the line, so this settles. */
        Receipt r = { 0, raw_tokens };
        for (;;) {
            line = context_json(query, budget, semantic, kept, &files, meta, sec, cand2sec, pieces, &bundle, &r);
            size_t used = line ? receipt_estimate_tokens(line, strlen(line)) : r.used_tokens;
            if (used == r.used_tokens) break;
            r.used_tokens = used;
            free(line);
        }
        if (!line || budget == 0) break;
        if (r.used_tokens <= budget) fits = avail; else over = avail;
        if (avail == fits && over - fits <= 1) break;
        avail = over - fits <= 1 ? fits : fits + (over - fits) / 2;
        free(line);
        bundle_free(&bundle);
    }
    int rc = line ? 0 : 1;
    fputs(line ? line : "{\"error\":\"out of memory\"}\n", stdout);
    free(line);

    /* Cleanup. */
    bundle_free(&bundle);
    free(pieces);
    free(list_cost);
    free(cand); free(cand2sec);
    free(file_best); free(file_bonus); free(file2node); free(node2file);
    graph_free(&g);
    for (int s = 0; s < nsec; s++) { free(sec[s].anchor); free(sec[s].plain); free(sec[s].abstract); }
    free(sec);
    for (int k = 0; srcs && k < files.n; k++) free(srcs[k]);
    free(srcs);
    bm25_free(ix);
    for (int k = 0; k < files.n; k++) meta_free(&meta[k]);
    free(meta); free(seen);
    vfiles_free(&files);
    return rc;
}
