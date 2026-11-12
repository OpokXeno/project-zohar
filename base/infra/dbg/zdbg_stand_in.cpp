/* The stand-in service and the lists of missing parts (zdbg_stand_in.h). */
#include "zohar/zdbg_stand_in.h"

#include "zohar/zdbg_problems.h"
#include "zohar/zreport.h"

#include <cstdio>
#include <cstring>

namespace {

const int kListLimit = 8;
const int kMissingLimit = 256;
const int kMissingName = 160;
const int kListKey = 48;

struct Missing {
    char name[kMissingName];
    unsigned long count;
    const void *key; /* the key of the last call under this name */
};

struct MissingList {
    char key[kListKey];
    Missing entries[kMissingLimit];
    int count;
};

ZdbgStandIn *g_first;
const void *(*g_current)(void *user);
ZdbgNameFunction g_name;
void *g_user;
char g_context_key[kListKey] = "contexts";
MissingList g_lists[kListLimit];
int g_list_count;

} // namespace

void zdbg_stand_in_called(ZdbgStandIn *stand_in) {
    static const ZdbgProblem kStandIn = {"stand_in", ZDBG_WARNING, "problem.stand_in", "problem.stand_in.advice", 0};
    const void *context = g_current ? g_current(g_user) : nullptr;

    zdbg_problem(&kStandIn, "%s", stand_in->name);
    if (stand_in->count++ == 0) {
        stand_in->next = g_first;
        g_first = stand_in;
        stand_in->last_slot = -1;
    }
    if (zreport_phase_active())
        stand_in->phase_count++;
    if (!context) {
        stand_in->last_context = nullptr;
        return;
    }
    if (context != stand_in->last_context) {
        char name[ZDBG_STAND_IN_NAME];

        if (!g_name || !g_name(context, name, sizeof(name), g_user))
            std::snprintf(name, sizeof(name), "?");
        stand_in->last_context = context;
        stand_in->last_slot = -1;
        for (int slot = 0; slot < ZDBG_STAND_IN_CONTEXTS; slot++) {
            if (stand_in->contexts[slot][0] == 0) {
                std::snprintf(stand_in->contexts[slot], sizeof(stand_in->contexts[slot]), "%s", name);
                stand_in->last_slot = slot;
                break;
            }
            if (std::strcmp(stand_in->contexts[slot], name) == 0) {
                stand_in->last_slot = slot;
                break;
            }
        }
    }
    if (stand_in->last_slot >= 0)
        stand_in->context_counts[stand_in->last_slot]++;
}

void zdbg_stand_in_set_context(const char *report_key, const void *(*current)(void *user), ZdbgNameFunction name,
                               void *user) {
    std::snprintf(g_context_key, sizeof(g_context_key), "%s", report_key && *report_key ? report_key : "contexts");
    g_current = current;
    g_name = name;
    g_user = user;
}

const char *zdbg_stand_in_context_key(void) {
    return g_context_key;
}

const ZdbgStandIn *zdbg_stand_in_first(void) {
    return g_first;
}

int zdbg_missing_list(const char *report_key) {
    if (!report_key || !*report_key)
        return -1;
    for (int i = 0; i < g_list_count; i++) {
        if (std::strcmp(g_lists[i].key, report_key) == 0)
            return i;
    }
    if (g_list_count >= kListLimit)
        return -1;
    std::snprintf(g_lists[g_list_count].key, sizeof(g_lists[0].key), "%s", report_key);
    g_lists[g_list_count].count = 0;
    return g_list_count++;
}

void zdbg_missing_note(int list, const void *key, ZdbgNameFunction name, void *user) {
    if (list < 0 || list >= g_list_count)
        return;
    MissingList &l = g_lists[list];
    int i = 0;

    for (; i < l.count && l.entries[i].key != key; i++) {
    }
    if (i < l.count) {
        l.entries[i].count++;
        return;
    }
    char text[kMissingName];
    int j = 0;

    if (!name || !name(key, text, sizeof(text), user))
        std::snprintf(text, sizeof(text), "?");
    /* A part met again under a new key (a script loaded again) keeps its entry. */
    for (; j < l.count && std::strcmp(l.entries[j].name, text) != 0; j++) {
    }
    if (j == l.count && l.count < kMissingLimit) {
        std::snprintf(l.entries[j].name, sizeof(l.entries[j].name), "%s", text);
        l.entries[j].count = 0;
        l.count++;
    }
    if (j < l.count) {
        l.entries[j].key = key;
        l.entries[j].count++;
    }
}

int zdbg_missing_list_count(void) {
    return g_list_count;
}

const char *zdbg_missing_list_key(int list) {
    return list >= 0 && list < g_list_count ? g_lists[list].key : nullptr;
}

int zdbg_missing_entry_count(int list) {
    return list >= 0 && list < g_list_count ? g_lists[list].count : 0;
}

bool zdbg_missing_entry(int list, int index, const char **name, unsigned long *count) {
    if (list < 0 || list >= g_list_count || index < 0 || index >= g_lists[list].count)
        return false;
    if (name)
        *name = g_lists[list].entries[index].name;
    if (count)
        *count = g_lists[list].entries[index].count;
    return true;
}

void zdbg_stand_in_reset(void) {
    /* The records are statics of their functions: a call after the reset links them anew. */
    for (ZdbgStandIn *s = g_first; s;) {
        ZdbgStandIn *next = s->next;

        s->count = 0;
        s->next = nullptr;
        s->phase_count = 0;
        s->last_context = nullptr;
        s->last_slot = -1;
        std::memset(s->contexts, 0, sizeof(s->contexts));
        std::memset(s->context_counts, 0, sizeof(s->context_counts));
        s = next;
    }
    g_first = nullptr;
    g_current = nullptr;
    g_name = nullptr;
    g_user = nullptr;
    std::snprintf(g_context_key, sizeof(g_context_key), "contexts");
    g_list_count = 0;
}
