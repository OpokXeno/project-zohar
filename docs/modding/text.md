# Text

Everything a player reads in the games, the dialogue, the names, the menus and the messages, is extracted as tables you can open in a spreadsheet. You change a line by typing the new text in the last column. Translations are made the same way.

[← Back to Modding](README.md)

## The tables

`zmod extract` writes the text into `text/`. Get all of it with:

```text
zmod extract --game x1 my-tree text/** data/scene/*.evt
zmod extract --game x2 my-tree text/** cf/en/*.sbl model/map/en/*.sbl movie/en/*.txt yosikawa/*.txd
```

| Table | Episode I | Episode II |
| --- | --- | --- |
| The dialogue of one scene or place | `text/scenes/ST0210.csv` and the others | `text/scenes/sc1010.csv` and the others |
| Menus and the main program | `text/menus.csv` | `text/menus.csv`, `text/menus/MainMenu.csv`, `Tutorial.csv`, `Location.csv` |
| Battle | `text/battle.csv`: names of ethers, techniques, items, enemies, battle messages | `text/battles/<map>.csv`: what each battle's script shows |
| Others | `text/title-and-terminal.csv`, `card-game.csv`, `casino.csv`, `agws-game.csv`, `sound.csv` | `text/title.csv`, the movie captions in `text/captions/<movie>.csv` |

Some text lives in the game data tables instead, beside the numbers it belongs to: in Episode II the names and descriptions of items, accessories, ethers, skills, techniques and enemies, and in Episode I the terminal's mails and pages, the save points' place names and the event items. Those are changed in [Game data tables](tables.md).

## Editing a line

A table has four columns:

```text
id,context,original,text
ST0210:57,KOS-MOS,Target input complete.,Target input complete.
```

| Column | Meaning |
| --- | --- |
| `id` | Which text this is. Never change it |
| `context` | Who says it, or where it comes from. Only a help for you |
| `original` | The game's own text |
| `text` | The text the game will show. **This is the only column you change** |

To have KOS-MOS answer in Spanish, change the last cell:

```text
ST0210:57,KOS-MOS,Target input complete.,Objetivo introducido.
```

A row whose `text` equals its `original` changes nothing, so you can leave all the other rows as they are. `zmod diff` then puts only the changed rows into the mod:

```text
id,context,original,text
ST0210:57,KOS-MOS,Target input complete.,Objetivo introducido.
```

A speaker's name is a row of its own (`ST0210:40,speaker's name,/[label(Allen)],/[label(Allen)]`), so renaming a speaker in a scene is one row.

## Using a spreadsheet

The tables are CSV files in UTF-8. In LibreOffice Calc, open the file with the character set UTF-8 and the comma as the separator, and save it again as Text CSV in UTF-8. In Excel, use Data > From Text/CSV with UTF-8, and save as "CSV UTF-8". A text editor works just as well.

- A cell may hold commas, quotes and line breaks. The spreadsheet takes care of the quoting.
- A line break inside a cell is a line break in the game.
- The message windows wrap long lines by themselves, so a dialogue line has no length limit.

## Tags: the parts in braces

Some texts hold codes in braces. They are instructions for the game's font, not letters, and they must stay as they are:

| You see | What it is |
| --- | --- |
| `{0c 80 80 80}` | A colour change. `0c` is the colour code and the three numbers are red, green and blue in hexadecimal, `80` being the normal colour |
| `{01}`, `{0d 02}` and other `{..}` | Other font codes: position, effects such as a shadow, size. Leave them in place |
| `{{` and `}}` | A real `{` or `}` |
| `{jis}` at the start | A Japanese text that the English font does not draw, shown here as Japanese. Leave the mark |

Each game also has markup of its own, written in words. Keep it too:

| Game | Markup |
| --- | --- |
| Episode I | `/[label(Allen)]` the speaker's name, `/[waitkey(64)]` wait for a button, `/[clear()]`, `/[close()]`, `/[color(0xRRGGBB)]` |
| Episode II | `[Ziggy]` at the start: the speaker; `$zoom13;`, `$col7AF9FB;` and other `$...;` font commands; `\n` a new line in cut-scene lines and captions |
| Both | `%d` and `%s`: a number or a name the game puts in. Keep the same ones, in the same order |

## Limits

- Write only characters the game's font can draw. A letter it lacks is refused with the table and the line: `the font of the game cannot draw the character ☃ (U+2603)`. Accented Latin letters such as é, ñ and ü work in both games. Some signs do not: Episode I's font has no `¿`, for one, and a glyph patch adds it ([Letters the font lacks](#letters-the-font-lacks)).
- Some menu texts have a fixed room in the game. A text that is too long is refused with its size.
- A text cannot be empty where the game's file needs at least one character.

`zmod check` tests every changed row and names each one it refuses, with its line and id. The other rows still apply.

## Translations

A translation is a mod of text tables, and of glyph patches when it needs letters the font lacks. It contains none of the game's files: the program writes your texts into them when it builds the mod's generated files. To make one:

1. Extract all the text with the commands above.
2. Translate the `text` column of each table.
3. Run `zmod diff`, then `zmod check`, and fix the rows it refuses.

A translation replaces the English text: the program reads one language of the game's tables. The project's sample translation, `tests/data/x1_translation_sample/`, is a small complete mod with a README about Episode I's fonts and encoding.

The launcher and settings screens are not game text. They are translated with language files ([Interface strings](../base/strings.md)).

## Letters the font lacks

A glyph patch draws new letters into the font. It is a text file below `text/glyphs/` of the mod that draws each letter as rows of characters:

```text
font data\font1.tex

glyph escape b0
width auto
|   ##############   |
|   #+          +#   |
```

In Episode I the text then writes that letter as `{#b0}`. Which places of each font are free, and the full form of a patch, are in [Translations of Episode I](../x1/translations.md#fonts-and-glyphs) and [Text of Episode II](../x2/text.md#glyph-patches).

## More detail

[Text tables](../base/text-forms.md) lists every tag and every check. [Translations of Episode I](../x1/translations.md) and [Text of Episode II](../x2/text.md#text-tables) list each game's tables and markup.
