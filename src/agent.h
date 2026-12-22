#ifndef GLANCE_AGENT_H
#define GLANCE_AGENT_H

#include <stddef.h>

/* Agent-facing structured exports. These print JSON to stdout so tools and LLM
 * agents can consume a Markdown file's structure (or a whole vault's link graph)
 * without rendering or a server — just `glance --graph .`. The ones over a vault print
 * {ok:false,error} and return 1 when its folder cannot be read. Those that answer with a
 * list take a `limit` (see limit.h), put what matters most first, and say with "total" and
 * "shown" that they were cut. */

/* Print the heading outline of `src` as a JSON array of {level,title,line}. */
void agent_outline(const char *src, size_t len);

/* Like agent_outline, but bounded and richer: `depth` > 0 keeps only headings of
 * that level or shallower; `abstract` adds each heading's first paragraph as an
 * "abstract" field. The token-cheap, progressively-disclosable map of a note. Cut by
 * `limit`, it is {total,shown,headings} instead of an array. */
void agent_outline_ex(const char *src, size_t len, int depth, int abstract, long limit);

/* Print the link-graph neighbourhood of `note` within the vault at `dir` out to
 * `depth` hops (<=0 means 1) as {note,found,depth,neighbors:[{note,distance,
 * direction}]}, where direction is outbound/backlink/both for direct neighbours
 * and "path" further out; the nearest first, then the most connected. Returns 0 on success, non-zero if dir is unreadable. */
int agent_neighbors(const char *dir, const char *note, int depth, long limit);

/* Print the section of `src` addressed by `anchor` (a heading text or slug; NULL
 * = whole document) as a JSON object {anchor,found,level,start_line,end_line,
 * text,receipt}, where receipt accounts the section's tokens versus a whole-file
 * read. This is the token-cheap bounded read behind `glance --section`. */
void agent_section(const char *src, size_t len, const char *anchor);

/* Print the links in `src` as a JSON array of {target,wiki}, in the order of the note.
 * Cut by `limit`, it is {total,shown,links} instead of an array. */
void agent_links(const char *src, size_t len, long limit);

/* Print the notes in the vault at `dir` that link to `note` (resolved by stem)
 * as {note,found,backlinks:[{note[,context]}]}; with `want_context`, each backlink
 * carries the source line that holds the link; the most connected notes come first. `found` is false when no note has that
 * name, so a mistyped one does not look like a note nobody links to. Returns 0 on success,
 * non-zero if dir is unreadable. */
int agent_backlinks(const char *dir, const char *note, int want_context, long limit);

/* Print the notes in the vault at `dir` modified after the Unix time `since` as
 * {since,changed:[{note,mtime}]}, the newest first — the cheap "what changed?" delta. Returns 0 on
 * success, non-zero if dir is unreadable. */
int agent_since(const char *dir, long since, long limit);

/* Print a hygiene report of the vault at `dir` as {vault,notes,summary,ok}:
 * per note, its size, age relative to `now` (Unix seconds), distinct link
 * degree, dangling links (wikilinks, embeds, relative .md links), TODO/FIXME
 * markers, and maintenance flags (unreadable/oversized/stale/orphan/
 * dangling-links) — the mechanical check behind a memory protocol. The
 * summary carries "clean" and, like the exit status, covers the whole vault whatever
 * `limit` shows; the worst notes come first, and a dead-link list cut short carries
 * "dangling_total". Returns 0 when clean, 2 when the report has
 * findings, 1 (with {ok:false,error}) if dir is unreadable. */
int agent_doctor(const char *dir, long now, long limit);

/* Scaffold a memory vault ("brain") for the repository containing `dir`:
 * locate the repo root (nearest .git/.obsidian ancestor, else `dir` itself),
 * create ROOT/memory/ and additively write the five protocol notes — existing
 * files are never touched — then print a JSON bundle for the filling agent:
 * {ok,root,marker,vault,created,skipped,facts,plan,wire_snippet,done_when}.
 * `now` dates the seeded notes. Returns 0 on success, non-zero on failure. */
int agent_seed(const char *dir, long now);

/* Surgically edit the section under heading `anchor` in `file` and write it back
 * atomically, through a symlink to the note it leads to; another glance writing the same
 * note waits its turn, and a read-only note is refused. `op` is an EditOp (0=append, 1=insert, 2=replace, 3=before).
 * Prints {ok,file,anchor,bytes,section} (the updated section) or
 * {ok:false,error} as JSON. Returns 0 on success, non-zero on failure. */
int agent_edit(const char *file, const char *anchor, int op, const char *text);

/* Set YAML frontmatter `key` to `value` in `file` and write it back atomically.
 * Prints {ok,file,key,value,bytes} or {ok:false,error}. Returns 0 on success. */
int agent_frontmatter(const char *file, const char *key, const char *value);

/* Scan `dir` for *.md files and print the link graph as {nodes,edges}. Edges
 * connect files via Markdown links and [[wikilinks]] resolved by base name, each pair once.
 * The most connected notes come first, with the links among them; `limit` holds for each
 * of the two lists, and total and shown are then {nodes,edges}. Returns 0 on success, non-zero if the directory can't be read. */
int agent_graph(const char *dir, long limit);

/* Token budget of a context query that names none. An explicit 0 lifts the cap. */
#define CONTEXT_DEFAULT_BUDGET 4000

/* Retrieve a token-cheap context bundle for `query` over the vault at `dir`:
 * rank note sections (BM25 + a graph prior; with `semantic`, fused with an
 * embedding cosine), select under `budget` tokens (0 = no cap), and print
 * {query,budget_tokens,semantic,chunks,truncated,receipt} as JSON. `chunks` are
 * the included sections (full or, coarse-to-fine, abstract); `truncated` names the
 * best sections left out and `truncated_more` counts the others. The budget and the
 * receipt cover the whole printed line; one too small for the bare frame yields no
 * chunks and a receipt above it. With no chunks, `message` says why. Returns 0 on success, non-zero if the directory
 * can't be read. */
int agent_context(const char *dir, const char *query, size_t budget, int semantic);

#endif /* GLANCE_AGENT_H */
