/* source.c — prepare and parse a note, once for every use of it (see source.h). */
#include "source.h"
#include "frontmatter.h"
#include "preprocess.h"
#include "util.h"   /* u8_clean, u8_entity */

#include <md4c.h>
#include <stdlib.h>
#include <string.h>

/* ---- lines ---------------------------------------------------------------- */

/* The line of the prepared text that holds the byte at `t`, from 0, or -1. */
static int text_line(const Source *s, const char *t) {
    if (t < s->text || t >= s->text + s->len) return -1;
    size_t off = (size_t)(t - s->text);
    int lo = 0, hi = s->nline - 1;
    while (lo < hi) {
        int mid = lo + (hi - lo + 1) / 2;
        if (s->start[mid] <= off) lo = mid; else hi = mid - 1;
    }
    return lo;
}

int source_line(const Source *s, const char *t) {
    int i = text_line(s, t);
    return i < 0 ? 0 : s->from[i];
}

/* The bytes of line i of the prepared text, its indent (up to three spaces) and its
 * trailing blanks left out; *in says how much indent it had. */
static const char *line_at(const Source *s, int i, size_t *n, size_t *in) {
    const char *p = s->text + s->start[i];
    size_t e = (i + 1 < s->nline ? s->start[i + 1] - 1 : s->len) - s->start[i], k = 0;
    while (e && strchr(" \t\r", p[e - 1])) e--;
    while (k < e && k < 3 && p[k] == ' ') k++;
    if (in) *in = k;
    *n = e - k;
    return p + k;
}

/* The level of the heading `# text` on line i, or 0, with its text as typed in [*a,*a+*n).
 * The space after the # may be missing. Whether it is a heading is the parser's call. */
static int atx(const Source *s, int i, const char **a, size_t *n) {
    size_t len, k = 0;
    const char *p = line_at(s, i, &len, NULL);
    while (k < len && p[k] == '#') k++;
    int level = (int)k;
    if (level < 1 || level > 6) return 0;
    while (k < len && (p[k] == ' ' || p[k] == '\t')) k++;
    while (len > k && p[len - 1] == '#') len--;
    while (len > k && (p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
    *a = p + k; *n = len - k;
    return level;
}

/* Whether line i is the === under a title. */
static int underline(const Source *s, int i) {
    size_t n;
    const char *p = line_at(s, i, &n, NULL);
    for (size_t k = 0; k < n; k++) if (p[k] != '=') return 0;
    return n > 2;
}

/* ---- the headings --------------------------------------------------------- */

/* The pass that lists the headings. */
typedef struct {
    Source *s;
    int   depth;                   /* open quotes and list items */
    int   level;                   /* inside a heading: its level */
    int   first, last;             /* lines of its first and last text, or -1 */
    int   seen, next;              /* the last line with text; the line below the last heading */
    int   from;                    /* inside a heading: the first line that can be its own */
    char *t; size_t n, cap;        /* the text so far */
    int   bare;                    /* inside an image that has shown no text yet */
    int   wait;                    /* the first heading whose quote or item ended with no text
                                    * after it yet, or -1 (see hold_ends) */
    int   cap_heads, bad;
} Pass;

/* Add n bytes to the text of the block. */
static void put(Pass *p, const char *s, size_t n) {
    if (p->n + n + 1 > p->cap) {
        size_t cap = (p->n + n + 1) * 2;
        char *t = realloc(p->t, cap);
        if (!t) { p->bad = 1; return; }
        p->t = t; p->cap = cap;
    }
    memcpy(p->t + p->n, s, n);
    p->t[p->n += n] = '\0';
}

/* Add text as it is drawn: every run of blanks becomes one space, none at the start. */
static void put_words(Pass *p, const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (!strchr(" \t\r\n", s[i])) put(p, s + i, 1);
        else if (p->n && p->t[p->n - 1] != ' ') put(p, " ", 1);
    }
}

/* Start collecting the text of a block. */
static void collect(Pass *p) { p->first = p->last = -1; p->n = 0; if (p->t) p->t[0] = '\0'; }

/* Copy n bytes without the blanks around them, non-breaking spaces included. */
static char *trimmed(const char *s, size_t n) {
    for (;;) {
        if (n && strchr(" \t\r\n", *s)) { s++; n--; }
        else if (n >= 2 && !memcmp(s, "\xC2\xA0", 2)) { s += 2; n -= 2; }
        else if (n && strchr(" \t\r\n", s[n - 1])) n--;
        else if (n >= 2 && !memcmp(s + n - 2, "\xC2\xA0", 2)) n -= 2;
        else break;
    }
    char *out = malloc(n + 1);
    if (out) { memcpy(out, s, n); out[n] = '\0'; }
    return out;
}

/* The heading above the one about to be listed, with `level` and `depth`: the nearest one
 * of a lower level that has text and is not in a quote or list this one is not in. */
static int above(const Source *s, int level, int depth) {
    int j = s->nhead - 1;
    while (j >= 0 && !(s->head[j].level < level && s->head[j].depth <= depth && s->head[j].title && s->head[j].title[0]))
        j = s->head[j].level >= level && s->head[j].depth == depth ? s->head[j].up : j - 1;   /* all between are lower still */
    return j;
}

/* List a heading on lines i..i+span-1 of the prepared text (i < 0: unknown), with the
 * collected text as its title and [raw, raw+rn) as typed. */
static void add(Pass *p, int level, int i, int span, const char *raw, size_t rn) {
    Source *s = p->s;
    if (s->nhead == p->cap_heads) {
        int cap = p->cap_heads ? p->cap_heads * 2 : 16;
        Head *h = realloc(s->head, (size_t)cap * sizeof *h);
        if (!h) { p->bad = 1; return; }
        s->head = h; p->cap_heads = cap;
    }
    Head h = { .level = level, .depth = p->depth, .up = above(s, level, p->depth), .line = i < 0 ? 0 : s->from[i],
               .title = trimmed(p->t ? p->t : "", p->n), .raw = trimmed(raw, rn) };
    if (i >= 0) { h.span = s->from[i + span - 1] - h.line + 1; p->next = i + span; }
    if (!h.title || !h.raw) p->bad = 1;
    for (char *c = h.raw; c && *c; c++) if (*c == '\n' || *c == '\r') *c = ' ';
    s->head[s->nhead++] = h;
}

/* What line i of the prepared text looks like past the markers of the quotes and list items
 * around it: the level of a `#` heading, -1 for the === under a title, or 0. */
static int held_shape(const Source *s, int i) {
    size_t n, k = 0, h = 0;
    const char *t = line_at(s, i, &n, NULL);
    while (k < n && strchr(" \t>-+*.)0123456789", t[k])) k++;
    while (k + h < n && t[k + h] == '#') h++;
    if (h) return h < 7 ? (int)h : 0;
    while (k + h < n && t[k + h] == '=') h++;
    return h > 2 && k + h == n ? -1 : 0;
}

/* The first line of the heading that ended inside a quote or a list item, or -1, and in
 * *span how many it takes. Its text says where it is, unless it is a picture: then it is
 * the next line of its shape below everything read before it. */
static int held_line(const Pass *p, int *span) {
    const Source *s = p->s;
    int i = p->first < 0 ? p->from : p->first, u;
    *span = 1;
    while (p->first < 0 && i < s->nline && held_shape(s, i) != p->level && held_shape(s, i) != -1) i++;
    if (i < s->nline && held_shape(s, i) == p->level) return i;
    for (u = p->last < 0 ? i : p->last + 1; u < s->nline && held_shape(s, u) != -1; ) u++;
    if (p->level != 1 || u >= s->nline) return p->first;
    for (i = u; i > p->from && !s->began[i]; i--) { }  /* the first line of the paragraph */
    *span = u - i + 1;
    return i;
}

/* A heading ended: find its lines. The parser says where its text is, but a picture or the
 * end of a link takes lines without any: such a heading is the next line of its shape below
 * everything read before it, or the paragraph above the next ===. */
static void end_heading(Pass *p) {
    Source *s = p->s;
    const char *raw = "";
    size_t n = 0;
    int i = p->first < 0 ? p->from : p->first;
    if (p->depth) {
        int span, line = held_line(p, &span);
        add(p, p->level, line, span, p->t ? p->t : "", p->n);
        return;
    }
    while (p->first < 0 && i < s->nline && atx(s, i, &raw, &n) != p->level && !underline(s, i)) i++;
    if (i < s->nline && atx(s, i, &raw, &n) == p->level) { add(p, p->level, i, 1, raw, n); return; }
    int u = p->last < 0 ? i : p->last + 1;
    while (u < s->nline && !underline(s, u)) u++;
    for (i = u; i > p->from && !s->began[i]; i--) { }  /* the first line of the paragraph */
    if (p->level != 1 || u >= s->nline || i >= u || (p->first >= 0 && i > p->first)) {
        add(p, p->level, -1, 0, p->t ? p->t : "", p->n);
        return;
    }
    add(p, p->level, i, u - i + 1, s->text + s->start[i], s->start[u] - s->start[i]);
}

/* A quote or list item ended, and so do the sections of its headings. Where is known only
 * from the next text: until then their `last` is -1, then the line of that text (find_ends). */
static void hold_ends(Pass *p) {
    for (int i = p->s->nhead - 1; i >= 0; i--) {
        Head *h = &p->s->head[i];
        if (h->depth > p->depth) continue;
        if (h->depth < p->depth || h->last) break;
        h->last = -1;
        if (p->wait < 0 || i < p->wait) p->wait = i;
    }
    p->depth--;
}

/* md4c block callback: keep count of what holds the text. */
static int enter_block(MD_BLOCKTYPE type, void *detail, void *ud) {
    Pass *p = ud;
    if (type == MD_BLOCK_QUOTE || type == MD_BLOCK_LI) p->depth++;
    if (type == MD_BLOCK_H) {
        p->level = (int)((MD_BLOCK_H_DETAIL *)detail)->level;
        p->from = p->next > p->seen ? p->next : p->seen + 1;
        collect(p);
    }
    return p->bad;
}

/* md4c block callback: the end of a heading or of what holds it. */
static int leave_block(MD_BLOCKTYPE type, void *detail, void *ud) {
    (void)detail;
    Pass *p = ud;
    if (type == MD_BLOCK_QUOTE || type == MD_BLOCK_LI) hold_ends(p);
    if (type == MD_BLOCK_H) { end_heading(p); p->level = 0; }
    return p->bad;
}

/* md4c span callback: a picture starts, with no description seen yet. */
static int enter_span(MD_SPANTYPE type, void *detail, void *ud) {
    (void)detail;
    if (type == MD_SPAN_IMG) ((Pass *)ud)->bare = 1;
    return 0;
}

/* md4c span callback: a picture without a description is drawn as its address. */
static int leave_span(MD_SPANTYPE type, void *detail, void *ud) {
    Pass *p = ud;
    if (type != MD_SPAN_IMG) return 0;
    const MD_ATTRIBUTE *src = &((MD_SPAN_IMG_DETAIL *)detail)->src;
    if (p->bare && p->level) put_words(p, src->text, src->size);
    p->bare = 0;
    return p->bad;
}

/* md4c text callback: collect the text of a heading, and where it is. */
static int text(MD_TEXTTYPE type, const MD_CHAR *t, MD_SIZE size, void *ud) {
    Pass *p = ud;
    int line = size && type != MD_TEXT_BR && type != MD_TEXT_SOFTBR ? text_line(p->s, t) : -1;
    if (line >= 0) {
        if (p->first < 0) p->first = line;
        p->last = line;
        if (line > p->seen) p->seen = line;
        for (; p->wait >= 0; p->wait = p->wait + 1 < p->s->nhead ? p->wait + 1 : -1)
            if (p->s->head[p->wait].last < 0) p->s->head[p->wait].last = line;
    }
    if (!p->level) return 0;
    char dec[4];
    size_t got = type == MD_TEXT_ENTITY ? u8_entity(t, size, dec) : 0;
    p->bare = 0;
    if (got) put(p, dec, got);
    else if (type == MD_TEXT_BR || type == MD_TEXT_SOFTBR) put_words(p, " ", 1);
    else if (type == MD_TEXT_CODE) put(p, t, size);
    else put_words(p, t, size);
    return p->bad;
}

void heads_free(Head *h, int n) {
    for (int i = 0; i < n; i++) { free(h[i].title); free(h[i].raw); }
    free(h);
}

int heads_next(const Head *h, int n, int i) {
    int j = i + 1;
    while (j < n && !(h[j].level <= h[i].level && h[j].depth <= h[i].depth)) j++;
    return j;
}

/* Find the last line of every section: the one above the next heading that ends it, or
 * where the quote or list item that holds its heading ends. That is above the first line
 * that does not go on with it, or above the first text the parser put after it: the parser
 * ends an item that starts with a heading at the first blank line. */
static void find_ends(Source *s) {
    int lines = s->nline && s->start[s->nline - 1] == s->len ? s->nline - 1 : s->nline;
    for (int i = 0; i < s->nhead; i++) {
        Head *h = &s->head[i];
        int next = heads_next(s->head, s->nhead, i), k = 0, text = h->last;
        h->last = 0;
        if (!h->line) continue;
        h->last = lines ? s->from[lines - 1] : 0;
        while (next < s->nhead && !s->head[next].line) next++;
        if (next < s->nhead) h->last = s->head[next].line - 1;
        if (!h->depth) continue;
        while (k < lines && s->from[k] < h->line + h->span) k++;
        while (k < lines && s->held[k] >= h->depth && k != text) k++;
        if (k && k == text && s->held[k] >= h->depth) {
            const char *above = s->text + s->start[k - 1];
            above += strspn(above, " \t");
            if (!strncmp(above, "```", 3) || !strncmp(above, "~~~", 3)) k--;    /* text in a code block */
        }
        if (k < lines && s->from[k] - 1 < h->last) h->last = s->from[k] - 1;
    }
}

const char *source_lines(const char *src, size_t len, int first, int *last, size_t *n) {
    size_t at = len >= 3 && !memcmp(src, "\xEF\xBB\xBF", 3) ? 3 : 0, from = len;
    int line = 1;
    for (; at < len && line <= *last; line++) {
        if (line == first) from = at;
        const char *nl = memchr(src + at, '\n', len - at);
        at = nl ? (size_t)(nl - src) + 1 : len;
    }
    *last = line - 1;
    *n = from < at ? at - from : 0;
    return src + from;
}

/* ---- open, parse, close --------------------------------------------------- */

int source_parse(const Source *s, MD_PARSER *p, void *ud) {
    p->abi_version = 0;
    p->flags = MD_DIALECT_GITHUB | MD_FLAG_PERMISSIVEATXHEADERS | MD_FLAG_WIKILINKS;
    return md_parse(s->text, (MD_SIZE)s->len, p, ud);
}

int source_open(Source *s, const char *src, size_t len) {
    *s = (Source){0};
    if (!(s->clean = u8_clean(src, len, &len))) return -1;
    s->front = frontmatter_len(s->clean, len);
    int above = 1;                                    /* the source line the text starts on */
    for (size_t i = 0; i < s->front; i++) above += s->clean[i] == '\n';
    s->text = preprocess(s->clean + s->front, len - s->front, &s->len, &s->from, &s->began, &s->held, &s->nline);
    if (!s->text || !s->from || !s->began || !s->held || !(s->start = malloc((size_t)s->nline * sizeof *s->start))) return -1;
    int k = 1;
    s->start[0] = 0;
    for (size_t i = 0; i < s->len; i++)
        if (s->text[i] == '\n' && k++ < s->nline) s->start[k - 1] = i + 1;
    if (k != s->nline) return -1;                     /* the map lost a line to memory */
    for (int i = 0; i < k; i++) s->from[i] += above;

    Pass p = { .s = s, .first = -1, .last = -1, .seen = -1, .wait = -1 };
    MD_PARSER md = { .enter_block = enter_block, .leave_block = leave_block,
                     .enter_span = enter_span, .leave_span = leave_span, .text = text };
    int bad = source_parse(s, &md, &p);
    free(p.t);
    if (bad || p.bad) return -1;
    find_ends(s);
    return 0;
}

void source_close(Source *s) {
    heads_free(s->head, s->nhead);
    free(s->clean); free(s->text); free(s->start); free(s->from); free(s->began); free(s->held);
    *s = (Source){0};
}
