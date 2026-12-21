# glance Strategy

## Vision

<!-- vision: author-approved 2026-12-17 -->

`glance` exists so that an agent can read and maintain a Markdown brain for a fraction of the tokens, and the person who owns that brain can read and correct the same files.
It serves people who keep what they know in a folder of Markdown notes, such as an Obsidian vault, an LLM wiki, or a repo's `memory/`, and the agents, local or remote, they hand that folder to.
It turns a question and a token budget into the few sections that answer it, each with a citation, a list of what was left out, and a receipt of what it cost.
It owns exactly one thing: the layer between a Markdown vault and whoever reads or maintains it, agent or human.

### The agent is the first customer

An agent-side feature ships only if the agent ends up cheaper, or better informed for the same cost, than it would be without glance.
Ranking and slicing happen inside the binary, so the agent pays only for the bundle it receives.
glance serves any agent that can run a command or speak MCP, on the same machine or over the network; a host plugin is a thin steering layer over the same commands, never a second implementation.
A host plugin may push memory as well as wait to be asked: a hook that injects a small budgeted bundle into every prompt is in scope, and that bundle carries its receipt like any other.
The MCP tools run the exact CLI exports, so the surfaces never drift.
glance's AI is the agent layer; it puts no chat panel and no AI edit overlay inside the editor.

### The person audits what the agents keep

The reader and editor are the human face of the same files, judged by whether a person can read, audit, and correct what their agents maintain, not by the agent test.
The terminal is the home of that face; the native window is a help beside it that shows one note and lets a person correct it, saving atomically like the terminal does.
The native window does not grow into a vault browser with its own sidebar, graph, and search; a person who wants a full GUI over their brain already has Obsidian.
The two faces ship together by default; a build without the TUI, for containers and CI where nobody reads, is welcome as long as it is the same code with the terminal face left out.

### Every number is honest

Every retrieval carries a token receipt, and it covers everything the answer prints; the best candidates that did not fit are named in a truncation manifest and the rest are counted, so nothing is dropped silently.
Every bundle says which retrieval tier produced it.
Savings are stated as a function of the budget, never as proof of answer quality.
An estimate is labelled an estimate, and a placeholder is never presented as the capability it stands in for.
A claim about retrieval quality waits for a measurement against a baseline that could have beaten it.

### The folder is the vault

Reading a vault needs no setup: no index to build, no metadata file, no account, and no server; serving a vault over the network is something a person chooses to run, never a requirement.
Notes stay plain Markdown that any editor opens; glance never asks for a format of its own.
Any cache glance keeps lives in the vault, is git-ignored, and can be rebuilt from the files at any time.
Retrieval uses the best local tier present: when the embedding model is on disk, semantic fusion with BM25 is the default, and plain lexical ranking is the fallback that always works.
The first query on a machine may fetch the embedding model in the background; lexical ranking answers until it lands, so reading never waits on the download.
A heavier tier earns its place in an on-device benchmark before it ships, and nothing in the core needs a GPU, a Python runtime, or a network call per query.
A local model that condenses retrieved sections into an answer is not ruled out, but it stays opt-in even where the model is present, and the agent can always reach the sections it cites.
A query stays inside the vault it was given; searching across several vaults is an opt-in a person turns on.

### glance writes structure, the agent writes knowledge

glance never changes what a note says on its own judgment; repair, distillation, and cleanup are the calling agent's work, guided by a skill, with glance supplying the facts and the surgical edits.
The vault doctor reports facts and flags; it never fixes them mechanically.
Writes are surgical and atomic: a section, a frontmatter key, or a new sibling heading in one note, never a blind rewrite of a file and never one operation across the whole vault.
A renamed note and the links it breaks are fixed by the agent, one surgical edit per note.
An unknown or ambiguous write is rejected rather than guessed, and no write path loses data silently.
Everything an agent sends is untrusted input, and the MCP boundary is hardened to match, whether it arrives on stdio or over the network.

### One renderer, owned end to end

Markdown is parsed once into a structured document that every sink consumes: the terminal, the agent projections, and the tests.
A rendering feature lands in the renderer, not in one sink, so what the person sees and what the agent reads cannot disagree.
Headings are the unit of retrieval, citation, and editing, which is why glance owns its parser instead of borrowing a black box.

### Scope

glance is not a chat assistant, not a hosted service, not a vector database, and not a note app or an Obsidian-style GUI.
glance serve runs on a machine the person controls; hosting vaults for people is outside the project today.
It is not a claim store or knowledge graph that replaces documents; it reads each note as its current text.
It reads Markdown only; it does not index source code, even in a repo whose `memory/` it serves.
It is one C binary with no runtime to install, macOS-first and built for Linux.
The repo holds itself to its own standard: it keeps its brain in `memory/`, queries it with glance, and gates it with the doctor.
New behaviour ships with an end-to-end check traced to its feature review, and the suite stays green under sanitizers.

A change aligns when an agent gets the same answer for fewer tokens or a better answer for the same tokens, when a person can read, audit, or correct the vault more easily, and when reads stay setup-free, local by default, and receipted.
A change should be resisted when it lets glance change what a note says on its own judgment, makes reading wait on a server, an index, or a download, reports a number nobody measured, reaches beyond the vault it was given without the person's opt-in, or lets one surface drift from the others.
