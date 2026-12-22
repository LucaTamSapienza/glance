#ifndef GLANCE_AGENT_OUT_H
#define GLANCE_AGENT_OUT_H

#include <stddef.h>
#include <stdio.h>

/* agent_out.h — what the files behind the JSON exports (agent.h) share to print them.
 * Defined in agent.c. */

/* Write the len bytes at s to f as a JSON string literal; a NUL must follow them. Control
 * characters are escaped, so the text of a note does nothing to a terminal. A byte that is
 * not UTF-8 becomes U+FFFD: a note in another encoding must not break the answer it is in. */
void json_text(FILE *f, const char *s, size_t len);

/* Write the string s to f as a JSON string literal. */
void json_str_to(FILE *f, const char *s);

/* Report a vault folder that cannot be opened. Returns the exit status, 1. */
int no_vault(void);

/* Report a folder with more in it than a vault may hold (see VFiles): half an answer
 * would pass for a whole one. Returns the exit status, 1. */
int too_large(void);

/* Report that there was no memory for an answer. Returns the exit status, 1. */
int no_memory(void);

#endif /* GLANCE_AGENT_OUT_H */
