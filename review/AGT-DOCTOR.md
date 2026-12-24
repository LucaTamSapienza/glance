---
feature: AGT-DOCTOR
intent: owner
---
# AGT-DOCTOR review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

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
- AGT-DOCTOR-8  `TODO:` in inline code, in an indented code block, in a code block that opens on a list item, or at the end of a longer word is no marker; one in a list item or an HTML comment is. ("a word in a sentence or an example in a code block")
- AGT-DOCTOR-9  A link written `my%20note.md` finds "my note.md" and counts as inbound there; one to a missing note is still dangling. ("it complains about things that are fine")
- AGT-DOCTOR-10  500 notes with 10 links each are judged in under 4 seconds.
- AGT-DOCTOR-20  The report on an 800-note vault stays within about 4,000 tokens, says how many notes it shows of how many, and its summary still counts every note; `--limit 0` lists them all.
- AGT-DOCTOR-21  The exit status and `clean` are the same whatever `--limit` shows. ("exit 2, so a script can stop on it")
- AGT-DOCTOR-22  Notes with something wrong come before clean ones: dead links, then `TODO:`, orphans and stale notes. ("it must name the right note")
- AGT-DOCTOR-23  A note with more than 20 dead links lists 20 and gives their number in `dangling_total`, so the next note is still shown; `--limit 0` lists them all.
- AGT-DOCTOR-24  `--doctor --limit N` without a folder reports on the current one; a bad limit or an unknown option exits 2 and prints no report.
- AGT-DOCTOR-40  An embed of a missing note or file (`![[gone]]`, `![[gone.png|300]]`) and an image whose file is missing (`![alt](gone.png)`) are dangling on the note that shows them, and the exit code is 2. ("it must name the right note and exit 2")
- AGT-DOCTOR-41  An attachment lying anywhere in the vault is found by its name or the end of its path, with a size, a page, `%20` or `?raw=true` after it and in a table; web addresses and `data:` are never missing. ("it complains about things that are fine")
- AGT-DOCTOR-42  A note that is only embedded is no orphan, and a note named like a picture (`plan.png.md`) gains no link from `![[plan.png]]`.
- AGT-DOCTOR-43  An embed in a code fence, in inline code or in an indented block counts for nothing. ("an example in a code block")
- AGT-DOCTOR-44  Through MCP the report is the same whether or not a file outside the folder exists, whatever embed names it (`../`, a full path, a symlink), and still names a missing one inside.
- AGT-DOCTOR-30  A link whose name several notes have, none of them beside it, is listed once under `ambiguous` with their number and the note it leads to; it is no flag, and the vault stays clean. ("it complains about things that are fine")
- AGT-DOCTOR-31  A link with a folder that no note of that name is in is dangling when several notes have the name, and fine when only one does. ("it must name the right note and exit 2")
- AGT-DOCTOR-45  A link to a note that `.gitignore` leaves out is not dead and counts as a link, so the note that has it is no orphan; the note left out is not judged and not counted. ("it complains about things that are fine")
