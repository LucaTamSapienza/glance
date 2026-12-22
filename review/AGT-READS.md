---
feature: AGT-READS
intent: delegated
---
# AGT-READS review

## How I judge it

> Answered on 2026-12-21 by an agent standing in for Luca, at his request, from what this repository records. These are not his words. Confidence: high on cost, medium on error answers. Luca confirms or rewrites it, then sets `intent: owner`.

I ask for one small thing, a section, an outline, or who links to a note, and look at how much comes back. It must be that thing and nothing else, cheaper than opening the file, in JSON my agent can use without cleaning it. Then I ask for things that don't exist. I reject it at once if the answer costs more than reading the file, if a heading inside a code block counts as real, or if a mistake looks like an empty result: an agent that mistypes a note's name must not conclude that nobody links to it. I don't care about key order, the exact abstract wording, or a receipt on every small command.

Basis: STRATEGY.md "The agent is the first customer"; docs/DESIGN.md §0 and §5; README "Agent commands".

## Checks

[gap] marks behaviour the judgment asks for and glance does not have yet; no scenario asserts it.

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
- AGT-READS-11 [gap]  `--backlinks` for a note that does not exist says so instead of answering an empty list, and a missing folder prints an error. ("a mistake looks like an empty result")
