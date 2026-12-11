/* Settings: a registry of typed options, loaded from and saved to TOML.
 *
 * Keys are dotted names such as "video.vsync". A saved file holds only the
 * options whose value differs from the default. Options are registered at
 * start from one thread, and later only from the main thread (the options of a
 * gamepad model made while the program runs): the list of options is walked
 * only on the main thread and an option never moves, so a pointer that another
 * thread holds stays good. Getters may be called from any thread. Setters,
 * load and save are for the main thread. */
#ifndef ZOHAR_ZCFG_H
#define ZOHAR_ZCFG_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZcfgRegistry ZcfgRegistry;
typedef struct ZcfgOption ZcfgOption;

/* When a changed value takes effect. */
typedef enum ZcfgApply { ZCFG_APPLY_NOW = 0, ZCFG_APPLY_NEXT_SCENE = 1, ZCFG_APPLY_RESTART = 2 } ZcfgApply;
typedef enum ZcfgType { ZCFG_BOOL = 0, ZCFG_INT = 1, ZCFG_ENUM = 2, ZCFG_STRING = 3, ZCFG_FLOAT = 4 } ZcfgType;

typedef struct ZcfgMeta {
    const char *description_key; /* key of the description in the text tables, may be null */
    int apply;                   /* ZcfgApply */
} ZcfgMeta;

ZcfgRegistry *zcfg_registry_create(void);
void zcfg_registry_destroy(ZcfgRegistry *r);

/* Registration. Registering an existing key returns the existing option.
 * The names array of an enum must outlive the registry. */
ZcfgOption *zcfg_register_bool(ZcfgRegistry *r, const char *key, bool default_value, const ZcfgMeta *meta);
ZcfgOption *zcfg_register_int(ZcfgRegistry *r, const char *key, int default_value, int min, int max,
                              const ZcfgMeta *meta);
ZcfgOption *zcfg_register_enum(ZcfgRegistry *r, const char *key, int default_value, const char *const *names, int count,
                               const ZcfgMeta *meta);
ZcfgOption *zcfg_register_string(ZcfgRegistry *r, const char *key, const char *default_value, const ZcfgMeta *meta);
ZcfgOption *zcfg_register_float(ZcfgRegistry *r, const char *key, float default_value, float min, float max,
                                const ZcfgMeta *meta);

/* Keys of the file that have no option here and are no mistake. A retired key is that of an option a later version
 * removed and whose value goes nowhere: load skips it with a line of information instead of a warning, and
 * zcfg_save_shared leaves it out of the file, whatever kept says. A key that begins with a prefix owned elsewhere
 * belongs to options that another part of the program registers where it runs (the options of the other games, in
 * a session of one game): load skips it without a word, and zcfg_save_shared keeps it when kept says so. A key with
 * an option is read as usual. */
void zcfg_retire(ZcfgRegistry *r, const char *key);
void zcfg_owned_elsewhere(ZcfgRegistry *r, const char *prefix);

ZcfgOption *zcfg_find(ZcfgRegistry *r, const char *key); /* null if absent */
int zcfg_count(const ZcfgRegistry *r);
ZcfgOption *zcfg_at(ZcfgRegistry *r, int index);

const char *zcfg_key(const ZcfgOption *o);
int zcfg_type(const ZcfgOption *o);
int zcfg_apply(const ZcfgOption *o);
const char *zcfg_description_key(const ZcfgOption *o);
/* The option's description in plain words: the English interface string (zstr.h) of its
 * description key, or of "settings." and its key when it names none. Null when the program has
 * no such string. A saved file carries it as a comment above the option. */
const char *zcfg_description(const ZcfgOption *o);
bool zcfg_is_default(const ZcfgOption *o);
void zcfg_reset(ZcfgOption *o);
void zcfg_range(const ZcfgOption *o, double *min, double *max);
const char *zcfg_enum_name(const ZcfgOption *o, int value); /* null if out of range */

bool zcfg_get_bool(const ZcfgOption *o);
int zcfg_get_int(const ZcfgOption *o); /* also the value of an enum */
float zcfg_get_float(const ZcfgOption *o);
const char *zcfg_get_string(const ZcfgOption *o); /* valid until the next set of this option */

/* Setters return Z_ERROR_RANGE for a value outside the range and leave the option unchanged. */
int zcfg_set_bool(ZcfgOption *o, bool value);
int zcfg_set_int(ZcfgOption *o, int value);
int zcfg_set_float(ZcfgOption *o, float value);
int zcfg_set_string(ZcfgOption *o, const char *value);
/* Parses text according to the option's type. Enums accept a name or a number. */
int zcfg_set_from_text(ZcfgOption *o, const char *text);

/* Marks the option's present value as one for this run only (a command line setting): zcfg_save
 * writes saved_text, the value from before, in its place, until the option's value is changed
 * again, which ends the hold. saved_text is parsed as zcfg_set_from_text parses it. Returns
 * Z_ERROR_FORMAT or Z_ERROR_RANGE, and holds nothing, for a text the option does not take. */
int zcfg_hold_for_run(ZcfgOption *o, const char *saved_text);
bool zcfg_held_for_run(const ZcfgOption *o);
/* Ends a hold without changing the value. */
void zcfg_release_hold(ZcfgOption *o);

/* The callback runs after each change of value, on the thread that made it. */
void zcfg_on_change(ZcfgOption *o, void (*callback)(void *user), void *user);

/* Load keeps the defaults of absent keys, skips unknown keys and out-of-range values with a warning (retired keys
 * and keys owned elsewhere without one), and returns Z_ERROR_NOT_FOUND if the file is absent. Save writes
 * the options whose value differs from the default. An option with a description gets it as
 * a comment, with its choices, and is listed as a comment with its default when it has it. */
int zcfg_load(ZcfgRegistry *r, const char *path);
int zcfg_save(ZcfgRegistry *r, const char *path);
/* For a file that several programs write (the launcher and the game that it started): writes only the options
 * changed here since the file was last read or written, and leaves the others as the file has them now. Values
 * without an option here stay in the file when their key begins with one of kept, a list that ends with null, and
 * is not retired. A file that is absent or cannot be read is written whole, as by zcfg_save. */
int zcfg_save_shared(ZcfgRegistry *r, const char *path, const char *const *kept);
/* Takes over what another program wrote since, except for options with a change that is not saved yet. Returns
 * Z_ERROR_NOT_FOUND, and changes nothing, when the file is absent or cannot be read. */
int zcfg_refresh(ZcfgRegistry *r, const char *path);
/* Calls key for each key with a value in the file that begins with prefix, in file order, so that
 * options whose keys come from data (a device model) can be registered before zcfg_load. Returns
 * Z_ERROR_NOT_FOUND if the file is absent and Z_ERROR_FORMAT if it is not TOML. */
int zcfg_file_keys(const char *path, const char *prefix, void (*key)(void *user, const char *key), void *user);

ZOHAR_EXTERN_C_END

#endif
