---
feature: AGT-DOCTOR
intent: agent-draft
---
# AGT-DOCTOR review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

I build a small vault that is healthy and run `glance --doctor`: it must say clean and exit 0. Then I plant one problem at a time, a link to a note that does not exist, a note nobody links to, a `TODO:` marker, a very long note and a note I have not touched for two months, and check that each is reported against the right note and that the exit code turns to 2. Text inside a code fence is an example, not a problem, so markers and links there must not count. A folder that does not exist is a different failure (exit 1), so a script can tell "unhealthy" from "broken".

## Checks

- AGT-DOCTOR-1  A healthy vault reports `clean: true`, exits 0 and flags no note. ("say clean and exit 0")
- AGT-DOCTOR-2  A link to a missing note is listed as dangling on the note that holds it, counted in the summary, and the exit code is 2.
- AGT-DOCTOR-3  A note with no inbound links is flagged `orphan`; a note that is linked is not.
- AGT-DOCTOR-4  A `TODO:` marker counts once, while markers and links inside a code fence count for nothing. ("an example, not a problem")
- AGT-DOCTOR-5  A note over 150 lines is flagged `oversized` and one untouched for 60 days is flagged `stale`, independently.
- AGT-DOCTOR-6  A folder that does not exist exits 1 with `ok:false`. ("unhealthy from broken")
