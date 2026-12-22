/* user_config.c — the person's config file, for every entry point that draws in a
 * theme without opening the TUI (see user_config.h). */
#include "user_config.h"
#include "util.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
