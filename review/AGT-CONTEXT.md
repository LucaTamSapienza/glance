---
feature: AGT-CONTEXT
intent: owner
---
# AGT-CONTEXT review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

This is the product. I ask our own `memory/` a question I know the answer to, with a small budget, and look first at whether the right section is there, near the top. Then I look at the bill: everything the command prints is what my agent pays for, so the receipt has to match it. I reject it at once if asking costs more than reading the files, if something is dropped without being listed, or if a number is prettier than the truth. A question with no answer should say so cheaply. I don't care about the exact scores or how ties are broken.

Basis: STRATEGY.md "Every number is honest" and "The agent is the first customer"; memory/decisions.md 2026-12-21, 2026-11-18, 2026-06-25, and 2026-12-17 (tie order deliberately untested).

## Checks

- AGT-CONTEXT-1  The question "kiwi bird" returns the matching section of the right note first, as a `section`, and no other note.
- AGT-CONTEXT-2  The receipt's `used_tokens` fits the budget, and the vault's `raw_tokens` is more than ten times larger with `saved_pct` at least 90.
- AGT-CONTEXT-3  With a budget too small for sections, every chunk is an `extract`, `truncated` names the best sections left out, best first, each with note, anchor and tokens, and `truncated_more` counts the rest, so with the sections that gave a chunk they add up to every match. ("dropped without being listed")
- AGT-CONTEXT-4  A query with no match exits 0, says `no results` and lists nothing. ("A question with no answer should say so cheaply")
- AGT-CONTEXT-6  A missing vault folder exits 1.
- AGT-CONTEXT-7  With no budget given, the overview, the same from the CLI and MCP `vault_context`, stays within 1200 tokens on a vault whose matches exceed it, and `--json` within 4000; an explicit 0 returns them all. ("asking costs more than reading the files")
- AGT-CONTEXT-8  The receipt counts everything the command prints, the `truncated` list included, and that total respects the budget; only an answer without sections, the least glance can print, may exceed a budget smaller than itself. ("the receipt has to match it")
- AGT-CONTEXT-9  A budget too small for any match says so instead of `no results`, and still accounts for every match. ("dropped without being listed")
- AGT-CONTEXT-10  A section that matches is returned whole at every budget its answer fits in, never refused as too large, and among equal sections a larger budget never returns fewer.
- AGT-CONTEXT-11  Case, accents and a last vowel or plural do not hide an answer: "Qualita", "qualità" typed either way and "gara" for "gare" find it, and so does a word in Greek, Cyrillic or Chinese. ("whether the right section is there, near the top")
- AGT-CONTEXT-12  Words that only hold the question together ("dove", "what", "is") find nothing by themselves while it has others, and a question made only of them is still looked up. ("whether the right section is there, near the top")
- AGT-CONTEXT-13  A section is found also by the name and folder of its note and by the headings above it. ("whether the right section is there, near the top")
- AGT-CONTEXT-14  Two sections of the note that answers best come before much weaker matches in other notes, while equal matches come from different notes first. ("whether the right section is there, near the top")
- AGT-CONTEXT-30  `--in FOLDER` keeps to the notes of that folder and its subfolders, whatever the case or the way an accent is typed; `.` is the whole vault.
- AGT-CONTEXT-31  A folder with no notes, a note's own path, an absolute path, one with `..` and an empty one are refused, so a mistyped folder does not pass for no answer.
- AGT-CONTEXT-32  `--where KEY=VALUE` keeps the notes whose frontmatter has that whole value, or a list with it in either YAML form, also with CRLF, quotes, comments and `[[ ]]`; case does not matter, and text outside the frontmatter does not count.
- AGT-CONTEXT-33  Several filters must all hold.
- AGT-CONTEXT-34  `--since DATE` keeps the notes dated that day or later: by the later of `date` and `updated`, and without them by when the file was last written.
- AGT-CONTEXT-35  A filter that is malformed is refused with the reason: no value, another comparison than equal, a day that does not exist, a date in another order; one left out or given twice where one is meant ends with status 2.
- AGT-CONTEXT-36  Filters that leave no note say so, not `no results`, and name a key no note has; `filtered_notes` says how many notes passed.
- AGT-CONTEXT-37  A chunk carries `status`, `superseded_by`, `date` and `updated` when its note's frontmatter has them, and none of them otherwise.
- AGT-CONTEXT-38  These fields and the filters are in the receipt and the budget, a long status is cut, and with filters `raw_tokens` counts only the notes that pass. ("a number is prettier than the truth")
- AGT-CONTEXT-39  A note whose status starts with superseded, archived or deprecated, in English or Italian, or that has `superseded_by`, comes after an equal answer that does not; an empty or `none` `superseded_by` and a nested status change nothing. ("whether the right section is there, near the top")
- AGT-CONTEXT-40  A replaced note still comes first when it alone answers the question.
- AGT-CONTEXT-41  A replaced note left out by the budget is marked in `truncated` too.
- AGT-CONTEXT-42  Quoted values with commas, brackets and quotes are read as YAML does, and broken or nested frontmatter neither matches by accident nor breaks the answer.
- AGT-CONTEXT-20  A `section` chunk is the note's own lines, byte for byte, the part above the first heading with its frontmatter included, and its `tokens` count that text. ("the receipt has to match it")
- AGT-CONTEXT-43  When a section is too long for the budget, the paragraph in it that answers is given as an `extract`: the note's own lines `start_line` to `end_line`, under the innermost heading, with what the whole section costs in `section_tokens`. ("whether the right section is there, near the top")
- AGT-CONTEXT-44  A row of a long table comes with the table's header in `under`, a nested list item with the item above it, a list item with the "…:" line before the list.
- AGT-CONTEXT-45  A paragraph too long for an extract is cut around the words asked for, with text on both sides of them, between whole characters, and marked `cut`. ("a number is prettier than the truth")
- AGT-CONTEXT-46  When not every section fits, whole sections and extracts of others share the budget, so more notes are heard; when all fit, or with budget 0, there are only whole sections.
- AGT-CONTEXT-47  The same lines are given once, though every section above them holds them too.
- AGT-CONTEXT-48  When the passage is nearly all of its section, the section is given whole.
- AGT-CONTEXT-58  A passage is judged by its own words, so the paragraph that answers comes first however long its section is, before a short note that has fewer of the words. ("whether the right section is there, near the top")
- AGT-CONTEXT-59  A passage with all the words asked for comes before one that repeats a single one. ("whether the right section is there, near the top")
- AGT-CONTEXT-60  Of two equal passages the one whose note speaks of what was asked comes first. ("whether the right section is there, near the top")
- AGT-CONTEXT-61  Every line of a note is found, wherever it stands: in a heading with nothing or only headings under it, in the frontmatter, a comment or a code block, after a list item or a quote that holds a heading, under a heading without text, after a byte order mark. ("whether the right section is there, near the top")
- AGT-CONTEXT-62  An answer names the headings above a passage, but not the note's title, and that name opens the section with `--section`; a very long heading is cut.
- AGT-CONTEXT-49  Without `--json` the answer is an overview in plain text: the best passage comes first and in full, under its note, lines, heading and date, without saying the heading twice. ("whether the right section is there, near the top")
- AGT-CONTEXT-54  Up to ten more matches follow in one line each: the note, the line and at most 150 bytes of that very line with the words asked for.
- AGT-CONTEXT-55  The last line counts every match not shown, and what the whole answer cost against the notes searched. ("the receipt has to match it")
- AGT-CONTEXT-56  The overview fits its budget, a larger one never shows fewer passages, budget 0 shows every match in full, and one too small for any says so.
- AGT-CONTEXT-57  A replaced note is marked, control characters of a note do not reach the terminal, and a question with no match costs less than 40 tokens. ("A question with no answer should say so cheaply")
- AGT-CONTEXT-22  A link is found by the words it shows, not by its address. ("whether the right section is there, near the top")
