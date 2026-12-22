---
feature: AGT-EDIT
intent: owner
---
# AGT-EDIT review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I let an agent change one section of a note I care about, then read the diff. The diff is the whole judgment: only the lines I asked for, in the section I named, and everything else untouched. Then I try to make it guess, with a heading that isn't there, a heading that appears twice, one inside a code block, or an operation it doesn't know. I reject it at once if it writes in the wrong place, loses a line, or picks for me when my request was ambiguous: refusing is always better than guessing. I don't care about exact blank-line style around the new text, or about vault-wide operations such as renaming a note everywhere. Those are the agent's job.

Basis: STRATEGY.md "glance writes structure, the agent writes knowledge" ("An unknown or ambiguous write is rejected rather than guessed"); commit `0f76c3f` (silent data loss, unknown operation treated as append); memory/decisions.md 2026-12-17.

## Checks

- AGT-EDIT-1  `append` puts the new line last in the section body, after the existing items.
- AGT-EDIT-2  After an append, the file is byte-identical outside that section, blank lines included. ("everything else untouched")
- AGT-EDIT-3  A file with mode 600 is still 600 after an edit.
- AGT-EDIT-4  `insert` puts the new line first in the section body, before the existing items.
- AGT-EDIT-5  `replace` swaps the section body, keeps the heading and leaves the following sections intact byte for byte.
- AGT-EDIT-6  `before` adds a new section above the named heading and below the previous section's content.
- AGT-EDIT-7  `append` to a heading that exists only inside a fenced code block exits 1 and leaves the file byte-identical. ("one inside a code block")
- AGT-EDIT-8  A missing heading exits 1, prints `{"ok":false,"error":"heading not found"}` and leaves the file byte-identical. ("a heading that isn't there")
- AGT-EDIT-9  A heading underlined with `===` ends the section above it: appended text lands before it.
- AGT-EDIT-10  `--set-frontmatter` creates a block when none exists, updates a key in place without duplicating it, and quotes a value containing a colon.
- AGT-EDIT-11  `--set-frontmatter` with a newline in the value exits 1 and leaves the file byte-identical.
- AGT-EDIT-12  An edit naming a heading that appears twice exits 1, reports the lines where it appears and a name for each (also with CRLF line endings, as a link, underlined with `===` or in a quote) and leaves the file byte-identical. ("picks for me when my request was ambiguous")
- AGT-EDIT-13  An unknown operation exits non-zero and leaves the file byte-identical. ("an operation it doesn't know")
- AGT-EDIT-14  A heading inside an HTML comment, underlined ones included, which no reader sees, neither matches nor makes the visible one ambiguous.
- AGT-EDIT-16  With frontmatter on top, an edit lands in the named section, the block stays byte-identical, and neither its comments nor its last field count as headings.
- AGT-EDIT-15  A title that starts with an entity, code, emphasis, a link, an image, an escape or a tag is edited in its own section, and its parent and siblings stay byte-identical. ("writes in the wrong place, loses a line")
- AGT-EDIT-17  A note holding a NUL byte keeps every byte after it, through an edit and through `--set-frontmatter`. ("loses a line")
- AGT-EDIT-18  A paragraph, table, quote or list with `---` right under it, a `#` line in HTML or in a code block that opens on a list item, and a line of inline code in triple backticks all stay in their section whole, and the next section, underlined with `===`, with a title on two lines or without the space after `#`, is untouched. ("writes in the wrong place, loses a line")
- AGT-EDIT-19  "C++" edits the section titled so and not "C"; "C#", or a title that differs only in letters outside ASCII, is not found when no heading has it. ("picks for me when my request was ambiguous")
- AGT-EDIT-20  Editing through a symlink changes the note it leads to and leaves the link a link.
- AGT-EDIT-21  Twelve edits of one note at the same time all report success and are all in the file. ("loses a line")
- AGT-EDIT-22  A read-only note is refused, by name of the reason, and stays as it was.
- AGT-EDIT-23  A note with CRLF line endings has only CRLF line endings after an edit.
- AGT-EDIT-24  `--set-frontmatter` replaces a value that spans several lines, a list included, whole. ("everything else untouched")
- AGT-EDIT-25  `--set-frontmatter` does not take text between two rules for frontmatter, and finds the block behind a byte order mark.
- AGT-EDIT-26  A key YAML cannot hold is refused, and a refusal says whether the key or the value is at fault.
- AGT-EDIT-27  A note whose name is as long as the filesystem allows can be edited.
- AGT-EDIT-28  A note that starts with a byte order mark is edited like any other, its first section included, and the mark stays the first bytes of the file.
- AGT-EDIT-29  `replace` drops exactly what `--section` shows, headings in a quote or a list item included, and the next section is untouched; naming such a heading is refused with that reason. ("everything else untouched")
- AGT-EDIT-30  A heading that is only a picture without a description is edited by the picture's address.
- AGT-EDIT-31  An edit leaves the next heading whole when it is underlined with `===` and starts or ends with something that shows no text of its own: a picture, a link broken over two lines.
- AGT-EDIT-32  Such a heading is edited by its own name, as shown or as typed, and only its own section changes.
- AGT-EDIT-33  A pipe, or a note's or pipe's name with a slash after it, is refused at once instead of being waited for.
- AGT-EDIT-40  `--create` writes a new note with the text it is given, its last line ended, makes the folders that are missing, and prints the size and the revision; the file has the permissions of any new file.
- AGT-EDIT-41  `--create` refuses a path where something is, a symlink that leads nowhere included, and leaves it as it was. ("everything else untouched")
- AGT-EDIT-42  `--create` refuses a name that does not end in `.md`, starts with a dot or holds a control character, a new folder that starts with a dot, and `..` after a folder that does not exist; no folder is left behind.
- AGT-EDIT-43  When `--create` cannot write the note it says why, and neither a file nor a folder is left behind.
- AGT-EDIT-44  Of twelve who create the same note at the same time one succeeds, the note is theirs whole, and the others are told that it exists. ("loses a line")
- AGT-EDIT-45  `--set-frontmatter ... --json` writes a list, a number and a boolean as such; without it, or for a JSON string on its own, the text is written as before.
- AGT-EDIT-46  A text in a list stays one item of text: it is quoted when YAML would read a number, a date, a boolean, two items or another key, and a character YAML takes for the end of a line is escaped.
- AGT-EDIT-47  A value that is an object, null, a list in a list, several lines or not JSON is refused and leaves the file byte-identical. ("refusing is always better than guessing")
- AGT-EDIT-48  A write with `--if-rev` and a revision the note no longer has exits 1, says to read it again and changes nothing. ("loses a line")
- AGT-EDIT-49  `--section` and every write print the revision of the whole note; the one a write prints is good for the next write, and a change anywhere in the note gives another.
- AGT-EDIT-50  Of twelve edits at the same time that know the same revision exactly one is made, and one that waited for its turn while the note changed is refused. ("loses a line")
- AGT-EDIT-51  A mistyped option, `--if-rev` without a value and a revision that is empty, cut or too long never let the write through. ("refusing is always better than guessing")
- AGT-EDIT-60  Of several headings with the same text, `Parent > Child` edits that one, and `Title @LINE` one of two under the same parent; everything else stays byte-identical. ("in the section I named, and everything else untouched")
- AGT-EDIT-61  A path or a line that fits several headings or none is refused and leaves the file byte-identical, so a line number that is out of date edits nothing. ("picks for me when my request was ambiguous")
- AGT-EDIT-62  A heading whose own text holds ` > ` is edited by that text, not taken for a path.
