#ifndef GLANCE_IGNORE_H
#define GLANCE_IGNORE_H

/* ignore.c — what the .gitignore files leave out of a scan, by git's own rules, so that an
 * agent is shown what the people who share a folder see: neither a private/ kept out of the
 * repository nor the notes inside downloaded packages. Every function takes NULL, a scan
 * that leaves nothing out. */

typedef struct Ignore Ignore;

/* Start a scan of `root`: read its .gitignore and those of the folders above it, up to the one
 * that holds .git. Whoever names a folder wants what is in it, so a rule that leaves out `root`
 * itself, or any note put in it, does not count. NULL when out of memory or without `root`. */
Ignore *ignore_open(const char *root);

/* Read the .gitignore of `rel`, a folder below `root`, before what is in it is asked about.
 * Its rules count until ignore_leave is given what this returned. */
int ignore_enter(Ignore *ig, const char *rel);
void ignore_leave(Ignore *ig, int mark);

/* Whether `rel`, a path below `root` and a folder when `dir` is set, is left out. What is in a
 * folder that is left out is not to be asked about: git never looks there either. */
int ignore_has(const Ignore *ig, const char *rel, int dir);

void ignore_free(Ignore *ig);

#endif /* GLANCE_IGNORE_H */
