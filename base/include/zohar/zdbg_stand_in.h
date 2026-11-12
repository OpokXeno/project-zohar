/* Stand-ins and missing parts: what a game reached that the port does not have yet.
 *
 * A stand-in is a function that takes the place of one the port lacks: its first line is
 * ZDBG_STAND_IN(), which counts its calls, notes from which call of the game's scripts it was
 * reached (the game names that context, zdbg_stand_in_set_context), counts the calls made during
 * the report's phase (zreport_set_phase) and reports the problem "stand_in" (zdbg_problems.h).
 * The counting runs in every session; the run report lists the stand-ins under "stand_ins".
 *
 * A missing part is something the game asks for by name and the port cannot give, for example a
 * script native without a function. The game declares a list for each kind, under the name of
 * its member in the run report ("missing_natives"), and notes each call; the report lists each
 * distinct name with its count.
 *
 * The calls are for the threads of the game, which run one at a time. */
#ifndef ZOHAR_ZDBG_STAND_IN_H
#define ZOHAR_ZDBG_STAND_IN_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

enum { ZDBG_STAND_IN_CONTEXTS = 4, ZDBG_STAND_IN_NAME = 96 };

/* One stand-in. The record is a static of the stand-in function. */
typedef struct ZdbgStandIn {
    const char *name;
    unsigned long count;
    struct ZdbgStandIn *next;
    /* The contexts the stand-in was called from, by name, and how often. */
    char contexts[ZDBG_STAND_IN_CONTEXTS][ZDBG_STAND_IN_NAME];
    unsigned long context_counts[ZDBG_STAND_IN_CONTEXTS];
    const void *last_context; /* the context of the last call, so that a name is built once per change */
    int last_slot;
    unsigned long phase_count; /* calls while the report's phase was active */
} ZdbgStandIn;

/* Counts a call of the stand-in that owns the record. */
void zdbg_stand_in_called(ZdbgStandIn *stand_in);

/* The first line of every stand-in function. */
#define ZDBG_STAND_IN()                                                                                                \
    do {                                                                                                               \
        static ZdbgStandIn zdbg_stand_in_ = {__func__, 0, 0, {{0}}, {0}, 0, 0, 0};                                     \
        zdbg_stand_in_called(&zdbg_stand_in_);                                                                         \
    } while (0)

/* Writes the name of a context (or of a missing part) into out; false when it has none. */
typedef bool (*ZdbgNameFunction)(const void *key, char *out, size_t size, void *user);

/* What the game is running when a stand-in is called: current gives a key for it (null for none,
 * for example no script native running) and name its name. report_key names the list of contexts
 * in each entry of the run report's "stand_ins" ("natives"; "contexts" when null). Null functions
 * note no context. */
void zdbg_stand_in_set_context(const char *report_key, const void *(*current)(void *user), ZdbgNameFunction name,
                               void *user);
/* The name of the contexts' list in the run report. */
const char *zdbg_stand_in_context_key(void);

/* The stand-ins called so far, linked by next: the one first called last comes first. */
const ZdbgStandIn *zdbg_stand_in_first(void);

/* Declares a list of missing parts under the name of its member in the run report, and returns
 * its number (the same number for the same name). Up to 8 lists; -1 past that. */
int zdbg_missing_list(const char *report_key);
/* Notes one call of a missing part. key identifies the part as the game holds it: a part met
 * again under the same key costs no name; a new key builds the name, and a name already listed
 * counts against its entry. Up to 256 names per list. */
void zdbg_missing_note(int list, const void *key, ZdbgNameFunction name, void *user);

/* For the run report: the lists and their entries. */
int zdbg_missing_list_count(void);
const char *zdbg_missing_list_key(int list);
int zdbg_missing_entry_count(int list);
bool zdbg_missing_entry(int list, int index, const char **name, unsigned long *count);

/* Forgets the stand-ins met, the context and the missing lists: for tests. */
void zdbg_stand_in_reset(void);

ZOHAR_EXTERN_C_END

#endif
