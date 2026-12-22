/* agent.c — JSON exports of Markdown structure for tools and agents. */
#include "agent.h"
#include "render.h"
#include "toc.h"
#include "section.h"
#include "receipt.h"
#include "context.h"
#include "bm25.h"
#include "embed.h"
#include "edit.h"
#include "create.h"
#include "fs_save.h"
#include "vault.h"
#include "graph.h"
#include "doctor.h"
#include "seed.h"
#include "util.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Report a vault folder that cannot be opened. Returns the exit status, 1. */
static int no_vault(void) {
    puts("{\"ok\":false,\"error\":\"cannot read vault directory\"}");
    return 1;
}

/* Report a folder with more in it than a vault may hold (see VFiles): half an answer
 * would pass for a whole one. Returns the exit status, 1. */
static int too_large(void) {
    puts("{\"ok\":false,\"error\":\"too many files in this folder: name a smaller one\"}");
    return 1;
}

/* Length of the valid UTF-8 sequence at s, or 0 if the bytes there are not one. */
static int utf8_len(const char *s) {
    static const unsigned min_cp[5] = { 0, 0, 0x80, 0x800, 0x10000 };
    const unsigned char *b = (const unsigned char *)s;
    int n = u8_runelen(b[0]);
    if (n == 1) return b[0] < 0x80;
    unsigned cp = b[0] & (0x7F >> n);
    for (int k = 1; k < n; k++) {
        if (!u8_cont(b[k])) return 0;
        cp = (cp << 6) | (b[k] & 0x3F);
    }
    return cp < min_cp[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) ? 0 : n;
}

/* Write s to f as a JSON string literal, escaping as needed. A byte that is not UTF-8
 * becomes U+FFFD: a note in another encoding must not break the answer it is in. */
static void json_str_to(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c >= 0x80) {
            int n = utf8_len(s);
            if (n) { fwrite(s, 1, (size_t)n, f); s += n - 1; }
            else fputs("\xEF\xBF\xBD", f);
            continue;
        }
        if (c == '"' || c == '\\') { fputc('\\', f); fputc((char)c, f); }
        else if (c == '\n') fputs("\\n", f);
        else if (c == '\t') fputs("\\t", f);
        else if (c < 0x20) fprintf(f, "\\u%04x", c);
        else fputc((char)c, f);
    }
    fputc('"', f);
}

/* Print s as a JSON string literal. */
static void json_str(const char *s) { json_str_to(stdout, s); }

/* Print a string, number, boolean or list of them as JSON. */
static void json_value(const Json *v) {
    if (v->type == JSON_STR) { json_str(v->str); return; }
    if (v->type != JSON_ARR) { fputs(v->type == JSON_NUM ? v->str : v->boolean ? "true" : "false", stdout); return; }
    putchar('[');
    for (int i = 0; i < v->n; i++) { if (i) putchar(','); json_value(v->items[i]); }
    putchar(']');
}

/* Print the member "rev", the revision of a note with this content. */
static void print_rev(const char *src, size_t len) {
    char rev[NOTE_REV];
    note_rev(src, len, rev);
    printf(",\"rev\":\"%s\"", rev);
}

void agent_outline_ex(const char *src, size_t len, int depth, int abstract) {
    Doc *d = render_doc(src, len, RENDER_TEXT_WIDTH, 1);
    TOC t = {0};
    toc_build(d, &t);
    putchar('[');
    int first = 1;
    for (int i = 0; i < t.n; i++) {
        if (depth > 0 && t.v[i].level > depth) continue;   /* bounded depth */
        printf("%s{\"level\":%d,\"title\":", first ? "" : ",", t.v[i].level);
        json_str(t.v[i].title);
        printf(",\"line\":%d", t.v[i].line);
        if (abstract) {
            char *ab = section_abstract(d, t.v[i].line, t.v[i].end);
            char *body = ab;   /* drop the heading line (already in "title") */
            if (ab) { char *nl = strchr(ab, '\n'); if (nl) body = nl + 1; }
            while (body && (*body == '\n' || *body == ' ' || *body == '\t')) body++;
            if (body) {        /* trim trailing whitespace for a clean field */
                size_t bl = strlen(body);
                while (bl > 0 && (body[bl-1] == '\n' || body[bl-1] == ' ' ||
                                  body[bl-1] == '\t' || body[bl-1] == '\r')) body[--bl] = '\0';
            }
            printf(",\"abstract\":");
            json_str(body ? body : "");
            free(ab);
        }
        putchar('}');
        first = 0;
    }
    puts("]");
    toc_free(&t);
    doc_free(d);
}

void agent_outline(const char *src, size_t len) { agent_outline_ex(src, len, 0, 0); }

void agent_section(const char *src, size_t len, const char *anchor) {
    Doc *d = render_doc(src, len, RENDER_TEXT_WIDTH, 1);
    Section s = section_find(d, anchor);

    printf("{\"anchor\":");
    json_str(anchor ? anchor : "");
    printf(",\"found\":%s", s.found ? "true" : "false");

    if (s.found) {
        print_rev(src, len);
        char *text = section_text(d, s.start, s.end);
        Receipt r = {
            text ? receipt_estimate_tokens(text, strlen(text)) : 0,
            receipt_estimate_tokens(src, len),
        };
        char rj[160];
        receipt_to_json(rj, sizeof rj, &r);
        printf(",\"level\":%d,\"start_line\":%d,\"end_line\":%d,\"text\":",
               s.level, s.start, s.end);
        json_str(text ? text : "");
        printf(",\"receipt\":%s", rj);
        free(text);
    }
    puts("}");
    doc_free(d);
}

void agent_links(const char *src, size_t len) {
    VLinks l = {0};
    vault_links(src, len, &l);
    putchar('[');
    for (int i = 0; i < l.n; i++) {
        printf("%s{\"target\":", i ? "," : "");
        json_str(l.v[i].target);
        printf(",\"wiki\":%s}", l.v[i].wiki ? "true" : "false");
    }
    puts("]");
    vlinks_free(&l);
}

/* ---- vault graph ---------------------------------------------------------- */

int agent_graph(const char *dir) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    Graph g;
    graph_build(dir, &g);                          /* shared with the TUI graph view */
    if (g.cut) { graph_free(&g); return too_large(); }

    printf("{\"nodes\":[");
    for (int i = 0; i < g.nn; i++) { printf("%s", i ? "," : ""); json_str(g.node[i]); }
    printf("],\"edges\":[");
    for (int e = 0; e < g.ne; e++) {
        printf("%s{\"from\":", e ? "," : "");
        json_str(g.node[g.edge[e].from]); printf(",\"to\":");
        json_str(g.node[g.edge[e].to]); printf(",\"wiki\":%s}", g.edge[e].wiki ? "true" : "false");
    }
    puts("]}");
    graph_free(&g);
    return 0;
}

/* ---- graph neighbourhood -------------------------------------------------- */

int agent_neighbors(const char *dir, const char *note, int depth) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);
    if (depth <= 0) depth = 1;

    Graph g;
    graph_build(dir, &g);
    if (g.cut) { graph_free(&g); return too_large(); }
    int start = graph_find(&g, note);

    printf("{\"note\":");
    json_str(note);
    if (start < 0) { puts(",\"found\":false,\"neighbors\":[]}"); graph_free(&g); return 0; }
    printf(",\"found\":true,\"depth\":%d,\"neighbors\":[", depth);

    int n = g.nn ? g.nn : 1;
    int *dist    = malloc((size_t)n * sizeof(int));
    int *linkdir = calloc((size_t)n, sizeof(int));   /* 1=outbound 2=backlink 3=both 0=path */
    int *q       = malloc((size_t)n * sizeof(int));
    for (int i = 0; i < g.nn; i++) dist[i] = -1;

    /* Breadth-first to `depth` hops over the undirected link graph; record the
     * link direction only for the immediate (distance-1) neighbours. */
    int qh = 0, qt = 0;
    dist[start] = 0;
    q[qt++] = start;
    while (qh < qt) {
        int u = q[qh++];
        if (dist[u] >= depth) continue;
        for (int e = 0; e < g.ne; e++) {
            int v = -1, outbound = 0;
            if (g.edge[e].from == u)      { v = g.edge[e].to;   outbound = 1; }
            else if (g.edge[e].to == u)   { v = g.edge[e].from; outbound = 0; }
            if (v < 0 || v == start) continue;
            if (dist[v] == -1) { dist[v] = dist[u] + 1; q[qt++] = v; }
            if (u == start) linkdir[v] |= outbound ? 1 : 2;
        }
    }

    int first = 1;
    for (int v = 0; v < g.nn; v++) {
        if (v == start || dist[v] < 0) continue;
        const char *d = linkdir[v] == 3 ? "both" : linkdir[v] == 1 ? "outbound"
                      : linkdir[v] == 2 ? "backlink" : "path";
        printf("%s{\"note\":", first ? "" : ",");
        json_str(g.node[v]);
        printf(",\"distance\":%d,\"direction\":\"%s\"}", dist[v], d);
        first = 0;
    }
    puts("]}");

    free(dist); free(linkdir); free(q);
    graph_free(&g);
    return 0;
}

/* ---- backlinks & recency -------------------------------------------------- */

/* Copy the source line around byte `pos`, trimmed of surrounding whitespace, into
 * out[cap]. This is the "why it links here" snippet for a backlink. */
static void line_around(const char *src, size_t len, size_t pos, char *out, size_t cap) {
    out[0] = '\0';
    if (pos >= len) return;
    size_t a = pos, b = pos;
    while (a > 0 && src[a-1] != '\n') a--;
    while (b < len && src[b] != '\n') b++;
    while (a < b && strchr(" \t", src[a])) a++;
    while (b > a && strchr(" \t\r", src[b-1])) b--;
    if (b - a >= cap) {
        b = a + cap - 1;
        while (b > a && u8_cont((unsigned char)src[b])) b--;   /* keep the last character whole */
    }
    memcpy(out, src + a, b - a);
    out[b - a] = '\0';
}

int agent_backlinks(const char *dir, const char *note, int want_context) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    Graph g;
    graph_build(dir, &g);
    if (g.cut) { graph_free(&g); return too_large(); }
    /* A bare name stands for every note called that; one with a folder for one note. A
     * name no note has can still be linked to: those links are listed, found or not. */
    int target = graph_find(&g, note), any = !strchr(note, '/');

    printf("{\"note\":");
    json_str(note);
    printf(",\"found\":%s,\"backlinks\":[", target >= 0 ? "true" : "false");
    int first = 1;
    for (int k = 0; k < g.nn; k++) {
        size_t len;
        char *src = vault_read(dir, g.node[k], &len);
        if (!src) continue;

        VLinks l = {0};
        vault_links(src, len, &l);
        int hit = -1;
        for (int i = 0; i < l.n && hit < 0; i++) {
            int to = graph_resolve(&g, k, l.v[i].target, l.v[i].wiki);
            if (target < 0 ? vault_match(l.v[i].target, note)
                           : to == target || (any && to >= 0 && vault_match(g.node[to], note))) hit = i;
        }

        if (hit >= 0) {
            printf("%s{\"note\":", first ? "" : ",");
            json_str(g.node[k]);
            if (want_context) {
                char snippet[512];
                line_around(src, len, vault_link_pos(src, len, hit), snippet, sizeof snippet);
                printf(",\"context\":");
                json_str(snippet);
            }
            putchar('}');
            first = 0;
        }
        vlinks_free(&l);
        free(src);
    }
    puts("]}");
    graph_free(&g);
    return 0;
}

int agent_since(const char *dir, long since) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    VFiles files = {0};
    vault_scan(dir, &files);
    if (files.cut) { vfiles_free(&files); return too_large(); }

    printf("{\"since\":%ld,\"changed\":[", since);
    int first = 1;
    for (int k = 0; k < files.n; k++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", dir, files.v[k]);
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if ((long)st.st_mtime <= since) continue;
        printf("%s{\"note\":", first ? "" : ",");
        json_str(files.v[k]);
        printf(",\"mtime\":%ld}", (long)st.st_mtime);
        first = 0;
    }
    puts("]}");
    vfiles_free(&files);
    return 0;
}

/* ---- vault hygiene -------------------------------------------------------- */

/* Judgement thresholds over doctor.c's facts. A note is oversized past the
 * memory-protocol line cap, stale when untouched for over DOCTOR_STALE_DAYS,
 * and an orphan when nothing links in or out of it (in a multi-note vault;
 * unreadable notes are reported as such and not judged). The summary carries
 * "clean"; the exit code makes it scriptable: 0 clean, 2 findings, 1 error. */
#define DOCTOR_LINE_CAP   150
#define DOCTOR_STALE_DAYS 45

int agent_doctor(const char *dir, long now) {
    DoctorReport rep;
    int why = doctor_scan(dir, &rep);
    if (why) return why == 2 ? too_large() : no_vault();

    int oversized = 0, stale = 0, orphans = 0, with_dangling = 0, with_todos = 0,
        unreadable = 0;
    printf("{\"vault\":");
    json_str(dir);
    printf(",\"notes\":[");
    for (int i = 0; i < rep.n; i++) {
        DoctorNote *dn = &rep.v[i];
        long age_days = dn->mtime > 0 && now > dn->mtime ? (now - dn->mtime) / 86400 : 0;
        int is_over   = dn->lines > DOCTOR_LINE_CAP;
        int is_stale  = age_days > DOCTOR_STALE_DAYS;
        int is_orphan = rep.n > 1 && !dn->unreadable &&
                        dn->inbound == 0 && dn->outbound == 0;
        oversized += is_over;
        stale += is_stale;
        orphans += is_orphan;
        with_dangling += dn->ndangling > 0;
        with_todos += dn->todos > 0;
        unreadable += dn->unreadable;

        printf("%s{\"note\":", i ? "," : "");
        json_str(dn->note);
        printf(",\"lines\":%d,\"age_days\":%ld,\"inbound\":%d,\"outbound\":%d,\"todos\":%d,\"dangling\":[",
               dn->lines, age_days, dn->inbound, dn->outbound, dn->todos);
        for (int d = 0; d < dn->ndangling; d++) {
            if (d) putchar(',');
            json_str(dn->dangling[d]);
        }
        printf("],\"flags\":[");
        int nf = 0;
        if (dn->unreadable)   printf("%s\"unreadable\"", nf++ ? "," : "");
        if (is_over)          printf("%s\"oversized\"", nf++ ? "," : "");
        if (is_stale)         printf("%s\"stale\"", nf++ ? "," : "");
        if (is_orphan)        printf("%s\"orphan\"", nf++ ? "," : "");
        if (dn->ndangling)    printf("%s\"dangling-links\"", nf++ ? "," : "");
        printf("]}");
    }
    int clean = !(oversized || stale || orphans || with_dangling || with_todos ||
                  unreadable);
    printf("],\"summary\":{\"notes\":%d,\"oversized\":%d,\"stale\":%d,\"orphans\":%d,"
           "\"dangling\":%d,\"todos\":%d,\"unreadable\":%d,\"clean\":%s},\"ok\":true}\n",
           rep.n, oversized, stale, orphans, with_dangling, with_todos, unreadable,
           clean ? "true" : "false");

    doctor_free(&rep);
    return clean ? 0 : 2;
}

/* ---- brain seeding --------------------------------------------------------- */

/* True if directory `dir` contains an entry named `name`. */
static int dir_has(const char *dir, const char *name) {
    char path[4096];
    struct stat st;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    return stat(path, &st) == 0;
}

/* Print ,"key":"..." with the template's {repo}/{vault}/{date} substituted. */
static void seed_emit(const char *key, const char *tpl, const char *repo,
                      const char *vault, const char *date) {
    char *s = seed_expand(tpl, repo, vault, date);
    printf(",\"%s\":", key);
    json_str(s ? s : "");
    free(s);
}

int agent_seed(const char *dir, long now) {
    char abs[4096];
    if (!realpath(dir, abs)) {
        printf("{\"ok\":false,\"error\":\"cannot resolve directory\"}\n");
        return 1;
    }

    /* vault_root expects a file path and starts from its directory, so probe
     * with a child of `abs` to consider `abs` itself first. */
    char probe[4352], root[4096];
    snprintf(probe, sizeof probe, "%s/.", abs);
    vault_root(probe, root, sizeof root);
    const char *marker = dir_has(root, ".git")      ? ".git"
                       : dir_has(root, ".obsidian") ? ".obsidian" : NULL;

    SeedFacts facts;
    if (seed_facts(root, &facts) != 0) {
        printf("{\"ok\":false,\"error\":\"cannot read repo root\"}\n");
        return 1;
    }

    char vault[4200];
    snprintf(vault, sizeof vault, "%s/memory", root);
    if (mkdir(vault, 0755) != 0 && errno != EEXIST) {
        printf("{\"ok\":false,\"error\":\"cannot create vault directory\"}\n");
        seed_facts_free(&facts);
        return 1;
    }

    char date[16];
    time_t t = (time_t)now;
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(date, sizeof date, "%Y-%m-%d", &tmv);

    /* Additive scaffold: write only the notes that don't exist yet. */
    SeedNote notes[SEED_NOTES];
    seed_notes(facts.repo, "memory", date, notes);
    int created[SEED_NOTES] = {0};
    for (int i = 0; i < SEED_NOTES; i++) {
        char path[4352];
        snprintf(path, sizeof path, "%s/%s", vault, notes[i].name);
        struct stat st;
        if (lstat(path, &st) == 0) continue;   /* a broken link is still someone's */
        if (!notes[i].text ||
            atomic_write(path, notes[i].text, strlen(notes[i].text)) != 0) {
            printf("{\"ok\":false,\"error\":\"cannot write note\",\"file\":");
            json_str(path);
            printf("}\n");
            seed_notes_free(notes);
            seed_facts_free(&facts);
            return 1;
        }
        created[i] = 1;
    }

    printf("{\"ok\":true,\"root\":");
    json_str(root);
    printf(",\"marker\":");
    if (marker) json_str(marker); else fputs("null", stdout);
    printf(",\"vault\":");
    json_str(vault);
    for (int pass = 0; pass < 2; pass++) {   /* created, then skipped */
        fputs(pass == 0 ? ",\"created\":[" : ",\"skipped\":[", stdout);
        int first = 1;
        for (int i = 0; i < SEED_NOTES; i++) {
            if (created[i] != (pass == 0)) continue;
            char rel[300];
            snprintf(rel, sizeof rel, "memory/%s", notes[i].name);
            if (!first) putchar(',');
            json_str(rel);
            first = 0;
        }
        putchar(']');
    }

    printf(",\"facts\":{\"repo\":");
    json_str(facts.repo);
    fputs(",\"languages\":[", stdout);
    for (int i = 0; i < facts.nlang; i++) {
        printf("%s{\"ext\":", i ? "," : "");
        json_str(facts.lang[i].ext);
        printf(",\"files\":%d}", facts.lang[i].files);
    }
    fputs("],\"toplevel\":[", stdout);
    for (int i = 0; i < facts.ntop; i++) {
        if (i) putchar(',');
        json_str(facts.top[i]);
    }
    fputs("],\"docs_found\":[", stdout);
    for (int i = 0; i < facts.ndocs; i++) {
        if (i) putchar(',');
        json_str(facts.docs[i]);
    }
    fputs("]}", stdout);

    fputs(",\"plan\":[", stdout);
    int nsteps = 0;
    const SeedStep *plan = seed_plan(&nsteps);
    for (int i = 0; i < nsteps; i++) {
        printf("%s{\"step\":%d", i ? "," : "", i + 1);
        if (plan[i].goal)     seed_emit("goal",     plan[i].goal,     facts.repo, "memory", date);
        if (plan[i].file)     seed_emit("file",     plan[i].file,     facts.repo, "memory", date);
        if (plan[i].sections) seed_emit("sections", plan[i].sections, facts.repo, "memory", date);
        if (plan[i].sources)  seed_emit("sources",  plan[i].sources,  facts.repo, "memory", date);
        if (plan[i].how)      seed_emit("how",      plan[i].how,      facts.repo, "memory", date);
        if (plan[i].hint)     seed_emit("hint",     plan[i].hint,     facts.repo, "memory", date);
        putchar('}');
    }
    putchar(']');
    seed_emit("wire_snippet", seed_wire_snippet(), facts.repo, "memory", date);
    seed_emit("done_when", seed_done_when(), facts.repo, "memory", date);
    fputs("}\n", stdout);

    seed_notes_free(notes);
    seed_facts_free(&facts);
    return 0;
}

/* ---- context retrieval ---------------------------------------------------- */

/* One retrievable unit: a section of a note, with both projections precomputed. */
typedef struct {
    int    note;             /* file index (note_id for diversity) */
    char  *anchor;           /* heading text, or "" for the preamble (owned) */
    char  *full;             /* full section text (owned) */
    char  *abstract;         /* abstract projection (owned) */
    size_t full_tokens;
    size_t abstract_tokens;
    double score;            /* BM25 base, with the graph prior folded in */
} Sec;

/* Append a section unit to a growable array. Takes ownership of anchor/full/abs. */
static void sec_push(Sec **v, int *n, int *cap, int note, char *anchor,
                     char *full, char *abstract) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 64; *v = realloc(*v, (size_t)*cap * sizeof **v); }
    Sec *s = &(*v)[(*n)++];
    s->note = note;
    s->anchor = anchor;
    s->full = full;
    s->abstract = abstract;
    s->full_tokens = receipt_estimate_tokens(full, strlen(full));
    s->abstract_tokens = receipt_estimate_tokens(abstract, strlen(abstract));
    s->score = 0.0;
}

/* Strength of the graph prior relative to a section's own BM25 score. */
#define CTX_GRAPH_ALPHA 0.25
/* Embedding dimension and the weight of the semantic signal in the fused score. */
#define CTX_EMBED_DIM      256
#define CTX_SEMANTIC_LAMBDA 1.0

/* Share of a budget, as a divisor, that the list of left-out sections may take
 * from the sections that fit. */
#define CTX_MANIFEST_SHARE 12
/* Cost of a part that could not be rendered: no budget takes it. */
#define CTX_NO_COST ((size_t)-1)

/* Close a stream opened on *out; returns *out, or NULL (freed) if a write failed. */
static char *stream_done(FILE *f, char **out) {
    int bad = ferror(f);
    if (fclose(f) != 0 || bad) { free(*out); *out = NULL; }
    return *out;
}

/* One retrieved section as a `chunks` element (its trailing comma included, so
 * the estimate of the parts never falls below the whole). Caller frees. */
static char *chunk_json(const char *note, const Sec *s, int abstract) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    fputs("{\"note\":", f);        json_str_to(f, note);
    fputs(",\"anchor\":", f);      json_str_to(f, s->anchor);
    fprintf(f, ",\"granularity\":\"%s\",\"score\":%.3f,\"text\":", abstract ? "abstract" : "section", s->score);
    json_str_to(f, abstract ? s->abstract : s->full);
    fprintf(f, ",\"tokens\":%zu},", abstract ? s->abstract_tokens : s->full_tokens);
    return stream_done(f, &out);
}

/* One left-out section as a `truncated` element, trailing comma included. */
static char *left_out_json(const char *note, const Sec *s) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    fputs("{\"note\":", f);        json_str_to(f, note);
    fputs(",\"anchor\":", f);      json_str_to(f, s->anchor);
    fprintf(f, ",\"score\":%.3f,\"tokens\":%zu},", s->score, s->full_tokens);
    return stream_done(f, &out);
}

/* Token cost of a rendered JSON part, which it frees. */
static size_t part_cost(char *part) {
    size_t n = part ? receipt_estimate_tokens(part, strlen(part)) : CTX_NO_COST;
    free(part);
    return n;
}

/* Append a rendered part to f, without its trailing comma when it is the last.
 * Returns 0, or -1 when the part could not be rendered. */
static int put_part(FILE *f, char *part, int last) {
    if (!part) return -1;
    fwrite(part, 1, strlen(part) - (last ? 1 : 0), f);
    free(part);
    return 0;
}

/* The whole answer as one JSON line. `listed` of the plan's left-out sections are
 * named, the rest only counted. The caller frees it; NULL on allocation failure. */
static char *context_json(const char *query, size_t budget, int semantic, const VFiles *files,
                          const Sec *sec, const int *cand2sec, const CtxPlan *plan, int listed,
                          const Receipt *r) {
    char *out = NULL; size_t n = 0;
    FILE *f = open_memstream(&out, &n);
    if (!f) return NULL;
    fputs("{\"query\":", f);
    json_str_to(f, query);
    fprintf(f, ",\"budget_tokens\":%zu,\"semantic\":%s,", budget, semantic ? "true" : "false");
    if (plan->npick == 0)
        fprintf(f, "\"message\":\"%s\",", plan->ntrunc ? "no result fits this budget; raise it"
                                                    : "no results");
    int bad = 0;
    fputs("\"chunks\":[", f);
    for (int i = 0; i < plan->npick; i++) {
        const Sec *s = &sec[cand2sec[plan->picks[i].cand]];
        bad |= put_part(f, chunk_json(files->v[s->note], s, plan->picks[i].granularity == CTX_ABSTRACT),
                        i == plan->npick - 1);
    }
    fputs("],\"truncated\":[", f);
    for (int i = 0; i < listed; i++) {
        const Sec *s = &sec[cand2sec[plan->trunc[i]]];
        bad |= put_part(f, left_out_json(files->v[s->note], s), i == listed - 1);
    }
    char rj[160];
    receipt_to_json(rj, sizeof rj, r);
    fprintf(f, "],\"truncated_more\":%d,\"receipt\":%s}\n", plan->ntrunc - listed, rj);
    if (!stream_done(f, &out) || !bad) return out;
    free(out);
    return NULL;
}

/* Pack the candidates into `avail` tokens (unlimited: take them all). When some do
 * not fit, a share is set aside to name the best of them, *listed in all; if that
 * share would leave no section, the sections come first, and if none fits at all
 * the names may use everything. list_cost[c] is the price of naming candidate c. */
static CtxPlan pack_bundle(const CtxCand *cand, int ncand, const size_t *list_cost,
                           size_t avail, int unlimited, int *listed) {
    *listed = 0;
    if (unlimited) return context_plan(cand, ncand, 0);
    size_t share = avail / CTX_MANIFEST_SHARE;
    /* A planner budget of 0 means no cap, so a spent one is passed as 1. */
    CtxPlan plan = context_plan(cand, ncand, avail ? avail : 1);
    if (plan.npick > 0 && plan.ntrunc > 0) {
        CtxPlan with_names = context_plan(cand, ncand, avail > share ? avail - share : 1);
        if (with_names.npick > 0) { context_plan_free(&plan); plan = with_names; }
        else context_plan_free(&with_names);
    }
    size_t left = avail > plan.used_tokens ? avail - plan.used_tokens : 0;
    if (plan.npick > 0 && left > share) left = share;
    while (*listed < plan.ntrunc && list_cost[plan.trunc[*listed]] <= left)
        left -= list_cost[plan.trunc[(*listed)++]];
    return plan;
}

/* Index a section as document `id`: its text and what it stands under, the note's path and
 * the headings above heading `h` (-1 for none), because a section seldom repeats them. */
static void index_section(Bm25 *ix, int id, const char *note, const TOC *t, int h, const char *text) {
    char *all = NULL;
    size_t n = 0;
    FILE *f = text ? open_memstream(&all, &n) : NULL;
    if (!f) return;
    fprintf(f, "%.*s\n", (int)(strlen(note) - 3), note);          /* without its .md */
    for (int i = h - 1, level = h < 0 ? 0 : t->v[h].level; i >= 0; i--)
        if (t->v[i].level < level) { fprintf(f, "%s\n", t->v[i].title); level = t->v[i].level; }
    fputs(text, f);
    if (fclose(f) == 0) bm25_add(ix, id, all, n);
    free(all);
}

int agent_context(const char *dir, const char *query, size_t budget, int semantic) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    VFiles files = {0};
    vault_scan(dir, &files);
    if (files.cut) { vfiles_free(&files); return too_large(); }

    Sec   *sec = NULL;
    int    nsec = 0, cap = 0;
    size_t raw_tokens = 0;
    Bm25  *ix = bm25_new();

    /* Split every note into sections (preamble + each heading subtree) and index
     * each section's full text for BM25. */
    for (int k = 0; k < files.n; k++) {
        size_t len;
        char *src = vault_read(dir, files.v[k], &len);
        if (!src) continue;
        raw_tokens += receipt_estimate_tokens(src, len);

        Doc *d = render_doc(src, len, RENDER_TEXT_WIDTH, 1);
        TOC t = {0};
        toc_build(d, &t);

        int first_h = (t.n > 0) ? t.v[0].line : (int)d->nline;
        if (first_h > 0) {   /* preamble before the first heading */
            char *full = section_text(d, 0, first_h);
            char *abst = section_abstract(d, 0, first_h);
            int id = nsec;
            sec_push(&sec, &nsec, &cap, k, strdup(""), full, abst);
            index_section(ix, id, files.v[k], &t, -1, full);
        }
        for (int i = 0; i < t.n; i++) {
            char *full = section_text(d, t.v[i].line, t.v[i].end);
            char *abst = section_abstract(d, t.v[i].line, t.v[i].end);
            int id = nsec;
            sec_push(&sec, &nsec, &cap, k, strdup(t.v[i].title), full, abst);
            index_section(ix, id, files.v[k], &t, i, full);
        }
        toc_free(&t);
        doc_free(d);
        free(src);
    }
    bm25_finalize(ix);

    /* BM25 base scores. */
    Bm25Hit *hits = malloc((size_t)(nsec ? nsec : 1) * sizeof *hits);
    int nhit = bm25_search(ix, query, hits, nsec);
    for (int h = 0; h < nhit; h++)
        if (hits[h].id >= 0 && hits[h].id < nsec) sec[hits[h].id].score = hits[h].score;
    free(hits);

    /* Optional semantic fusion: blend the lexical score (normalized to [0,1] by
     * the top BM25 score) with each section's embedding cosine to the query, so
     * notes a keyword search misses can still surface. Lexical-only is default. */
    if (semantic) {
        Embedder *emb = embedder_default(CTX_EMBED_DIM);
        if (emb) {
            int dim = emb->dim;
            float *qv = malloc((size_t)dim * sizeof *qv);
            float *sv = malloc((size_t)dim * sizeof *sv);
            if (qv && sv) {
                emb->embed(emb, query, strlen(query), qv);
                double maxb = 0.0;
                for (int s = 0; s < nsec; s++) if (sec[s].score > maxb) maxb = sec[s].score;
                for (int s = 0; s < nsec; s++) {
                    double bn = (maxb > 0.0) ? sec[s].score / maxb : 0.0;
                    emb->embed(emb, sec[s].full, strlen(sec[s].full), sv);
                    double cos = embed_cosine(qv, sv, dim);
                    if (cos < 0.0) cos = 0.0;
                    sec[s].score = bn + CTX_SEMANTIC_LAMBDA * cos;
                }
            }
            free(qv); free(sv);
            embedder_free(emb);
        }
    }

    /* Graph prior: a section is boosted by the best base score among sections in
     * its note's 1-hop neighbours, so notes linked to strong matches rank up. */
    Graph g;
    graph_build(dir, &g);
    double *file_best = calloc((size_t)(files.n ? files.n : 1), sizeof *file_best);
    int    *file2node = malloc((size_t)(files.n ? files.n : 1) * sizeof *file2node);
    int    *node2file = malloc((size_t)(g.nn ? g.nn : 1) * sizeof *node2file);
    for (int nidx = 0; nidx < g.nn; nidx++) node2file[nidx] = -1;
    for (int k = 0; k < files.n; k++) {
        file2node[k] = -1;
        for (int nidx = 0; nidx < g.nn; nidx++)
            if (!strcmp(g.node[nidx], files.v[k])) { file2node[k] = nidx; node2file[nidx] = k; break; }
    }
    for (int s = 0; s < nsec; s++)
        if (sec[s].score > file_best[sec[s].note]) file_best[sec[s].note] = sec[s].score;

    double *file_bonus = calloc((size_t)(files.n ? files.n : 1), sizeof *file_bonus);
    for (int k = 0; k < files.n; k++) {
        int nf = file2node[k];
        if (nf < 0) continue;
        double best = 0.0;
        for (int e = 0; e < g.ne; e++) {
            int other = -1;
            if (g.edge[e].from == nf) other = g.edge[e].to;
            else if (g.edge[e].to == nf) other = g.edge[e].from;
            if (other < 0) continue;
            int of = node2file[other];
            if (of >= 0 && file_best[of] > best) best = file_best[of];
        }
        file_bonus[k] = CTX_GRAPH_ALPHA * best;
    }
    for (int s = 0; s < nsec; s++)
        if (sec[s].score > 0.0) sec[s].score += file_bonus[sec[s].note];

    /* Candidates = sections with a positive score, priced as they will be printed. */
    size_t room = (size_t)(nsec ? nsec : 1);
    CtxCand *cand = malloc(room * sizeof *cand);
    int    *cand2sec = malloc(room * sizeof *cand2sec);
    size_t *list_cost = malloc(room * sizeof *list_cost);
    int     ncand = 0, ok = cand && cand2sec && list_cost;
    for (int s = 0; s < nsec && ok; s++) {
        if (sec[s].score <= 0.0) continue;
        const char *note = files.v[sec[s].note];
        cand2sec[ncand] = s;
        list_cost[ncand] = part_cost(left_out_json(note, &sec[s]));
        cand[ncand++] = (CtxCand){ sec[s].note, sec[s].score, part_cost(chunk_json(note, &sec[s], 0)),
                                   part_cost(chunk_json(note, &sec[s], 1)) };
        ok = list_cost[ncand-1] != CTX_NO_COST && cand[ncand-1].full_tokens != CTX_NO_COST &&
             cand[ncand-1].abstract_tokens != CTX_NO_COST;
    }

    /* The budget pays for the whole printed line, frame included, so the room for
     * its parts is found by measuring: try all of it, then halve the gap between the
     * largest room that fitted and the smallest that did not. With no room at all
     * the answer has no sections, and is printed whatever it costs. */
    char *line = NULL;
    CtxPlan plan = {0};
    size_t fits = 0, over = budget + 1, avail = budget;
    while (ok) {
        int listed;
        plan = pack_bundle(cand, ncand, list_cost, avail, budget == 0, &listed);
        /* The receipt counts the line it is part of: render until its digits agree.
         * A higher bill never shortens the line, so this settles. */
        Receipt r = { 0, raw_tokens };
        for (;;) {
            line = context_json(query, budget, semantic, &files, sec, cand2sec, &plan, listed, &r);
            size_t used = line ? receipt_estimate_tokens(line, strlen(line)) : r.used_tokens;
            if (used == r.used_tokens) break;
            r.used_tokens = used;
            free(line);
        }
        if (!line || budget == 0) break;
        if (r.used_tokens <= budget) fits = avail; else over = avail;
        if (avail == fits && over - fits <= 1) break;
        avail = over - fits <= 1 ? fits : fits + (over - fits) / 2;
        free(line);
        context_plan_free(&plan);
    }
    int rc = line ? 0 : 1;
    fputs(line ? line : "{\"error\":\"out of memory\"}\n", stdout);
    free(line);

    /* Cleanup. */
    context_plan_free(&plan);
    free(list_cost);
    free(cand); free(cand2sec);
    free(file_best); free(file_bonus); free(file2node); free(node2file);
    graph_free(&g);
    for (int s = 0; s < nsec; s++) { free(sec[s].anchor); free(sec[s].full); free(sec[s].abstract); }
    free(sec);
    bm25_free(ix);
    vfiles_free(&files);
    return rc;
}

/* ---- surgical writes ------------------------------------------------------ */

/* A note being changed: where it really is, and its content. */
typedef struct { char *path; char *src; size_t len; int fd; } Note;

/* Let go of a note opened by note_open, saved or not. */
static void note_close(Note *n) {
    if (n->fd >= 0) close(n->fd);                  /* gives the lock up */
    free(n->path);
    free(n->src);
}

/* Open `file` to change it: follow links to the real file, so that saving replaces the
 * note and not the link, and lock it, so that a second glance editing it waits and then
 * reads what this one wrote. With `if_rev` the note must still be at that revision.
 * Returns NULL when the note is open, else why it cannot be changed. */
static const char *note_open(const char *file, const char *if_rev, Note *n) {
    *n = (Note){0};
    n->fd = note_lock(file, 1, &n->path);
    if (n->fd >= 0) n->src = vault_read(NULL, n->path, &n->len);
    if (!n->src) return "cannot read file";
    char rev[NOTE_REV];
    note_rev(n->src, n->len, rev);
    if (if_rev && strcmp(rev, if_rev)) return "the note is not at revision if_rev: read it again";
    return access(n->path, W_OK) == 0 ? NULL : "file is read-only";
}

/* Print {ok:false,error} for a write that did not happen. Returns the exit status, 1. */
static int no_edit(const char *why) {
    printf("{\"ok\":false,\"error\":\"%s\"}\n", why);
    return 1;
}

int agent_create(const char *file, const char *text) {
    size_t n = strlen(text);
    char *data = malloc(n + 2);
    if (!data) return no_edit("out of memory");
    memcpy(data, text, n + 1);
    if (n && data[n-1] != '\n') { data[n++] = '\n'; data[n] = '\0'; }      /* a text file ends its last line */
    const char *why = note_create(file, data, n);
    if (why) { free(data); return no_edit(why); }
    printf("{\"ok\":true,\"file\":");
    json_str(file);
    printf(",\"bytes\":%zu", n);
    print_rev(data, n);
    puts("}");
    free(data);
    return 0;
}

int agent_edit(const char *file, const char *anchor, int op, const char *text, const char *if_rev) {
    Note n;
    const char *why = note_open(file, if_rev, &n);
    if (why) { note_close(&n); return no_edit(why); }

    EditMatch m;
    size_t len = 0;
    char *out = edit_section(n.src, n.len, anchor, (EditOp)op, text ? text : "", &len, &m);
    int saved = out && atomic_write(n.path, out, len) == 0;
    note_close(&n);
    if (m.n > 1) {
        printf("{\"ok\":false,\"error\":\"heading is ambiguous\",\"matches\":%d,\"lines\":[", m.n);
        for (int i = 0; i < m.n && i < EDIT_MATCH_LINES; i++) printf("%s%d", i ? "," : "", m.lines[i]);
        puts("]}");
        return 1;
    }
    if (!out) return no_edit(m.why);
    if (!saved) { free(out); return no_edit("write failed"); }

    /* Confirm by echoing the updated section back. */
    Doc *d = render_doc(out, len, RENDER_TEXT_WIDTH, 1);
    Section s = section_find(d, anchor);
    char *sectext = s.found ? section_text(d, s.start, s.end) : NULL;
    printf("{\"ok\":true,\"file\":");
    json_str(file);
    printf(",\"anchor\":");
    json_str(anchor ? anchor : "");
    printf(",\"bytes\":%zu", len);
    print_rev(out, len);
    printf(",\"section\":");
    json_str(sectext ? sectext : "");
    puts("}");
    free(sectext); doc_free(d); free(out);
    return 0;
}

int agent_frontmatter(const char *file, const char *key, const Json *value, const char *if_rev) {
    Note n;
    const char *why = note_open(file, if_rev, &n);
    if (why) { note_close(&n); return no_edit(why); }

    size_t len = 0;
    char *out = edit_frontmatter(n.src, n.len, key, value, &len, &why);
    int saved = out && atomic_write(n.path, out, len) == 0;
    note_close(&n);
    if (!out) return no_edit(why);
    if (!saved) { free(out); return no_edit("write failed"); }

    printf("{\"ok\":true,\"file\":");
    json_str(file);
    printf(",\"key\":");
    json_str(key);
    printf(",\"value\":");
    json_value(value);
    printf(",\"bytes\":%zu", len);
    print_rev(out, len);
    puts("}");
    free(out);
    return 0;
}
