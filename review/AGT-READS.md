---
feature: AGT-READS
intent: agent-draft
---
# AGT-READS review

## How I judge it

> agent-draft: written by the builder from the shipped behaviour; rewrite in your own words.

An agent reads my notes without opening whole files, so I judge each read command by asking: does it return exactly the small piece I asked for, as JSON a script can parse, and does it tell me when there is nothing? I take a three-note vault with a few links and run the outline (full, shallow, with abstracts), a single section by heading and by slug, the outbound links, who links back to a note, the neighbourhood at one and two hops, the whole link graph and "what changed since". Headings inside a code fence are never headings. Asking for something that does not exist must be an answer (`found:false`) when the question was well formed and a non-zero exit when the file itself is not there. A section read must also report how many tokens it used against reading the whole file.

## Checks

- AGT-READS-1  `--outline` lists headings with their level in document order and ignores a heading inside a code fence. ("never headings")
- AGT-READS-2  `--outline --depth 2 --abstract` drops level 3 and adds a first-line abstract to each heading.
- AGT-READS-3  `--section FILE#Heading` returns that section with its sub-sections and nothing from the next sibling heading, resolves a slug (`deep-dive` for "Deep dive"), and carries a token receipt that used fewer tokens than the file holds. ("how many tokens it used")
- AGT-READS-4  A missing heading answers `{"anchor":"Nope","found":false}`. ("an answer (`found:false`)")
- AGT-READS-5  `--links` lists wiki and Markdown link targets and marks which are wikilinks.
- AGT-READS-6  `--backlinks N DIR --context` lists every note linking to N, with the line that links.
- AGT-READS-7  `--neighbors` returns notes by hop distance; `--depth 2` reaches two hops; an unknown note answers `found:false` with no neighbours.
- AGT-READS-8  `--graph` lists every note as a node and each link as a directed edge.
- AGT-READS-9  `--since TS` lists only notes modified after the timestamp.
- AGT-READS-10 `--outline` of a missing file exits 1. ("a non-zero exit when the file itself is not there")
