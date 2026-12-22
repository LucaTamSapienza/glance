/* meta.c — what the frontmatter of a note says about it (see meta.h). */
#include "meta.h"
#include "agent_out.h"
#include "frontmatter.h"
#include "terms.h"
#include "util.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* The longest status and superseded_by printed, in bytes: every section carries them. */
#define META_SHOWN 80

/* ---- the values of a key --------------------------------------------------- */

typedef struct { char **v; int n; } Values;

/* Free the values and forget them. */
static void values_free(Values *l) {
    for (int i = 0; i < l->n; i++) free(l->v[i]);
    free(l->v);
    *l = (Values){0};
}

/* Add the n bytes at s, trimmed, unless they are one of YAML's ways to write nothing. */
static void values_add(Values *l, const char *s, size_t n, int quoted) {
    while (!quoted && n && isspace((unsigned char)*s)) { s++; n--; }
    while (!quoted && n && isspace((unsigned char)s[n-1])) n--;
    if (!n || (!quoted && ((n == 1 && *s == '~') || (n == 4 && !strncasecmp(s, "null", 4))))) return;
    char **v = realloc(l->v, (size_t)(l->n + 1) * sizeof *v);
    if (v) l->v = v;
    if (v && (v[l->n] = strndup(s, n))) l->n++;
}

/* Read one YAML scalar at s, up to `end`, or in a [list] up to its comma or bracket, and
 * add it. Returns where it stopped. */
static const char *scalar(Values *l, const char *s, const char *end, int in_list) {
    while (s < end && isspace((unsigned char)*s)) s++;
    if (s < end && (*s == '"' || *s == '\'')) {
        char q = *s++, *text = malloc((size_t)(end - s) + 1);
        size_t n = 0;
        for (; s < end; s++) {
            if (*s == q && !(q == '\'' && s + 1 < end && s[1] == q)) break;
            if ((*s == '\\' && q == '"' && s + 1 < end) || *s == q) s++;
            if (text) text[n++] = *s;
        }
        if (text) values_add(l, text, n, 1);
        free(text);
        while (s < end && *s != '\n' && !(in_list && (*s == ',' || *s == ']'))) s++;
        return s;
    }
    const char *from = s;
    int link = 0;                                  /* inside a [[link]] nothing ends the value */
    for (; s < end && *s != '\n'; s++) {
        if (s + 1 < end && s[0] == '[' && s[1] == '[') link = 1;
        else if (link && s[0] == ']' && s[-1] == ']') { link = 0; continue; }
        if (!link && in_list && (*s == ',' || *s == ']')) break;
        if (*s == '#' && (s == from || s[-1] == ' ' || s[-1] == '\t')) break;
    }
    values_add(l, from, (size_t)(s - from), 0);
    while (s < end && *s != '\n' && !in_list) s++;
    return s;
}

/* Add the values written in the n bytes at s, all that follows a key: one, a [list] or the
 * `- ` lines of a list. Nested keys and blocks of text are not values. */
static void values_parse(Values *l, const char *s, size_t n) {
    const char *end = s + n;
    while (s < end && *s != '\n' && isspace((unsigned char)*s)) s++;     /* a \r too */
    if (s < end && *s == '[' && !(s + 1 < end && s[1] == '[')) {
        for (s++; s < end && *s != ']'; ) {
            const char *at = s;
            s = scalar(l, s, end, 1);
            if (s < end && *s != ']') s++;         /* the comma, or the end of a line */
            if (s == at) break;
        }
        return;
    }
    if (s < end && *s != '\n' && *s != '#') {
        if (!strchr("{|>", *s)) scalar(l, s, end, 0);
        return;
    }
    while (s < end) {                              /* the lines below the key */
        while (s < end && isspace((unsigned char)*s)) s++;
        if (s + 1 < end && *s == '-' && (s[1] == ' ' || s[1] == '\t')) s = scalar(l, s + 1, end, 0);
        while (s < end && *s != '\n') s++;
    }
}

/* Whether the n bytes at s, a line of the block, name `key`. */
static int same_key(const char *s, size_t n, const char *key, size_t nkey) {
    while (n && isspace((unsigned char)s[n-1])) n--;
    if (n != nkey) return 0;
    for (size_t i = 0; i < n; i++) {
        int a = tolower((unsigned char)s[i]), b = tolower((unsigned char)key[i]);
        if (a == '-' || a == ' ') a = '_';
        if (b == '-' || b == ' ') b = '_';
        if (a != b) return 0;
    }
    return 1;
}

/* Collect the values of `key` in the frontmatter of src. Returns whether it has the key. */
static int values_of(const char *src, size_t len, const char *key, size_t nkey, Values *l) {
    *l = (Values){0};
    if (len >= 3 && !memcmp(src, "\xEF\xBB\xBF", 3)) { src += 3; len -= 3; }     /* a byte order mark */
    size_t fm = frontmatter_len(src, len), pos = 0, n;
    int has = 0;
    const char *s = fm ? frontmatter_line(src, fm, &pos, &n) : NULL;
    while (s) {
        const char *colon = n && !strchr(" \t#-]}", *s) ? memchr(s, ':', n) : NULL;
        if (!colon || !same_key(s, (size_t)(colon - s), key, nkey)) { s = frontmatter_line(src, fm, &pos, &n); continue; }
        const char *from = colon + 1, *to = s + n;
        /* the value goes on over the lines that cannot start a key of their own */
        while ((s = frontmatter_line(src, fm, &pos, &n)) && (!n || strchr(" \t#-]}", *s))) to = s + n;
        values_parse(l, from, (size_t)(to - from));
        has = 1;
    }
    return has;
}

/* What a value names: a [[link]] without its brackets and its |label, else itself. */
static const char *value_core(const char *s, size_t *n) {
    *n = strlen(s);
    if (*n < 4 || strncmp(s, "[[", 2) || strcmp(s + *n - 2, "]]")) return s;
    *n = strcspn(s + 2, "]|");
    return s + 2;
}

/* ---- what a note says about itself ----------------------------------------- */

/* The date a text starts with, year first, as the number YYYYMMDD, or 0 when it is none.
 * `rest` gets what follows it. */
static int date_at(const char *s, const char **rest) {
    static const int days[] = { 31, 29, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int part[3] = {0};
    char sep = 0;
    for (int k = 0; k < 3; k++) {
        int digits = 0;
        for (; isdigit((unsigned char)*s) && digits < 5; s++, digits++) part[k] = part[k] * 10 + (*s - '0');
        if (k ? digits < 1 || digits > 2 : digits != 4) return 0;
        if (k == 2) break;
        if ((*s != '-' && *s != '/') || (sep && *s != sep)) return 0;
        sep = *s++;
    }
    int y = part[0], m = part[1], d = part[2];
    int leap = (y % 4 == 0 && y % 100) || y % 400 == 0;
    if (!y || m < 1 || m > 12 || d < 1 || d > days[m-1] || (m == 2 && d == 29 && !leap)) return 0;
    *rest = s;
    return y * 10000 + m * 100 + d;
}

/* The first date among the values of `key`, or 0. */
static int date_of(const char *src, size_t len, const char *key) {
    Values l;
    int date = 0;
    values_of(src, len, key, strlen(key), &l);
    for (int i = 0; i < l.n && !date; i++) {
        size_t n;
        const char *rest;
        date = date_at(value_core(l.v[i], &n), &rest);
    }
    values_free(&l);
    return date;
}

/* The values joined into one line of at most META_SHOWN bytes, or NULL without any. */
static char *shown(const Values *l) {
    char *all = NULL;
    size_t n = 0;
    FILE *f = l->n ? open_memstream(&all, &n) : NULL;
    if (!f) return NULL;
    for (int i = 0; i < l->n; i++) fprintf(f, "%s%s", i ? ", " : "", l->v[i]);
    if (fclose(f) != 0) { free(all); return NULL; }
    if (n > META_SHOWN) {
        n = META_SHOWN - 3;
        while (n && u8_cont((unsigned char)all[n])) n--;
        memcpy(all + n, "\xE2\x80\xA6", 4);        /* an ellipsis and the end */
    }
    return all;
}

/* Whether a status starts with a word for "no longer in force", as term_next writes them:
 * "superat" is superata, superato and superati. */
static int says_replaced(const char *status) {
    static const char WORDS[] = " superseded archived deprecated obsolet replaced "
                                "superat archiviat sostituit deprecat ";
    char term[TERM_MAX], word[TERM_MAX + 2];
    size_t at = 0;
    if (!term_next(status, strlen(status), &at, term)) return 0;
    snprintf(word, sizeof word, " %s ", term);
    return strstr(WORDS, word) != NULL;
}

void meta_read(const char *src, size_t len, NoteMeta *m) {
    *m = (NoteMeta){0};
    Values l;
    values_of(src, len, "status", 6, &l);
    if (!l.n) { values_free(&l); values_of(src, len, "stato", 5, &l); }
    for (int i = 0; i < l.n; i++) m->replaced |= says_replaced(l.v[i]);
    m->status = shown(&l);
    values_free(&l);
    values_of(src, len, "superseded_by", 13, &l);
    /* a template leaves the key there with a word for nobody */
    if (l.n && !(l.n == 1 && (!strcasecmp(l.v[0], "none") || !strcasecmp(l.v[0], "no") || !strcasecmp(l.v[0], "false")))) {
        m->superseded_by = shown(&l);
        m->replaced = 1;
    }
    values_free(&l);
    if (!(m->date = date_of(src, len, "date"))) m->date = date_of(src, len, "data");
    m->updated = date_of(src, len, "updated");
}

void meta_free(NoteMeta *m) {
    free(m->status);
    free(m->superseded_by);
    *m = (NoteMeta){0};
}

/* Print one date as a JSON member, when there is one. */
static void date_json(FILE *f, const char *key, int date) {
    if (date) fprintf(f, ",\"%s\":\"%04d-%02d-%02d\"", key, date / 10000, date / 100 % 100, date % 100);
}

void meta_json(FILE *f, const NoteMeta *m) {
    if (m->status)        { fputs(",\"status\":", f);        json_str_to(f, m->status); }
    if (m->superseded_by) { fputs(",\"superseded_by\":", f); json_str_to(f, m->superseded_by); }
    date_json(f, "date", m->date);
    date_json(f, "updated", m->updated);
}

/* ---- filters --------------------------------------------------------------- */

/* The next folder name of the path *p, its length in *n, or NULL at the end; *p moves past it. */
static const char *next_part(const char **p, size_t *n) {
    do {
        *p += strspn(*p, "/");
        const char *s = *p;
        *n = strcspn(s, "/");
        *p += *n;
        if (*n && !(*n == 1 && *s == '.')) return s;
    } while (*n);
    return NULL;
}

/* The key of a "key=value" filter: its length, trimmed, or 0 when it is not one; *value
 * gets the start of the value, trimmed on the left. */
static size_t where_key(const char *w, const char **value) {
    const char *eq = strchr(w, '=');
    if (!eq) return 0;
    size_t n = (size_t)(eq - w);
    while (n && isspace((unsigned char)w[n-1])) n--;
    for (*value = eq + 1; isspace((unsigned char)**value); ) ++*value;
    return n;
}

const char *filter_wrong(const NoteFilter *q) {
    const char *value, *rest, *part;
    size_t n;
    if (q->in) {
        const char *p = q->in;
        if (!*p || *p == '/') return "in must be a folder of the vault, written from there, such as clients/acme";
        while ((part = next_part(&p, &n)))
            if (n == 2 && !memcmp(part, "..", 2)) return "in must stay inside the vault: no ..";
    }
    for (int i = 0; i < q->nwhere; i++) {
        const char *w = q->where[i];
        n = where_key(w, &value);
        if (!n || !*value || *value == '=' || isspace((unsigned char)*w) || strchr("!<>~", w[n-1]))
            return "where must be KEY=VALUE, such as status=accepted; it only tests for equal";
    }
    if (q->since && (!date_at(q->since, &rest) || *rest)) return "since must be a date, such as 2026-11-01";
    return NULL;
}

int filter_in(const NoteFilter *q, const char *rel) {
    if (!q->in) return 1;
    const char *p = q->in, *want, *have;
    size_t n, m;
    while ((want = next_part(&p, &n)))
        if (!(have = next_part(&rel, &m)) || !*rel || !text_same(want, n, have, m)) return 0;
    return 1;
}

int filter_where(const NoteFilter *q, const char *src, size_t len, char *seen) {
    int all = 1;
    for (int i = 0; i < q->nwhere; i++) {
        const char *value;
        size_t nkey = where_key(q->where[i], &value), n, m;
        Values l;
        int hit = 0;
        seen[i] |= (char)values_of(src, len, q->where[i], nkey, &l);
        const char *want = value_core(value, &n);
        while (n && isspace((unsigned char)want[n-1])) n--;
        for (int k = 0; k < l.n && !hit; k++) {
            const char *have = value_core(l.v[k], &m);
            hit = text_same(want, n, have, m);
        }
        values_free(&l);
        all &= hit;
    }
    return all;
}

int filter_since(const NoteFilter *q, const NoteMeta *m, time_t changed) {
    if (!q->since) return 1;
    const char *rest;
    int date = m->date > m->updated ? m->date : m->updated;
    struct tm t;
    if (!date && localtime_r(&changed, &t)) date = (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
    return date >= date_at(q->since, &rest);
}
