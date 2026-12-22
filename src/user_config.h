#ifndef GLANCE_USER_CONFIG_H
#define GLANCE_USER_CONFIG_H
#include "theme.h"

/* Load ~/.config/glance/config, if there is one, into the theme registry, so the
 * configured default and the custom themes are known. */
void user_config_load(void);

/* The theme a page or a piped document is drawn in: `name` if given, else the
 * configured default, else auto for a dark (or light) background. A name nobody
 * defined falls back to auto. Loads the config. */
const Theme *user_theme(const char *name, int dark);

#endif
