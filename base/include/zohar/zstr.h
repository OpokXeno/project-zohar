/* Interface strings: the words that the launcher and the overlay show, looked up by stable keys.
 *
 * Every key has an English text, which the program adds at its start: the texts of its English
 * language file, built into it (zstr_add_text), and those a module adds by itself. A language
 * file replaces texts by key, and a key that the language lacks falls back to its English text. A text may hold the
 * placeholders {1} to {9}, which zstr_format fills; "{{" and "}}" stand for one brace. A translation must
 * use the same placeholders as the English text or it is refused, so that a language file can
 * never make the program show the wrong value.
 *
 * A language file is TOML: one line "key" = "text" per string, or tables whose dotted names
 * make the keys. The key language.name names the language in the language choice. The game's
 * own text is not here: it lives in the game's text tables.
 *
 * Every function may be called from any thread. A returned text stays valid for the life of
 * the process, whatever language is chosen later. */
#ifndef ZOHAR_ZSTR_H
#define ZOHAR_ZSTR_H

#include "zohar/zbase.h"

ZOHAR_EXTERN_C_BEGIN

typedef struct ZstrEntry {
    const char *key;
    const char *text; /* English */
} ZstrEntry;

/* What a check or a load found wrong in a language file. */
typedef enum ZstrProblem {
    ZSTR_PROBLEM_SYNTAX = 0,       /* the file is not TOML: nothing of it is used */
    ZSTR_PROBLEM_NOT_TEXT = 1,     /* a value that is not a string: skipped */
    ZSTR_PROBLEM_EMPTY = 2,        /* an empty text: the English text is shown */
    ZSTR_PROBLEM_PLACEHOLDERS = 3, /* other placeholders than the English text's: skipped */
    ZSTR_PROBLEM_UNKNOWN = 4,      /* a key the program does not have (check only) */
    ZSTR_PROBLEM_MISSING = 5,      /* a key of the program the file lacks (check only) */
    ZSTR_PROBLEM_ENCODING = 6      /* a text that is not UTF-8: skipped */
} ZstrProblem;

/* Called for each problem: the key (empty for a syntax error), the line (0 when unknown) and a
 * message in English. */
typedef void (*ZstrProblemFunction)(void *user, int problem, const char *key, int line, const char *message);

/* Adds English texts. The table and its strings must stay for the life of the process. A key
 * that already has a text keeps it. */
void zstr_add_table(const ZstrEntry *entries, int count);
/* Adds one English text, copied: the description of an option. A text added this way may be
 * replaced by a later call with the same key. */
void zstr_add(const char *key, const char *text);
/* Adds the English texts of a file of the language files' form, held in memory, copied: the
 * program's own English file. A key that already has a text keeps it. Texts that cannot be used
 * are reported and left out. Returns the number of texts added, or Z_ERROR_FORMAT on a syntax
 * error, which adds nothing. problem may be null. */
int zstr_add_text(const char *text, size_t size, ZstrProblemFunction problem, void *user);
/* Whether the key has an English text. */
bool zstr_known(const char *key);

/* The text of the key in the chosen language, its English text when the language has none, and
 * the key itself for a key without an English text. */
const char *zstr_get(const char *key);
/* The English text, or null for a key without one. */
const char *zstr_english(const char *key);
/* The text of the key with each {N} replaced by args[N - 1]. A placeholder without an argument
 * is left as it is. Returns the length of the whole text; out holds as much as fits, ended. */
size_t zstr_format(char *out, size_t size, const char *key, const char *const *args, int count);

/* The keys with an English text, sorted. */
int zstr_count(void);
const char *zstr_key_at(int index);

/* Reads a language file and makes it the chosen language under the name code (such as "es").
 * Strings that cannot be used are reported and left out. On a syntax error nothing changes.
 * Returns Z_OK, Z_ERROR_NOT_FOUND for a missing file or Z_ERROR_FORMAT. problem may be null. */
int zstr_load_file(const char *code, const char *path, ZstrProblemFunction problem, void *user);
/* As zstr_load_file from text in memory. */
int zstr_load_text(const char *code, const char *text, size_t size, ZstrProblemFunction problem, void *user);
/* Back to English. */
void zstr_use_english(void);
/* The code of the chosen language: "en" for English. */
const char *zstr_language(void);

/* Compares a language file with the program's keys: every problem a load reports, plus each key
 * the file has that the program does not and each key of the program the file lacks. Returns the
 * number of problems, or Z_ERROR_NOT_FOUND for a missing file. Nothing changes. */
int zstr_check_file(const char *path, ZstrProblemFunction problem, void *user);
/* The value of language.name in a language file, copied into out. Returns Z_OK, or an error
 * with out empty. */
int zstr_file_language_name(const char *path, char *out, size_t size);

ZOHAR_EXTERN_C_END

#endif
