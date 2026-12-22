/* edit.c — surgical edits on raw Markdown source (see edit.h). */
#include "edit.h"
#include "frontmatter.h"
#include "render.h"
#include "section.h"   /* section_title_matches */
#include "toc.h"
#include "vault.h"     /* vault_headings */

#include <stdlib.h>
#include <string.h>

/* ---- a growable byte buffer ----------------------------------------------- */

typedef struct { char *p; size_t len, cap; const char *eol; } Buf;   /* eol: the document's line ending */

/* Append n bytes; returns 0 on success, -1 on OOM. */
static int buf_add(Buf *b, const char *s, size_t n) {
    if (b->len + n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap : 256;
        while (nc < b->len + n + 1) nc *= 2;
        char *np = realloc(b->p, nc);
        if (!np) return -1;
        b->p = np; b->cap = nc;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = '\0';
    return 0;
}
/* Append a NUL-terminated string; same result as buf_add. */
static int buf_str(Buf *b, const char *s) { return buf_add(b, s, strlen(s)); }

/* The line ending the document uses, judged by its first line. */
static const char *doc_eol(const char *src, size_t len) {
    const char *nl = memchr(src, '\n', len);
    return nl && nl > src && nl[-1] == '\r' ? "\r\n" : "\n";
}

/* Append `text` with its line endings turned into the document's. Returns 0 / -1. */
static int buf_text(Buf *b, const char *text) {
    for (const char *nl; (nl = strchr(text, '\n')); text = nl + 1) {
        size_t n = (size_t)(nl - text);
        if (n && text[n-1] == '\r') n--;
        if (buf_add(b, text, n) || buf_str(b, b->eol)) return -1;
    }
    return buf_str(b, text);
}

/* Emit `text` as its own block: collapse any trailing newlines already in the
 * buffer to a single blank-line separator, write the text, then a trailing blank
 * line — so the insertion is cleanly spaced on both sides. Returns 0 / -1. */
static int emit_block(Buf *b, const char *text) {
    while (b->len > 0 && b->p[b->len-1] == '\n') {
        b->len--;
        if (b->len > 0 && b->p[b->len-1] == '\r') b->len--;
    }
    if (b->p) b->p[b->len] = '\0';   /* may be empty: BEFORE the first heading */
    if (b->len > 0 && (buf_str(b, b->eol) || buf_str(b, b->eol))) return -1;
    if (buf_text(b, text)) return -1;
    if (b->len == 0 || b->p[b->len-1] != '\n') { if (buf_str(b, b->eol)) return -1; }
    return buf_str(b, b->eol);
}

#define BOM "\xEF\xBB\xBF"

/* Bytes of the byte order mark a note may start with (Windows editors write one). */
static size_t bom_len(const char *src, size_t len) {
    return len >= 3 && !memcmp(src, BOM, 3) ? 3 : 0;
}

/* ---- line model ----------------------------------------------------------- */

typedef struct { size_t off, full, clen; } Ln;   /* full includes the line ending; clen excludes it */

/* Split src into lines (each carrying its trailing newline if present). Returns
 * NULL only on OOM (an empty document yields a valid pointer with *nout == 0). */
static Ln *split_lines(const char *src, size_t len, int *nout) {
    int n = 0, cap = 64;
    Ln *v = malloc((size_t)cap * sizeof *v);
    if (!v) { *nout = 0; return NULL; }
    size_t i = 0;
    while (i < len) {
        size_t start = i;
        while (i < len && src[i] != '\n') i++;
        size_t clen = i - start;
        if (i < len && clen > 0 && src[i-1] == '\r') clen--;   /* CRLF ends a line too */
        if (i < len) i++;                 /* consume the newline */
        if (n == cap) {
            int nc = cap * 2;
            Ln *nv = realloc(v, (size_t)nc * sizeof *v);
            if (!nv) { free(v); *nout = 0; return NULL; }
            v = nv; cap = nc;
        }
        v[n].off = start; v[n].full = i - start; v[n].clen = clen; n++;
    }
    *nout = n;
    return v;
}

/* Up to 3 leading spaces of indent (CommonMark slack). */
static size_t indent(const char *s, size_t n) {
    size_t i = 0;
    while (i < n && i < 3 && s[i] == ' ') i++;
    return i;
}

/* If the line has the shape of an ATX heading, return its level (1..6) and copy a
 * trimmed title into out[cap]; else return 0. The space after the # run may be
 * missing, as the renderer allows; whether the line is a heading is md4c's call. */
static int atx_level(const char *s, size_t n, char *out, size_t cap) {
    size_t i = indent(s, n);
    int hashes = 0;
    while (i < n && s[i] == '#') { hashes++; i++; }
    if (hashes < 1 || hashes > 6) return 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    size_t e = n;
    while (e > i && (s[e-1] == ' ' || s[e-1] == '\t')) e--;
    while (e > i && s[e-1] == '#') e--;
    while (e > i && (s[e-1] == ' ' || s[e-1] == '\t')) e--;
    size_t tl = e - i; if (tl >= cap) tl = cap - 1;
    memcpy(out, s + i, tl); out[tl] = '\0';
    return hashes;
}

/* All-whitespace line? */
static int blank_src(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) if (s[i] != ' ' && s[i] != '\t') return 0;
    return 1;
}

/* A setext underline: only '=' (level 1) or only '-' (level 2) after indent, at
 * least one char, nothing else. Returns 1, 2, or 0. */
static int setext_underline(const char *s, size_t n) {
    size_t i = indent(s, n), e = n;
    while (e > i && (s[e-1] == ' ' || s[e-1] == '\t')) e--;
    if (e == i) return 0;
    char c = s[i];
    if (c != '=' && c != '-') return 0;
    for (size_t k = i; k < e; k++) if (s[k] != c) return 0;
    return c == '=' ? 1 : 2;
}

/* A line where a section may start or end: its heading level (0: none), and the
 * lines the heading spans (2 for setext). */
typedef struct { int level, span; } Head;

/* Record one more heading that matches, on 1-based source line `line` (0: unknown).
 * A match by text outranks matches by slug only, which are then forgotten. */
static void add_match(EditMatch *m, int line, int how) {
    if (how > m->how) *m = (EditMatch){ .how = how };
    if (!how || how < m->how) return;
    if (m->n < EDIT_MATCH_LINES) m->lines[m->n] = line;
    m->n++;
}

/* What marking the headings of the source needs. The offsets the parser gives
 * count from `base`, the end of any frontmatter. */
typedef struct {
    const char *src; size_t base;
    const Ln *L; int nline, next;      /* next: the first line below the last heading */
    const char *anchor;
    Head *h; EditMatch *m;
} Scan;

/* The line holding byte `off` of the source. */
static int line_of(const Ln *L, int nline, size_t off) {
    int lo = 0, hi = nline - 1;
    while (lo < hi) {
        int mid = lo + (hi - lo + 1) / 2;
        if (L[mid].off <= off) lo = mid; else hi = mid - 1;
    }
    return lo;
}

/* Mark the lines of one heading the parser found. One without text (`##`, or only an
 * image) is the next line that reads as a heading of its level. A setext title that
 * matches the anchor is recorded here, because the renderer shows it as text. */
static int mark_head(const VHead *f, void *ud) {
    Scan *s = ud;
    int i = s->next, last = -1, level = f->level;
    char title[512];
#define LINE(k) s->src + s->L[k].off, s->L[k].clen
    if (f->first != VAULT_NO_POS) {
        i = line_of(s->L, s->nline, s->base + f->first);
        last = line_of(s->L, s->nline, s->base + f->last);
    } else {
        int below = f->seen ? line_of(s->L, s->nline, s->base + f->seen - 1) + 1 : 0;
        if (below > i) i = below;
        while (i < s->nline && atx_level(LINE(i), title, sizeof title) != level &&
               (blank_src(LINE(i)) || i + 1 >= s->nline || setext_underline(LINE(i + 1)) != level)) i++;
    }
    if (i >= s->nline) return 0;
    if (atx_level(LINE(i), title, sizeof title) == level) {
        s->h[i] = (Head){ level, 1 };
        s->next = i + 1;
        return 0;
    }
    int under = (last > i ? last : i) + 1;
    while (under < s->nline && setext_underline(LINE(under)) != level) under++;
    if (under >= s->nline) return 0;
#undef LINE
    s->h[i] = (Head){ level, under - i + 1 };
    s->next = under + 1;
    size_t n = s->L[under].off - s->L[i].off, o = 0;   /* the title, its lines joined */
    char *text = malloc(n + 1);
    if (!text) return -1;
    for (const char *p = s->src + s->L[i].off, *e = p + n; p < e; p++)
        if (*p != '\r') text[o++] = *p == '\n' ? ' ' : *p;
    text[o] = '\0';
    add_match(s->m, i + 1, section_title_matches(text, s->anchor));
    free(text);
    return 0;
}

/* Mark the source lines that are headings, ATX (# ...) or setext (text + ===/---
 * underline), as the parser sees them: a look-alike in code, HTML, a table or a list
 * is none. Returns 0, or non-zero on OOM. */
static int scan_heads(const char *src, size_t len, const Ln *L, int nline, const char *anchor,
                      Head *h, EditMatch *m) {
    size_t fm = frontmatter_len(src, len);             /* `key: x` over the closing --- */
    Scan s = { src, fm, L, nline, 0, anchor, h, m };
    while (s.next < nline && L[s.next].off < fm) s.next++;
    return nline ? vault_headings(src + fm, len - fm, mark_head, &s) : 0;
}

/* Add the matching headings of the rendered document to m, and mark in h the ATX
 * ones whose source line is certain: a line of that level that no other heading
 * claims. Returns 0, or -1 when a heading was lost to OOM. */
static int match_heads(const char *src, size_t len, const Ln *L, int nline, const char *anchor,
                       Head *h, EditMatch *m) {
    Doc *d = render_doc(src, len, 100000, 1);          /* huge width: no wrapping */
    char *claimed = calloc((size_t)nline + 1, 1);
    TOC t = {0};
    int nhead = 0, rc = -1;
    char title[512];
    if (!d || !claimed) goto done;
    toc_build(d, &t);
    for (size_t i = 0; i < d->nline; i++) nhead += d->lines[i].heading > 0;
    if (nhead != t.n) goto done;                       /* toc_build skips what it cannot allocate */
    for (int i = 0; i < t.n; i++) {
        int line = d->lines[t.v[i].line].source_line - 1;
        if (line >= 0 && line < nline && h[line].span > 1) continue;   /* setext: scan_heads has it */
        int sure = line >= 0 && line < nline && !claimed[line] &&
                   atx_level(src + L[line].off, L[line].clen, title, sizeof title) == t.v[i].level;
        if (sure) { claimed[line] = 1; h[line] = (Head){ t.v[i].level, 1 }; }
        /* the title as shown, or as written in the source */
        int how = section_title_matches(t.v[i].title, anchor), raw = sure ? section_title_matches(title, anchor) : 0;
        if (raw > how) how = raw;
        /* A heading in a quote or a list shows its marker, so its text never matches
         * exactly: count it as if it did, to refuse rather than overlook it. */
        add_match(m, sure ? line + 1 : 0, how && !sure ? 2 : how);
    }
    rc = 0;
done:
    toc_free(&t);
    if (d) doc_free(d);
    free(claimed);
    return rc;
}

char *edit_section(const char *src, size_t len, const char *anchor, EditOp op, const char *text,
                   size_t *out_len, EditMatch *m) {
    int nline;
    *m = (EditMatch){0};
    if (!anchor || !*anchor) return NULL;
    size_t bom = bom_len(src, len);        /* not part of the first line; put back below */
    src += bom; len -= bom;
    Ln *L = split_lines(src, len, &nline);
    Head *h = L ? calloc((size_t)nline + 1, sizeof *h) : NULL;
    if (!h || scan_heads(src, len, L, nline, anchor, h, m) ||
        match_heads(src, len, L, nline, anchor, h, m)) m->n = -1;

    /* One match, on a source line known to be its own (0: in a quote or a list item). */
    if (m->n == 1 && !m->lines[0]) m->n = 0;
    int target = m->n == 1 ? m->lines[0] - 1 : -1;
    if (m->n != 1) { free(h); free(L); return NULL; }

    /* The section ends at the next heading of its level or above. */
    int level = h[target].level, tspan = h[target].span, end = target + tspan;
    while (end < nline && !(h[end].level && h[end].level <= level)) end++;
    free(h);

    /* The line index before which the payload is inserted, and the body range
     * that REPLACE drops. A setext heading occupies tspan (2) lines. */
    int insert_at = (op == EDIT_INSERT) ? target + tspan
                  : (op == EDIT_BEFORE) ? target : end;           /* APPEND uses end */
    int drop_from = -1, drop_to = -1;
    if (op == EDIT_REPLACE) { drop_from = target + tspan; drop_to = end; insert_at = target + tspan; }

    Buf b = { .eol = doc_eol(src, len) };
    int ok = 0;
    for (int i = 0; i <= nline; i++) {
        if (i == insert_at) {
            if (emit_block(&b, text)) goto done;
        }
        if (i == nline) break;
        if (op == EDIT_REPLACE && i >= drop_from && i < drop_to) continue;   /* drop old body */
        if (buf_add(&b, src + L[i].off, L[i].full)) goto done;
    }
    ok = 1;
done:
    free(L);
    if (!ok) { free(b.p); return NULL; }
    if (bom) {
        if (buf_str(&b, BOM)) { free(b.p); return NULL; }
        memmove(b.p + bom, b.p, b.len - bom);
        memcpy(b.p, BOM, bom);
    }
    if (!b.p) b.p = calloc(1, 1);   /* empty document edge case */
    *out_len = b.len;
    return b.p;
}

/* ---- frontmatter ---------------------------------------------------------- */

/* Is the line exactly a frontmatter fence "---" (optionally trailing spaces)? */
static int is_fm_fence(const char *s, size_t clen) {
    if (clen < 3 || s[0] != '-' || s[1] != '-' || s[2] != '-') return 0;
    for (size_t i = 3; i < clen; i++) if (s[i] != ' ' && s[i] != '\t') return 0;
    return 1;
}

/* Can the lines between two fences be YAML: every one blank, a comment, a `key:` or
 * something belonging to one? Text between two rules is not frontmatter. */
static int fm_block(const char *src, const Ln *L, int close) {
    for (int i = 1; i < close; i++) {
        const char *s = src + L[i].off;
        size_t n = L[i].clen, k = 0;
        if (blank_src(s, n) || strchr(" \t#-]}", s[0])) continue;
        while (k < n && !(s[k] == ':' && (k + 1 == n || s[k+1] == ' ' || s[k+1] == '\t'))) k++;
        if (k == n) return 0;
    }
    return 1;
}

/* The line after the value of the key on line i: the value may go on in indented
 * lines, in a list or a closing bracket at the margin, and over blank lines in it. */
static int fm_value_end(const char *src, const Ln *L, int i, int close) {
    int end = i + 1;
    for (int k = i + 1; k < close; k++) {
        const char *s = src + L[k].off;
        if (blank_src(s, L[k].clen)) continue;
        if (!strchr(" \t-]}", s[0])) break;
        end = k + 1;
    }
    return end;
}

/* Write a "key: value\n" frontmatter line into b, double-quoting the value when
 * it would otherwise be misparsed as YAML (a colon, a '#', leading/trailing
 * space, empty, or a leading indicator character). Returns 0 / -1. The value is
 * already known to be newline-free. */
static int fm_pair(Buf *b, const char *key, const char *value) {
    if (buf_str(b, key) || buf_str(b, ": ")) return -1;
    int quote = value[0] == '\0';
    for (const char *p = value; *p && !quote; p++)
        if (*p == ':' || *p == '#' || *p == '"' || *p == '\\' || *p == '\t') quote = 1;
    if (!quote) {
        size_t n = strlen(value);
        if (value[0] == ' ' || value[n-1] == ' ' || strchr("[]{}&*!|>'%@`,?-", value[0])) quote = 1;
    }
    if (!quote) return buf_str(b, value) || buf_str(b, b->eol);
    if (buf_str(b, "\"")) return -1;
    for (const char *p = value; *p; p++) {
        if ((*p == '"' || *p == '\\') && buf_add(b, "\\", 1)) return -1;
        if (buf_add(b, p, 1)) return -1;
    }
    return buf_str(b, "\"") || buf_str(b, b->eol);
}

char *edit_frontmatter(const char *src, size_t len, const char *key, const char *value,
                       size_t *out_len, const char **why) {
    *why = "the key is not a plain YAML key";
    if (!key || !*key || strpbrk(key, "\n\r:") || strchr(" \t#-?[]{},&*!|>%@`", key[0]) || strstr(key, " #"))
        return NULL;
    *why = "the value must be a single line";  /* a newline would corrupt the YAML */
    if (!value || strpbrk(value, "\n\r")) return NULL;
    *why = "out of memory";

    int nline;
    size_t bom = bom_len(src, len);   /* stays the first bytes */
    src += bom; len -= bom;
    Ln *L = split_lines(src, len, &nline);
    if (!L) return NULL;

    /* A frontmatter block exists if line 0 is "---" and a later "---" closes it. */
    int close = -1;
    if (nline > 0 && is_fm_fence(src + L[0].off, L[0].clen))
        for (int i = 1; i < nline; i++)
            if (is_fm_fence(src + L[i].off, L[i].clen)) { close = i; break; }
    int has_fm = close > 0 && fm_block(src, L, close);

    size_t klen = strlen(key);
    Buf b = { .eol = doc_eol(src, len) };
    int ok = 0;
    if (bom && buf_str(&b, BOM)) goto done;

    if (!has_fm) {
        /* Prepend a fresh block. */
        if (buf_str(&b, "---") || buf_str(&b, b.eol) || fm_pair(&b, key, value) ||
            buf_str(&b, "---") || buf_str(&b, b.eol) || buf_str(&b, b.eol) || buf_add(&b, src, len)) goto done;
        ok = 1; goto done;
    }

    /* Walk the existing block, replacing the key's line if present. */
    int replaced = 0;
    for (int i = 0; i < nline; i++) {
        if (i == close) {                          /* before the closing fence */
            if (!replaced && fm_pair(&b, key, value)) goto done;
            if (buf_add(&b, src + L[i].off, L[i].full)) goto done;
            continue;
        }
        const char *s = src + L[i].off;
        size_t cl = L[i].clen;
        int is_key = (i > 0 && i < close && cl > klen &&
                      strncmp(s, key, klen) == 0 && s[klen] == ':');
        if (is_key) {
            if (fm_pair(&b, key, value)) goto done;
            replaced = 1;
            i = fm_value_end(src, L, i, close) - 1;    /* the old value goes whole */
        } else {
            if (buf_add(&b, src + L[i].off, L[i].full)) goto done;
        }
    }
    ok = 1;
done:
    free(L);
    if (!ok) { free(b.p); return NULL; }
    *out_len = b.len;
    return b.p;
}
