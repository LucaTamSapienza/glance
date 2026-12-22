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

/* The level a title gets from line i under it: 1 for ===, 2 for ---, else 0. */
static int underline(const Source *s, int i) {
    size_t n;
    const char *p = line_at(s, i, &n, NULL);
    if (!n || (*p != '=' && *p != '-')) return 0;
    for (size_t k = 1; k < n; k++) if (p[k] != *p) return 0;
    return *p == '=' ? 1 : 2;
}

/* ---- the headings --------------------------------------------------------- */

/* The pass that lists the headings. */
typedef struct {
    Source *s;
    int   depth;                   /* open quotes and list items */
    int   level;                   /* inside a heading: its level */
    int   para;                    /* inside a paragraph of the note itself */
    int   closed;                  /* such a paragraph was the last block */
    int   first, last;             /* lines of the first and last text of either, or -1 */
    int   seen, next;              /* the last line with text; the line below the last heading */
    char *t; size_t n, cap;        /* the text so far */
    int   bare;                    /* inside an image that has shown no text yet */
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

/* List a heading on lines i..i+span-1 of the prepared text (i < 0: unknown), with the
 * collected text as its title and [raw, raw+rn) as typed. */
static void add(Pass *p, int level, int i, int span, int shown, const char *raw, size_t rn) {
    Source *s = p->s;
    if (s->nhead == p->cap_heads) {
        int cap = p->cap_heads ? p->cap_heads * 2 : 16;
        Head *h = realloc(s->head, (size_t)cap * sizeof *h);
        if (!h) { p->bad = 1; return; }
        s->head = h; p->cap_heads = cap;
    }
    Head h = { .level = level, .depth = p->depth, .line = i < 0 ? 0 : s->from[i], .shown = shown,
               .title = trimmed(p->t ? p->t : "", p->n), .raw = trimmed(raw, rn) };
    if (i >= 0) { h.span = s->from[i + span - 1] - h.line + 1; p->next = i + span; }
    if (!h.title || !h.raw) p->bad = 1;
    s->head[s->nhead++] = h;
}

/* A heading ended: find its lines. One without text is the next line below everything
 * read so far that has its shape. */
static void end_heading(Pass *p) {
    Source *s = p->s;
    const char *raw = "";
    size_t n = 0;
    int i = p->first;
    if (p->depth) { add(p, p->level, i, 1, 1, p->t ? p->t : "", p->n); return; }
    if (i < 0) {
        i = p->next > p->seen ? p->next : p->seen + 1;
        while (i < s->nline && atx(s, i, &raw, &n) != p->level) i++;
    }
    if (i < s->nline && atx(s, i, &raw, &n) == p->level) { add(p, p->level, i, 1, 1, raw, n); return; }
    if (p->first < 0) { add(p, p->level, -1, 0, 1, "", 0); return; }
    int u = p->last + 1;                              /* a title the fix-ups left underlined */
    if (u >= s->nline || underline(s, u) != p->level) i = -1;
    add(p, p->level, i, u - i + 1, 1, p->t ? p->t : "", p->n);
}

/* A block starts right after a paragraph: when the fix-ups moved a line of dashes or
 * equals signs off that paragraph, it is an underlined title. */
static void end_paragraph(Pass *p, MD_BLOCKTYPE next) {
    const Source *s = p->s;
    int i = p->last;
    size_t n = 1;
    p->closed = 0;
    if (i < 0 || (next != MD_BLOCK_HR && next != MD_BLOCK_P)) return;
    while (i < s->nline && (line_at(s, i, &n, NULL), n)) i++;
    if (i + 1 >= s->nline || s->from[i] != s->from[i + 1]) return;   /* no line put in between */
    int level = underline(s, i + 1);
    if (level) add(p, level, p->first, i + 2 - p->first, 0, p->t, p->n);
}

/* md4c block callback: keep count of what holds the text. */
static int enter_block(MD_BLOCKTYPE type, void *detail, void *ud) {
    Pass *p = ud;
    if (p->closed) end_paragraph(p, type);
    if (type == MD_BLOCK_QUOTE || type == MD_BLOCK_LI) p->depth++;
    if (type == MD_BLOCK_H) { p->level = (int)((MD_BLOCK_H_DETAIL *)detail)->level; collect(p); }
    if (type == MD_BLOCK_P && !p->depth) { p->para = 1; collect(p); }
    return p->bad;
}

/* md4c block callback: the end of a heading, a paragraph or what holds them. */
static int leave_block(MD_BLOCKTYPE type, void *detail, void *ud) {
    (void)detail;
    Pass *p = ud;
    if (type == MD_BLOCK_QUOTE || type == MD_BLOCK_LI) p->depth--;
    if (type == MD_BLOCK_H) { end_heading(p); p->level = 0; }
    if (type == MD_BLOCK_P && p->para) { p->para = 0; p->closed = 1; }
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
    if (p->bare && (p->level || p->para)) put_words(p, src->text, src->size);
    p->bare = 0;
    return p->bad;
}

/* md4c text callback: collect the text of a heading or paragraph, and where it is. */
static int text(MD_TEXTTYPE type, const MD_CHAR *t, MD_SIZE size, void *ud) {
    Pass *p = ud;
    int line = size && type != MD_TEXT_BR && type != MD_TEXT_SOFTBR ? text_line(p->s, t) : -1;
    if (line >= 0) {
        if (p->first < 0) p->first = line;
        p->last = line;
        if (line > p->seen) p->seen = line;
    }
    if (!p->level && !p->para) return 0;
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

int heads_next(const Head *h, int n, int i, int underlined) {
    int j = i + 1;
    while (j < n && !(h[j].level <= h[i].level && h[j].depth <= h[i].depth && (h[j].shown || underlined))) j++;
    return j;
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
    s->text = preprocess(s->clean + s->front, len - s->front, &s->len, &s->from, &s->nline);
    if (!s->text || !s->from || !(s->start = malloc((size_t)s->nline * sizeof *s->start))) return -1;
    int k = 1;
    s->start[0] = 0;
    for (size_t i = 0; i < s->len; i++)
        if (s->text[i] == '\n' && k++ < s->nline) s->start[k - 1] = i + 1;
    if (k != s->nline) return -1;                     /* the map lost a line to memory */
    for (int i = 0; i < k; i++) s->from[i] += above;

    Pass p = { .s = s, .first = -1, .last = -1, .seen = -1 };
    MD_PARSER md = { .enter_block = enter_block, .leave_block = leave_block,
                     .enter_span = enter_span, .leave_span = leave_span, .text = text };
    int bad = source_parse(s, &md, &p);
    free(p.t);
    return bad || p.bad ? -1 : 0;
}

void source_close(Source *s) {
    heads_free(s->head, s->nhead);
    free(s->clean); free(s->text); free(s->start); free(s->from);
    *s = (Source){0};
}
