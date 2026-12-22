/* names.c — which note of a vault a name means (see names.h). */
#include "names.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

/* Copy a path into out as paths are compared: lowercase ASCII, without a last ".md", with
 * "." and ".." steps resolved and one slash between steps. */
static void path_key(const char *path, char *out, size_t cap) {
    size_t o = 0;
    if (*path == '/') out[o++] = '/';
    size_t root = o;
    while (*path) {
        size_t n = strcspn(path, "/");
        if (n == 2 && !strncmp(path, "..", 2)) {
            while (o > root && out[o-1] != '/') o--;
            if (o > root) o--;
        } else if (n && !(n == 1 && *path == '.') && o + n + 2 < cap) {
            if (o > root) out[o++] = '/';
            for (size_t i = 0; i < n; i++) out[o++] = (char)(path[i] >= 'A' && path[i] <= 'Z' ? path[i] + 32 : path[i]);
        }
        path += n;
        while (*path == '/') path++;
    }
    if (o > 3 && !memcmp(out + o - 3, ".md", 3)) o -= 3;
    out[o] = '\0';
}

/* The key of `target` taken from the folder of note `from` (NULL: from the root). */
static void key_from(const char *root, const char *from, const char *target, char *out, size_t cap) {
    char path[8192];
    const char *slash = from ? strrchr(from, '/') : NULL;
    snprintf(path, sizeof path, "%s/%.*s/%s", root, slash ? (int)(slash - from) : 0, slash ? from : "", target);
    path_key(path, out, cap);
}

/* Does `s` end in "/" + `tail`? */
static int ends_in(const char *s, const char *tail) {
    size_t n = strlen(s), t = strlen(tail);
    return n > t && s[n-t-1] == '/' && !strcmp(s + n - t, tail);
}

/* Does `target` start with a step that only makes sense from the folder of its note? */
static int dotted(const char *target) { return !strncmp(target, "./", 2) || !strncmp(target, "../", 3); }

/* How many folders `path` names above its file. */
static int depth(const char *path) {
    int n = 0;
    for (; *path; path++) n += *path == '/';
    return n;
}

/* Steps from the folder of note `a` to the folder of note `b`, up and then down. */
static int steps(const char *a, const char *b) {
    int shared = 0;
    for (size_t i = 0; a[i] && a[i] == b[i]; i++) shared += a[i] == '/';
    return depth(a) + depth(b) - 2 * shared;
}

void name_stem(const char *path, char *out, size_t cap) {
    const char *slash = strrchr(path, '/');
    snprintf(out, cap, "%s", slash ? slash + 1 : path);
    size_t n = strlen(out);
    if (n > 3 && !strcasecmp(out + n - 3, ".md")) out[n - 3] = '\0';
}

int name_rank(const char *root, const char *rel, const char *from, const char *target) {
    char have[1024], want[1024], note[8192], key[8192];
    name_stem(rel, have, sizeof have);
    name_stem(target, want, sizeof want);
    if (!want[0] || strcasecmp(have, want)) return NAME_NO;
    size_t n = strlen(target);
    int same_case = !strcmp(have, want), folders = strchr(target, '/') != NULL;
    int md = n > 3 && !strcasecmp(target + n - 3, ".md");
    if (!folders && !md)
        return from && steps(from, rel) == 0 ? NAME_BESIDE + same_case : NAME_BARE;
    key_from(root, NULL, rel, note, sizeof note);
    if (from && *target != '/') {          /* a path from the note's folder */
        key_from(root, from, target, key, sizeof key);
        if (!strcmp(note, key)) return (md || dotted(target) ? NAME_EXACT : NAME_PATH) + same_case;
    }
    if (folders ? !from || !dotted(target) : !from && md) {   /* a path from the root */
        key_from(root, NULL, target, key, sizeof key);
        if (!strcmp(note, key)) return (md && from ? NAME_PATH : NAME_EXACT) + same_case;
        path_key(target, key, sizeof key);                    /* or in full, or from above the vault */
        if (!strcmp(note, key)) return NAME_EXACT + same_case;
        if (folders && ends_in(note, key + (*key == '/'))) return NAME_TAIL;
    }
    return folders ? NAME_ASTRAY : NAME_BARE;
}

int name_outside(const char *root, const char *from, const char *target) {
    char top[8192], key[8192];
    if (*target == '/' || !strstr(target, "..")) return 0;
    key_from(root, NULL, "x", top, sizeof top);
    key_from(root, from, target, key, sizeof key);
    return strncmp(key, top, strlen(top) - 1) != 0;           /* all but the x: "/root/" */
}

int name_nearer(const char *from, const char *a, const char *b) {
    int near = steps(from ? from : "", a) - steps(from ? from : "", b);
    if (!near) near = depth(a) - depth(b);
    return near ? near : strcmp(a, b);
}
