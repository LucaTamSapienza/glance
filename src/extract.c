/* extract.c — the lines of a section that answer a question best (see extract.h). */
#include "extract.h"
#include "terms.h"

#include <stdlib.h>
#include <string.h>

/* Bytes of the longest passage: a longer one is cut around the words asked for. */
#define PASSAGE_MOST 1600
/* A table up to this many bytes is one passage; the rows of a longer one are taken singly. */
#define TABLE_MOST 800
/* Bytes of `under` at most. */
#define UNDER_MOST 240
/* How deep the items of a list are followed. */
#define NEST_MOST 8

typedef struct { char term[TERM_MAX]; double worth; } Word;
struct Ask { Word *word; int n; };

Ask *ask_new(const Bm25 *ix, const char *question) {
    Ask *a = calloc(1, sizeof *a);
    size_t len = strlen(question);
    if (a) a->word = malloc((len + 1) * sizeof *a->word);
    if (!a || !a->word) { free(a); return NULL; }
    int all = !terms_telling(question);
    char term[TERM_MAX];
    for (size_t at = 0; term_next(question, len, &at, term); ) {
        int k = 0;
        while (k < a->n && strcmp(a->word[k].term, term)) k++;
        double worth = bm25_worth(ix, term);
        if (k < a->n || worth <= 0.0 || (!all && term_is_filler(term))) continue;
        memcpy(a->word[a->n].term, term, sizeof term);
        a->word[a->n++].worth = worth;
    }
    return a;
}

void ask_free(Ask *a) {
    if (a) free(a->word);
    free(a);
}

/* What the n bytes at s are worth: each word of the question counts once. */
static double worth_of(const Ask *a, const char *s, size_t n) {
    double sum = 0.0;
    char term[TERM_MAX];
    unsigned long long had = 0;                        /* words past the 64th are not told apart */
    for (size_t at = 0; term_next(s, n, &at, term); )
        for (int k = 0; k < a->n && k < 64; k++)
            if (!(had >> k & 1) && !strcmp(a->word[k].term, term)) { had |= 1ULL << k; sum += a->word[k].worth; }
    return sum;
}

/* Whether c only separates words. */
static int blank(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

/* Where a line of text may be cut at or before s[n]: after a blank, or else between characters. */
static size_t cut_at(const char *s, size_t n) {
    size_t k = n;
    while (k > 0 && n - k < 80 && !blank(s[k-1])) k--;
    if (k > 0 && blank(s[k-1])) return k;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return n;
}

/* The passages found so far, best first. */
typedef struct { const Ask *ask; Extract *out; int n, most; } Best;

/* Offer the passage [s, s+n) with what it stands under. */
static void offer(Best *b, const char *s, size_t n, const char *under, size_t under_len) {
    Extract e = { .under = under, .under_len = under_len };
    while (n && blank(s[n-1])) n--;
    if (n > PASSAGE_MOST) {                            /* the piece with most of what was asked */
        size_t best = 0;
        double top = -1.0;
        for (size_t at = 0; at < n; at += PASSAGE_MOST / 4) {
            size_t from = cut_at(s, at), take = n - from < PASSAGE_MOST ? n - from : PASSAGE_MOST;
            double w = worth_of(b->ask, s + from, take);
            if (w > top) { top = w; best = from; }
        }
        size_t take = n - best;
        if (take > PASSAGE_MOST) take = cut_at(s + best, PASSAGE_MOST);
        s += best;
        n = take;
        e.cut = 1;
        while (n && blank(s[n-1])) n--;
        while (n && (*s == '\n' || *s == '\r')) { s++; n--; }
    }
    e.text = s;
    e.len = n;
    e.score = worth_of(b->ask, s, n);
    if (e.score <= 0.0) return;
    int k = b->n < b->most ? b->n : b->most;           /* sorted in; the first of equals stays first */
    while (k > 0 && b->out[k-1].score < e.score) { if (k < b->most) b->out[k] = b->out[k-1]; k--; }
    if (k == b->most) return;
    b->out[k] = e;
    if (b->n < b->most) b->n++;
}

/* The start of the line at s, up to n bytes, short enough to stand above a passage. */
static size_t short_line(const char *s, size_t n) {
    const char *nl = memchr(s, '\n', n);
    if (nl) n = (size_t)(nl - s);
    while (n && blank(s[n-1])) n--;
    return n > UNDER_MOST ? cut_at(s, UNDER_MOST) : n;
}

/* Columns of indent of the line at s, and in *text where it starts. */
static int indent(const char *s, size_t n, size_t *text) {
    int col = 0;
    size_t i = 0;
    for (; i < n && (s[i] == ' ' || s[i] == '\t'); i++) col += s[i] == '\t' ? 4 - col % 4 : 1;
    *text = i;
    return col;
}

/* Whether the text at s starts a list item: "- ", "* ", "+ ", "1. " or "1) ". */
static int is_item(const char *s, size_t n) {
    size_t i = 0;
    if (n > 1 && strchr("-*+", s[0])) return blank(s[1]);
    while (i < n && i < 9 && s[i] >= '0' && s[i] <= '9') i++;
    return i && i + 1 < n && (s[i] == '.' || s[i] == ')') && blank(s[i+1]);
}

/* What a run of lines is. */
enum { NONE, TEXT, ITEM, TABLE, FENCE };

/* Offer a table: whole when it is short, else row by row under its header. */
static void offer_table(Best *b, const char *s, size_t n) {
    if (n <= TABLE_MOST) { offer(b, s, n, NULL, 0); return; }
    size_t head = short_line(s, n), row = 0;
    for (size_t at = 0; at < n; row++) {
        const char *nl = memchr(s + at, '\n', n - at);
        size_t len = nl ? (size_t)(nl - s) + 1 - at : n - at;
        if (row != 1) offer(b, s + at, len, row ? s : NULL, row ? head : 0);     /* 1 is the line of dashes */
        at += len;
    }
}

int extract_best(const Ask *a, const char *src, size_t len, int first, Extract *out, int most) {
    Best b = { a, out, 0, most };
    struct { int col; const char *s; size_t n; } item[NEST_MOST];     /* the items the line is in */
    int items = 0, kind = NONE;
    const char *intro = NULL;                                         /* the "...:" a list comes after */
    size_t intro_len = 0, from = 0;
    char fence = 0;
    const char *under = NULL;
    size_t under_len = 0;

    for (size_t at = 0; at <= len; ) {
        const char *nl = at < len ? memchr(src + at, '\n', len - at) : NULL;
        size_t n = nl ? (size_t)(nl - src) + 1 - at : len - at, text;
        const char *line = src + at;
        int col = indent(line, n, &text), end = at == len;
        const char *t = line + text;
        size_t tn = n - text;
        int empty = !tn || blank(*t), marks = tn > 2 && (*t == '`' || *t == '~') && t[1] == *t && t[2] == *t;

        if (kind == FENCE && !end) {                                  /* code runs to its closing marks */
            if (marks && *t == fence) { offer(&b, src + from, at + n - from, under, under_len); kind = NONE; }
            at += n;
            continue;
        }
        int next = end || empty ? NONE : marks ? FENCE : *t == '|' ? TABLE : is_item(t, tn) ? ITEM : TEXT;
        int title = next == TEXT && col < 4 && *t == '#';
        int goes_on = kind != NONE && next == kind && kind != ITEM && !title;
        if (kind == ITEM && next == TEXT && !title) goes_on = 1;      /* the rest of an item */
        if (!goes_on && kind != NONE) {
            if (kind == TABLE) offer_table(&b, src + from, at - from);
            else offer(&b, src + from, at - from, under, under_len);
            if (kind == TEXT) {
                size_t e = at;
                while (e > from && blank(src[e-1])) e--;
                size_t s = e;
                while (s > from && src[s-1] != '\n') s--;
                intro = e > from && src[e-1] == ':' ? src + s : NULL;
                intro_len = intro ? short_line(intro, e - s) : 0;
            }
            kind = NONE;
        }
        if (end) break;
        if (title) { intro = NULL; items = 0; }
        else if (next != NONE && !goes_on) {
            from = at;
            kind = next;
            under = NULL;
            under_len = 0;
            if (next == FENCE) fence = *t;
            while (items && item[items-1].col >= col) items--;
            if (next == TEXT && !col) intro = NULL;
            if (items) { under = item[items-1].s; under_len = item[items-1].n; }
            else if (next == ITEM && intro) { under = intro; under_len = intro_len; }
            if (next == ITEM && items < NEST_MOST) {
                item[items].col = col;
                item[items].s = t;
                item[items++].n = short_line(t, tn);
            }
        }
        at += n;
    }
    for (int i = 0; i < b.n; i++) {                                   /* now where they are */
        Extract *e = &out[i];
        e->line = first;
        for (const char *p = src; p < e->text; p++) e->line += *p == '\n';
        e->last = e->line;
        for (const char *p = e->text; p < e->text + e->len; p++) e->last += *p == '\n';
    }
    return b.n;
}

size_t extract_line(const Ask *a, const char *src, size_t len, size_t most, const char **at) {
    size_t best = 0;
    double top = -1.0;
    for (size_t i = 0, n; i < len; i += n + 1) {
        const char *s = src + i, *nl = memchr(s, '\n', len - i);
        n = nl ? (size_t)(nl - s) : len - i;
        size_t end = n, from = 0, text = 0;
        while (end && blank(s[end-1])) end--;
        while (from < end && blank(s[from])) from++;
        while (from + text < end && strchr("|-: ", s[from+text])) text++;
        if (from + text == end || s[from] == '#') continue;
        for (size_t k = from; k < end; ) {
            size_t take = end - k > most ? cut_at(s + k, most) : end - k;
            double w = worth_of(a, s + k, take);
            if (w > top) { top = w; best = take; *at = s + k; }
            if (k + take >= end) break;
            size_t next = cut_at(s + k, most / 2);
            k += next ? next : take;
        }
    }
    while (best && blank((*at)[best-1])) best--;
    return best;
}
