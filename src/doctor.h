#ifndef GLANCE_DOCTOR_H
#define GLANCE_DOCTOR_H

/* Vault hygiene facts — the mechanical half of a memory protocol. For every
 * note in a vault: how big it is, how long since it was touched, how connected
 * it is, which links and embeds point nowhere, and whether TODO markers linger.
 * This module only measures; judgements (what counts as oversized or stale)
 * belong to the caller (agent.c applies the documented thresholds). */

/* A link whose name several notes have, with no folder to tell them apart. */
typedef struct { char *link, *leads_to; int notes; } DoctorUnclear;

typedef struct {
    char  *note;        /* path relative to the vault root, owned */
    int    lines;       /* source lines in the note */
    long   mtime;       /* last modification, Unix seconds */
    int    inbound;     /* distinct notes linking here (self-links excluded) */
    int    outbound;    /* distinct notes this note links to (self-links excluded) */
    char **dangling;    /* targets of links and embeds that lead to nothing, owned, deduped */
    int    ndangling;
    DoctorUnclear *unclear;   /* owned, each link once */
    int    nunclear;
    int    todos;       /* TODO:/TODO(/FIXME markers left in the text (fences skipped) */
    int    unreadable;  /* the note could not be read; other facts are absent */
} DoctorNote;

typedef struct { DoctorNote *v; int n; } DoctorReport;

/* Scan the vault at `root` and fill `out` (cleared first) with one entry per
 * note, sorted by path. Returns 0 on success, 1 if `root` is unreadable, 2 if it
 * holds more than a vault may (see VFiles). */
int doctor_scan(const char *root, DoctorReport *out);

void doctor_free(DoctorReport *out);

#endif /* GLANCE_DOCTOR_H */
