/* user_config.c — the person's config file, for every entry point that draws in a
 * theme, and the one thing the TUI writes there (see user_config.h). */
#include "user_config.h"
#include "fs_save.h"
#include "util.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

void user_config_load(void) {
    const char *home = getenv("HOME");
    char path[PATH_MAX];
    if (!home || snprintf(path, sizeof path, "%s/.config/glance/config", home) >= (int)sizeof path) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    size_t n;
    char *text = read_file(f, &n);
    fclose(f);
    if (text) theme_load_config(text);
    free(text);
}

const Theme *user_theme(const char *name, int dark) {
    user_config_load();
    if (!name) name = theme_default_name();
    const Theme *t = strcmp(name, "auto") ? theme_by_name(name) : NULL;
    return t ? t : theme_auto(dark);
}

int user_config_set_theme(const char *name) {
    const char *home = getenv("HOME");
    if (!home) return -1;
    char base[3072], dir[4096], path[4096];
    snprintf(base, sizeof base, "%s/.config", home);
    snprintf(dir, sizeof dir, "%s/glance", base);
    snprintf(path, sizeof path, "%s/config", dir);
    mkdir(base, 0755); mkdir(dir, 0755);   /* ignore EEXIST */

    char *existing = NULL; size_t elen = 0;
    FILE *f = fopen(path, "rb");
    if (!f && errno != ENOENT) return -1;    /* there, but unreadable: do not replace it */
    if (f) {
        existing = read_file(f, &elen);
        fclose(f);
        if (!existing) return -1;
    }
    size_t cap = elen + 256;
    char *out = malloc(cap);
    int n = out ? theme_config_set_default(existing ? existing : "", name, out, cap) : -1;
    int rc = n < 0 ? -1 : atomic_write(path, out, (size_t)n);
    free(existing); free(out);
    return rc;
}
