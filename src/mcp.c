/* mcp.c — MCP server over stdio (see mcp.h). */
#include "mcp.h"
#include "json.h"
#include "agent.h"
#include "limit.h"
#include "fence.h"
#include "util.h"
#include "vault.h"

#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

#define MCP_NAME            "glance"
#define MCP_VERSION         "0.1.0"
#define MCP_PROTOCOL_FALLBACK "2024-11-05"

/* ---- small JSON output helpers (writing is done by hand) ------------------ */

/* Emit `s` as a JSON string literal (with surrounding quotes) to stdout. Valid
 * UTF-8 multibyte sequences pass through; any invalid byte (captured tool output
 * can come from arbitrary, possibly non-UTF-8 vault files) becomes U+FFFD so the
 * emitted JSON stays well-formed. */
static void emit_jstr(const char *s) {
    static const unsigned min_cp[5] = { 0, 0, 0x80, 0x800, 0x10000 };
    putchar('"');
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        unsigned char c = *p;
        if (c == '"' || c == '\\') { putchar('\\'); putchar((char)c); p++; }
        else if (c == '\n') { fputs("\\n", stdout); p++; }
        else if (c == '\r') { fputs("\\r", stdout); p++; }
        else if (c == '\t') { fputs("\\t", stdout); p++; }
        else if (c < 0x20) { printf("\\u%04x", c); p++; }
        else if (c < 0x80) { putchar((char)c); p++; }
        else {
            int len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
            unsigned cp = len ? (unsigned)(c & (0x7F >> len)) : 0;
            int ok = len != 0;
            for (int i = 1; ok && i < len; i++) {
                if ((p[i] & 0xC0) != 0x80) ok = 0;
                else cp = (cp << 6) | (p[i] & 0x3F);
            }
            if (ok && (cp < min_cp[len] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) ok = 0;
            if (ok) { for (int i = 0; i < len; i++) putchar((char)p[i]); p += len; }
            else { fputs("\xEF\xBF\xBD", stdout); p++; }
        }
    }
    putchar('"');
}

/* Emit a request id verbatim: a JSON-RPC id is a number, a string, or null. A
 * number goes back as it was written, because a double cannot hold every one. */
static void emit_id(const Json *id) {
    if (id && id->type == JSON_NUM)      fputs(id->str, stdout);
    else if (id && id->type == JSON_STR) emit_jstr(id->str);
    else                                 fputs("null", stdout);
}

/* ---- capturing an export's stdout ----------------------------------------- */

/* Redirect stdout to a fresh temp file; *saved keeps the real stdout fd. Returns
 * NULL, with stdout as it was, when that is not possible. */
static FILE *cap_begin(int *saved) {
    fflush(stdout);
    FILE *tmp = tmpfile();
    *saved = tmp ? dup(fileno(stdout)) : -1;
    if (*saved >= 0 && dup2(fileno(tmp), fileno(stdout)) >= 0) return tmp;
    if (*saved >= 0) close(*saved);
    if (tmp) fclose(tmp);
    return NULL;
}

/* Restore stdout and return the captured text (owned), or NULL if some was lost. */
static char *cap_end(int saved, FILE *tmp) {
    int lost = fflush(stdout) != 0 || ferror(stdout);
    clearerr(stdout);
    dup2(saved, fileno(stdout));
    close(saved);
    rewind(tmp);
    size_t len;
    char *out = lost ? NULL : read_file(tmp, &len);
    fclose(tmp);
    return out;
}

/* ---- the folder the tools keep to ------------------------------------------ */

/* Whether what a tool would touch lies in the folder served: its `file`, its `dir`, and for
 * vault_seed the memory/ it would write at the root of the repository around `dir`. */
static int args_inside(const char *tool, const Json *args) {
    const char *dir = json_str_or(json_get(args, "dir"), "."), *file = json_str_or(json_get(args, "file"), NULL);
    if (!fence_allows(dir) || (file && !fence_allows(file))) return 0;
    char probe[PATH_MAX + 3], root[PATH_MAX], memory[PATH_MAX + 8], *real = realpath(dir, NULL);
    if (strcmp(tool, "vault_seed") || !real) { free(real); return 1; }
    snprintf(probe, sizeof probe, "%s/.", real);
    free(real);
    vault_root(probe, root, sizeof root);
    snprintf(memory, sizeof memory, "%s/memory", root);
    return fence_allows(root) && fence_allows(memory);
}

/* ---- tools ---------------------------------------------------------------- */

/* Read args.file, a regular file, into a NUL-terminated buffer; *len gets the
 * length. On failure print the error a tool answers with and return NULL. */
static char *load_file(const Json *args, size_t *len) {
    FILE *f = fopen(json_str_or(json_get(args, "file"), ""), "rb");
    char *s = f ? read_file(f, len) : NULL;
    if (f) fclose(f);
    if (!s) printf("{\"error\":\"cannot read file\"}");
    return s;
}

/* Run vault_context: its filters come as text and a list of texts. */
static int run_context(const char *dir, const Json *args) {
    const Json *where = json_get(args, "where");
    int n = where && where->type == JSON_ARR ? where->n : 0;
    NoteFilter only = { .in = json_str_or(json_get(args, "in"), NULL), .since = json_str_or(json_get(args, "since"), NULL),
                        .where = calloc((size_t)n + 1, sizeof *only.where), .nwhere = n };
    if (!only.where) { fputs("{\"ok\":false,\"error\":\"out of memory\"}", stdout); return 1; }
    for (int i = 0; i < n; i++) only.where[i] = where->items[i]->str;
    int rc = agent_context(dir, json_str_or(json_get(args, "query"), ""),
                           (size_t)json_num_or(json_get(args, "budget"), CONTEXT_DEFAULT_BUDGET),
                           json_bool_or(json_get(args, "semantic"), 0), &only);
    free(only.where);
    return rc;
}

/* Run the named tool with `args`, which fit its schema, printing its JSON answer.
 * Returns the exit status of the matching command: 1 is a failure, 2 is a doctor
 * with findings. */
static int run_tool(const char *name, const Json *args) {
    const char *dir = json_str_or(json_get(args, "dir"), ".");
    const char *file = json_str_or(json_get(args, "file"), "");
    const char *note = json_str_or(json_get(args, "note"), "");
    const char *if_rev = json_str_or(json_get(args, "if_rev"), NULL);
    double depth = json_num_or(json_get(args, "depth"), !strcmp(name, "vault_neighbors"));
    int hops = depth > INT_MAX ? INT_MAX : depth < 0 ? 0 : (int)depth;
    long limit = (long)json_num_or(json_get(args, "limit"), LIMIT_DEFAULT);
    size_t len;
    char *src;

    if (!strcmp(name, "vault_context")) return run_context(dir, args);
    if (!strcmp(name, "vault_neighbors")) return agent_neighbors(dir, note, hops, limit);
    if (!strcmp(name, "vault_backlinks")) return agent_backlinks(dir, note, json_bool_or(json_get(args, "context"), 0), limit);
    if (!strcmp(name, "vault_since"))     return agent_since(dir, (long)json_num_or(json_get(args, "since"), 0), limit);
    if (!strcmp(name, "vault_graph"))     return agent_graph(dir, limit);
    if (!strcmp(name, "vault_doctor"))    return agent_doctor(dir, (long)time(NULL), limit);
    if (!strcmp(name, "vault_seed"))      return agent_seed(dir, (long)time(NULL));
    if (!strcmp(name, "vault_create"))    return agent_create(file, json_str_or(json_get(args, "text"), ""));
    if (!strcmp(name, "vault_edit")) {
        const char *opname = json_str_or(json_get(args, "op"), "append");
        int op = !strcmp(opname, "append") ? 0 : !strcmp(opname, "insert") ? 1
               : !strcmp(opname, "replace") ? 2 : !strcmp(opname, "before") ? 3 : -1;
        if (op >= 0) return agent_edit(file, json_str_or(json_get(args, "heading"), NULL), op,
                                       json_str_or(json_get(args, "text"), ""), if_rev);
        printf("{\"ok\":false,\"error\":\"op must be append, insert, replace, or before\"}");
        return 1;
    }
    if (!strcmp(name, "vault_set_frontmatter"))
        return agent_frontmatter(file, json_str_or(json_get(args, "key"), ""), json_get(args, "value"), if_rev);

    if (!(src = load_file(args, &len))) return 1;
    int rc = 0;
    if (!strcmp(name, "vault_section"))      rc = agent_section(src, len, json_str_or(json_get(args, "heading"), NULL));
    else if (!strcmp(name, "vault_outline")) agent_outline_ex(src, len, hops, json_bool_or(json_get(args, "abstract"), 0), limit);
    else                                     agent_links(src, len, limit);
    free(src);
    return rc;
}

/* One tool's schema line: name, description, and a JSON Schema for its args. */
typedef struct { const char *name, *desc, *schema; } ToolDef;

/* The optional argument both edits share. */
#define IF_REV "\"if_rev\":{\"type\":\"string\",\"description\":\"the rev you read: when the note has changed since, nothing is written\"}"

/* The `limit` of every tool that answers with a list (see limit.h). */
#define LIMIT_ARG "\"limit\":{\"type\":\"integer\",\"minimum\":0,\"description\":\"show the first N entries, what matters most first (0 = all; default: what fits in about 4000 tokens); a cut answer has total and shown\"}"

static const ToolDef TOOLS[] = {
    { "vault_context",
      "Retrieve a token-cheap, budget-bounded context bundle for a query over a Markdown vault: ranked note sections (BM25 + a link-graph prior), with diversity, coarse-to-fine projection, a truncation manifest (the best left out, plus truncated_more for the rest), and a token receipt; budget and receipt cover the whole answer (at least about 60 tokens plus the query). A chunk of granularity section is the note's own Markdown; an extract is only the lines of a longer section that match, start_line to end_line, with under, the table header or list item above them, and section_tokens, what the whole section costs from vault_section; an abstract is plain text without links. Neither of these two is to be written back as the section. With no chunks, message says why. in, where and since keep to some notes, and filtered_notes says how many. A chunk carries its note's status, superseded_by, date and updated when the frontmatter has them; a replaced note ranks lower.",
      "{\"type\":\"object\",\"properties\":{\"dir\":{\"type\":\"string\",\"description\":\"vault directory\"},\"query\":{\"type\":\"string\"},\"budget\":{\"type\":\"integer\",\"minimum\":0,\"description\":\"max tokens (default 4000; 0 = no cap)\"},\"semantic\":{\"type\":\"boolean\",\"description\":\"fuse embedding similarity with the lexical score\"},\"in\":{\"type\":\"string\",\"description\":\"only notes in this folder of dir, written from dir\"},\"where\":{\"type\":\"array\",\"items\":{\"type\":\"string\"},\"description\":\"only notes whose frontmatter has all of these, each KEY=VALUE, e.g. status=accepted; a list has each of its items\"},\"since\":{\"type\":\"string\",\"description\":\"only notes dated YYYY-MM-DD or later (frontmatter date or updated, else when the file was last written)\"}},\"required\":[\"dir\",\"query\"]}" },
    { "vault_section",
      "Return one heading's subtree from a Markdown file (matched by heading text or slug, or by path, \"Parent > Child\") as the file's own lines, start_line to end_line, plus a token receipt versus reading the whole file and rev, the note's revision: pass it as if_rev when you write, and a change made in between is not undone. The text can be changed and given back to vault_edit with op=replace. A heading that appears twice is refused, with the candidates to ask for instead.",
      "{\"type\":\"object\",\"properties\":{\"file\":{\"type\":\"string\"},\"heading\":{\"type\":\"string\",\"description\":\"heading text, slug, or Parent > Child\"}},\"required\":[\"file\"]}" },
    { "vault_outline",
      "Print a file's heading tree, depth-bounded, optionally with each heading's first paragraph as an abstract.",
      "{\"type\":\"object\",\"properties\":{\"file\":{\"type\":\"string\"},\"depth\":{\"type\":\"integer\"},\"abstract\":{\"type\":\"boolean\"}," LIMIT_ARG "},\"required\":[\"file\"]}" },
    { "vault_neighbors",
      "The link-graph neighbourhood of a note out to N hops, with direction (outbound/backlink/both) for direct neighbours; resolved says which note the name led to. A name several notes have is refused, with their paths.",
      "{\"type\":\"object\",\"properties\":{\"dir\":{\"type\":\"string\"},\"note\":{\"type\":\"string\",\"description\":\"name, or path in the vault\"},\"depth\":{\"type\":\"integer\"}," LIMIT_ARG "},\"required\":[\"dir\",\"note\"]}" },
    { "vault_backlinks",
      "The notes that link to a given note; with context=true, each backlink carries the source line that cites it; resolved says which note the name led to. A name several notes have is refused, with their paths.",
      "{\"type\":\"object\",\"properties\":{\"dir\":{\"type\":\"string\"},\"note\":{\"type\":\"string\",\"description\":\"name, or path in the vault\"},\"context\":{\"type\":\"boolean\"}," LIMIT_ARG "},\"required\":[\"dir\",\"note\"]}" },
    { "vault_since",
      "The notes in a vault modified after a Unix timestamp — the cheap 'what changed?' delta.",
      "{\"type\":\"object\",\"properties\":{\"dir\":{\"type\":\"string\"},\"since\":{\"type\":\"integer\"}," LIMIT_ARG "},\"required\":[\"dir\",\"since\"]}" },
    { "vault_links",
      "The outbound links of a Markdown file: Markdown links, [[wikilinks]], and with embed=true ![[embeds]] and images.",
      "{\"type\":\"object\",\"properties\":{\"file\":{\"type\":\"string\"}," LIMIT_ARG "},\"required\":[\"file\"]}" },
    { "vault_graph",
      "The whole vault's link graph as {nodes,edges}: the most connected notes first, each pair of linked notes once. On a large vault it is cut to those hubs: it shows what the vault turns around and does not find things; vault_context does, and vault_neighbors shows the links of one note.",
      "{\"type\":\"object\",\"properties\":{\"dir\":{\"type\":\"string\"}," LIMIT_ARG "},\"required\":[\"dir\"]}" },
    { "vault_doctor",
      "Vault hygiene report: per note, its size, age, link degree, dangling links (also embeds and images whose file is missing), links whose name several notes have (ambiguous: a fact, not a finding), TODO markers, and maintenance flags (oversized/stale/orphan) — run it after editing the vault and fix what it flags. The worst notes come first; summary covers the whole vault even when the list is cut.",
      "{\"type\":\"object\",\"properties\":{\"dir\":{\"type\":\"string\",\"description\":\"vault directory\"}," LIMIT_ARG "},\"required\":[\"dir\"]}" },
    { "vault_seed",
      "Scaffold a memory vault (a \"brain\") for the repo containing dir: additively creates memory/ at the repo root — an index with the maintenance protocol plus status/decisions/lessons/history notes; existing files are never touched. Returns repo facts, a step-by-step fill plan for the calling agent, a wire_snippet for the repo's agent instructions, and the done-check (vault_doctor clean).",
      "{\"type\":\"object\",\"properties\":{\"dir\":{\"type\":\"string\",\"description\":\"any directory inside the repo (default .)\"}}}" },
    { "vault_create",
      "Create a new Markdown note holding the given text, and any folders missing on the way. A file that exists is never overwritten: the call is refused, and vault_edit is the way to change it. The name must end in .md. Returns rev, the note's revision.",
      "{\"type\":\"object\",\"properties\":{\"file\":{\"type\":\"string\",\"description\":\"path of the new note, ending in .md\"},\"text\":{\"type\":\"string\",\"description\":\"the whole note, frontmatter included\"}},\"required\":[\"file\",\"text\"]}" },
    { "vault_edit",
      "Surgically edit a section of a Markdown file and save it atomically: op=append adds text at the end of the section under the given heading, insert adds it right after the heading, replace swaps the section body (text may start with the unchanged heading, as vault_section returns it), before inserts it immediately above the heading (the way to add a new sibling section to a dated log). A heading that is missing or appears twice is refused; name one of several by path, \"Parent > Child\". All other formatting is preserved. Returns the updated section and rev, the note's new revision.",
      "{\"type\":\"object\",\"properties\":{\"file\":{\"type\":\"string\"},\"heading\":{\"type\":\"string\",\"description\":\"heading text, slug, or Parent > Child\"},\"op\":{\"type\":\"string\",\"enum\":[\"append\",\"insert\",\"replace\",\"before\"]},\"text\":{\"type\":\"string\"}," IF_REV "},\"required\":[\"file\",\"heading\",\"text\"]}" },
    { "vault_set_frontmatter",
      "Set a YAML frontmatter key to a value in a Markdown file (updating the key, adding it, or creating the frontmatter block), saved atomically. Returns rev, the note's new revision.",
      "{\"type\":\"object\",\"properties\":{\"file\":{\"type\":\"string\"},\"key\":{\"type\":\"string\"},\"value\":{\"type\":[\"string\",\"number\",\"boolean\",\"array\"],\"items\":{\"type\":[\"string\",\"number\",\"boolean\"]},\"description\":\"for a list send a JSON array, not text that looks like one\"}," IF_REV "},\"required\":[\"file\",\"key\",\"value\"]}" },
};
static const int NTOOLS = (int)(sizeof TOOLS / sizeof TOOLS[0]);

/* ---- request handlers ----------------------------------------------------- */

/* Emit the standard response envelope head: {"jsonrpc":"2.0","id":<id>, */
static void emit_head(const Json *id) {
    fputs("{\"jsonrpc\":\"2.0\",\"id\":", stdout);
    emit_id(id);
    putchar(',');
}

static void respond_error(const Json *id, int code, const char *msg) {
    emit_head(id);
    printf("\"error\":{\"code\":%d,\"message\":", code);
    emit_jstr(msg);
    fputs("}}\n", stdout);
    fflush(stdout);
}

static void handle_initialize(const Json *id, const Json *params) {
    const char *proto = json_str_or(json_get(params, "protocolVersion"), MCP_PROTOCOL_FALLBACK);
    emit_head(id);
    fputs("\"result\":{\"protocolVersion\":", stdout);
    emit_jstr(proto);
    fputs(",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"" MCP_NAME
          "\",\"version\":\"" MCP_VERSION "\"},\"instructions\":", stdout);
    char *say = NULL;
    size_t n = 0;
    FILE *f = open_memstream(&say, &n);
    if (f) {
        fprintf(f, "The tools reach only what is in %s. Relative paths start there: dir \".\" is all of it.", fence_root());
        fclose(f);
    }
    emit_jstr(say ? say : "");
    free(say);
    fputs("}}\n", stdout);
    fflush(stdout);
}

static void handle_tools_list(const Json *id) {
    emit_head(id);
    fputs("\"result\":{\"tools\":[", stdout);
    for (int i = 0; i < NTOOLS; i++) {
        if (i) putchar(',');
        fputs("{\"name\":", stdout);
        emit_jstr(TOOLS[i].name);
        fputs(",\"description\":", stdout);
        emit_jstr(TOOLS[i].desc);
        fputs(",\"inputSchema\":", stdout);
        fputs(TOOLS[i].schema, stdout);   /* already valid JSON */
        putchar('}');
    }
    fputs("]}}\n", stdout);
    fflush(stdout);
}

/* Check `args` against a tool's schema: what it requires is there, what is there has
 * its type, and `file` is not a device or a pipe, which could block the server for
 * good. Returns 0, or -1 with the problem in err. An argument sent as null counts as
 * not sent. */
static int check_args(const char *schema, const Json *args, char *err, size_t cap) {
    Json *s = json_parse(schema);
    const Json *props = json_get(s, "properties"), *required = json_get(s, "required");
    const double whole = 9007199254740992.0;           /* 2^53: past it a double skips numbers */
    struct stat st;
    err[0] = '\0';
    if (!s) snprintf(err, cap, "out of memory");
    else if (args && args->type != JSON_OBJ && args->type != JSON_NULL) snprintf(err, cap, "arguments must be an object");
    for (int i = 0; !err[0] && required && i < required->n; i++) {
        const Json *v = json_get(args, required->items[i]->str);
        if (!v || v->type == JSON_NULL) snprintf(err, cap, "missing argument: %s", required->items[i]->str);
    }
    for (int i = 0; !err[0] && props && i < props->n; i++) {
        const char *type = json_str_or(json_get(props->items[i], "type"), "");
        const Json *v = json_get(args, props->keys[i]), *least = json_get(props->items[i], "minimum");
        if (!v || v->type == JSON_NULL) continue;
        if (!strcmp(type, "string") && v->type != JSON_STR)
            snprintf(err, cap, "%s must be a string", props->keys[i]);
        else if (!strcmp(type, "boolean") && v->type != JSON_BOOL)
            snprintf(err, cap, "%s must be true or false", props->keys[i]);
        else if (!strcmp(type, "array")) {
            int texts = v->type == JSON_ARR;
            for (int k = 0; texts && k < v->n; k++) texts = v->items[k]->type == JSON_STR;
            if (!texts) snprintf(err, cap, "%s must be a list of strings", props->keys[i]);
        }
        else if (!strcmp(type, "integer") && (v->type != JSON_NUM || v->num != floor(v->num) || v->num > whole ||
                                              v->num < json_num_or(least, -whole)))
            snprintf(err, cap, "%s must be a whole number%s", props->keys[i], least ? ", 0 or more" : "");
    }
    if (!err[0] && stat(json_str_or(json_get(args, "file"), ""), &st) == 0 && !S_ISREG(st.st_mode))
        snprintf(err, cap, "cannot read file: not a regular file");
    json_free(s);
    return err[0] ? -1 : 0;
}

static void handle_tools_call(const Json *id, const Json *params) {
    const char *name = json_str_or(json_get(params, "name"), "");
    const Json *args = json_get(params, "arguments");
    int t = 0;
    while (t < NTOOLS && strcmp(TOOLS[t].name, name)) t++;
    if (t == NTOOLS) { respond_error(id, -32602, "unknown tool"); return; }

    int saved, failed = 1;
    FILE *tmp = cap_begin(&saved);
    if (!tmp) { respond_error(id, -32603, "no room for a temporary file; the tool did not run"); return; }
    char err[160];
    if (check_args(TOOLS[t].schema, args, err, sizeof err) != 0) printf("{\"ok\":false,\"error\":\"%s\"}", err);
    else if (!args_inside(name, args)) {
        printf("{\"ok\":false,\"error\":\"outside the folder this server keeps to\",\"root\":");
        emit_jstr(fence_root());
        putchar('}');
    }
    else failed = run_tool(name, args) == 1;
    char *out = cap_end(saved, tmp);
    if (!out) { respond_error(id, -32603, "the tool ran, but its answer was lost: no room for a temporary file"); return; }

    emit_head(id);
    fputs("\"result\":{\"content\":[{\"type\":\"text\",\"text\":", stdout);
    emit_jstr(failed && !*out ? "{\"ok\":false,\"error\":\"cannot read vault directory\"}" : out);
    printf("}],\"isError\":%s}}\n", failed ? "true" : "false");
    fflush(stdout);
    free(out);
}

/* Dispatch one parsed message. A notification, which has no id, is never answered
 * and asks for nothing here; anything that is not a request object is refused. */
static void handle(const Json *msg) {
    const Json *id = json_get(msg, "id");
    const char *method = json_str_or(json_get(msg, "method"), NULL);
    const Json *params = json_get(msg, "params");

    if (msg->type == JSON_ARR)                    respond_error(NULL, -32600, "batches are not supported; send one request per line");
    else if (!method || (id && id->type != JSON_NUM && id->type != JSON_STR && id->type != JSON_NULL))
                                                  respond_error(id, -32600, "not a JSON-RPC request");
    else if (!id)                                 return;
    else if (!strcmp(method, "initialize"))       handle_initialize(id, params);
    else if (!strcmp(method, "tools/list"))       handle_tools_list(id);
    else if (!strcmp(method, "tools/call"))       handle_tools_call(id, params);
    else if (!strcmp(method, "ping"))             { emit_head(id); fputs("\"result\":{}}\n", stdout); fflush(stdout); }
    else                                          respond_error(id, -32601, "method not found");
}

int mcp_serve(const char *root) {
    if ((root && chdir(root) != 0) || fence_set(".") != 0) {
        fprintf(stderr, "glance mcp: cannot serve %s: %s\n", root ? root : "this folder", strerror(errno));
        return 2;
    }
    if (!root && !strcmp(fence_root(), "/")) {       /* where Claude Desktop starts it: no limit at all */
        fputs("glance mcp: started in /, which would open the whole disk to the tools; "
              "name the folder they may reach: glance mcp --root DIR\n", stderr);
        return 2;
    }
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    while ((n = getline(&line, &cap, stdin)) != -1) {
        if (strspn(line, " \t\r\n") == (size_t)n) continue;             /* skip blanks */
        /* a NUL would hide the rest of the line */
        Json *msg = memchr(line, '\0', (size_t)n) ? NULL : json_parse(line);
        if (msg) handle(msg);
        else respond_error(NULL, -32700, "parse error");
        json_free(msg);
    }
    free(line);
    return 0;
}
