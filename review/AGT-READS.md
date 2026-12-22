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
- AGT-READS-40  A link by a name that several notes have leads to the one in its own folder, else to the nearest, the same on every disk; one with a folder leads there, or to the only note of that name.
- AGT-READS-41  `--neighbors` and `--backlinks` refuse a name that several notes have, with their number and the paths of at most 20; each path works and `resolved` says which note was used; a name with the wrong folder is not found. ("It must be that thing and nothing else")
- AGT-READS-42  `--section` refuses a heading that appears several times, with its lines and a name for each that returns that section alone: `Parent > Child`, or `Title @LINE` for two under one parent. ("It must be that thing and nothing else")
- AGT-READS-43  A heading whose own text holds ` > ` or ` @7` is found by that text, and a path may go through one.
- AGT-READS-44  A link that leads out of the vault (`../log.md` at its root) is no link to a note of that name inside.
- AGT-READS-45  A note with 2,000 headings that all look like paths is still answered in under 5 seconds, with at most 20 candidates.
