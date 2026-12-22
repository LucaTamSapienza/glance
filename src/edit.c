/* edit.c — surgical edits on raw Markdown source (see edit.h). */
#include "edit.h"
#include "frontmatter.h"
#include "section.h"   /* section_matches */
#include "source.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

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

/* All-whitespace line? */
static int blank_src(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) if (s[i] != ' ' && s[i] != '\t') return 0;
    return 1;
}

/* A piece of text, without the blank lines around it. */
typedef struct { const char *s; size_t n; } Span;

/* The span of n bytes at s without the blank lines before and after its text, and without
 * the line ending after it. */
static Span core(const char *s, size_t n) {
    size_t a = 0;
    for (size_t i = 0; i < n && strchr(" \t\r\n", s[i]) && s[i]; i++) if (s[i] == '\n') a = i + 1;
    size_t e = n;
    while (e > a && s[e-1] && strchr(" \t\r\n", s[e-1])) e--;
    const char *nl = memchr(s + e, '\n', n - e);       /* blanks at the end of a line are text */
    if (e > a) { e = nl ? (size_t)(nl - s) : n; if (nl && e > a && s[e-1] == '\r') e--; }
    return (Span){ s + a, e - a };
}

/* How many bytes of `t` say the same as all of `s`, whatever the line endings of the two,
 * up to the end of a line of `t`; 0 when it does not start so. */
static size_t same_start(Span t, Span s) {
    size_t i = 0, k = 0;
    while (k < s.n) {
        if (s.s[k] == '\r' && k + 1 < s.n && s.s[k+1] == '\n') { k++; continue; }
        if (i + 1 < t.n && t.s[i] == '\r' && t.s[i+1] == '\n') { i++; continue; }
        if (i == t.n || t.s[i++] != s.s[k++]) return 0;
    }
    return i == t.n || t.s[i] == '\n' || t.s[i] == '\r' ? i : 0;
}

/* Write the document with `text` in place of the body [from,to) of the section whose heading
 * starts at `head`. The blank lines around the old body stay, or one is made. The text may
 * bring the heading along, as the section is read: the same line again could not be part of
 * the body, because it would start another section. Returns 0 / -1. */
static int replace_body(Buf *b, const char *src, size_t head, size_t from, size_t to, size_t len, const char *text) {
    Span old = core(src + from, to - from), new = core(text, strlen(text));
    size_t title = same_start(new, core(src + head, from - head));
    if (title) new = core(new.s + title, new.n - title);
    if (same_start(new, old) == new.n && (old.n || !new.n)) return buf_add(b, src, len);

    size_t at = (size_t)(old.s - src), rest = at + old.n;
    while (rest < to && src[rest-1] != '\n' && old.n) rest++;       /* past its line ending */
    if (buf_add(b, src, at) || (b->p[at-1] != '\n' && buf_str(b, b->eol)) || (at == from && buf_str(b, b->eol))) return -1;
    char *body = malloc(new.n + 1);
    if (!body) return -1;
    memcpy(body, new.s, new.n);
    body[new.n] = '\0';
    int bad = buf_text(b, body) || (new.n && buf_str(b, b->eol)) || (rest == to && buf_str(b, b->eol));
    free(body);
    return bad || buf_add(b, src + rest, len - rest) ? -1 : 0;
}

/* Which headings match the anchor. A match by text outranks matches by slug only. */
static void match_heads(const Head *h, int n, const char *anchor, EditMatch *m, int *target) {
    int best = 0;
    for (int i = 0; i < n; i++) {
        int how = section_matches(h[i].title, h[i].raw, anchor);
        if (how > best) { best = how; m->n = 0; }
        if (!how || how < best) continue;
        if (m->n < EDIT_MATCH_LINES) m->lines[m->n] = h[i].line;
        m->n++;
        *target = i;
    }
}

char *edit_section(const char *src, size_t len, const char *anchor, EditOp op, const char *text,
                   size_t *out_len, EditMatch *m) {
    int nline, t = -1;
    *m = (EditMatch){ .why = "heading not found" };
    if (!anchor || !*anchor) return NULL;
    size_t bom = bom_len(src, len);        /* not part of the first line; put back below */
    src += bom; len -= bom;
    Source in;
    int bad = source_open(&in, src, len);
    if (!bad) match_heads(in.head, in.nhead, anchor, m, &t);
    if (m->n == 1 && in.head[t].depth) { m->n = 0; m->why = "heading is inside a quote or a list"; }
    if (bad) m->why = "out of memory";
    int target = 0, tspan = 0, end = 0;    /* the section, in source lines from 0 */
    if (m->n == 1) {
        int next = heads_next(in.head, in.nhead, t);
        target = in.head[t].line - 1; tspan = in.head[t].span;
        end = next < in.nhead ? in.head[next].line - 1 : INT_MAX;
        if (target < 0 || end < 0) { m->n = 0; m->why = "cannot tell which lines the section takes"; }
    }
    source_close(&in);
    if (m->n != 1) return NULL;
    m->why = "out of memory";
    Ln *L = split_lines(src, len, &nline);
    if (!L) return NULL;
    if (end > nline) end = nline;

    /* The line index before which the payload is inserted. A title underlined with ===
     * occupies tspan (2) lines. */
    int insert_at = (op == EDIT_INSERT) ? target + tspan
                  : (op == EDIT_BEFORE) ? target : end;           /* APPEND uses end */

    Buf b = { .eol = doc_eol(src, len) };
    int ok = 0;
    if (op == EDIT_REPLACE) {
        int body = target + tspan;
        size_t head = L[target].off, from = body < nline ? L[body].off : len, to = end < nline ? L[end].off : len;
        if (replace_body(&b, src, head, from, to, len, text)) goto done;
    }
    for (int i = 0; op != EDIT_REPLACE && i <= nline; i++) {
        if (i == insert_at) {
            if (emit_block(&b, text)) goto done;
        }
        if (i == nline) break;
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

/* The bytes of the character at p when YAML does not allow it as it is or takes it for the
 * end of a line, which would let a value start a line of its own; else 0. */
static int fm_odd(const char *p, unsigned *cp) {
    const unsigned char *u = (const unsigned char *)p;
    *cp = u[0];
    if ((u[0] < 0x20 && u[0] != '\t') || u[0] == 0x7F) return 1;
    if (u[0] == 0xC2 && u[1] >= 0x80 && u[1] < 0xA0) { *cp = u[1]; return 2; }
    if (u[0] == 0xE2 && u[1] == 0x80 && (u[2] == 0xA8 || u[2] == 0xA9)) { *cp = 0x2000 + (u[2] & 0x3F); return 3; }
    if (!strncmp(p, BOM, 3)) { *cp = 0xFEFF; return 3; }
    return 0;
}

/* Is there such a character anywhere in s? */
static int fm_has_odd(const char *s) {
    unsigned cp;
    while (*s && !fm_odd(s, &cp)) s++;
    return *s != '\0';
}

/* Would YAML read the text s in a list as something else than text, or as two items? */
static int fm_not_text(const char *s) {
    static const char *const words[] = { "null", "true", "false", "yes", "no", "on", "off", "y", "n" };
    for (size_t i = 0; i < sizeof words / sizeof *words; i++) if (!strcasecmp(s, words[i])) return 1;
    return strchr("0123456789+-.~<=", s[0]) || strpbrk(s, ",[]{}?");
}

/* Write a string as a YAML scalar, double-quoting it when it would otherwise be misparsed
 * (a colon, a '#', leading/trailing space, empty, a leading indicator character) and, for
 * an item of a list, when it would not stay one piece of text. Returns 0 / -1. The string
 * is already known to be newline-free. */
static int fm_string(Buf *b, const char *value, int item) {
    int quote = value[0] == '\0' || strpbrk(value, ":#\"\\\t") || fm_has_odd(value) || (item && fm_not_text(value));
    if (!quote) {
        size_t n = strlen(value);
        if (value[0] == ' ' || value[n-1] == ' ' || strchr("[]{}&*!|>'%@`,?-", value[0])) quote = 1;
    }
    if (!quote) return buf_str(b, value);
    if (buf_str(b, "\"")) return -1;
    for (const char *p = value; *p; ) {
        unsigned cp;
        char esc[8];
        int odd = fm_odd(p, &cp);
        if (odd) snprintf(esc, sizeof esc, cp < 0x100 ? "\\x%02X" : "\\u%04X", cp);
        else snprintf(esc, sizeof esc, "%s%c", *p == '"' || *p == '\\' ? "\\" : "", *p);
        if (buf_str(b, esc)) return -1;
        p += odd ? odd : 1;
    }
    return buf_str(b, "\"");
}

/* Can `v` be written on the line of a key? NULL, or why not. */
static const char *fm_refuse(const Json *v, int item) {
    if (v && v->type == JSON_STR) return strpbrk(v->str, "\n\r") ? "the value must be a single line" : NULL;
    if (v && (v->type == JSON_NUM || v->type == JSON_BOOL)) return NULL;
    if (!v || v->type != JSON_ARR || item) return "the value must be text, a number, true or false, or a list of these";
    for (int i = 0; i < v->n; i++) {
        const char *why = fm_refuse(v->items[i], 1);
        if (why) return why;
    }
    return NULL;
}

/* Write a value fm_refuse accepts; `item` when it is in a list. Returns 0 / -1. */
static int fm_value(Buf *b, const Json *v, int item) {
    if (v->type == JSON_STR) return fm_string(b, v->str, item);
    if (v->type == JSON_NUM) return buf_str(b, v->str);
    if (v->type == JSON_BOOL) return buf_str(b, v->boolean ? "true" : "false");
    if (buf_str(b, "[")) return -1;
    for (int i = 0; i < v->n; i++)
        if ((i && buf_str(b, ", ")) || fm_value(b, v->items[i], 1)) return -1;
    return buf_str(b, "]");
}

/* Write a "key: value\n" frontmatter line into b. Returns 0 / -1. */
static int fm_pair(Buf *b, const char *key, const Json *value) {
    return buf_str(b, key) || buf_str(b, ": ") || fm_value(b, value, 0) || buf_str(b, b->eol) ? -1 : 0;
}

char *edit_frontmatter(const char *src, size_t len, const char *key, const Json *value,
                       size_t *out_len, const char **why) {
    *why = "the key is not a plain YAML key";
    if (!key || !*key || strpbrk(key, "\n\r:") || strchr(" \t#-?[]{},&*!|>%@`", key[0]) || strstr(key, " #") ||
        fm_has_odd(key)) return NULL;
    if ((*why = fm_refuse(value, 0))) return NULL;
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
