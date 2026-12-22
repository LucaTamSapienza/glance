/* html_images.c — embed the images of an exported HTML page (see html_images.h).
 *
 * It works on the finished page rather than in the Markdown sink, so raw <img> tags
 * are covered too and the native preview, which shares the sink, still loads files. */
#include "html_images.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* Does text (NUL-terminated, at most `max` bytes looked at) contain `what`? */
static int has_early(const char *text, size_t max, const char *what) {
    const char *p = strstr(text, what);
    return p && (size_t)(p - text) < max;
}

/* Media type of an image by its content, never by its name; NULL if not one. */
static const char *image_type(const char *b, size_t n) {
    if (n >= 8 && !memcmp(b, "\x89PNG\r\n\x1a\n", 8)) return "image/png";
    if (n >= 3 && !memcmp(b, "\xff\xd8\xff", 3)) return "image/jpeg";
    if (n >= 6 && (!memcmp(b, "GIF87a", 6) || !memcmp(b, "GIF89a", 6))) return "image/gif";
    if (n >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) return "image/webp";
    if (n >= 12 && !memcmp(b + 4, "ftypavif", 8)) return "image/avif";
    if (n >= 26 && !memcmp(b, "BM", 2) && !memcmp(b + 6, "\0\0\0\0", 4)) return "image/bmp";
    if (n >= 3 && !memcmp(b, "\xef\xbb\xbf", 3)) b += 3;
    while (*b && isspace((unsigned char)*b)) b++;
    if (!strncmp(b, "<svg", 4)) return "image/svg+xml";
    if ((!strncmp(b, "<?xml", 5) || !strncmp(b, "<!--", 4) || !strncasecmp(b, "<!doctype svg", 13)) &&
        has_early(b, 4096, "<svg")) return "image/svg+xml";
    return NULL;
}

/* Read a regular file whole, NUL-terminated; NULL if there is none. */
static char *read_image(const char *path, size_t *n) {
    struct stat st;
    if (!path || stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return NULL;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char *b = read_file(f, n);
    fclose(f);
    return b;
}

/* Write n bytes as base64. */
static void put_base64(FILE *f, const unsigned char *b, size_t n) {
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (unsigned)b[i] << 16 | (i + 1 < n ? (unsigned)b[i+1] << 8 : 0) | (i + 2 < n ? b[i+2] : 0);
        fputc(abc[v >> 18], f);
        fputc(abc[v >> 12 & 63], f);
        fputc(i + 1 < n ? abc[v >> 6 & 63] : '=', f);
        fputc(i + 2 < n ? abc[v & 63] : '=', f);
    }
}

/* Copy an attribute value with its character entities decoded (caller frees). */
static char *attr_text(const char *s, size_t n) {
    static const struct { const char *name; char c; } ents[] = {
        {"&amp;", '&'}, {"&quot;", '"'}, {"&#39;", '\''}, {"&lt;", '<'}, {"&gt;", '>'} };
    char *out = malloc(n + 1);
    size_t o = 0;
    for (size_t i = 0; out && i < n; ) {
        size_t k = 0, l = 0;
        for (; k < sizeof ents / sizeof *ents; k++) {
            l = strlen(ents[k].name);
            if (i + l <= n && !strncmp(s + i, ents[k].name, l)) break;
        }
        if (k < sizeof ents / sizeof *ents) { out[o++] = ents[k].c; i += l; }
        else out[o++] = s[i++];
    }
    if (out) out[o] = '\0';
    return out;
}

/* Undo %XX escapes in place. */
static void percent_decode(char *s) {
    char *o = s;
    for (; *s; s++) {
        unsigned v;
        if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2]) &&
            sscanf(s + 1, "%2x", &v) == 1 && v) { *o++ = (char)v; s += 2; }
        else *o++ = *s;
    }
    *o = '\0';
}

/* Write the src value [s, s+n) as a data: URI, or unchanged with a line on stderr
 * when it cannot be embedded. Returns 0, or -1 on OOM. */
static int put_src(FILE *f, const char *s, size_t n, const char *basedir) {
    char *url = attr_text(s, n);
    if (!url) return -1;
    const char *why = NULL, *type = NULL;
    char *data = NULL; size_t len = 0;
    int inlined = !strncasecmp(url, "data:", 5) || !*url;
    if (!strncmp(url, "//", 2) || (strstr(url, "://") && strncmp(url, "file://", 7))) why = "remote";
    for (int decoded = 0; !inlined && !why && !data && decoded < 2; decoded++) {
        if (decoded) percent_decode(url);              /* a name may hold a real % */
        char *path = path_resolve(basedir, strncmp(url, "file://", 7) ? url : url + 7);
        data = read_image(path, &len);
        free(path);
    }
    if (data) type = image_type(data, len);
    if (type) {
        fprintf(f, "data:%s;base64,", type);
        put_base64(f, (const unsigned char *)data, len);
    } else {
        fwrite(s, 1, n, f);
        if (!inlined) fprintf(stderr, "image not embedded: %.*s (%s)\n", (int)n, s,
                              why ? why : data ? "not an image" : "not found");
    }
    free(data);
    free(url);
    return 0;
}

/* Find the src value inside the tag that starts at `tag`; returns its start and
 * length, or NULL. *end is set past the tag. */
static const char *find_src(const char *tag, size_t *n, const char **end) {
    const char *p = tag, *found = NULL;
    while (*p && *p != '>') {
        while (isspace((unsigned char)*p) || *p == '/') p++;
        const char *name = p;
        while (*p && *p != '=' && *p != '>' && *p != '/' && !isspace((unsigned char)*p)) p++;
        size_t name_len = (size_t)(p - name);
        while (isspace((unsigned char)*p)) p++;
        if (*p != '=') { if (!name_len && *p && *p != '>' && *p != '/') p++; continue; }
        p++;
        while (isspace((unsigned char)*p)) p++;
        char quote = (*p == '"' || *p == '\'') ? *p++ : 0;
        const char *val = p;
        while (*p && (quote ? *p != quote : *p != '>' && !isspace((unsigned char)*p))) p++;
        if (!found && name_len == 3 && !strncasecmp(name, "src", 3)) { found = val; *n = (size_t)(p - val); }
        if (quote && *p) p++;
    }
    *end = p;
    return found;
}

char *html_embed_images(char *html, const char *basedir) {
    char *out = NULL; size_t cap = 0;
    FILE *f = open_memstream(&out, &cap);
    int bad = !f;
    const char *done = html;                           /* everything before is written */
    for (const char *p = html; !bad && (p = strchr(p, '<')); ) {
        p++;
        if (strncasecmp(p, "img", 3) || !(isspace((unsigned char)p[3]) || p[3] == '/')) continue;
        size_t n = 0;
        const char *src = find_src(p + 3, &n, &p);
        if (!src) continue;
        fwrite(done, 1, (size_t)(src - done), f);
        bad = put_src(f, src, n, basedir) != 0;
        done = src + n;
    }
    if (f) {
        fputs(done, f);
        bad |= ferror(f) != 0;
        bad |= fclose(f) != 0;
    }
    free(html);
    if (bad) { free(out); return NULL; }
    return out;
}
