# Interface strings

`zstr` holds the words that the program shows around a game: the launcher, the settings pages, the debug panels, the problem notices and the error dialogs. Each text is looked up by a stable key, such as `launcher.play` or `settings.page.title`. Every key has an English text, which comes from the English language file `app/lang/en.toml`: the build puts the file into the program, so the program has its texts without a file beside it. A language file replaces texts by key, and a key the chosen language lacks falls back to English. The header is `base/include/zohar/zstr.h`, the implementation `base/infra/str/zstr.cpp`, built on the TOML parser tomlc17.

The game's own text is not here. What characters say, item names and menu labels inside the game live in the game module's text tables and are translated through mods ([translations](../x1/translations.md)). `zstr` translates only the program around the game, which belongs to the project and is the same for every game module. Keeping the two apart means a translator of the interface does not need the game's data, and a translation of the game does not need a new program.

[← Back to the index](README.md)

## Keys and English texts

The English texts are added at start, before anything is shown. No English sentence of the interface stands in the code: the launcher, the settings and their descriptions, the debug panels of the base and of the game modules, the problems and the detectors all take their words from `app/lang/en.toml`, the same kind of file as a translation. The library `zohar_lang` (`app/strings/`) holds the file's text, made by the build, and `lang_english_register()` gives it to `zstr_add_text(text, size, problem, user)`, which reads a language file held in memory and adds each of its texts as the English text of its key. A key that already has a text keeps it. The program calls it once at its start, and a test that needs the texts links the library and does the same.

To change an English text, or to add a key, edit `app/lang/en.toml` and build. A key that the code uses and the file lacks is shown as the key itself, and the check `language_en_complete` fails for a key that only the code adds.

`zstr_add_table(entries, count)` adds a table of `ZstrEntry` pairs (key and English text) whose strings stay for the life of the process, and `zstr_add(key, text)` adds one English text and copies it. They are for texts that only exist at run time. The program uses `zstr_add` for the name of each choice of an option that the English file gives no text for, so that a choice always has a key a language file can translate.

`zstr_known(key)` tells whether a key has an English text and `zstr_english(key)` returns that text, or null. `zstr_count` and `zstr_key_at(index)` list the keys with an English text, sorted. That list is what `zohar --strings` prints as a starting file for a new translation: every key with its English text, as a valid language file.

## Lookup and placeholders

`zstr_get(key)` returns the text in the chosen language, else the English text, else the key itself. Returning the key for an unknown key is deliberate. A missing registration then shows up on screen as a readable key instead of an empty label, and the program never crashes on a lookup.

Texts can hold placeholders `{1}` to `{9}`. `zstr_format(out, size, key, args, count)` takes the text of `zstr_get` and replaces each `{N}` with `args[N - 1]`. `{{` and `}}` stand for one brace. A placeholder without an argument stays as it is. The function returns the length of the whole result and writes as much as fits into `out`, always ended by a zero byte, as `snprintf` does.

Placeholders carry numbers and names into a sentence without fixing their order, which languages need: "{1} of {2} files" may become "{2} 個のファイルのうち {1}". A translation must use exactly the same set of placeholders as the English text, in any order, or it is refused and the English text is shown. A language file can therefore never make the program show the wrong value, or drop one, or read past the arguments it was given.

The check needs the English text. A translation whose English text is not registered yet when the language loads, such as the description of an option registered later, is checked on its first use. It is checked again when `zstr_add` changes the English text later.

## Languages

`zstr_load_file(code, path, problem, user)` reads a language file and makes it the chosen language under `code`, such as `es`. `zstr_load_text` does the same from memory. Strings that cannot be used are reported through the `problem` function and left out. On a syntax error nothing changes and the call returns `Z_ERROR_FORMAT`, and a file that cannot be read returns `Z_ERROR_NOT_FOUND`. `zstr_use_english` returns to English, and `zstr_language` gives the code of the chosen language, `en` for English.

A load that succeeds replaces the chosen language with the new one, including the strings it left out. Those fall back to English, never to the language chosen before. Languages are never freed: a text returned earlier stays valid for the life of the process, whatever language is chosen later, and copied English texts are kept in a list that only grows. The store itself is never destroyed, so a text may be looked up even during static destruction.

### How the program chooses a language

The program looks for language files named `CODE.toml` in two folders: `lang/` in the user's config folder and `lang/` beside the program. When both hold a file of the same code, the user's file wins, so a user can improve a shipped translation without touching the installation. When no language file is found the interface is the built-in English, and the log says `interface language en (built in)`. When the folder `lang/` beside the program does not exist, the log warns that the program's files are incomplete. The project ships the English file `app/lang/en.toml` and a Spanish file, `app/lang/es.toml`, which the build copies beside the program. An `en.toml` in either folder replaces the built-in English texts by key, as any language file does, so the English words can be changed without a build.

The setting `ui.language` names a code, `en` for English, or `auto`. With `auto` the program asks the system for the user's preferred languages (`zp_preferred_languages`, see [platform](platform.md)) and takes the first one that has a file, trying each with its region and then without it: `es_MX`, then `es`. A code without a file falls back to English with a warning in the log. The program follows the setting while it runs, so a change on the settings page takes effect at once. This logic lives in `app/ui_strings.cpp`.

The built-in fonts of the launcher and of the debug panels have the Latin letters with accents only. For a language in another script, `ui.font` gives the panels in a game a font file with its letters. The launcher and the settings page keep their own fonts. `zstr` supplies no fonts.

## The language file format

A language file is TOML in UTF-8, with or without a byte order mark. Each string is a line `"key" = "text"`, or a key inside a table whose dotted name makes the prefix. The key `language.name` gives the language's own name, shown in the language choice, and `zstr_file_language_name(path, out, size)` reads it without loading the file.

```toml
"language.name" = "Español"
"launcher.play" = "Jugar"

[launcher.game]
resume = "Reanudar"
```

## Problems and the check

Each problem found in a file is passed to the caller's `ZstrProblemFunction` with the key (empty for a syntax error), the line (0 when unknown) and an English message.

| Problem | Meaning | Effect |
| --- | --- | --- |
| `ZSTR_PROBLEM_SYNTAX` | The file is not TOML, a key given twice included | Nothing of the file is used |
| `ZSTR_PROBLEM_NOT_TEXT` | A value that is not a string, such as a number or an array | The key is skipped |
| `ZSTR_PROBLEM_EMPTY` | An empty text | The key is skipped and shows English |
| `ZSTR_PROBLEM_PLACEHOLDERS` | Other placeholders than the English text's | The key is skipped |
| `ZSTR_PROBLEM_ENCODING` | A text that is not well-formed UTF-8: stray bytes, overlong forms, surrogates or values above U+10FFFF | The key is skipped |
| `ZSTR_PROBLEM_UNKNOWN` | A key the program does not have | Reported by the check only |
| `ZSTR_PROBLEM_MISSING` | A key of the program that the file lacks | Reported by the check only |

`zstr_check_file(path, problem, user)` compares a file with the program's keys without changing anything. It reports every problem a load would report, plus each key the file has that the program does not and each key of the program the file lacks, and returns the number of problems. `zohar --check-language FILE` runs it after registering every string of the program and of every linked game module, prints the problems, and exits with status 1 when there are any. A translator runs it to see what is left to do after a new version adds keys.

## Rules

- Every function takes the store's mutex and may be called from any thread.
- A returned text stays valid for the life of the process.
- `zstr` translates the program's interface only. It has no plural forms and no formatting of numbers or dates: the caller formats values and passes them as texts.

## How it is checked

Unit tests check lookup and fallback, formatting with placeholders and small buffers, both ways of adding English texts, loading with each kind of bad string, the late placeholder check and the full check of a file. An automated check runs `--check-language` on the shipped Spanish file, so it must have a text for every key of the program and no key the program lacks ([automated checks](../guide/checks.md)).
