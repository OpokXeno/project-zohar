/* The program's English interface texts, built in from lang/en.toml. */
#ifndef ZOHAR_APP_STRINGS_ENGLISH_H
#define ZOHAR_APP_STRINGS_ENGLISH_H

#ifdef __cplusplus
extern "C" {
#endif

/* Adds the built-in English texts to the interface strings (zstr.h), once. Any thread. A text
 * of the file that cannot be used is written to the log. */
void lang_english_register(void);

#ifdef __cplusplus
}
#endif

#endif
