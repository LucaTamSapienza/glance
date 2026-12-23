#ifndef GLANCE_AGENT_H
#define GLANCE_AGENT_H

#include "meta.h"

#include "json.h"

#include <stddef.h>

/* Agent-facing structured exports. These print JSON to stdout so tools and LLM
 * agents can consume a Markdown file's structure (or a whole vault's link graph)
 * without rendering or a server — just `glance --graph .`. The ones over a vault print
 * {ok:false,error} and return 1 when its folder cannot be read. Those that answer with a
 * list take a `limit` (see limit.h), put what matters most first, and say with "total" and
 * "shown" that they were cut. */

/* Print s as a JSON string literal; a byte that is not UTF-8 becomes U+FFFD. */
void json_str(const char *s);

/* Print the heading outline of `src` as a JSON array of {level,title,line}, the line
 * being the heading's in the file, from 1. */
void agent_outline(const char *src, size_t len);

/* Like agent_outline, but bounded and richer: `depth` > 0 keeps only headings of
 * that level or shallower; `abstract` adds each heading's first paragraph as an
 * "abstract" field. The token-cheap, progressively-disclosable map of a note. Cut by
 * `limit`, it is {total,shown,headings} instead of an array. */
void agent_outline_ex(const char *src, size_t len, int depth, int abstract, long limit);

/* Print the link-graph neighbourhood of `note` within the vault at `dir` out to
 * `depth` hops (<=0 means 1) as {note,found,resolved,depth,neighbors:[{note,distance,
 * direction}]}, where `resolved` is the note the name led to and direction is
 * outbound/backlink/both for direct neighbours and "path" further out; the nearest first, then the most connected. A name that several
 * notes have is refused (see ambiguous.h). Returns 0 on success, 1 on refusal or if dir is
 * unreadable. */
int agent_neighbors(const char *dir, const char *note, int depth, long limit);

/* Print the section of `src` addressed by `anchor` (see heads_match; NULL = whole document) as a JSON object {anchor,found[,rev,level,start_line,
 * end_line,text,receipt]}: text is lines start_line to end_line of the file, from 1, as they are,
 * and rev is the revision of the whole note, for a write that
 * must not undo somebody else's, and receipt accounts their tokens versus a whole-file read. This is the token-cheap bounded read behind `glance --section`. An anchor that several headings
 * match is refused (see ambiguous.h). Returns 0, or 1 on refusal. */
int agent_section(const char *src, size_t len, const char *anchor);

/* Print the links in `src` as a JSON array of {target,wiki[,embed]}, in the order of the
 * note: `embed` is there, and true, for an ![[embed]] or an image. Cut by `limit`, it is
 * {total,shown,links} instead of an array. */
void agent_links(const char *src, size_t len, long limit);

/* Print the notes in the vault at `dir` that link to `note` (a name or a path)
 * as {note,found,resolved,backlinks:[{note[,context]}]}; with `want_context`, each backlink
 * carries the source line that holds the link; the most connected notes come first. `found` is false when no note has that
 * name, so a mistyped one does not look like a note nobody links to; a name that several
 * notes have is refused (see ambiguous.h). Returns 0 on success, 1 on refusal or if dir is
 * unreadable. */
int agent_backlinks(const char *dir, const char *note, int want_context, long limit);

/* Print the notes in the vault at `dir` modified after the Unix time `since` as
 * {since,changed:[{note,mtime}]}, the newest first — the cheap "what changed?" delta. Returns 0 on
 * success, non-zero if dir is unreadable. */
int agent_since(const char *dir, long since, long limit);

/* Print a hygiene report of the vault at `dir` as {vault,notes,summary,ok}:
 * per note, its size, age relative to `now` (Unix seconds), distinct link
 * degree, dangling links (wikilinks, embeds, images, relative .md links), TODO/FIXME
 * markers, and maintenance flags (unreadable/oversized/stale/orphan/
 * dangling-links), plus the links whose name several notes have, which are no finding — the mechanical check behind a memory protocol. The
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

/* Create the note `file` with `text`, its last line ended, and the folders on the way that
 * are missing. Refuses a file that exists, whatever it is, and a name glance would not take
 * for a note; nothing is left behind then. Prints {ok,file,bytes,rev} or {ok:false,error}.
 * Returns 0 on success. */
int agent_create(const char *file, const char *text);

/* Surgically edit the section under heading `anchor` in `file` and write it back
 * atomically, through a symlink to the note it leads to; another glance writing the same
 * note waits its turn, and a read-only note is refused. `op` is an EditOp (0=append, 1=insert, 2=replace, 3=before).
 * With `if_rev` (NULL: any) the note must still have that revision, checked under the same
 * lock as the write. Prints {ok,file,anchor,bytes,rev,section} (the new revision and the
 * updated section) or {ok:false,error} as JSON. Returns 0 on success, non-zero on failure. */
int agent_edit(const char *file, const char *anchor, int op, const char *text, const char *if_rev);

/* Set YAML frontmatter `key` to `value` (a string, a number, a boolean or a list of these)
 * in `file` and write it back atomically; `if_rev` as in agent_edit. Prints
 * {ok,file,key,value,bytes,rev} or {ok:false,error}. Returns 0 on success. */
int agent_frontmatter(const char *file, const char *key, const Json *value, const char *if_rev);

/* Scan `dir` for *.md files and print the link graph as {nodes,edges}. Edges
 * connect notes via Markdown links, [[wikilinks]] and ![[embeds]], resolved as names.h says, each
 * pair once, with
 * `wiki` and `embed` set when any of its links is one. The most connected notes come first,
 * with the links among them; `limit` holds for each of the two lists, and total and shown
 * are then {nodes,edges}. Returns 0 on success, non-zero if the directory can't be read. */
int agent_graph(const char *dir, long limit);

/* Token budget of a context query that names none. An explicit 0 lifts the cap. */
#define CONTEXT_DEFAULT_BUDGET 1200
#define CONTEXT_DEFAULT_BUDGET_JSON 4000

/* Retrieve a token-cheap context bundle for `query` over the vault at `dir`:
 * rank note sections (BM25 + a graph prior; with `semantic`, fused with an
 * embedding cosine), select under `budget` tokens (0 = no cap), and print
 * {query,budget_tokens,semantic,chunks,truncated,receipt} as JSON. `chunks` are
 * the included sections (whole, as the note's own lines, or, coarse-to-fine, an abstract
 * in plain text); `truncated` names the
 * best sections left out and `truncated_more` counts the others. The budget and the
 * receipt cover the whole printed line; one too small for the bare frame yields no
 * chunks and a receipt above it. With no chunks, `message` says why. A chunk carries what
 * its note says of itself (NoteMeta), and one of a replaced note ranks lower.
 * `only` keeps to some notes: the answer then has `filtered_notes`, how many they are, and
 * its receipt compares with reading those. Returns 0 on success, non-zero if the directory
 * can't be read, a filter is malformed or its folder has no notes.
 *
 * All that is with `json`, for programs. Without it the answer is an overview in plain text,
 * for an agent to choose from: the best passages in full, each under "== NOTE:LINES > HEADING",
 * then the next matches in one line each, then how many more there are and what it all cost.
 * It has the words of the notes and as few others as it can; errors are JSON all the same. */
int agent_context(const char *dir, const char *query, size_t budget, int semantic, const NoteFilter *only, int json);

#endif /* GLANCE_AGENT_H */
