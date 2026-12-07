# Menus

Episode III has several kinds of menu and screen in its main program: the field main menu with its pages, the shop screen, the Database and Segment File screens, the U.M.N. scene list, the save, load and options screens, the message windows, talk balloons and choice boxes that scripts open, the battle result screen, the Data mode with its narrated episode summaries, and the full-screen picture screens. The battle has its own interface in overlay 2, the title screen lives in overlay 1, and the HaKox puzzle game runs in overlay 4. This page explains how the menus and screens are entered and run, how messages and fonts work, and what the module changes.

The menu code is game code of Episode III in `games/x3/src/main` (and `games/x3/src/ov04` for HaKox). It draws through the font module and the 2D drawing layer (`port/x3_ui2d.c`) on the render services ([rendering](../base/render.md)), and it reads the pad through the game's controller module on the base's logical pads ([input](../base/input.md)).

[← Back to Episode III](README.md)

## How the menus are entered

The field step (`src/main/gameScene.c`) checks the pad once per frame when the player has control (`modelFlags` bit `0x400000`, `player.mode == 0`) and no script, transition or start-menu flag (`0x4800`) holds the scene.

- **The main menu.** Pressing Triangle saves the camera slots (`x3_cameraCaptureOrRestoreSlots(1)`), pauses the sound driver (`x3_soundDriverSetOutputMode(1)`) and voice slot 1 (`x3_soundSlotSetLevelIfStill(1, 1)`), and calls `x3_mainMenuRun` with bit 0 set when the player controls an E.S. unit. When the menu closes, the camera and sound come back.
- **Terminals and save points.** Stepping into a terminal (`src/main/terminalObject.c`) plays sound `0x19` (a save point, row 0, also heals party HP and EP). Pressing Circle opens the screen for that terminal's row: row 0 runs the save screen (`x3_saveScreenRun(0)`), row 1 opens the U.M.N. scene list (`x3_sceneListRun`), and row 3 opens a shop (`x3_shopOpenGuarded`). Save points and shops save and restore the camera and sound around the screen.
- **Scripts.** Place scripts open the main menu through `OpenMenu` and shops through `OpenShop` (`src/main/partyNatives.c`), launch the HaKox puzzle game through `minigame` (`src/main/sbRuntimeNatives.c`), and open talk windows, balloons, choice boxes and event conversations through the `talk` and `extalk` native modules (`src/main/messageRuntime.c`).
- **Title screen.** Overlay 1 (`src/ov01/title.c`) opens the new-game Episode II bonus check (`x3_saveScreenRun(2)`), the load screen (`x3_saveScreenRun(1)`), Data mode (`x3_dataModeRun`), and the `OPTIONS` screen added by the module (`x3_saveScreenOptionsRun`).

## The main menu

`x3_mainMenuRun` (`src/main/mainMenu.c`) switches the frame length to one display field (`x3_gVsyncsPerFrame = 1`), initializes the menu memory pool in `X3_WIN_MENU_POOL`, and calls `x3_mainMenuScreenOpen`. The menu refuses to open when roster 0 has no members. Its state lives in a single `MainMenu` block (`gMainMenu`) drawn over a floating shard field (`shardField.c`), with two rosters: roster 0 for characters (up to 7 entries) and roster 1 for E.S. units (up to 4 entries).

The menu is organized into eleven pages (`MAIN_MENU_PAGE_COUNT`), where entry `n` of the main list opens page `n + 1`:

| Page | Constant | What it handles |
| --- | --- | --- |
| 0 | `MAIN_MENU_PAGE_MAIN` | Top command list, roster bars and return-to-field confirmation |
| 1 | `MAIN_MENU_PAGE_ITEM` | Category 0 consumable items and held key items (category 8) |
| 2 | `MAIN_MENU_PAGE_ETHER` | Field ether casting and target selection |
| 3 | `MAIN_MENU_PAGE_SKILL_BOARD` | 3D skill-board camera (`CameraActor`) and node learning |
| 4 | `MAIN_MENU_PAGE_EQUIP` | Character equipment and E.S. parts with `BattleStats` preview |
| 5 | `MAIN_MENU_PAGE_STATUS` | Character and E.S. stat and command lists |
| 6 | `MAIN_MENU_PAGE_ROSTER_ORDER` | Active party order and leader swapping |
| 7 | `MAIN_MENU_PAGE_SEGMENT_FILE` | Segment Address doors (`src/main/segmentFile.c`) |
| 8 | `MAIN_MENU_PAGE_DATABASE` | In-game encyclopedia (`src/main/databaseScreen.c`) |
| 9 | `MAIN_MENU_PAGE_OPTIONS` | Game options and the program's settings tabs |
| 10 | `MAIN_MENU_PAGE_PROMPT` | Yes/No prompt (used for U.M.N. scene return when `LOOP_FLAG_SCENE_RETURN` is set) |

Each list on a page is a `PagedTable` (`src/main/pagedTable.c`) with its own cursor, page size, navigation options, disabled/dimmed entry flags, and highlight animation. Only `gMainMenu->activeRecord` receives pad input on a given frame. When enough pool memory is free (`MAIN_MENU_CONTROL_SYNOPSIS`), pressing L2 or R2 on the main page opens the synopsis viewer (`x3_synopsisViewer`).

On exit, `x3_mainMenuRun` restores the frame length, resets the menu pool, and runs follow-up actions recorded in `x3_gMainMenuExitActions`: bit 1 reloads party resources (`x3_partyResourcesUpdate`) after roster or equipment changes, and bit 2 restores the saved field state when returning from a U.M.N. replay (`x3_sceneReturnRestore`).

## Shops, Database, Segment File and U.M.N.

- **Shops** (`src/main/shopScreen.c`). `x3_shopScreenInit` reads `mnu\shop\NN.shp` into a `0x214`-byte `ShopTable` (25 shop tables, also editable as CSV through [data tables](tables.md#the-shops)) and copies the seen-item bit rows (`gShopSeenItems`). The screen moves between its top command menu, buy and sell lists (browsing, quantity selection up to 99 or 10 for item 56, and Yes/No confirmation), and an equipment comparison panel that previews stat changes across party members.
- **Database** (`src/main/databaseScreen.c`). Opened as page 8 of the main menu, it runs a four-state machine with `update` and `draw` callbacks: top choice, category list, entry list, and entry viewer (with cross-entry link navigation). Entry unlock tiers are kept as bit flags in `gDatabaseEntryFlags` (set by scripts through the `database` native module), and setting bit 0 of entry 0 shows a centred completion `NoticeBox`.
- **Segment File** (`src/main/segmentFile.c`). Opened as page 7 when unlocked (`unlockFlags` bit 0), it tracks the 15 Segment Address doors (whether each door has been reached and whether the party owns its decoder and prize) using three sliding door frames (`PlaneObject`) and the `seg` script native module.
- **U.M.N. scene list** (`src/main/sceneList.c`). Opened from U.M.N. terminals, it lists revisit destinations and streams their 128 x 112 JPEG preview thumbnails (`mnu\umn\N.jpg`) asynchronously into runtime images (`x3_picture_image`), with a confirmation prompt before entering a temporary replay scene.

## Options and settings tabs

The module embeds the program's own settings ([settings](../base/settings.md)) directly into the game's Options interface (`port/x3_options_tabs.c`), in two places:

- **Main menu Options page** (`MAIN_MENU_PAGE_OPTIONS` in `src/main/mainMenu.c`).
- **Title screen `OPTIONS`** (`src/ov01/title.c`, which adds a fourth row on the title menu and opens `x3_saveScreenOptionsRun` in `src/main/saveScreen.c` as `SAVE_SCREEN_MODE_OPTIONS`, reusing the save screen's shard backdrop, help line and key guide without reading or writing any save file).

Both open the same five-tab bar from `zohar/zsettings_page.h`: `Game`, `Display`, `Graphics`, `Audio`, and `Gameplay`. L1 and R1 switch tabs. On the `Game` tab, the original options list controls audio output (stereo or mono), subtitles, vibration, cursor memory, screen adjustment (`x3_monitorSetupRun`), and reset to defaults through `x3_optionsEntryStep`. Those system options are mirrored to and from the program's settings (`game.x3.system.*` in `port/x3_options.c`). On the four program tabs, `x3_options_tabs.c` draws a two-column list matching the game's style (up to 10 rows per page), wraps each option's help text into 3-line pages for the help line, and adds a Square key-guide hint when an option's help spans more than one page.

## Message windows, balloons and talk

The message system (`src/main/messageRuntime.c`, `textStep.c`, `selectBox.c`, `windowFrame.c`) keeps its state in `x3_gMessageBlock` and exposes two script native modules:

| Native module | Calls | What they control |
| --- | --- | --- |
| `extalk` | `Msg`, `Exit`, `MsgWait`, `KeyWait`, `NpclenGet`, `HearReserve`, `ScaleReserve` | Up to 24 3D-projected NPC talk balloons (`TalkBalloon` slots), distance checks, hearing radius and scale |
| `talk` | `Msg`, `Think`, `Sys`, `Sel`, `SelResult`, `PosReserve`, `EvtMsg`, `EvtScr`, `EvtEnd`, `DebSlot`, `Slot` | Field talk, thought and system windows, choice boxes, event conversations with portraits and full-screen event pictures, and debug selectors |

Every text window and balloon is driven by a `TextStep` (`src/main/textStep.c`). Bit 0 of `textFlags` selects the balloon path (3D anchor projected onto the screen with a speech tail and camera-distance sort key) rather than the screen window path (dialogue band, animated window box for `0x80`, or darkening fade layer for `0x40`). `TextStep` lays out lines, binds `<k` keyword labels (`keywordLabelBind`), expands inline button tags (`<○>`, `<×>`, `<L1>` and the rest) into atlas sprites (`windowFrame.c`), steps character reveal, and draws the blinking page cursor when a page finishes.

A choice menu (`SelectBox` in `src/main/selectBox.c`) splits a script string on newlines, centres the box on `(256, 224)`, and displays up to 5 visible rows at 27 pixels per row. Event conversations use two event window slots (`eventWindow[0]` and `eventWindow[1]`), each paired with a `facePicture` portrait, plus an `EventPictureFade` for full-screen event stills (`EvtScr`). On the field, the player can toggle the message mode and a fading mode label appears at the lower right (`x3_messageModeLabelDraw`).

## Battle results, Data mode and full-screen screens

- **Battle result screen** (`src/main/battleResultScreen.c`). Allocates `BattleResultBlock`, displays active and reserve roster rows, drains earned experience, skill points, money and battle bonuses, announces level-ups and newly learned commands, lists dropped items, and shows total play time at the top right.
- **Data mode** (`src/main/dataMode.c`). Loads the state key table (`0x0900000A`) and opens the load screen (`x3_saveScreenRun(1)`) to read story progress and unlock flags. Its four-entry menu opens Memory Code (chapter, event and scene lists that replay unlocked cut scenes through `x3_Game`, with swimsuit costume toggle when unlocked), the Model Viewer (`src/main/modelViewer.c`), and the narrated episode summaries (`x3_narrEvPlayEpisode`).
- **Narrated episode summaries** (`src/main/NarrEv.c`). Plays scripted slide shows (`mnu/pse/episode1.txt`, `episode2.txt`, and related scripts in `x3_gNarrEvScriptList`) made of 512 x 448 JPEG cuts (up to four fading pictures per cut), a 136 x 90 TIM2 logo (`logo_ep1.tm2`, `logo_ep2.tm2`), ADX narration on sound slot 0, and line-by-line text. The file also holds the developer cat-picture test (`x3_narrEvCatPictureTest`).
- **Game over, intermission, disc change and synopsis** (`src/main/game_movie.c`). All four decode 512 x 448 JPEG pictures into a runtime image (`x3_DrawImage`) with black sides on wider displays (`x3_picture_black_sides`).
  - Game over (`x3_gameOverScreen`) decodes `mnu\xx\gameov1.jpg`, crossfades from the captured frame (`x3_DrawBack`), waits at least 121 frames for Start or Circle, and fades out.
  - Intermission (`x3_intermissionScreenRun`) decodes `mnu\intm\NN.jpg`, prints prompts from `mnu\xx\discchg.txd`, opens `x3_saveScreenRun(4)` on Circle or confirms continuing without saving on Cross (with ADX prompts on slot 1), and calls `x3_discChangeScreenRun(2)` at story progress `0xF0`.
  - Disc change (`x3_discChangeScreenRun`) unpacks the JPEG and ADX voice clips inside `mnu\diskchg.bin` and waits for the requested disc (skipped immediately when the mounted packs already contain it).
  - Synopsis (`x3_synopsisLoad`, `x3_synopsisShow`, `x3_GameSynopsisCrossfadeWait`, `x3_synopsisViewer`) picks an image from the 79-row `x3_gSynopsisStepTable` by story progress, decodes `mnu\syno\NNN.jpg`, blends `mnu\xx\syno.png` into it, and displays the heading and summary text from `mnu\xx\synopsis.txd`.
- **Screen adjustment** (`src/main/screenMonitor.c`). `x3_monitorSetupRun` reads `mnu\monitor.bin` and lets the player adjust X and Y offsets within ±20 steps and brightness within `-64..63`, storing the offsets in `monitorScreenOffset` and the game's system settings while stepping through `x3_menuStepLoopFrameBegin` and its peers so high frame rates redraw smoothly. `x3_monitorSetupDraw` decodes the inline XTX icon texture and GIF packet inside `mnu\monitor.bin` through `x3_draw` (substituting Xbox button icons from the menu atlas when Xbox symbols are active) before printing its five text labels.
- **Save and load screens** (`src/main/saveScreen.c`). Run through `x3_saveScreenRun` for saving (mode 0), loading (mode 1), new-game Episode II clear-data check (mode 2), intermission saving (mode 4), and title options (mode 5), backed by the base's save stores ([saves](../base/saves.md), `port/x3_saves.c`, `port/x3_save_card.c`).

## HaKox puzzle game (overlay 4)

The HaKox mini-game lives in overlay 4 (`games/x3/src/ov04/`), entered from scripts via the `minigame` native (`x3_minigameRun` in `src/main/gameLoop.c`, which loads overlay 4, runs `x3_minigameMainLoop`, and reloads overlay 2 afterwards).

`x3_minigameStart` initializes a dedicated memory pool at `0x00E00000` (`0x01200000` bytes), switches sound to layout mode 3 (`x3_soundLayoutModeSelect(3)`), and loads its resources from `mg1\`: localized text (`mg1\xx\Message.Dat`), 2D textures (`mg1\xx\Picture.xtx`), stage definitions (`mg1\com\Stage\World.Dat`), 3D block, gimmick, symbol and background models, and its sound banks (`MINI_SYS.dap` plus per-character voice banks `MINI_*.dat`).

Its main loop (`src/ov04/minigame_main.c`) drives a screen-mode state machine covering the title, main menu, stage groups and stages, stage ready and play, pause and results, character select, options, help pages, and the board editor (with editor menus, tools, title entry and passwords). All 2D menus and HUD sprites draw through a placed-record table (`src/ov04/transform_pool.c`). HaKox also supports Xbox button symbols on its gimmick blocks (`gimic01.txy` to `gimic04.txy`), replacing each console symbol with its painted Xbox letter while keeping the block's original colours ([button symbols](button-symbols.md#the-puzzle-game)).

## Fonts, help line, key guide and 2D drawing

- **Font module** (`src/main/xgl_font.c`, `port/x3_font.c`). Queues EUC-JP text with binary control codes, `$name` inline commands (`$col`, `$bg`, `$shadow`, `$alpha`, `$zoom`, `$prop`, `$han`, `$ruby`, `$init` and others), and callback codes (`FONT_OP_CALLBACK`, expanded in place from `%buttonN` by `x3_xglFontExpandButtonEscapes` and `\b` by `x3_captionTableRelocate`). `x3_font_glyph_sheet` and `x3_font_mark_sheet` build RGBA glyph and mark sheets directly from the loaded `mnu\us\font1.bin` bytes and upload them via `zr_image_update_twin`, so texture dumping and PNG texture replacement apply cleanly while `xgl_font.c` draws glyphs through `x3_ui2d.c`.
- **2D primitives and state** (`src/main/fontQueue.c`, `port/x3_ui2d.c`). Menu panels, bevel frames, ruled lines, highlight bars and gauges go through `fontQueue.c` into `x3_ui2d.c`, which tracks blend, test, depth-write, scissor, texture, palette, target page and colour state on the render services.
- **Help line and key guide** (`src/main/helpLine.c`, `src/main/keyGuide.c`, `src/main/menuStatusWindows.c`). `helpLine.c` draws the bottom description band, slides in its corner glyph and scissors the text reveal left to right, and horizontally scrolls descriptions wider than 480 pixels. `keyGuide.c` right-aligns button glyphs and labels, crossfades changed entries while keeping shared prefixes steady, and scrolls guides wider than 493 pixels. `menuStatusWindows.c` draws the top-left help bar (`x3_helpBarDraw`), status cards, skill-board node lists and icon captions.

## What the module changes

- **Wide-picture anchors.** Interface elements set their `ZR_ANCHOR_*` before drawing (`x3_frame_anchor_set`, read by `x3_ui2d.c` and the font module) so a wider picture places edge-aligned HUD and menu chrome cleanly while keeping centred panels together:
  - *Spanning edge to edge (`ZR_ANCHOR_SPAN` / `ZR_ANCHOR_FILL`):* the help line's dark band and faded strip (`helpLine.c`), full-width menu bars and full-screen dim sprites (`fontQueue.c`), pause and game-over fades (`game_movie.c`), and title bars (`ov01/title.c`).
  - *Left edge (`ZR_ANCHOR_LEFT`):* the help line text and corner glyph (`helpLine.c`), the top-left help bar (`menuStatusWindows.c`), the Data mode title box (`dataMode.c`), left-side window boxes (`textStep.c`), the battle HUD's turn order, E.S. EN gauge, command list, hit readout and caption box (`hudSequence.c`, `hudPanels.c`), and HaKox's left HUD placed records (`ov04/transform_pool.c`, slots 102 to 104 and 107 to 116).
  - *Right edge (`ZR_ANCHOR_RIGHT`):* the key guide (`keyGuide.c`), the main menu's page counter tabs (`mainMenu.c`), the battle result play-time panel (`battleResultScreen.c`), the field message-mode label (`messageRuntime.c`), the battle HUD's counter box, party slot panels and action banner (`hudSequence.c`, `hudBanner.c`), and HaKox's right HUD placed records (`ov04/transform_pool.c`, slots 106 and 117 to 125).
  - *Centred with black sides:* full-screen JPEG screens (game over, intermission, disc change, synopsis) draw at 512 x 448 in the middle with `x3_picture_black_sides`.
- **Settings tabs in Options and Title OPTIONS.** Both the main menu's Options page and the added Title `OPTIONS` screen expose the program's settings tabs (`port/x3_options_tabs.c`) and sync the game's system options with `port/x3_options.c`.
- **Button symbols.** Atlas button cells, font button glyphs and button words switch dynamically between console and Xbox sets ([button symbols](button-symbols.md)).
- **Between logic frames.** At frame rates above the game's native cadence, `src/main/step_loop.c` (`x3_StepShownMoved`, `x3_StepShownPut`, `x3_StepShownTake`) interpolates tracked menu and HUD positions, alphas and counters between logic frames and audits that logical state is always restored before the next tick ([the step service](../base/runtime.md#the-step-service)).
- **Mod text and tables.** Menu strings, Database entries, narrations, captions, HaKox messages and shop stock are read from the game files and replaced by mods through [text tables](text.md) and [data tables](tables.md).

## Where the code is

| Path | What it holds |
| --- | --- |
| `src/main/mainMenu.c`, `pagedTable.c`, `menuStatusWindows.c` | Field main menu, paged lists, status cards and help bar |
| `src/main/shopScreen.c`, `databaseScreen.c`, `segmentFile.c`, `sceneList.c` | Shop, Database, Segment File and U.M.N. scene list screens |
| `src/main/battleResultScreen.c`, `dataMode.c`, `NarrEv.c` | Battle results, Data mode and narrated episode summaries |
| `src/main/saveScreen.c`, `game_movie.c`, `screenMonitor.c` | Save/load/options screen, full-screen JPEG screens and screen adjustment |
| `src/main/messageRuntime.c`, `textStep.c`, `selectBox.c`, `windowFrame.c` | Talk balloons, message windows, choice boxes and event portraits |
| `src/main/xgl_font.c`, `fontQueue.c`, `helpLine.c`, `keyGuide.c`, `step_loop.c` | Font queue, 2D primitives, help line, key guide and between-frame stepping |
| `src/ov04/minigame_main.c`, `menus.c`, `hud.c`, `transform_pool.c` | HaKox puzzle game loop, menus, HUD and anchored placed records |
| `port/x3_ui2d.c`, `x3_font.c`, `x3_options.c`, `x3_options_tabs.c`, `x3_symbols.c` | 2D render bridge, font sheets, settings sync, Options tabs and button symbols |

## How it is checked

`tests/test_x3_symbols.c` checks button-symbol rewriting across menu texts, text-step reveals, font glyphs and atlas cells ([button symbols](button-symbols.md#checks)). `tests/test_x3_text_forms.cpp` and `tests/test_x3_table_forms.cpp` check the round trip of menu, Database, narration, HaKox and shop tables ([text](text.md#how-it-is-checked), [data tables](tables.md)). The step audit in `src/main/step_loop.c` checks menu pose consistency at higher frame rates, and automated runs exercise the menus, options tabs, shops and full-screen transitions directly.
