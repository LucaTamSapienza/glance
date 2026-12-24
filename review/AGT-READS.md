---
feature: AGT-READS
intent: owner
---
# AGT-READS review

## How I judge it

> Drafted on 2026-12-21 by an agent from what this repository records; confirmed by Luca on 2026-12-21.

I ask for one small thing, a section, an outline, or who links to a note, and look at how much comes back. It must be that thing and nothing else, cheaper than opening the file, in JSON my agent can use without cleaning it. Then I ask for things that don't exist. I reject it at once if the answer costs more than reading the file, if a heading inside a code block counts as real, or if a mistake looks like an empty result: an agent that mistypes a note's name must not conclude that nobody links to it. I don't care about key order, the exact abstract wording, or a receipt on every small command.

Basis: STRATEGY.md "The agent is the first customer"; docs/DESIGN.md §0 and §5; README "Agent commands".

## Checks

- AGT-READS-1  `--outline` lists headings with their level in document order and ignores a heading inside a code fence. ("a heading inside a code block counts as real")
- AGT-READS-2  `--outline --depth 2 --abstract` drops level 3 and adds a first-line abstract to each heading.
- AGT-READS-3  `--section FILE#Heading` returns that section with its sub-sections and nothing from the next sibling heading, resolves a slug (`deep-dive` for "Deep dive"), and carries a token receipt that used fewer tokens than the file holds. ("It must be that thing and nothing else")
- AGT-READS-4  A missing heading answers `{"anchor":"Nope","found":false}`.
- AGT-READS-5  `--links` lists wiki and Markdown link targets and marks which are wikilinks.
- AGT-READS-6  `--backlinks N DIR --context` lists every note linking to N, with the line that links.
- AGT-READS-7  `--neighbors` returns notes by hop distance; `--depth 2` reaches two hops; an unknown note answers `found:false` with no neighbours.
- AGT-READS-8  `--graph` lists every note as a node and each link as a directed edge.
- AGT-READS-9  `--since TS` lists only notes modified after the timestamp.
- AGT-READS-10  `--outline` of a missing file exits 1.
- AGT-READS-11  `--backlinks` for a note that does not exist says so instead of answering an empty list, and a missing folder prints an error. ("a mistake looks like an empty result")
- AGT-READS-12  `--section FILE#C++` returns the section titled so, not an earlier "C"; a slug keeps letters of every script, and an anchor with punctuation no title has is not found. ("It must be that thing and nothing else")
- AGT-READS-13  The line `--backlinks --context` shows is the one that holds the link, not an earlier one that has the name in it, also for a reference-style link.
- AGT-READS-14  A Markdown link leads to the note at that path when two notes share a name, `%20` included, and a web address that ends like a note's name links to no note.
- AGT-READS-15  A note that is not valid UTF-8 still answers in valid JSON. ("JSON my agent can use without cleaning it")
- AGT-READS-16  A command with an argument missing, or an option glance does not know, exits 2 with a message on stderr instead of opening the editor. ("a mistake looks like an empty result")
- AGT-READS-17  A budget, depth or time that is not a whole number in range exits 2 and prints no answer. ("a mistake looks like an empty result")
- AGT-READS-18  A folder given as the file exits 1 and names it. ("a mistake looks like an empty result")
- AGT-READS-19  `--section` finds a heading or a file whose name contains `#`.
- AGT-READS-20  A heading in a quote or a list item is listed by its text alone and does not end the section around it, its own section ends with the quote or item, and a heading without text ends a section. ("It must be that thing and nothing else")
- AGT-READS-21  A picture in a section costs its one line: no blank room for a drawing nobody sees, and the same answer whether the file is there or not. ("It must be that thing and nothing else")
- AGT-READS-22 [manual]  A folder with more than 100,000 notes or a million entries (`glance --graph ~`) is refused within seconds with a reason, instead of an answer that leaves notes out. ("a mistake looks like an empty result")
- AGT-READS-50  The text of `--section` is the note's own lines, byte for byte: links, `[[note|label]]`, bold, code, tables, nested lists, fences, `===` headings, CRLF, and with no heading the whole file, frontmatter included. ("It must be that thing and nothing else")
- AGT-READS-51  A section written back with `--edit … replace` as it was read, with its heading or without, leaves the file byte-identical.
- AGT-READS-52  `start_line` and `end_line` are the first and last line of the section in the file, from 1 and after any frontmatter, and `--outline` gives a heading the same `line`. ("JSON my agent can use without cleaning it")
- AGT-READS-53  One word changed in a section that was read and written back changes that word only, the blank lines around it included.
- AGT-READS-54  A section in a quote or a list item takes the lines up to the end of what holds it, a closing fence or rule included, also when its title is a picture. ("It must be that thing and nothing else")
- AGT-READS-55  The section receipt counts the text it returns against the whole file, and a table costs what it costs in the file. ("the answer costs more than reading the file")
- AGT-READS-56  A NUL, an escape or another control character comes back as itself, escaped in the JSON, and never reaches the terminal raw. ("JSON my agent can use without cleaning it")
- AGT-READS-30  On an 800-note vault, and a note with 800 headings and links, a list no `--limit` was given for (`--graph`, `--neighbors`, `--backlinks`, `--since`, `--links`, `--outline`) stays within about 4,000 tokens and says how many entries there are (`total`) and how many it shows (`shown`). ("look at how much comes back")
- AGT-READS-31  `--limit N` shows the first N entries of the whole list and `--limit 0` all of them; an answer that is whole carries neither `total` nor `shown`.
- AGT-READS-32  `--graph` lists two linked notes once however many links join them, puts the most connected notes first, and when cut shows no edge to a note it does not list. ("nothing else")
- AGT-READS-33  What comes first is what matters most: the nearest notes of `--neighbors`, then the most connected; the newest of `--since`; `--outline` keeps the order of the note.
- AGT-READS-34  A `--limit` that is missing its number, negative or not a whole number exits 2 and prints no answer. ("a mistake looks like an empty result")
- AGT-READS-60  `--links` lists `![[embeds]]` and images with `embed: true` and their target alone, without size or alias, also in a table; `\![[x]]` is a plain link, and a picture written out as `data:` is left out. ("cheaper than opening the file")
- AGT-READS-64  A cut `--graph` says in `message` that it holds only the most connected notes and names what finds the rest, `--context` and `--neighbors`; a whole one has no message. ("a mistake looks like an empty result")
- AGT-READS-61  An embedded note is an edge with `embed: true` in `--graph`, one edge even when the note is linked too, and a neighbour in `--neighbors`; an embedded picture is neither a node nor an edge.
- AGT-READS-62  `--backlinks --context` lists a note that embeds this one, with the line that holds the embed, also after pictures and embeds of others.
- AGT-READS-63  `--backlinks` with the name of a picture lists the notes that show it, with `found: false` because it is no note.
- AGT-READS-40  A link by a name that several notes have leads to the one in its own folder, else to the nearest, the same on every disk; one with a folder leads there, or to the only note of that name.
- AGT-READS-41  `--neighbors` and `--backlinks` refuse a name that several notes have, with their number and the paths of at most 20; each path works and `resolved` says which note was used; a name with the wrong folder is not found. ("It must be that thing and nothing else")
- AGT-READS-42  `--section` refuses a heading that appears several times, with its lines and a name for each that returns that section alone: `Parent > Child`, or `Title @LINE` for two under one parent. ("It must be that thing and nothing else")
- AGT-READS-43  A heading whose own text holds ` > ` or ` @7` is found by that text, and a path may go through one.
- AGT-READS-44  A link that leads out of the vault (`../log.md` at its root) is no link to a note of that name inside.
- AGT-READS-45  A note with 2,000 headings that all look like paths is still answered in under 5 seconds, with at most 20 candidates.
- AGT-READS-65  What a `.gitignore` lists is in no answer about a folder (`--context`, `--graph`, `--since`, `--neighbors`, `--backlinks`), nor is what one in a sub-folder lists, or one above the folder asked for; a note that a `!` line takes back is. ("nothing else")
- AGT-READS-66  Over 200 folders with random rules the notes glance lists are the ones git lists (`git ls-files -o --exclude-standard`).
- AGT-READS-67  A folder that `.gitignore` leaves out is read when it is the one asked for, whichever way the rule is written (`private/`, `private/*`, a `*` inside the folder itself), without what the rules inside it leave out.
- AGT-READS-68  A search that finds nothing, or is limited to an ignored folder with `--in`, says that what `.gitignore` lists was not searched; without anything left out it does not mention it. ("a mistake looks like an empty result")
- AGT-READS-69  A `.gitignore` that is a pipe, a folder or a link leaves nothing out and stops nothing, and one written to be slow is still answered in under 3 seconds.
