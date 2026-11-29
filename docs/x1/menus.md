# Menus

The menus are the screens of Episode I outside the field and the battle commands. Triangle in the field opens the main menu, with its pages for items, ethers, characters and their status, techniques, skills, the mechs the game calls A.G.W.S., the formation, the U.M.N. terminal and the game's own options. Start opens the pause screen. Circle on a shop symbol opens a shop, and after a battle the settlement screen sums up what the battle gave. The system library of the game also has list menus drawn with a plain debug font, which only the developer tools use.

The menu code lives under `games/x1/src/main` and keeps the structure the game has: each screen is a state machine stepped once per logic frame, windows are records that a print module draws, and the 3D models of the menus (party members, mechs) are tasks of the game's scheduler. What changes in the game module is the layer underneath: drawing goes through the base's 2D services, memory is released when a screen ends, and every visible string comes from the game's text tables. The save and load screen is described in [Saves](saves.md) and the terminal in [Terminal, mail and database](terminal.md).

[← Back to the index](README.md)

## How the menus are entered

The field loop in `src/main/game.c` reads the pad once per logic frame. It looks at the menu buttons only when nothing else holds the player: no conversation, no open window, no script that has taken control, no load in progress. Three buttons lead to menus from there.

- **Triangle** runs `x1_MainMenu`. Before it, `x1_nmlModelSendMenuStart` tells the model library that the menu takes over the screen, and the camera and lights are saved. After it, `x1_nmlModelSendMenuEnd` gives the field its drawing back.
- **Save anywhere.** With the setting `saves.save_anywhere`, the main menu's tenth row, which the original leaves empty (its help line "Save/Load data." is in the game's tables), reads Save. Choosing it leaves the menu as the cancel row does. Three field frames later the field opens the save screen through `x1_GameSaveScreenOpen` (`game.c`), the function that the save symbol and the debug tools' Save anywhere also use. The play time and money panels move down by one row. The row is not there with the setting off. The save and load screens show the automatic save first ([saves](saves.md#the-autosave-entry)).
- **Start** switches the field to the pause mode. Its mode function runs `x1_PauseMenu` (`src/main/game_pause_disp.c`) once per frame until Start is pressed again.
- **Circle** on a save symbol opens the save screen (`x1_MenuFileMain(0)`). On a shop symbol it opens `x1_MenuShopMain` with the shop the symbol names. Scripts open a shop by number through the native `Runtime.enterShop`.

The settlement screen is not entered from the field. It runs inside the battle: the battle's last phase calls `x1_resultProcInit` and `x1_resultProc` (`src/ov01/result.c`), which call `x1_SeisanInit` and `x1_SeisanMain`. The [Battle](battle.md) page describes the phases that lead there.

## The main menu loop

`x1_MainMenu` in `src/main/window_tex_load.c` is a small dispatcher. It first takes a work block from the game's resource memory and starts asynchronous loads of everything the menu needs: the background, the window textures, the fonts and the formation models. While those loads run, the background already animates. When they are done, the loop runs the current level each frame. The level is a number in `x1_MenuWork.menu_state[1]`, and each page sets the next one when it closes.

| Level | Page |
| --- | --- |
| `MENU_LEVEL_TOP` | The top menu: the status windows of the party, the help bar and the command window (`menu_top_command_check.c`) |
| `MENU_LEVEL_ITEM` | Items (`menu_item.c`) |
| `MENU_LEVEL_ETHER` | Ethers and the ether tree (`menu_ether.c`, `ether_tree.c`) |
| `MENU_LEVEL_CHARACTER` | Character status pages (`menu_para_pt_rate_get.c`, `x1_MenuCharactor` with argument 0) |
| `MENU_LEVEL_FORMATION` | Formation (the same function with argument 1) |
| `MENU_LEVEL_AGWS` | The A.G.W.S. screen (`menu_agws_para_set.c`) |
| `MENU_LEVEL_UMN` | The U.M.N. terminal, which loads its own code overlay (see [Terminal, mail and database](terminal.md)) |
| `MENU_LEVEL_SYSTEM` | The game options (`menu_system.c`) |
| `MENU_LEVEL_TEC`, `MENU_LEVEL_SKILL` | Techniques and skills (`menu_tec.c`, `menu_skill.c`) |
| `MENU_LEVEL_QUIT` | Ends the loop |

The levels are declared in `include/main/window_tex_load.h`. The top menu also decides which commands are locked at a given point of the story (`x1_MenuTopCommandCheck`), from the story position that `x1_MenuScenarioNoGet` derives from the story flags.

The item screen has a second role: using a passport item on a minigame symbol makes it return a minigame number. When the menu then closes, `x1_MainMenu` saves the field state, loads the minigame's code overlay (a part of the game's program that the console loaded on demand), runs it and restores the field. Number 15 is the drill game, which needs no code overlay. The [Minigames](minigames.md) page follows that path.

## The other screens

- **The shop** (`menu_shop.c`, `x1_MenuShopMain`) buys, sells and tunes the A.G.W.S. Its prices and discount levels come from the shop tables of the disc and from five discount bytes in the save block.
- **The settlement screen** (`seisan_count_init1.c`) shows the results, raises levels, shows new skills and ethers, lists the items found and ends with a hint.
- **The pause screen** (`game_pause_disp.c`) draws its caption and shade, a credit display and a snapshot mode that takes a still of the scene.
- **The game options** (`menu_system.c`) hold sound output, cursor memory, vibration, the radar, the screen position and a hard disk row. The screen position page (`tya_display_setting.c`) shows a test picture and moves the picture in steps.

Shared helpers live in `menu_1.c`: party and character checks, character names and faces, the item boxes and the money, equipment checks and sorted lists. `menu_model.c` drives the 3D models shown inside the menus. `menu_2.c` holds the natives of the script class `Menu`, through which scripts open menu pages (see [The script machine](script-machine.md)).

## What the game module changes

The menus behave as on the console. The changes are in how they reach the machine.

**Drawing.** On the console, the print module built lists of drawing commands for the console's graphics chip. Here the same print module (`end_print.c`), the gauges (`tya_draw_gauge.c`) and the menu background (`tya_menu_bg_entry.c`) call the 2D interface of the render services at the point where they used to add a command. Pictures whose colours depend on a palette come from `games/x1/port/x1_battle_ui.c`. See [Rendering](rendering.md).

**Typed records.** The menu state, the windows and the panels are named structures (`MenuWork`, `WindowDX`, `MenuShopWorkData`, `SeisanWork`) instead of offsets into raw memory. Window callbacks have the exact type the window record expects.

**Released resources.** The main menu reads its models and pictures into its work block. On the console, the next user of that memory simply overwrote it. The game module keeps a twin for each model and texture set, a counterpart of the game file that the converter decoded ahead of time into a form ready to draw. When the menu ends, `x1_nml_twin_release_range` and `x1_picture_set_release_range` release every twin registered for addresses inside the block, so that no stale twin points into memory the next screen reuses.

**Text by identifier.** Visible strings are cells of the text tables, named by identifiers such as `X1_TEXT_MAIN_CANCEL_TEXT`. See [Text](text.md).

**The screen position.** The screen position page stores its two offsets in the save block and in the display settings, as on the console. A PC window does not move with them: the render services present the whole picture, so the offsets have no visible effect.

**The hard disk row.** The game options keep their hard disk row, dimmed. `src/main/xgl_hdd.c` answers every request as the console did without a hard disk attached.

**The pause snapshot.** The snapshot mode encodes its still behind the end of the work area. The console version aligned that start to a cache line for its hardware encoder. The encoder here runs on the processor, so the snapshot starts at the end of the work area itself.

## Settings and game arguments

The game menus read none of the module's settings. The options they edit (sound output, vibration, cursor memory, radar, screen position) are fields of the save block, where the game keeps them, and travel with each save. The program's own settings page, opened with Escape, is part of the program, not of the game: see [Running the program](../guide/running.md).

Two things of the game module do touch menus:

- The game argument `terminal=1` opens the main menu once on its U.M.N. level, without the button. See [Terminal, mail and database](terminal.md).
- The list menus of the system library (`xgl_menu.c`, the table `x1_menutbl`) are used only by the developer tools, which the setting `game.x1.debug.menus` or the game argument `debug=1` opens. The setting `game.x1.debug.english` shows their labels in English. See [Debug tools of Episode I](debug-tools.md).

## Known limits

These come from the game's own behaviour and are listed in the register of the original's defects (see [Options and the defect register](options-and-defects.md)).

- **Reads in front of a table** (entry A2). A few menu helpers index a table with -1 or an id below its first entry: `MenuFaceEpidGet` and `MenuSortGet` in `menu_1.c`, `subListChange` in `menu_tec.c` and `CharWeaponMain` in `menu_para_pt_rate_get.c`. Each site returns the bytes that lay in front of the table in the console's memory layout, which is what the console shows, and reports the read once.
- **The fourth formation pointer** (entry A11). The main menu creates four pointer tasks for three attack slots. The fourth reads the halfword behind the slots, which is the first technique record. The value there always makes the task remove itself, so the console never shows a fourth pointer. The game module reads the same word from the record that holds it and reports it once.
- **A weapon without a technique** (entry B7). The menu would read the name of the weapon's motion through a missing record, which faulted on the console. The menu shows no motion name.

## How it is checked

Tests drive the main menu pages, the shop, the settlement screen and the list menus with scripted pad input on the user's converted data, and compare the states and values they reach with the data files. See [Automated checks](../guide/checks.md).

## Where the code is

| Path | What it holds |
| --- | --- |
| `games/x1/src/main/window_tex_load.c` | The main menu loop, its loads and teardown, the minigame start |
| `games/x1/src/main/menu_*.c`, `ether_tree.c` | The menu pages and their helpers |
| `games/x1/src/main/seisan_count_init1.c` | The settlement screen |
| `games/x1/src/main/game_pause_disp.c` | The pause screen |
| `games/x1/src/main/end_print.c`, `tya_draw_gauge.c`, `tya_menu_bg_entry.c` | Windows, text, gauges and the menu background |
| `games/x1/src/main/xgl_menu.c` | The list menus of the system library |
