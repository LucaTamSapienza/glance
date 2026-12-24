/* agent.c — JSON exports of Markdown structure for tools and agents. */
#include "agent.h"
#include "agent_out.h"
#include "ambiguous.h"
#include "render.h"
#include "toc.h"
#include "section.h"
#include "receipt.h"
#include "edit.h"
#include "create.h"
#include "fs_save.h"
#include "vault.h"
#include "graph.h"
#include "graph_rank.h"
#include "limit.h"
#include "seed.h"
#include "util.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int no_vault(void) {
    puts("{\"ok\":false,\"error\":\"cannot read vault directory\"}");
    return 1;
}

int too_large(void) {
    puts("{\"ok\":false,\"error\":\"too many files in this folder: name a smaller one\"}");
    return 1;
}

int no_memory(void) {
    puts("{\"ok\":false,\"error\":\"out of memory\"}");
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

void json_text(FILE *f, const char *s, size_t len) {
    fputc('"', f);
    for (const char *end = s + len; s < end; s++) {
        unsigned char c = (unsigned char)*s;
        if (c >= 0x80) {
            int n = utf8_len(s);
            if (c == 0xC2 && n && (unsigned char)s[1] < 0xA0) fprintf(f, "\\u%04x", (unsigned char)s[1]);
            else if (n) fwrite(s, 1, (size_t)n, f);
            else fputs("\xEF\xBF\xBD", f);
            s += n ? n - 1 : 0;
            continue;
        }
        if (c == '"' || c == '\\') { fputc('\\', f); fputc((char)c, f); }
        else if (c == '\n') fputs("\\n", f);
        else if (c == '\r') fputs("\\r", f);
        else if (c == '\t') fputs("\\t", f);
        else if (c < 0x20 || c == 0x7F) fprintf(f, "\\u%04x", c);
        else fputc((char)c, f);
    }
    fputc('"', f);
}

void json_str_to(FILE *f, const char *s) { json_text(f, s, strlen(s)); }

void json_str(const char *s) { json_str_to(stdout, s); }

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

void agent_outline_ex(const char *src, size_t len, int depth, int abstract, long limit) {
    Doc *d = render_doc(src, len, RENDER_TEXT_WIDTH, 1);
    TOC t = {0};
    toc_build(d, &t);
    List l;
    list_open(&l, limit);
    for (int i = 0; i < t.n; i++) {
        if (depth > 0 && t.v[i].level > depth) continue;   /* bounded depth */
        FILE *f = list_entry(&l);
        fprintf(f, "{\"level\":%d,\"title\":", t.v[i].level);
        json_str_to(f, t.v[i].title);
        fprintf(f, ",\"line\":%d", t.v[i].first);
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
            fputs(",\"abstract\":", f);
            json_str_to(f, body ? body : "");
            free(ab);
        }
        fputc('}', f);
        list_done(&l);
    }
    list_print_alone(&l, "headings");
    toc_free(&t);
    doc_free(d);
}

void agent_outline(const char *src, size_t len) { agent_outline_ex(src, len, 0, 0, LIMIT_DEFAULT); }

int agent_section(const char *src, size_t len, const char *anchor) {
    Doc *d = render_doc(src, len, RENDER_TEXT_WIDTH, 1);
    Section s = section_find(d, anchor);
    if (s.found > 1) { doc_free(d); return ambiguous_heading(src, len, anchor); }

    printf("{\"anchor\":");
    json_str(anchor ? anchor : "");
    printf(",\"found\":%s", s.found ? "true" : "false");

    if (s.found && !s.first) printf(",\"error\":\"cannot tell which lines the section takes\"");
    else if (s.found) {
        print_rev(src, len);
        size_t n;
        const char *text = source_lines(src, len, s.first, &s.last, &n);
        Receipt r = { receipt_estimate_tokens(text, n), receipt_estimate_tokens(src, len) };
        char rj[160];
        receipt_to_json(rj, sizeof rj, &r);
        printf(",\"level\":%d,\"start_line\":%d,\"end_line\":%d,\"text\":",
               s.level, s.first, s.last);
        json_text(stdout, text, n);
        printf(",\"receipt\":%s", rj);
    }
    puts("}");
    doc_free(d);
    return 0;
}

void agent_links(const char *src, size_t len, long limit) {
    VLinks l = {0};
    vault_links(src, len, &l);
    List out;
    list_open(&out, limit);
    for (int i = 0; i < l.n; i++) {
        FILE *f = list_entry(&out);
        fputs("{\"target\":", f);
        json_str_to(f, l.v[i].target);
        fprintf(f, ",\"wiki\":%s%s}", l.v[i].wiki ? "true" : "false", l.v[i].embed ? ",\"embed\":true" : "");
        list_done(&out);
    }
    list_print_alone(&out, "links");
    vlinks_free(&l);
}

/* ---- graph neighbourhood -------------------------------------------------- */

int agent_neighbors(const char *dir, const char *note, int depth, long limit) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);
    if (depth <= 0) depth = 1;

    Graph g;
    graph_build(dir, &g, NOTES_SHARED);
    if (g.cut) { graph_free(&g); return too_large(); }
    int same[AMBIGUOUS_SHOWN], named = graph_named(&g, note, same, AMBIGUOUS_SHOWN), start = same[0];
    if (named > 1) { ambiguous_note(&g, note, same, named); graph_free(&g); return 1; }

    printf("{\"note\":");
    json_str(note);
    if (!named) { puts(",\"found\":false,\"neighbors\":[]}"); graph_free(&g); return 0; }
    GRank r;
    Ranked *near = malloc((size_t)g.nn * sizeof *near);
    if (!near || graph_rank(&g, &r) != 0) { puts(",\"error\":\"out of memory\"}"); free(near); graph_free(&g); return 1; }
    fputs(",\"found\":true,\"resolved\":", stdout);
    json_str(g.node[start]);
    printf(",\"depth\":%d,", depth);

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

    int nnear = 0;                                 /* nearest first, then most connected */
    for (int v = 0; v < g.nn; v++)
        if (v != start && dist[v] >= 0) near[nnear++] = (Ranked){ (long long)dist[v] * n + r.place[v], g.node[v], v };
    rank_sort(near, nnear);
    List l;
    list_open(&l, limit);
    for (int k = 0; k < nnear; k++) {
        int v = near[k].i;
        const char *d = linkdir[v] == 3 ? "both" : linkdir[v] == 1 ? "outbound"
                      : linkdir[v] == 2 ? "backlink" : "path";
        FILE *f = list_entry(&l);
        fputs("{\"note\":", f);
        json_str_to(f, g.node[v]);
        fprintf(f, ",\"distance\":%d,\"direction\":\"%s\"}", dist[v], d);
        list_done(&l);
    }
    list_print(&l, "neighbors");
    puts("}");

    free(near);
    graph_rank_free(&r);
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

int agent_backlinks(const char *dir, const char *note, int want_context, long limit) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    Graph g;
    graph_build(dir, &g, NOTES_SHARED);
    if (g.cut) { graph_free(&g); return too_large(); }
    int same[AMBIGUOUS_SHOWN], named = graph_named(&g, note, same, AMBIGUOUS_SHOWN), target = named ? same[0] : -1;
    if (named > 1) { ambiguous_note(&g, note, same, named); graph_free(&g); return 1; }
    GRank r;
    if (graph_rank(&g, &r) != 0) { graph_free(&g); return no_memory(); }

    printf("{\"note\":");
    json_str(note);
    printf(",\"found\":%s,", named ? "true" : "false");
    if (named) { fputs("\"resolved\":", stdout); json_str(g.node[target]); putchar(','); }
    List out;
    list_open(&out, limit);
    for (int p = 0; p < g.nn; p++) {               /* most connected first */
        int k = r.node[p];
        size_t len;
        char *src = vault_read(dir, g.node[k], &len);
        if (!src) continue;

        VLinks l = {0};
        vault_links(src, len, &l);
        int hit = -1;
        for (int i = 0; i < l.n && hit < 0; i++) {
            /* a name no note has can still be linked to: those links are listed */
            int to = vlink_is_file(&l.v[i]) ? -1 : graph_resolve(&g, k, l.v[i].target, NULL);
            if (named ? to == target : to < 0 && graph_same_name(l.v[i].target, note)) hit = i;
        }

        if (hit >= 0) {
            FILE *f = list_entry(&out);
            fputs("{\"note\":", f);
            json_str_to(f, g.node[k]);
            if (want_context) {
                char snippet[512];
                line_around(src, len, vault_link_pos(src, len, hit), snippet, sizeof snippet);
                fputs(",\"context\":", f);
                json_str_to(f, snippet);
            }
            fputc('}', f);
            list_done(&out);
        }
        vlinks_free(&l);
        free(src);
    }
    list_print(&out, "backlinks");
    puts("}");
    graph_rank_free(&r);
    graph_free(&g);
    return 0;
}

int agent_since(const char *dir, long since, long limit) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    VFiles files = {0};
    vault_scan(dir, &files, NOTES_SHARED);
    if (files.cut) { vfiles_free(&files); return too_large(); }

    Ranked *hit = malloc((size_t)(files.n ? files.n : 1) * sizeof *hit);
    if (!hit) { vfiles_free(&files); return no_memory(); }
    int nhit = 0;
    for (int k = 0; k < files.n; k++) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%s", dir, files.v[k]);
        struct stat st;
        if (stat(path, &st) != 0) continue;
        if ((long)st.st_mtime <= since) continue;
        hit[nhit++] = (Ranked){ ~(long long)st.st_mtime, files.v[k], k };   /* ~ puts the newest first */
    }
    rank_sort(hit, nhit);
    List l;
    list_open(&l, limit);
    for (int k = 0; k < nhit; k++) {
        FILE *f = list_entry(&l);
        fputs("{\"note\":", f);
        json_str_to(f, hit[k].name);
        fprintf(f, ",\"mtime\":%lld}", ~hit[k].key);
        list_done(&l);
    }
    printf("{\"since\":%ld,", since);
    list_print(&l, "changed");
    puts("}");
    free(hit);
    vfiles_free(&files);
    return 0;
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
    if (m.n > 1) ambiguous_heading(n.src, n.len, anchor);
    note_close(&n);
    if (m.n > 1) return 1;
    if (!out) return no_edit(m.why);
    if (!saved) { free(out); return no_edit("write failed"); }

    /* Confirm by echoing the updated section back. */
    Doc *d = render_doc(out, len, RENDER_TEXT_WIDTH, 1);
    Section s = section_find(d, anchor);
    size_t took = 0;
    const char *now = s.found ? source_lines(out, len, s.first, &s.last, &took) : "";
    printf("{\"ok\":true,\"file\":");
    json_str(file);
    printf(",\"anchor\":");
    json_str(anchor ? anchor : "");
    printf(",\"bytes\":%zu", len);
    print_rev(out, len);
    printf(",\"section\":");
    json_text(stdout, now, took);
    puts("}");
    doc_free(d); free(out);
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
