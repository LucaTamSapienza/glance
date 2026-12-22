#ifndef GLANCE_TERMS_H
#define GLANCE_TERMS_H

#include <stddef.h>

/* terms.c — what counts as a word when a question is matched with a note, in any script,
 * with Italian and English endings. Notes and questions are read by the same rules. */

#define TERM_MAX 64      /* bytes of a term, its NUL included; the rest of a longer one is dropped */

/* Write the next term of the `n` bytes of `s` from *at on into `out` and move *at past it.
 * Returns 0 at the end. Case, accents and a last vowel or plural `s` are dropped, so
 * "perché", "perche" and "Perché" are one term, and so are "gara" and "gare". A
 * character of a script written without spaces is a term by itself. */
int term_next(const char *s, size_t n, size_t *at, char out[TERM_MAX]);

/* Whether two texts of an and bn bytes are the same but for case and accents, whichever
 * way an accent is typed. */
int text_same(const char *a, size_t an, const char *b, size_t bn);

/* Whether `term`, as term_next gives it, only holds a sentence together ("the", "della"). */
int term_is_filler(const char *term);

/* Whether `question` has any term that is not such a word. */
int terms_telling(const char *question);

#endif /* GLANCE_TERMS_H */
