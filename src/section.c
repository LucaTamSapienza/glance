/* section.c — extract a heading's subtree from a rendered Doc, by anchor.
 * Matching reuses the TOC (tagged heading lines), so titles are already clean
 * of any heading-chip padding; the subtree ends at the next heading of the same
 * or higher level. */
#include "section.h"
#include "toc.h"
#include "util.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* ASCII-lowercase one byte. */
static char lc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

/* Equal after trimming leading/trailing ASCII whitespace, ASCII case-folded. */
static int ci_trim_eq(const char *a, const char *b) {
    while (*a && isspace((unsigned char)*a)) a++;
    while (*b && isspace((unsigned char)*b)) b++;
    const char *ae = a + strlen(a), *be = b + strlen(b);
    while (ae > a && isspace((unsigned char)ae[-1])) ae--;
    while (be > b && isspace((unsigned char)be[-1])) be--;
    if ((ae - a) != (be - b)) return 0;
    for (; a < ae; a++, b++) if (lc(*a) != lc(*b)) return 0;
    return 1;
}

/* Decode the codepoint at *p and step past it. A byte that is not valid UTF-8 comes
 * back alone, as a value no character has. */
static uint32_t next_cp(const char **p) {
    const unsigned char *b = (const unsigned char *)*p;
    int n = u8_runelen(b[0]);
    uint32_t cp = n == 1 ? b[0] : (uint32_t)(b[0] & (0x7F >> n));
    for (int k = 1; k < n; k++) {
        if (!u8_cont(b[k])) { n = 1; cp = b[0]; break; }
        cp = (cp << 6) | (b[k] & 0x3F);
    }
    *p += n;
    return n == 1 && cp >= 0x80 ? 0x110000 + cp : cp;
}

/* Lowercase an ASCII, Latin, Greek or Cyrillic letter; anything else is unchanged. */
static uint32_t fold(uint32_t c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) ||
        (c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
    if ((c >= 0x100 && c <= 0x137 && c != 0x130) || (c >= 0x14A && c <= 0x177)) return c | 1;
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return c + (c & 1);
    return c;
}

enum { CP_WORD, CP_GAP, CP_PUNCT };

/* What a character is in a slug: a letter or digit it keeps, a gap that becomes '-',
 * or punctuation and symbols (emoji included), which it drops. */
static int cp_kind(uint32_t c) {
    if (c == ' ' || c == '\t' || c == '-' || c == '_' || c == 0xA0 || c == 0x3000 || (c >= 0x2000 && c <= 0x200A)) return CP_GAP;
    if (c < 0x80) return (c >= '0' && c <= '9') || (fold(c) >= 'a' && fold(c) <= 'z') ? CP_WORD : CP_PUNCT;
    if (c < 0xC0) return c == 0xAA || c == 0xB5 || c == 0xBA ? CP_WORD : CP_PUNCT;
    static const uint32_t drop[][2] = {
        {0xD7, 0xD7}, {0xF7, 0xF7}, {0x200B, 0x206F}, {0x20A0, 0x20CF}, {0x2190, 0x2BFF}, {0x2E00, 0x2E7F},
        {0x3001, 0x3004}, {0x3008, 0x3020}, {0x3030, 0x3030}, {0xFE00, 0xFE6F}, {0xFF01, 0xFF0F},
        {0xFF1A, 0xFF20}, {0xFF3B, 0xFF40}, {0xFF5B, 0xFF65}, {0x1F000, 0x1FAFF} };
    for (size_t i = 0; i < sizeof drop / sizeof *drop; i++) if (c >= drop[i][0] && c <= drop[i][1]) return CP_PUNCT;
    return CP_WORD;
}

/* The next character of the GitHub-style slug of *p, 0 at its end: letters and digits
 * of any script, lowercased, with one '-' for each gap between them. *started is 0
 * before the first call. */
static uint32_t slug_next(const char **p, int *started) {
    int gap = 0;
    while (**p) {
        const char *at = *p;
        uint32_t c = next_cp(p);
        int kind = cp_kind(c);
        if (kind == CP_GAP) gap = 1;
        if (kind != CP_WORD) continue;
        if (gap && *started) { *p = at; *started = 0; return '-'; }
        *started = 1;
        return fold(c);
    }
    return 0;
}

/* Is the punctuation of `anchor` in `title` too, in order? A slug drops it, so "C++"
 * would otherwise name a section titled "C". Markdown markers and quotes do not count,
 * and a typographic character of the title stands for what was typed instead of it. */
static int punct_in(const char *anchor, const char *title) {
    while (*anchor) {
        uint32_t a = next_cp(&anchor);
        if (a >= 0x80 || cp_kind(a) != CP_PUNCT || strchr("`*~\\[]'\"", (int)a)) continue;
        for (;;) {
            if (!*title) return 0;
            const char *at = title;
            uint32_t t = next_cp(&title);
            if (t == a) break;
            if (t >= 0x80 && cp_kind(t) == CP_PUNCT) { title = at; break; }
        }
    }
    return 1;
}

/* How heading `title` matches `anchor`; see section.h. */
int section_title_matches(const char *title, const char *anchor) {
    if (ci_trim_eq(title, anchor)) return 2;
    const char *a = anchor + strspn(anchor, " \t"), *t = title;
    size_t hashes = strspn(a, "#");                    /* "## Tasks", as the source has it */
    if (hashes && (a[hashes] == ' ' || a[hashes] == '\t')) a += hashes;
    if (!punct_in(a, title)) return 0;
    int as = 0, ts = 0, any = 0;
    for (;;) {
        uint32_t x = slug_next(&a, &as), y = slug_next(&t, &ts);
        if (x != y) return 0;
        if (!x) return any;
        any = 1;
    }
}

Section section_find(const Doc *d, const char *anchor) {
    Section r = {0, 0, 0, 0};
    if (!anchor || !*anchor) {
        r.end = (int)d->nline;
        r.found = 1;
        return r;
    }
    TOC t = {0};
    toc_build(d, &t);
    int mi = -1, best = 0;                 /* the first by text, else the first by slug */
    for (int i = 0; i < t.n; i++) {
        int how = section_title_matches(t.v[i].title, anchor);
        if (how > best) { best = how; mi = i; }
    }
    if (mi >= 0) {
        int level = t.v[mi].level;
        int end = (int)d->nline;
        for (int j = mi + 1; j < t.n; j++)
            if (t.v[j].level <= level) { end = t.v[j].line; break; }
        r.start = t.v[mi].line;
        r.end = end;
        r.level = level;
        r.found = 1;
    }
    toc_free(&t);
    return r;
}

/* Does Doc line `i` carry no non-whitespace text? */
static int line_blank(const Doc *d, int i) {
    char *t = line_text(&d->lines[i]);
    int blank = 1;
    if (t) {
        for (char *p = t; *p; p++)
            if (!isspace((unsigned char)*p)) { blank = 0; break; }
        free(t);
    }
    return blank;
}

char *section_abstract(const Doc *d, int start, int end) {
    if (start < 0) start = 0;
    if (end > (int)d->nline) end = (int)d->nline;
    if (start >= end) return section_text(d, start, end);

    int i = start;
    if (d->lines[start].heading > 0) i++;          /* keep the heading line */
    while (i < end && line_blank(d, i)) i++;        /* skip blanks before the body */
    int para_start = i;
    while (i < end && !line_blank(d, i)) i++;        /* consume the first paragraph */

    int aend = (para_start < end) ? i : start + 1;   /* heading-only if no body */
    if (aend <= start) aend = start + 1;
    if (aend > end) aend = end;
    return section_text(d, start, aend);
}

char *section_text(const Doc *d, int start, int end) {
    if (start < 0) start = 0;
    if (end > (int)d->nline) end = (int)d->nline;
    size_t total = 1;   /* trailing NUL */
    for (int i = start; i < end; i++) {
        char *lt = line_text(&d->lines[i]);
        if (lt) { total += strlen(lt); free(lt); }
        total += 1;     /* one '\n' per line */
    }
    char *out = malloc(total);
    if (!out) return NULL;
    size_t o = 0;
    for (int i = start; i < end; i++) {
        char *lt = line_text(&d->lines[i]);
        if (lt) { size_t n = strlen(lt); memcpy(out + o, lt, n); o += n; free(lt); }
        out[o++] = '\n';
    }
    out[o] = '\0';
    return out;
}
