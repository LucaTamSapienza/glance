/* agent_vault.c — the answers about a whole vault: its link graph and its health (see agent.h). */
#include "agent.h"
#include "agent_out.h"
#include "doctor.h"
#include "graph.h"
#include "graph_rank.h"
#include "limit.h"
#include "vault.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>

/* ---- vault graph ---------------------------------------------------------- */

int agent_graph(const char *dir, long limit) {
    DIR *probe = opendir(dir);
    if (!probe) return no_vault();
    closedir(probe);

    Graph g;
    graph_build(dir, &g, NOTES_SHARED);            /* the TUI graph view shows them all */
    if (g.cut) { graph_free(&g); return too_large(); }
    GRank r;
    if (graph_rank(&g, &r) != 0) { graph_free(&g); return no_memory(); }

    /* Each note brings the links that join it to those before it, so that a cut graph is
     * still a graph: no link leads to a note that is not in it. */
    List nodes, edges;
    list_open(&nodes, limit);
    list_open(&edges, limit);
    for (int i = 0, e = 0; i < g.nn; i++) {
        json_str_to(list_entry(&nodes), g.node[r.node[i]]);
        list_done(&nodes);
        if (nodes.cut) break;
        edges.used = nodes.used;                   /* the two share one allowance */
        for (; e < r.ne && r.edge[e].from <= i && r.edge[e].to <= i; e++) {
            FILE *f = list_entry(&edges);
            fputs("{\"from\":", f);
            json_str_to(f, g.node[r.node[r.edge[e].from]]); fputs(",\"to\":", f);
            json_str_to(f, g.node[r.node[r.edge[e].to]]);
            fprintf(f, ",\"wiki\":%s%s}", r.edge[e].wiki ? "true" : "false", r.edge[e].embed ? ",\"embed\":true" : "");
            list_done(&edges);
        }
        nodes.used = edges.used;
    }
    const char *n = list_text(&nodes), *e = list_text(&edges);
    putchar('{');
    if (nodes.shown < g.nn || edges.shown < r.ne)
        printf("\"total\":{\"nodes\":%d,\"edges\":%d},\"shown\":{\"nodes\":%d,\"edges\":%d},"
               "\"message\":\"only the most connected notes, a map of the hubs: to find something, search "
               "(--context, vault_context); for what one note links to, ask about it (--neighbors, vault_neighbors)\",",
               g.nn, r.ne, nodes.shown, edges.shown);
    printf("\"nodes\":[%s],\"edges\":[%s]}\n", n, e);
    list_free(&nodes);
    list_free(&edges);
    graph_rank_free(&r);
    graph_free(&g);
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

/* A list of dead or ambiguous links longer than this is cut, unless everything was asked for: it would
 * take the room of the other notes. */
#define DOCTOR_DANGLING   20

/* What can be wrong with a note, the worst highest, so that the sum puts notes in order. */
enum { DOC_STALE = 1, DOC_OVERSIZED = 2, DOC_ORPHAN = 4, DOC_TODOS = 8, DOC_DANGLING = 16, DOC_UNREADABLE = 32 };

/* Days since the note was changed. */
static long doctor_age(const DoctorNote *dn, long now) {
    return dn->mtime > 0 && now > dn->mtime ? (now - dn->mtime) / 86400 : 0;
}

/* What is wrong with a note of a vault of `n`, as a sum of DOC_ values. */
static int doctor_judge(const DoctorNote *dn, int n, long now) {
    int orphan = n > 1 && !dn->unreadable && dn->inbound == 0 && dn->outbound == 0;
    return (dn->unreadable ? DOC_UNREADABLE : 0) | (dn->ndangling ? DOC_DANGLING : 0) | (dn->todos ? DOC_TODOS : 0) |
           (orphan ? DOC_ORPHAN : 0) | (dn->lines > DOCTOR_LINE_CAP ? DOC_OVERSIZED : 0) |
           (doctor_age(dn, now) > DOCTOR_STALE_DAYS ? DOC_STALE : 0);
}

int agent_doctor(const char *dir, long now, long limit) {
    DoctorReport rep;
    int why = doctor_scan(dir, &rep);
    if (why) return why == 2 ? too_large() : no_vault();

    int oversized = 0, stale = 0, orphans = 0, with_dangling = 0, with_todos = 0,
        unreadable = 0, unclear = 0;
    Ranked *order = malloc((size_t)(rep.n ? rep.n : 1) * sizeof *order);
    if (!order) { doctor_free(&rep); return no_memory(); }
    for (int i = 0; i < rep.n; i++) {
        int wrong = doctor_judge(&rep.v[i], rep.n, now);
        order[i] = (Ranked){ -wrong, rep.v[i].note, i };
        oversized     += !!(wrong & DOC_OVERSIZED);
        stale         += !!(wrong & DOC_STALE);
        orphans       += !!(wrong & DOC_ORPHAN);
        with_dangling += !!(wrong & DOC_DANGLING);
        with_todos    += !!(wrong & DOC_TODOS);
        unreadable    += !!(wrong & DOC_UNREADABLE);
    }
    rank_sort(order, rep.n);

    List l;
    list_open(&l, limit);
    for (int k = 0; k < rep.n; k++) {
        const DoctorNote *dn = &rep.v[order[k].i];
        int wrong = (int)-order[k].key, nd = limit && dn->ndangling > DOCTOR_DANGLING ? DOCTOR_DANGLING : dn->ndangling;
        FILE *f = list_entry(&l);
        fputs("{\"note\":", f);
        json_str_to(f, dn->note);
        fprintf(f, ",\"lines\":%d,\"age_days\":%ld,\"inbound\":%d,\"outbound\":%d,\"todos\":%d,",
                dn->lines, doctor_age(dn, now), dn->inbound, dn->outbound, dn->todos);
        if (nd < dn->ndangling) fprintf(f, "\"dangling_total\":%d,", dn->ndangling);
        fputs("\"dangling\":[", f);
        for (int d = 0; d < nd; d++) {
            if (d) fputc(',', f);
            json_str_to(f, dn->dangling[d]);
        }
        fputc(']', f);
        int na = limit && dn->nunclear > DOCTOR_DANGLING ? DOCTOR_DANGLING : dn->nunclear;
        for (int d = 0; d < na; d++) {             /* a fact and no flag: the link does work */
            fputs(d ? ",{\"link\":" : ",\"ambiguous\":[{\"link\":", f);
            json_str_to(f, dn->unclear[d].link);
            fprintf(f, ",\"notes\":%d,\"leads_to\":", dn->unclear[d].notes);
            json_str_to(f, dn->unclear[d].leads_to);
            fputs(d == na - 1 ? "}]" : "}", f);
        }
        if (na < dn->nunclear) fprintf(f, ",\"ambiguous_total\":%d", dn->nunclear);
        unclear += dn->nunclear;
        fputs(",\"flags\":[", f);
        static const struct { int is; const char *name; } FLAGS[] = {
            { DOC_UNREADABLE, "unreadable" }, { DOC_OVERSIZED, "oversized" }, { DOC_STALE, "stale" },
            { DOC_ORPHAN, "orphan" }, { DOC_DANGLING, "dangling-links" } };
        for (size_t i = 0, nf = 0; i < sizeof FLAGS / sizeof *FLAGS; i++)
            if (wrong & FLAGS[i].is) fprintf(f, "%s\"%s\"", nf++ ? "," : "", FLAGS[i].name);
        fputs("]}", f);
        list_done(&l);
    }
    free(order);
    printf("{\"vault\":");
    json_str_to(stdout, dir);
    putchar(',');
    list_print(&l, "notes");
    int clean = !(oversized || stale || orphans || with_dangling || with_todos ||
                  unreadable);
    printf(",\"summary\":{\"notes\":%d,\"oversized\":%d,\"stale\":%d,\"orphans\":%d,"
           "\"dangling\":%d,\"todos\":%d,\"unreadable\":%d,\"ambiguous\":%d,\"clean\":%s},\"ok\":true}\n",
           rep.n, oversized, stale, orphans, with_dangling, with_todos, unreadable, unclear,
           clean ? "true" : "false");

    doctor_free(&rep);
    return clean ? 0 : 2;
}
