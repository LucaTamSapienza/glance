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
            if (!(had >> k & 1) && !strcmp(a->word[k].term, term)) had |= 1ULL << k;
    for (int k = 0; k < a->n && k < 64; k++) if (had >> k & 1) sum += a->word[k].worth;
    return sum;                                        /* the same words give the same sum, in any order */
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

/* The passages found so far, in their order. */
typedef struct { Extract *v; int n, cap; } List;

/* Add the passage [s, s+n) with what it stands under. Out of memory it is left out. */
static void add(List *l, const char *s, size_t n, const char *under, size_t under_len) {
    while (n && blank(s[n-1])) n--;
    if (!n) return;
    if (l->n == l->cap) {
        int cap = l->cap ? l->cap * 2 : 8;
        Extract *v = realloc(l->v, (size_t)cap * sizeof *v);
        if (!v) return;
        l->v = v; l->cap = cap;
    }
    l->v[l->n++] = (Extract){ .text = s, .len = n, .under = under, .under_len = under_len };
}

/* Cut a passage of *n bytes, too long to be shown, to the piece with most of what was asked. The
 * first such piece mostly has it near its end, so the next one is taken when it holds as much.
 * Returns where the piece starts, and its length in *n. */
static const char *piece_of(const Ask *a, const char *s, size_t *n) {
    size_t best = 0, len = 0, next = 0, from = 0, take = 0;
    double top = -1.0;
    for (size_t at = 0; from + take < *n; at += PASSAGE_MOST / 4) {      /* until one reaches the end */
        from = cut_at(s, at);
        take = *n - from > PASSAGE_MOST ? cut_at(s + from, PASSAGE_MOST) : *n - from;
        double w = worth_of(a, s + from, take);
        if (w > top) next = at + PASSAGE_MOST / 4;
        else if (w < top || w <= 0.0 || at != next) continue;
        top = w;
        best = from;
        len = take;
    }
    *n = len;
    return s + best;
}

void extract_ready(const Ask *a, const char *src, int first, Extract *e) {
    if (e->len > PASSAGE_MOST) {
        e->text = piece_of(a, e->text, &e->len);
        e->cut = 1;
        while (e->len && blank(e->text[e->len-1])) e->len--;
        while (e->len && (*e->text == '\n' || *e->text == '\r')) { e->text++; e->len--; }
    }
    e->line = first;
    for (const char *p = src; p < e->text; p++) e->line += *p == '\n';
    e->last = e->line;
    for (const char *p = e->text; p < e->text + e->len; p++) e->last += *p == '\n';
}

void extract_words(FILE *f, const char *s, size_t n) {
    size_t from = 0;                                   /* what is not yet written starts here */
    if (!n) return;
    for (size_t i = 0; i + 1 < n; i++) {
        size_t skip = 0;
        if (s[i] == ']' && s[i+1] == '(') {            /* the address of a link */
            size_t k = i + 2;
            while (k < n && s[k] != ')' && s[k] != '\n') k++;
            if (k < n && s[k] == ')') skip = k + 1;
        } else if (s[i] == '[' && s[i+1] == '[') {     /* [[note|label]] */
            size_t k = i + 2, bar = 0;
            for (; k < n && s[k] != ']' && s[k] != '\n'; k++) if (s[k] == '|') bar = k;
            if (bar && k < n && s[k] == ']') skip = bar + 1;
        }
        if (!skip) continue;
        fwrite(s + from, 1, i - from, f);
        fputc(' ', f);
        from = skip;
        i = skip - 1;
    }
    fwrite(s + from, 1, n - from, f);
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
enum { NONE, TEXT, ITEM, TABLE, FENCE, TITLE };

/* Add a table: whole when it is short, else row by row under its header. */
static void add_table(List *l, const char *s, size_t n) {
    if (n <= TABLE_MOST) { add(l, s, n, NULL, 0); return; }
    size_t head = short_line(s, n), row = 0;
    for (size_t at = 0; at < n; row++) {
        const char *nl = memchr(s + at, '\n', n - at);
        size_t len = nl ? (size_t)(nl - s) + 1 - at : n - at;
        if (row != 1) add(l, s + at, len, row ? s : NULL, row ? head : 0);     /* 1 is the line of dashes */
        at += len;
    }
}

int extract_all(const char *src, size_t len, Extract **out) {
    List l = {0};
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
            if (marks && *t == fence) { add(&l, src + from, at + n - from, under, under_len); kind = NONE; }
            at += n;
            continue;
        }
        int next = end || empty ? NONE : marks ? FENCE : *t == '|' ? TABLE : is_item(t, tn) ? ITEM
                 : *t == '#' && col < 4 ? TITLE : TEXT;
        int goes_on = kind == ITEM ? next == TEXT : kind == next && kind != TITLE;     /* TEXT: the rest of an item */
        if (!goes_on && kind != NONE) {
            if (kind == TABLE) add_table(&l, src + from, at - from);
            else add(&l, src + from, at - from, under, under_len);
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
        if (next == TITLE) { intro = NULL; items = 0; }
        if (next != NONE && !goes_on) {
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
    *out = l.v;
    return l.n;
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
