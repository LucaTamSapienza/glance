---
feature: AGT-DOCTOR
intent: delegated
---
# AGT-DOCTOR review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: high. Luca confirms or rewrites it, then sets `intent: owner`.

I run it on our own `memory/` and ask whether I agree with every line. A report I agree with is one I will act on. Then I break something, a dead link, a note nobody links to, a leftover `TODO:`, and it must name the right note and exit 2, so a script can stop on it. I reject it at once if it complains about things that are fine, such as a word in a sentence or an example in a code block, because then everyone learns to ignore it. I also reject it if it changes a file. I don't care about the exact thresholds, a severity scale, or automatic fixes: the agent does the fixing.

Basis: memory/decisions.md 2026-07-11 and 2026-07-10; commit `3c00c8f` (false alarms found by using it); STRATEGY.md "The vault doctor reports facts and flags; it never fixes them".

## Checks

- AGT-DOCTOR-1  A healthy vault reports `clean: true`, exits 0 and flags no note.
- AGT-DOCTOR-2  A link to a missing note is listed as dangling on the note that holds it, counted in the summary, and the exit code is 2. ("it must name the right note and exit 2")
- AGT-DOCTOR-3  A note with no inbound links is flagged `orphan`; a note that is linked is not.
- AGT-DOCTOR-4  A `TODO:` marker counts once, while markers and links inside a code fence count for nothing. ("an example in a code block")
- AGT-DOCTOR-5  A note over 150 lines is flagged `oversized` and one untouched for 60 days is flagged `stale`, independently.
- AGT-DOCTOR-6  A folder that does not exist exits 1 with `ok:false`.
- AGT-DOCTOR-7  A run on a vault with problems changes no file in it. ("I also reject it if it changes a file")
