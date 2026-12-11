# Terminal, mail and database

The U.M.N. terminal is the in-game network of Episode I, opened from the main menu. It offers four services: the mail (read mail, answer it, take attachments), a database (the enemies the party has met and analysed, and keyword pages about the story), a simulator, called EVS in the game, which replays places the party has visited, and the list of installed plug-ins, which unlock the other services. A small guide character talks to the player in short dialogues while the terminal is open.

All these screens live in code overlay 2, a part of the game's program that the console loaded on demand. Overlay 2 also holds the logos and the title screen, and it is not loaded while the player is in the field, where code overlay 1 sits in the same place. So the main program keeps a small part of the terminal itself: the functions that fill the database records from overlay 1's tables, swap the overlays and give control back to the menu. The terminal's state is kept in the save block, so it travels with each save.

[← Back to the index](README.md)

## How the game enters and leaves

The top level of the main menu has a terminal command. `x1_MainMenu` dispatches the level `MENU_LEVEL_UMN` to `x1_UmnInterface` in `games/x1/src/main/window_tex_load.c`, which:

1. fills the database records for the enemy ids 0x22 to 0x3E from overlay 1's unit tables: hit points, weaknesses, rewards and the names of the items they drop
2. loads overlay 2 and runs `x1_UmnMain`
3. loads overlay 1 back and gives the menu its model memory back

When `x1_UmnInterface` returns, the menu goes back to its top level. Inside, `x1_UmnMain` runs one mode per frame (`UMN_MODE_TOP_MENU`, `UMN_MODE_MAIL`, `UMN_MODE_DATA_BASE`, `UMN_MODE_SIMULATION`, `UMN_MODE_PLUGIN`), then the guide's dialogue layer (`x1_UmnInterface2Main`), the task lists and the menu models, until the mode is cleared. The [Menus](menus.md) page describes the main menu.

Scripts reach the mail through two natives of `games/x1/src/main/runtime.c`. `Runtime.mailFlag(int)` acts on one mail, the mail id in the low 24 bits: it marks a mail received, plays the arrival sound and vibrates the pad. `Runtime.mailExec(int)` saves the camera and light state and runs `x1_UmnMailMain`, which loads overlay 2, runs the mail screen alone (`x1_UmnMain2`) and loads overlay 1 back. See [The script machine](script-machine.md) for how natives are called.

### The simulator

When the player picks a simulation, the terminal sets `x1_UmnSimulationNo` and both the terminal and the menu close. The field loop in `games/x1/src/main/game.c` then notes where the player stands (the current event and the actor's position, in the user word and user longs of the game loop state) and jumps to the simulation's field place through `Runtime.jumpCF`, as a story jump would. The list of simulations grows with the story: each entry unlocks from a scenario number, the story position the game derives from its flags.

## What is kept in the save block

| Data | Where | Who reads and writes it |
| --- | --- | --- |
| The mail box: received mail ids in order of arrival | 128 bytes at 0x1025C | `x1_UmnMailBoxSet` |
| The mail data: flags and attachment of each mail id | 256 bytes at 0x10304 | `x1_UmnMailDataGet` |
| Enemies met and enemies analysed, one bit per enemy id | at 0x102E4 and 0x102F4 | `x1_UmnDataBaseMonsterSet` and `x1_UmnDataBaseAnalisisSet` and their checks |
| The plug-in flags | 0x102E2 | The plug-in screen and the top window, which shows the database and simulator options only when their plug-ins are installed (`UMN_TOP_UNLOCK_DATA_BASE`, `UMN_TOP_UNLOCK_SIMULATION`) |

All of it lies inside the terminal's work area at 0x1025C. The fields are listed in [The save block](save-block.md).

## What the game module changes

**Drawing.** The terminal sent its own drawing settings and vertex lists to the console's graphics chip. The game module draws with the 2D interface of the render services and the state those settings meant. The terminal opens with a fade over the picture that was on screen before. On the console that picture was read straight from the screen's back buffer as a texture. Here it is a capture slot of the frame services, `X1_FRAME_CAPTURE_FLIP`, a stored copy of a finished picture that later draws can sample. `x1_UmnMain` fills it with the last picture before the terminal opens, and `umn_interface2.c` draws the fade from it. See [Rendering](rendering.md).

**Pages.** Mail bodies and keyword pages may show pictures behind their text. On the console each picture was decoded into 16-bit texels, pixels of 5 bits per colour channel and 1 bit of alpha. `tya_uml.c` decodes 32-bit pixels into an image of its own and keeps of each channel only the five bits a 16-bit texel had, with the alpha that the console's texture memory gave such a texel, so the pictures look the same. The page text marked a page's parameters by the address of a record. The game module writes the number of a slot in a table instead, and when every slot is in use, the oldest is taken again.

**Hidden characters.** Text that a page marks with `@(` or `@<` stays scrambled until the plug-in that decodes it is installed. The page loader turns each of its characters into a "W" overprinted with a random letter between two font control codes 19, which make the glyph texture repeat inside a small region with a random offset: each glyph samples scattered texels of the font sheet and the letters break into fragments. The render services have no repeating texture region, so the font module (`xgl_font.c`) splits such a glyph into runs of texels that sample one run of the sheet and draws each run as a piece of its own. A frame that starts no logic frame draws the offsets of the last one.

**Work memory.** The page loader used a fixed address of the console's memory as its work area. The game module takes a block of game memory instead, the first time a page is loaded without a work area of its own.

**Bounded overflows.** A page with more marks than its table has slots wrote past the table, and the simulator's information line could run past a 10-byte buffer. The page loader stops at the last slot, and the information line has a buffer that holds the longest line (`UMN_SIM_INFO_TEXT_SIZE`). `Runtime.mailFlag` with a mail id past the save block's table is reported as a script fault and answered with 0, where the console read outside the block. These are part of entry B11 of the defect register (see [Options and the defect register](options-and-defects.md)).

**Text.** The terminal's interface strings come from the game text tables. See [Text](text.md). The pages, the mail list, the keywords, the plug-ins' texts, the mail tree and the guide's dialogues are data tables a mod edits ([data tables](data-tables.md#the-terminal)).

**Debug tools.** The terminal shares overlay 2 with the title, and the game's flag of an open menu does not tell them apart, because the title's load screen sets it too. So `x1_UmnInterface` and `x1_UmnMailMain` mark the terminal's run from just before their load of overlay 2 until just after their load of overlay 1 (`x1_overlay_umn_set_running` in `games/x1/include/x1_overlay.h`). While overlay 2 is current, the "Where am I" sentence of the debug tools, the state line and the problem reports name the U.M.N. terminal when the mark is set and the title screen when it is not. Nothing in the game reads the mark.

## Opening the terminal without playing to it

The game argument `terminal=1` (`--game-arg terminal=1`) opens the terminal at the start of a run. `x1_boot_read_arguments` in `games/x1/port/x1_boot.c` reads it. `terminal=0` is accepted and does nothing, other values are logged and ignored. The steps:

1. The session starts as for `scene=` (see [Automated runs of Episode I](automated-runs.md)). Without a scene, it starts in the field place `cf0210`, the first field of the game, in the state of a new game with the party of the game's battle tests.
2. While the terminal is pending, the field loop looks at the menu buttons from its first frames. The first time the field would accept Triangle, `x1_boot_terminal_menu_due` opens the main menu once without the button and marks the terminal as running.
3. `x1_MainMenu` waits for the menu's reads to finish and changes to `MENU_LEVEL_UMN` at once.
4. When the terminal returns, the mark is cleared and the menu closes straight to the field instead of to its top level.

The game's developer test programs also show the terminal's parts: one runs the mail page and page display tests, another a page display test of its own. See [Debug tools of Episode I](debug-tools.md).

## Known limits

- A mail id past the save block's table is refused with a script fault (entry B11).
- The simulator jumps to a field place like any story jump, so a simulation's field has the limits of that field (see [Field and maps](field.md)).

## How it is checked

A test runs the terminal on the user's converted data, on the game's own threads with the real render step, opened through the terminal entry. It gives the save block the database plug-in and a first enemy, then drives the mail, the database and the plug-in screen with scripted input, and checks the screen states, a mail subject against the data file and the database record. See [Automated checks](../guide/checks.md).

## Where the code is

| Path | What it holds |
| --- | --- |
| `games/x1/src/ov02/tsk_umn_object_task_main.c` | `x1_UmnMain`, `x1_UmnMain2`, the per-frame loop over the modes |
| `games/x1/src/ov02/task_umn_top_win.c` | The top window and the dialogue window records |
| `games/x1/src/ov02/tsk_umn_mail_pas.c` | The mail screens |
| `games/x1/src/ov02/umn_guno_data_base_get.c`, `tya_uml.c` | The enemy database, the page display and the keyword browser |
| `games/x1/src/ov02/tsk_umn_simulation_pas.c`, `tsk_umn_plugin_pas.c` | The simulator list and the plug-in list |
| `games/x1/src/ov02/umn_event_text_symbol_check.c` | The parser of event text tags and the attachment table |
| `games/x1/src/ov02/umn_procurator.c`, `umn_interface2.c` | The guide character and the entry fade |
| `games/x1/src/main/window_tex_load.c` | The parts kept in the main program: entry, mail boxes, database bits |
