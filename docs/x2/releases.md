# Releases

Episode II came out on several two-disc releases, and each release runs a program of its own (see [disc conversion](conversion.md#identification) for the list). The module's code plays two of them: the North American release (`SLUS-20892` / `SLUS-21133`, program `SLUS-20892`) and the Japanese release (`SLPS-25368` / `SLPS-25369`, program `SLPS-25368`). There is one game code for both. Where the Japanese program does something else, the code asks which release the data are of and takes the Japanese path there; everything else is shared. A disc of another release is converted, and the game does not start from it unless the program is started with `--start-unsupported`.

[← Back to Episode II](README.md)

## How the code knows the release

The converter writes the label of the disc's program into the common pack's manifest (`main.zpk`). When a session starts, the program reads it (`ZGameConverter.data_identity`) and hands it to the game as `ZGameRunArgs.program`. `x2_release_set` (`games/x2/port/x2_release.c`) keeps whether that label is `SLPS-25368`, once, before the game's own start-up, and `x2_release_is_japanese()` (`games/x2/include/x2_release.h`) gives it to the code from then on. The value does not change while a session runs. Data without a program label, and data of the North American program, take the North American behaviour.

The converter's list of the programs the code plays is `kPlayedPrograms` (`games/x2/convert/x2_convert.h`). The launcher, `zconv identify` and a session's start take "supported" from it.

## Text and fonts

With the Japanese data, dialogue, place scripts, battle data (`yamamoto\batdat.bin`), menu graphics, cut-scene captions and movie captions come from the disc in Japanese (EUC-JP). The strings held by the module's program text tables (`games/x2/text/main.en.txt`, `ov02.en.txt`) remain English, as in Episode I.

The Japanese disc stores its fonts at `font0.bin` and `font1.bin` (`font0.us` and `font1.us` on the North American discs). Each Japanese font file is `0x6E300` bytes (168 proportional width-span pairs, proportional glyphs starting at cell row 18, small glyph strips at rows 30 and 31 of sheet 0, four 2-bit glyph planes). The converter (`games/x2/convert/x2_convert.cpp`, `x2_modding.cpp`) detects the Japanese layout by file size and builds the same font twin format. `games/x2/src/main/xgl_font.c` selects `font0.bin` / `font1.bin`, reads the 168-entry width table, maps full EUC-JP lead/trail pairs (`0xA1..0xFE`) across all four glyph sheets (`attributes & 3`), and uses the Japanese program's proportional glyph index and kerning rules.

## Differences the code follows

| Where | North American program | Japanese program |
| --- | --- | --- |
| Localized paths (`res_get_path.c`, `cfePlugIn.c`, `game_movie.c`, `save_screen.c`, `xgl_font.c`) | `.us` suffixes and `en\` subfolders (`font0.us`, `font1.us`, `movie\en\*.txt`, `cfe\en\*`, `menu\en\carddata.bin`) | Base paths without `.us` or `en\` (`font0.bin`, `font1.bin`, `movie\*.txt`, `cfe\*`, `menu\carddata.bin`) |
| Script strings (`src/ov01/sb_vm.c`, `sb_natives.c`) | Localized strings loaded from separate `.sbl` libraries (`cf\en\scNNNN.sbl`, `model\map\en\*.sbl`) | Strings live inline inside each `.sb` image; `.sbl` loading is skipped |
| Battle data (`src/ov01/data_file_load.c`, `convert/x2_tables.cpp`) | `yamamoto\batdat.us` | `yamamoto\batdat.bin`, decoded and edited as EUC-JP in `zmod` |
| Captions option (`save_party_init.c`, `save_screen.c`, `menu_scene.c`, `game_movie.c`) | `caption_all` uses values `{0, 2}` (English captions on) | `caption_all` uses values `{0, 1}` (Japanese captions on) |
| Confirm / cancel buttons (`ytachi_test.c`, menu input) | Cross confirms, Circle cancels | Circle confirms, Cross cancels |
| Memory card families (`xgl_mc_request.c`, `port/x2_saves.c`) | `/BASLUS-20892Xeno2`, Episode I check `/BASLUS-20469Xeno` | `/BISLPS-25368Xeno2`, Episode I check `/BISLPS-29002Xeno` (`x1/saves-SLPS-29002`) |
| Button symbols (`port/x2_symbols.c`) | Swaps Xbox button icons in `font1.us` and `menu\en\*` sheets | Swaps Xbox button icons in `font1.bin` and `menu\*` sheets |

## Saves

Saves are kept by program ([saves](saves.md)): those of the Japanese data live in `x2/saves-SLPS-25368` under the user data folder, apart from the North American saves. New-game clear-data checks look in Episode I's Japanese save folder (`x1/saves-SLPS-29002`).

## How it is checked

`test_game_convert` converts synthetic Japanese discs (`SLPS-25368` and `SLPS-25369`) and checks that they are supported while other unported releases (such as `SLES-82034`) are refused without `--start-unsupported`. Live runs of converted Japanese discs verify the title screen, opening FMV captions, cut-scene captions, field dialogue, active E.S. and character battles, options and controller help (including `--set input.button_symbols=xbox`), save/load screens, `zmod` table extraction from `yamamoto\batdat.bin`, and a 20-scene plus 5-battle sweep across both discs with zero graphics errors, script faults or hangs.
