---
feature: AGT-CONTEXT
intent: owner
---
# AGT-CONTEXT review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

This is the product. I ask our own `memory/` a question I know the answer to, with a small budget, and look first at whether the right section is there, near the top. Then I look at the bill: everything the command prints is what my agent pays for, so the receipt has to match it. I reject it at once if asking costs more than reading the files, if something is dropped without being listed, or if a number is prettier than the truth. A question with no answer should say so cheaply. I don't care about the exact scores, how ties are broken, or the placeholder `--semantic` mode until a real model is behind it.

Basis: STRATEGY.md "Every number is honest" and "The agent is the first customer"; memory/decisions.md 2026-12-21, 2026-11-18, 2026-06-25, and 2026-12-17 (tie order deliberately untested).

## Checks

- AGT-CONTEXT-1  The question "kiwi bird" returns the matching section of the right note first, as a `section`, and no other note.
- AGT-CONTEXT-2  The receipt's `used_tokens` fits the budget, and the vault's `raw_tokens` is more than ten times larger with `saved_pct` at least 90.
- AGT-CONTEXT-3  With a budget too small for sections, every chunk is an `abstract`, `truncated` names the best sections left out, best first, each with note, anchor and tokens, and `truncated_more` counts the rest, so the three add up to every match. ("dropped without being listed")
- AGT-CONTEXT-4  A query with no match exits 0, says `no results` and lists nothing. ("A question with no answer should say so cheaply")
- AGT-CONTEXT-5  `--semantic` reports `semantic:true` and still ranks the answer first.
- AGT-CONTEXT-6  A missing vault folder exits 1.
- AGT-CONTEXT-7  With no budget given, the CLI and MCP `vault_context` both report and respect a budget of 4000 on a vault whose matches exceed it; an explicit 0 returns them all. ("asking costs more than reading the files")
- AGT-CONTEXT-8  The receipt counts everything the command prints, the `truncated` list included, and that total respects the budget; only an answer without sections, the least glance can print, may exceed a budget smaller than itself. ("the receipt has to match it")
- AGT-CONTEXT-9  A budget too small for any match says so instead of `no results`, and still accounts for every match. ("dropped without being listed")
- AGT-CONTEXT-10  A section that matches is returned whole at every budget its answer fits in, never refused as too large, and among equal sections a larger budget never returns fewer.
- AGT-CONTEXT-11  Case, accents and a last vowel or plural do not hide an answer: "Qualita", "qualità" typed either way and "gara" for "gare" find it, and so does a word in Greek, Cyrillic or Chinese. ("whether the right section is there, near the top")
- AGT-CONTEXT-12  Words that only hold the question together ("dove", "what", "is") find nothing by themselves while it has others, and a question made only of them is still looked up. ("whether the right section is there, near the top")
- AGT-CONTEXT-13  A section is found also by the name and folder of its note and by the headings above it. ("whether the right section is there, near the top")
- AGT-CONTEXT-14  Two sections of the note that answers best come before much weaker matches in other notes, while equal matches come from different notes first. ("whether the right section is there, near the top")
- AGT-CONTEXT-20  A `section` chunk is the note's own lines, byte for byte, the part above the first heading with its frontmatter included, and its `tokens` count that text. ("the receipt has to match it")
- AGT-CONTEXT-21  An `abstract` chunk is plain text: the words of the first paragraph, without markers or link addresses.
- AGT-CONTEXT-22  A link is found by the words it shows, not by its address. ("whether the right section is there, near the top")
