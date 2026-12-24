/* agent_context.c — `glance --context`: split a vault into sections, rank them for a
 * question and print the best under a token budget (see agent.h). */
#include "agent.h"
#include "agent_out.h"
#include "receipt.h"
#include "context.h"
#include "bm25.h"
#include "extract.h"
#include "source.h"
#include "vault.h"
#include "graph.h"
#include "meta.h"
#include "util.h"

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* One section of a note, as the note's own lines. */
typedef struct {
    int    note;             /* file index (note_id for diversity) */
    int    up;               /* how many sections before it is the one it is in, 0 for none */
    int    title;            /* its heading is the title of the note, the only one of level 1 */
    char  *anchor;           /* its heading, or "" for lines that no heading is above (owned) */
    const char *full;        /* its lines, inside the note's source */
    size_t full_len;
    size_t head_len;         /* how much of that is the heading */
    int    line;             /* the first of them in the note */
    size_t full_tokens;
    double score;            /* that of its best passage */
} Sec;

/* The sections of all the notes, those of each note together and in their order. */
typedef struct { Sec *v; int n, cap; } Secs;

/* The innermost section around `text`, given the last one that starts at or before it, or NULL. */
static const Sec *sec_around(const Sec *s, const char *text) {
    while (s->full + s->full_len <= text) {
        if (!s->up) return NULL;
        s -= s->up;
    }
    return s;
}

/* Add lines `first` to `last` of note `k`, whose source `src` must outlive them, as the section
 * of heading `h`, or of none when it is NULL. */
static void sec_push(Secs *all, int k, const char *src, size_t len, const Head *h, int first, int last) {
    size_t n, head = 0;
    int top = h ? first + h->span - 1 : 0;
    const char *full = source_lines(src, len, first, &last, &n);
    if (h) source_lines(src, len, first, &top, &head);
    if (!n) return;
    if (all->n == all->cap) { all->cap = all->cap ? all->cap * 2 : 256; all->v = realloc(all->v, (size_t)all->cap * sizeof *all->v); }
    Sec *s = &all->v[all->n++];
    const Sec *up = all->n > 1 && s[-1].note == k ? sec_around(s - 1, full) : NULL;
    *s = (Sec){ .note = k, .up = up ? (int)(s - up) : 0, .anchor = strdup(h ? h->title : ""), .full = full, .full_len = n,
                .head_len = head, .line = first, .full_tokens = receipt_estimate_tokens(full, n) };
}

/* List the sections of note `k`: one for each heading, and one without a name for each run of
 * lines in none of those, before the first heading or after a list item that was one. */
static void secs_of_note(Secs *all, int k, const char *src, size_t len, const Source *s) {
    int next = 1, tops = 0;                        /* the first line that is in no section yet */
    for (int i = 0; i < s->nhead; i++) tops += s->head[i].level == 1 && !s->head[i].depth;
    for (int i = 0; i < s->nhead; i++) {
        const Head *h = &s->head[i];
        if (!h->line || !*h->title) continue;
        if (h->line > next) sec_push(all, k, src, len, NULL, next, h->line - 1);
        sec_push(all, k, src, len, h, h->line, h->last);
        all->v[all->n-1].title = tops == 1 && h->level == 1 && !h->depth;
        if (h->last >= next) next = h->last + 1;
    }
    sec_push(all, k, src, len, NULL, next, INT_MAX);
}

/* Strength of the graph prior relative to a section's own BM25 score. */
#define CTX_GRAPH_ALPHA 0.25
/* What is left of the score of a section whose note says it was replaced. On ten invented
 * pairs of an old and a new decision (2026-12-24) anything from 0.4 to 0.85 put the new one
 * first in 9, and 1 in 3; the old one stayed first in all 10 when only it had the answer. */
#define CTX_REPLACED 0.7

/* Share of a budget, as a divisor, that the list of left-out sections may take
 * from the sections that fit. */
#define CTX_MANIFEST_SHARE 12
/* How many of the best passages may be shown. */
#define CTX_LOOK 600
/* What the words of a whole note count for each of its passages, beside the passage's own. */
#define CTX_NOTE 0.5
/* Bytes a passage may leave out of its section and still be given as the whole of it, beside a
 * third of its own: saying that it is a part takes as many. */
#define CTX_REST 40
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
static char *chunk_json(const char *note, const NoteMeta *m, const Sec *s) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    fputs("{\"note\":", f);        json_str_to(f, note);
    fputs(",\"anchor\":", f);      json_str_to(f, s->anchor);
    meta_json(f, m);
    fprintf(f, ",\"granularity\":\"section\",\"score\":%.3f,\"text\":", s->score);
    json_text(f, s->full, s->full_len);
    fprintf(f, ",\"tokens\":%zu},", s->full_tokens);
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
    if (p->whole) return chunk_json(note, m, s);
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

/* What an answer holds: whole sections, then passages of others, then the names of the best
 * sections left out. */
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
static char *context_json(const char *query, size_t budget, Kept kept, const VFiles *files,
                          const NoteMeta *meta, const Sec *sec, const int *cand2sec, const Piece *pieces, const Bundle *b,
                          const Receipt *r) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    const CtxPlan *plan = &b->plan;
    fputs("{\"query\":", f);
    json_str_to(f, query);
    fprintf(f, ",\"budget_tokens\":%zu,", budget);
    if (kept.notes >= 0) fprintf(f, "\"filtered_notes\":%d,", kept.notes);
    if (plan->npick + b->npiece == 0) message_json(f, plan, kept);
    int bad = 0;
    fputs("\"chunks\":[", f);
    for (int i = 0; i < plan->npick; i++) {
        const Sec *s = &sec[cand2sec[plan->pick[i]]];
        bad |= put_part(f, chunk_json(files->v[s->note], &meta[s->note], s), i + 1 == plan->npick + b->npiece);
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
        const Sec *s = &sec[cand2sec[plan->pick[i]]];
        if (p->x.text >= s->full && p->x.text < s->full + s->full_len) return 1;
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
            if (sec[cand2sec[b->plan.pick[k]]].note == sec[pieces[i].sec].note) worth[i] *= PIECE_REPEAT;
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

/* Order passages by score, best first, then as they stand in the vault. */
static int by_score(const void *a, const void *b) {
    const Piece *x = a, *y = b;
    if (x->score != y->score) return x->score < y->score ? 1 : -1;
    if (x->sec != y->sec) return x->sec - y->sec;
    return x->x.text < y->x.text ? -1 : x->x.text > y->x.text;
}

/* Bring the best passages to the front of v, ready to be shown. Returns how many. */
static int pieces_best(const Ask *ask, Piece *v, int n, const Sec *sec) {
    if (n) qsort(v, (size_t)n, sizeof *v, by_score);
    int k = 0;
    for (; k < n && k < CTX_LOOK && v[k].score > 0.0; k++) {
        const Sec *s = &sec[v[k].sec];
        extract_ready(ask, s->full, s->line, &v[k].x);
        v[k].whole = !v[k].x.cut && s->full_len - s->head_len <= v[k].x.len / 3 * 4 + CTX_REST;
        if (v[k].whole) { v[k].x.text = s->full; v[k].x.len = s->full_len; }          /* nothing else of it */
    }
    return k;
}

/* ---- the overview --------------------------------------------------------- */

/* Tokens kept for the one-line matches and the last line, how many matches, and their bytes. */
#define VIEW_LINES_ROOM 550
#define VIEW_LINES 10
#define VIEW_LINE_MOST 150
/* Columns of a heading: a paragraph over a line of === is one too. */
#define VIEW_HEAD_MOST 200

/* One match: a section, or a passage of it. */
typedef struct { const Sec *s; const Piece *p; double score; } Match;

/* Order matches by score, best first. */
static int by_match(const void *a, const void *b) {
    const Match *x = a, *y = b;
    if (x->score != y->score) return x->score < y->score ? 1 : -1;
    if (x->p && y->p) return x->p < y->p ? -1 : x->p > y->p;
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

/* What a match shows: its text in *s, and the line of the note it starts at. */
static int match_text(const Match *m, const char **s, size_t *n) {
    int part = m->p && !m->p->whole;
    *s = part ? m->p->x.text : m->s->full;
    *n = part ? m->p->x.len : m->s->full_len;
    return part ? m->p->x.line : m->s->line;
}

/* Whether what match i shows is in one before it that was shown: a section holds those under it. */
static int is_told(const Match *v, const char *done, int i) {
    const char *s, *t;
    size_t n, len;
    match_text(&v[i], &s, &n);
    for (int k = 0; k < i; k++) {
        if (!done[k]) continue;
        match_text(&v[k], &t, &len);
        if (s >= t && s < t + len) return 1;
    }
    return 0;
}

/* Print " > HEADING" for a section, after the headings above it, so that it says what it is about
 * and names the section for --section. The title of the note is not one of those: it mostly
 * repeats the file's name. */
static void put_heads(FILE *f, const Sec *s, int last) {
    size_t n = strlen(s->anchor), most = u8_fit(s->anchor, n, VIEW_HEAD_MOST, NULL);
    if (s->up) put_heads(f, s - s->up, 0);
    if (!n || (!last && s->title)) return;
    fputs(" > ", f);
    put_text(f, s->anchor, most);
    if (most < n) fputs("…", f);
}

/* Print where a match is: "NOTE:LINE-LAST > HEADINGS", and what its note says of itself when it
 * was replaced. */
static void put_where(FILE *f, const char *note, const NoteMeta *m, const Sec *s, int line, int last) {
    put_text(f, note, strlen(note));
    fprintf(f, last > line ? ":%d-%d" : ":%d", line, last);
    put_heads(f, s, 1);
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
    int line = match_text(m, &s, &n), last = line, part = m->p && !m->p->whole;
    int date = meta->updated ? meta->updated : meta->date;
    while (n && strchr("\r\n\t ", s[n-1])) n--;
    for (size_t i = 0; i < n; i++) last += s[i] == '\n';
    fputs("== ", f);
    put_where(f, note, meta, m->s, line, last);
    if (date) fprintf(f, " %04d-%02d-%02d", date / 10000, date / 100 % 100, date % 100);
    if (part) fprintf(f, " [part of a section of %zu tokens]", m->s->full_tokens);
    fputc('\n', f);
    if (!part && strlen(m->s->anchor) <= VIEW_HEAD_MOST) {
        size_t skip = m->s->head_len < n ? m->s->head_len : n;
        while (skip < n && strchr("\r\n", s[skip])) skip++;
        s += skip; n -= skip;
    }
    if (part && m->p->x.under_len) { put_text(f, m->p->x.under, m->p->x.under_len); fputc('\n', f); }
    put_text(f, s, n);
    fputs(part && m->p->x.cut ? " [cut]\n\n" : n ? "\n\n" : "\n", f);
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
    for (const char *p = s; at && p < at; p++) line += *p == '\n';
    put_where(f, note, meta, m->s, line, line);
    if (len) { fputs(": ", f); put_text(f, at, len); }
    fputc('\n', f);
    return stream_done(f, &out);
}

/* The overview of a bundle in `budget` tokens, 0 for all of it. Caller frees; NULL on OOM. */
static char *overview(const Ask *ask, size_t budget, Kept kept, const VFiles *files, const NoteMeta *meta, const Sec *sec, int nsec,
                      const int *cand2sec, int ncand, const Piece *pieces, int npiece, size_t raw_tokens) {
    int n = 0, shown = 0, lines = 0;
    char *body = NULL; size_t size = 0;
    Match *v = malloc((size_t)(ncand + npiece + 1) * sizeof *v);
    char *done = calloc((size_t)(ncand + npiece + 1), 1), *told = calloc((size_t)nsec + 1, 1);
    FILE *f = open_memstream(&body, &size);
    if (!v || !done || !told || !f) { free(v); free(done); free(told); if (f) fclose(f); free(body); return NULL; }
    for (int i = 0; i < ncand && !budget; i++) v[n++] = (Match){ &sec[cand2sec[i]], NULL, sec[cand2sec[i]].score };
    for (int i = 0; i < npiece && budget; i++) v[n++] = (Match){ &sec[pieces[i].sec], &pieces[i], pieces[i].score };
    if (n) qsort(v, (size_t)n, sizeof *v, by_match);

    size_t room = budget > 2 * VIEW_LINES_ROOM ? budget - VIEW_LINES_ROOM : budget * 55 / 100, used = 0, foot = 45;
    for (int i = 0; i < n; i++) {
        if (is_told(v, done, i)) {
            done[i] = 1; shown += !told[v[i].s - sec]; told[v[i].s - sec] = 1;
            continue;
        }
        char *full = match_full(&v[i], files->v[v[i].s->note], &meta[v[i].s->note]);
        size_t cost = part_cost(full ? strdup(full) : NULL);
        /* The best passage may take most of the answer, if it needs to. */
        if (full && cost != CTX_NO_COST && (!budget || used + cost <= (used ? room : budget * 85 / 100) )) {
            fputs(full, f);
            used += cost; done[i] = 1; shown += !told[v[i].s - sec]; told[v[i].s - sec] = 1;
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
            used += cost; shown += !told[v[i].s - sec]; told[v[i].s - sec] = 1;
        }
        free(line);
    }
    free(v); free(done); free(told);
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

/* A growing list of passages. */
typedef struct { Piece *v; int n, cap; } Pieces;

/* List the passages of a note, whose sections are sec[from] to sec[to-1], and index each: its
 * text, and what it stands under, the note's path and the headings, because a passage seldom
 * repeats them. A heading is a passage only when nothing is under it. */
static void index_passages(Bm25 *ix, Pieces *all, const char *note, const char *src, size_t len, const Sec *sec, int from, int to) {
    Extract *x = NULL;
    size_t mark = from < to ? (size_t)(sec[from].full - src) : 0;     /* a byte order mark is in no section */
    int n = from < to ? extract_all(src + mark, len - mark, &x) : 0, next = from;
    for (int k = 0; k < n; k++) {
        Extract e = x[k];
        while (next < to && sec[next].full <= e.text) next++;
        const Sec *in = next > from ? sec_around(&sec[next - 1], e.text) : NULL;
        if (!in) continue;
        const char *end = in->full + in->full_len, *stop = next < to && sec[next].full < end ? sec[next].full : end;
        if (e.text + e.len > stop) {                                  /* a quote or an item can hold a heading: cut there */
            e.len = (size_t)(stop - e.text);
            x[k].len -= e.len;
            x[k--].text = stop;                                       /* the rest is the next passage */
        }
        int bare = e.text + e.len <= in->full + in->head_len;         /* it is only the heading */
        if (bare && (stop < end || (k + 1 < n && x[k+1].text < end))) continue;

        char *text = NULL;
        size_t size = 0;
        FILE *f = open_memstream(&text, &size);
        if (!f) break;
        fprintf(f, "%.*s\n", (int)(strlen(note) - 3), note);          /* without its .md */
        for (const Sec *s = in; s; s = s->up ? s - s->up : NULL) fprintf(f, "%s\n", s->anchor);
        if (!bare) {
            extract_words(f, e.under, e.under_len);
            fputc('\n', f);
            extract_words(f, e.text, e.len);
        }
        if (all->n == all->cap) {
            int cap = all->cap ? all->cap * 2 : 256;
            Piece *v = realloc(all->v, (size_t)cap * sizeof *v);
            if (v) { all->v = v; all->cap = cap; }
        }
        if (fclose(f) == 0 && all->n < all->cap && bm25_add(ix, all->n, text, size) == 0)
            all->v[all->n++] = (Piece){ .sec = (int)(in - sec), .x = e };
        free(text);
    }
    free(x);
}

/* Index a whole note as document `id`: its path and its words, those of its frontmatter apart. */
static void index_note(Bm25 *ix, int id, const char *note, const Source *s) {
    char *text = NULL;
    size_t n = 0;
    FILE *f = open_memstream(&text, &n);
    if (!f) return;
    fprintf(f, "%.*s\n", (int)(strlen(note) - 3), note);
    extract_words(f, s->text, s->len);
    if (fclose(f) == 0) bm25_add(ix, id, text, n);
    free(text);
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

int agent_context(const char *dir, const char *query, size_t budget, const NoteFilter *only, int json) {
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

    Secs   secs = {0};
    size_t raw_tokens = 0;
    Bm25  *ix = bm25_new(), *notes = bm25_new();         /* the passages, and the notes whole */
    Pieces found = {0};
    char **srcs = calloc((size_t)(files.n ? files.n : 1), sizeof *srcs);
    int    ok = srcs != NULL;

    /* Read every note, list its sections and index its passages. */
    for (int k = 0; ok && k < files.n; k++) {
        size_t len;
        char *src = srcs[k] = filter_in(only, files.v[k]) ? vault_read(dir, files.v[k], &len) : NULL;
        if (!src) continue;
        meta_read(src, len, &meta[k]);
        if (filtered && !note_passes(only, dir, files.v[k], src, len, &meta[k], seen)) { free(src); srcs[k] = NULL; continue; }
        if (filtered) kept.notes++;
        raw_tokens += receipt_estimate_tokens(src, len);

        Source s;
        ok = source_open(&s, src, len) == 0;
        if (ok) {
            int first = secs.n;
            secs_of_note(&secs, k, src, len, &s);
            index_passages(ix, &found, files.v[k], src, len, secs.v, first, secs.n);
            index_note(notes, k, files.v[k], &s);
        }
        source_close(&s);
    }
    Sec *sec = secs.v;
    int  nsec = secs.n;
    bm25_finalize(ix);
    bm25_finalize(notes);
    for (int i = only->nwhere - 1; i >= 0; i--) if (!seen[i]) kept.no_key = only->where[i];

    /* What a passage is worth: its own words, half as much those of its note, and up to twice
     * that when it holds all that was asked. */
    int most = found.n > files.n ? found.n : files.n;
    Bm25Hit *hits = malloc((size_t)(most ? most : 1) * sizeof *hits);
    double *of_note = calloc((size_t)(files.n ? files.n : 1), sizeof *of_note);
    int nhit = hits && of_note ? bm25_search(notes, query, hits, files.n) : 0;
    for (int h = 0; h < nhit; h++) of_note[hits[h].id] = hits[h].score;
    nhit = hits && of_note ? bm25_search(ix, query, hits, found.n) : 0;
    for (int h = 0; h < nhit; h++)
        found.v[hits[h].id].score = (hits[h].score + CTX_NOTE * of_note[sec[found.v[hits[h].id].sec].note]) * (1.0 + hits[h].cover);
    free(hits);
    free(of_note);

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
    for (int p = 0; p < found.n; p++)
        if (found.v[p].score > file_best[sec[found.v[p].sec].note]) file_best[sec[found.v[p].sec].note] = found.v[p].score;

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
    for (int p = 0; p < found.n; p++) {
        Sec *s = &sec[found.v[p].sec];
        if (found.v[p].score <= 0.0) continue;
        found.v[p].score += file_bonus[s->note];
        /* What was replaced stays findable, but below an equal answer that still holds. */
        if (meta[s->note].replaced) found.v[p].score *= CTX_REPLACED;
        if (found.v[p].score > s->score) s->score = found.v[p].score;
    }

    /* Candidates = sections with a positive score, priced as they will be printed. */
    size_t room = (size_t)(nsec ? nsec : 1);
    CtxCand *cand = malloc(room * sizeof *cand);
    int    *cand2sec = malloc(room * sizeof *cand2sec);
    size_t *list_cost = malloc(room * sizeof *list_cost);
    int     ncand = 0;
    ok = ok && cand && cand2sec && list_cost;
    for (int s = 0; s < nsec && ok; s++) {
        if (sec[s].score <= 0.0) continue;
        const char *note = files.v[sec[s].note];
        const NoteMeta *m = &meta[sec[s].note];
        cand2sec[ncand] = s;
        if (!json) { ncand++; continue; }
        list_cost[ncand] = part_cost(left_out_json(note, m, &sec[s]));
        cand[ncand++] = (CtxCand){ sec[s].note, sec[s].score, part_cost(chunk_json(note, m, &sec[s])) };
        ok = list_cost[ncand-1] != CTX_NO_COST && cand[ncand-1].tokens != CTX_NO_COST;
    }

    /* The budget pays for the whole printed line, frame included, so the room for
     * its parts is found by measuring: try all of it, then halve the gap between the
     * largest room that fitted and the smallest that did not. With no room at all
     * the answer has no sections, and is printed whatever it costs. */
    Ask *ask = ask_new(ix, query);
    Piece *pieces = found.v;
    int npiece = ok && ask && budget ? pieces_best(ask, pieces, found.n, sec) : 0;
    int *cand_of = malloc((size_t)(nsec ? nsec : 1) * sizeof *cand_of);
    for (int c = 0; cand_of && c < ncand; c++) cand_of[cand2sec[c]] = c;
    for (int p = 0; cand_of && p < npiece && json; p++) {
        const Sec *s = &sec[pieces[p].sec];
        pieces[p].cand = cand_of[pieces[p].sec];
        pieces[p].cost = part_cost(piece_json(files.v[s->note], &meta[s->note], s, &pieces[p]));
    }
    free(cand_of);
    char *line = NULL;
    Bundle bundle = {0};
    size_t fits = 0, over = budget + 1, avail = budget;
    if (ok && ask && !json) line = overview(ask, budget, kept, &files, meta, sec, nsec, cand2sec, ncand, pieces, npiece, raw_tokens);
    while (ok && json) {
        bundle = pack_bundle(cand, ncand, list_cost, pieces, npiece, sec, cand2sec, avail, budget == 0);
        /* The receipt counts the line it is part of: render until its digits agree.
         * A higher bill never shortens the line, so this settles. */
        Receipt r = { 0, raw_tokens };
        for (;;) {
            line = context_json(query, budget, kept, &files, meta, sec, cand2sec, pieces, &bundle, &r);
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
    ask_free(ask);
    free(pieces);
    free(list_cost);
    free(cand); free(cand2sec);
    free(file_best); free(file_bonus); free(file2node); free(node2file);
    graph_free(&g);
    for (int s = 0; s < nsec; s++) free(sec[s].anchor);
    free(sec);
    for (int k = 0; srcs && k < files.n; k++) free(srcs[k]);
    free(srcs);
    bm25_free(ix);
    bm25_free(notes);
    for (int k = 0; k < files.n; k++) meta_free(&meta[k]);
    free(meta); free(seen);
    vfiles_free(&files);
    return rc;
}
