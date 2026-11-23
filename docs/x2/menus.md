# Menus

Episode II has several kinds of menu and screen in its main program: the pause menu with its pages, the save and load screens, the configuration screen, the choice menus and message windows that scripts open, and the result screen after a battle. The battle has its own interface in overlay 1 ([battle](battle.md)). This page explains how the main program's menus are entered and run, what the message windows are, and what the module changes.

The menu code is game code of Episode II in `games/x2/src/main`. It draws through the font module and the 2D drawing of the render services, and it reads the pad through the game's controller module on the base's logical pads.

[← Back to the index](README.md)

## How the menus are entered

The field loop checks the pad once per frame when nothing holds the player: no cut scene, no script that holds the player, no ladder step, no encounter. A button press opens one of these.

- **The main menu.** One button runs `x2_menuSceneRunLoop`, the scene of the main menu. Before it opens, the camera's state is saved and the sound is muted. After it closes, the camera and the sound come back. The scene refuses to open when the party has no members.
- **The file menu.** Another button opens `x2_MenuFileMain`, which runs the save and load screens, when the nearest map object is of type 7 or 8.
- **A key check.** The same button with a nearest object of type 9 runs `x2_menuSceneRunKeyCheck`. It sets a pending key check when the progress record holds no map and then runs the main menu scene.

With the setting `saves.save_anywhere` the main menu's lower row gets one more card, Save (`MENU_KIND_SAVE` in `menu_scene.c`), drawn with the save screen's own word and a help line from the game's text table. Choosing it leaves the menu. Once the fade back to the field has ended, the field loop opens the save screen through `x2_GameSaveScreenOpen(1)`. The save and load screens show the automatic save first ([saves](saves.md#the-autosave-row)).

A script can also open menus and choices through the `menu` and `talk` calls ([the script machine](script-machine.md#engine-calls)).

## The main menu scene

The scene is a tree of control slots. Each slot has a state, an enter direction and a leave direction, a list cursor and a page it draws. `x2_menuSceneRunLoop` steps the slots and the menu once per frame until a result is set: 1 leaves, and 2 and 3 reload a sub-scene. Then it runs `menuSceneExit`. On entry, it runs the actors once, copies the frame that the field drew, and sets a bit of the control word that tells the rest of the game a menu is open.

The pages are drawn by their own functions in `menu_scene.c`: the main cards, the items, the ethers, the skills, the commands, the equipment, the key item detail, the configuration page, the map and the party page. `x2_menuModelDraw` draws a character's model into a page. Some pages load data when they open: `x2_menuUmnImageLoad` and `x2_menuUmnImageDecode` load and decode images of the menu, and `x2_menuSkillModelLoadOnce` loads the model that belongs to a skill.

A list on a page is a ListCursor, a buffer of rows with a capacity, a row size and mode flags. `x2_cursorBufferSetOrInit` creates or resets one, and `x2_cursorBuffersRewind` rewinds all of them when a page reopens.

The party's state, its split mode and the roster are kept by `pt_member.c`. `x2_menuSceneRunSplit` runs the scene inside the split that `x2_ptEnterSplit` opens, which compacts the roster.

The battle's calculation functions that the menu needs (using an item, equipping a skill or an accessory) are in overlay 1, and the menu calls them directly ([battle](battle.md)).

## Message windows and talk

A message window is a set of up to five slots (`msg_window_run.c`). A slot has a type that selects its handlers:

| Type | What it is |
| --- | --- |
| 1 | A text slot, which prints text with a moving cursor and a scroll that can ease |
| 2 | A list window |
| 3 | A number entry slot, which shows a time in hours, minutes and seconds or a plain number and lets the player edit it |
| 4 | An item or choice slot |

A slot opens and closes over 12 frames. The time units of the slots are frames of a 30-frame second. A script opens a window with the `talk` calls, and the text arrives as an entry of the place's library ([text](text.md#text-outside-the-tables)). The frame of the talk windows is made of pieces of 32 texels with one of five palettes, and the page cursor is the last piece of the texture, which the converter lists as windows ([disc conversion](conversion.md#texture-windows)).

The text system is the font module: queued text with control codes, positions and zoom tags. Moving text objects (`font_obj.c`) have six slots and eleven textures and use tracks, records with a current pair, a target pair and a step count, so that a label slides to its place. Choice menus and text entries are two record pools in `choice_menu.c`: a choice menu has rows of 24 pixels and opens and closes in four steps. A generic menu list (`xgl_menu.c`) has a position, flags, a current index and up to eight items with their row offsets.

## The screens around a battle and the field

- **The result screen** after a battle (`battle_result.c`) counts up, tallies, summarises and lists entries.
- **The pause screen** (`game_pause_disp.c`) shows a title and two hints, one to skip and one to cancel the pause.
- **The game over screen and the ending** (`game_over.c`) show a decoded 512 by 448 JPEG picture that the game reads into a buffer. On a wider picture the sides stay black (`x2_picture_black_sides`, as for the intermission, the disc change, the synopsis and the screen adjustment page).
- **The chapter-end screen** (`x2_Intermission` in `game_over.c`, reached by the jumps to places 7011, 7039, 8060 and 8070) fades in the chapter's picture from `yajima\im.bin` and asks whether to save: Circle resets the scene for the save screen, Cross asks again whether to go on without saving. The field may have switched the clear at the start of a frame off when it jumps there, and the picture writes no depth, so the question, drawn at the nearest depth with the depth test GREATER, relies on the global fade's sprite, which puts the depth back at its farthest at the end of every frame as the original's does ([the frame](start-up-and-code-overlays.md#the-frame)).
- **The synopsis and the disc change prompts** (`game_disk_change.c`) show the story so far and ask for disc 2 when the story needs it ([files and resources](files-and-resources.md#two-discs-in-one-file-system)).
- **The save, load and configuration screens** are described in [saves](saves.md).

## What the module changes

- **Text through identifiers.** The visible strings of the menus are read from the tables ([text](text.md)).
- **Anchors.** The code of an interface element sets its anchor before it draws, so that a wider picture puts it at the left edge, the right edge or the centre ([start-up](start-up-and-code-overlays.md#the-frame)). The help and label bars run from edge to edge, the help text from the left end and the button hints at the right. The extra and play time panel keeps to the right edge and waits beyond it. The save screen's and the result's banners keep to the left edge. The pages stay together in the middle over the enlarged backdrop.
- **Between logic frames.** At a frame rate above the game's, the menus, the save and load screens, the result screen and the number entry advance by pieces of a frame: the logic runs once per logic frame and every picture draws the panels, cursors, fades and digits on their way from the logic frame before ([the logic frame](start-up-and-code-overlays.md#the-logic-frame), `src/main/step_loop.c`).
- **Pictures from twins.** The menu's pictures are read as windows of texture sets that the converter prepared ([disc conversion](conversion.md#texture-windows)).
- **The card.** The save screens talk to a memory card that is a save store ([saves](saves.md)).

## Where the code is

| Path | What it holds |
| --- | --- |
| `src/main/menu_scene.c` | The main menu scene and its pages |
| `src/main/menu_draw.c`, `menu_selection.c`, `pause_menu_page_uwamono.c` | Drawing helpers, selection rules and a pause menu page that works on the map object records |
| `src/main/save_screen.c` | The save, load and configuration screens |
| `src/main/msg_*.c`, `interp_*.c`, `timecode_*.c`, `talk_*.c` | Message windows, text slots and the talk calls |
| `src/main/choice_menu.c`, `xgl_menu.c`, `font_obj.c` | Choice menus, menu lists and moving text |

## How it is checked

The menus are covered by automated runs that start in a place and by the problem detectors that report a script that waits for a window forever ([automated runs](automated-runs.md), [debug tools](debug-tools.md#detectors)). `tests/test_x2_render.c` draws a picture without depth and a line at the text's depth with the field's clear switched off, with and without a fade, and checks that the line is drawn on every frame. `tests/test_x2_step.c` checks the pieces of the loops.

The screens can be reached for a look: the sale of the shop is K-2 in place 1610, the chapter-end images are the places 7011, 7039, 8060 and 8070, the request for disc 2 is place 8070 with only disc 1 in the data folder, the ending is `scene=7057`, and the game over screen follows a battle started with `defeat=1` ([automated runs](automated-runs.md#starting-a-battle)).
