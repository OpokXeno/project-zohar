# Text

Everything a player reads in the games, the dialogue, the names, the menus and the messages, is extracted as tables you can open in a spreadsheet. You change a line by typing the new text in the last column. A translation is a set of such changes.

[← Back to Modding](README.md)

## The tables

`zmod extract` writes the text into `text/`. Get all of it with the line for your game. The words after the folder name are patterns of game paths, the game files that hold text ([Choosing files with patterns](getting-the-files.md#choosing-files-with-patterns)):

```text
zmod extract --game x1 my-tree text/** data/scene/*.evt
zmod extract --game x2 my-tree text/** cf/en/*.sbl model/map/en/*.sbl movie/en/*.txt yosikawa/*.txd
```

| Table | Episode I | Episode II |
| --- | --- | --- |
| The dialogue of one scene or place | `text/scenes/ST0210.csv` and the others | `text/scenes/sc1010.csv` and the others |
| Menus and the main program | `text/menus.csv` | `text/menus.csv`, `text/menus/MainMenu.csv`, `Tutorial.csv`, `Location.csv` |
| Battle | `text/battle.csv`: names of ethers, techniques, items, enemies, battle messages | `text/battles/<map>.csv`, one table per map: the texts its battles show |
| Others | `text/title-and-terminal.csv`, `card-game.csv`, `casino.csv`, `agws-game.csv`, `sound.csv` | `text/title.csv`, and `text/captions/<movie>.csv`, the captions of each movie |

Some text is in the game data tables instead, beside the numbers it belongs to. In Episode II these are the names and descriptions of items, accessories, ethers, skills, techniques and enemies. In Episode I they are the mails and pages of the terminal (the in-game computer), the place names that the save screen shows for each save point, and the names and descriptions of the event items (`tables/field/event-items.csv`). Those are changed in [Game data tables](tables.md).

## Editing a line

A table has four columns:

```text
id,context,original,text
ST0210:57,KOS-MOS,Target input complete.,Target input complete.
```

| Column | Meaning |
| --- | --- |
| `id` | Which text this is, such as `ST0210:57`, text number 57 of the scene script `ST0210` (the game file `data/scene/ST0210.evt`). Never change it |
| `context` | Who says it, or where it comes from. Only a help for you |
| `original` | The game's text |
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

In Episode I, the name shown above a message window is a separate row, written with the markup `/[label(...)]` described [below](#tags-the-parts-in-braces): `ST0210:40,speaker's name,/[label(Allen)],/[label(Allen)]`. Renaming a speaker in a scene is a change to that one row.

## Using a spreadsheet

The tables are CSV files in UTF-8. In LibreOffice Calc, open the file with the character set UTF-8 and the comma as the separator, and save it again as Text CSV in UTF-8. In Excel, use Data > From Text/CSV with UTF-8, and save as "CSV UTF-8". A text editor works just as well.

- A cell may hold commas, quotes and line breaks. The spreadsheet takes care of the quoting.
- A line break inside a cell is a line break in the game.
- The message windows wrap long lines, so a dialogue line has no length limit. In Episode II's cut-scene lines and captions, write `\n` where a new line starts.

## Tags: the parts in braces

Some texts hold codes in braces. They are instructions for the game's font, not letters, and they must stay as they are:

| You see | What it is |
| --- | --- |
| `{0c 80 80 80}` | A colour change. `0c` is the colour code and the three numbers are red, green and blue in hexadecimal, `80` being the normal colour |
| `{01}`, `{0d 02}` and other `{..}` | Other font codes: position, effects such as a shadow, size. Leave them in place |
| `{{` and `}}` | A real `{` or `}` |
| `{jis}` at the start | A Japanese text that the English font does not draw, which the table shows in Japanese letters. A few texts the developers left in the English data have it. Leave the mark |

Each game also has markup written in words. Keep it too:

| Game | Markup |
| --- | --- |
| Episode I | `/[label(Allen)]` the speaker's name, `/[waitkey(64)]` wait for a button, `/[clear()]`, `/[close()]`, `/[color(0xRRGGBB)]` |
| Episode II | `[Ziggy]` at the start: the speaker; `$zoom13;`, `$col7AF9FB;` and other `$...;` font commands; `\n` a new line in cut-scene lines and captions |
| Both | `%d` and `%s`: a number or a name the game puts in. Keep the same ones, in the same order |

## Limits

- Write only characters the game's font can draw. A letter it lacks is refused with the table and the line: `the font of the game cannot draw the character ☃ (U+2603)`. Accented Latin letters such as é, ñ and ü work in both games. Some signs do not: Episode I's font has no `¿`, for example, and a glyph patch adds it ([Letters the font lacks](#letters-the-font-lacks)).
- Some menu texts have a fixed room in the game, which limits their length. A text that is too long is refused with its size.
- A text cannot be empty where the game's file needs at least one character.

`zmod check` tests every changed row and names each one it refuses, with its line and id. The other rows still apply.

## Translations

A translation is a mod of text tables, plus glyph patches when it needs letters the font lacks. It holds only your texts, no files of the game: the program writes your texts into the game's files when it builds the mod's generated files at the start. To make one:

1. Extract all the text with the commands above.
2. Translate the `text` column of each table.
3. Run `zmod diff`, then `zmod check`, and fix the rows it refuses.

A translation replaces the English text: the game shows one language, and with the mod enabled that is yours. The project's source code, on its repository, holds a sample translation, `tests/data/x1_translation_sample/`: a small complete mod with a README about Episode I's fonts and encoding. The release archive does not include it.

The launcher and settings screens are not game text. They are translated with language files ([Interface strings](../base/strings.md)).

## Letters the font lacks

A glyph patch draws new letters into the font. It is a text file below `text/glyphs/` of the mod. This is the start of one for Episode I:

```text
font data\font1.tex

glyph escape b0
width auto
|   ##############   |
|   #+          +#   |
```

`font` names the font file. `glyph escape b0` names the place of the new letter, `b0`. `width auto` takes the letter's width from the columns you draw on. Then come 24 rows of 20 pixels between bars, where a space is transparent and `.`, `+` and `#` are the grey levels 1 to 3.

In Episode I, `glyph escape` names one of the font's places for extra letters, and a text writes the letter of place `b0` as `{#b0}`. The free places are `ae` to `bf`. Episode II uses `glyph proportional` followed by the number its font gives the letter. The full rules, with the free places of Episode II, are in [Translations of Episode I](../x1/translations.md#fonts-and-glyphs) and [Text of Episode II](../x2/text.md#glyph-patches).

## More detail

[Text tables](../base/text-forms.md) lists every tag and every check. [Translations of Episode I](../x1/translations.md) and [Text of Episode II](../x2/text.md#text-tables) list each game's tables and markup.
