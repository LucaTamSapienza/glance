#ifndef GLANCE_AGENT_OUT_H
#define GLANCE_AGENT_OUT_H

#include <stdio.h>

/* agent_out.h — what the files behind the JSON exports (agent.h) share to print them.
 * Defined in agent.c. */

/* Write s to f as a JSON string literal, escaping as needed. A byte that is not UTF-8
 * becomes U+FFFD: a note in another encoding must not break the answer it is in. */
void json_str_to(FILE *f, const char *s);

/* Report a vault folder that cannot be opened. Returns the exit status, 1. */
int no_vault(void);

/* Report a folder with more in it than a vault may hold (see VFiles): half an answer
 * would pass for a whole one. Returns the exit status, 1. */
int too_large(void);

#endif /* GLANCE_AGENT_OUT_H */
