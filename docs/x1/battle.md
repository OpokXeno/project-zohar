# Battle

Battles in Episode I are turn-based. Up to three party members, characters on foot or A.G.W.S. (the walking combat machines of the game), face up to five enemies on a stage. Units act in an order set by their speed. On a party member's turn the player spends action points on attack buttons, ethers (the game's magic), items or a guard, and the enemies act through behaviour programs read from data. The battle ends when one side has no one left standing or the party escapes.

The battle code of Episode I lives in `games/x1/src/ov01`, with its headers in `games/x1/include/ov01`. On the console it was a code overlay: a part of the program loaded into memory only for the length of a battle. In Project Zohar every code overlay is a unit of its own, built as a library and linked whole, and the field calls into it through `X1_OVERLAY_CALL` (see [start-up, the frame and code overlays](start-up-and-code-overlays.md)). The battle unit also holds the battle data getters that the menus read, the battle camera, the battle movie players and the battle's own effect objects.

[← Back to the index](README.md)

## How a battle starts

Every battle runs inside one function, `x1_battleProc` (`src/ov01/entry_first_init.c`), which has its own frame loop and returns when the battle is over. Its caller then reads the result with `x1_battleRetCodeGet`: 1 for a win, 2 for a loss, 3 for an escape. Five callers start battles:

| Caller | File | How |
| --- | --- | --- |
| The field loop | `src/main/game.c` | A field enemy touched the player and filled the encounter record. The field pushes its state, sets the battle mode, runs the battle, then pops its state and tells the scene's script the result (see [field and maps](field.md)) |
| `Runtime.execBattle(stage, set)` | `src/main/runtime.c` | A script starts a battle directly, then the scene's actors and fade are set up again |
| The developers' debug menu | `src/main/game_debug_menu.c` | Its battle row runs the developers' battle test |
| The game argument `battle=` | `src/main/control_entry.c` | `x1_ControlBattleRun`, described below |
| The debug action `x1.battle` | `games/x1/port/x1_debug_actions.c` | A tester starts a battle from the debug panels |

Before a battle starts, the caller sets what it is: the think file (the behaviour data of the map's enemies, see below), the monster set inside it, the stage, the encounter flags and the event flags. On the field, the encounter record says how the enemy was touched. Its flags can give the party a first strike: every member starts with an empty wait count and so acts first, and with one form of contact each member also gets a boost (`x1_calcCfEncount` in `calc.c`).

### The entry sequence

`x1_battleProc` seeds the battle's random generator from the clock, installs the drawing hook of the battle objects, and steps a sequencer of phases (`battleSeq`) once per frame. Each phase does a piece of work and names the next one. Spreading the start over many frames let the console load files in the background while the screen faded, and keeps the same shape here:

```mermaid
flowchart LR
    A[Phase 00: reset systems, studio, lights, camera] --> B[10 to 20: load leader, enemy models, sounds, stage, entry camera]
    B --> C[25, 26: create the party units]
    C --> D[30 to 36: create the enemy units of the set]
    D --> E[40, 45: wait for loads, encounter effect]
    E --> F[50: battleMain every frame until the end]
    F --> G[51 to 70: end message, fade out]
    G --> H[80, 90: settlement screen]
    H --> I[100: end]
```

After the phase of the frame, the battle loop runs the think processes, the battle objects, the actors and the effects, then draws the frame and waits for the next one. A pause flag exists but the pause handler always answers "run", so a battle cannot be paused.

The encounter effect turns the field's last picture while the battle loads (phases 10 to 20) and turns it back for as long as it turned, while a square of the battle grows over it by 16 pixels a logic frame, which takes 32 logic frames to fill the picture. The port's loads end in a few logic frames, so phase 20 waits until the effect has turned for as long as the console's drive took for the same reads (`ENC_LOAD_FRAMES` in `src/ov01/entry_first_init.c`). Behind the effect the entry camera (camera event 4) sweeps over the field while the units appear. On the console their reads outlasted that sweep, so the first turn started from the picture it ended on. Phase 45 waits until the sweep is done (`x1_MCamMoveRunning` in `src/ov01/m_cam.c`), so the turn's camera takes over from the same picture.

## How a turn runs

`x1_battleMain` (`src/ov01/battle_init.c`) runs every frame of phase 50. It calls the battle control (`x1_battleCtrl`, who acts next and what they do), the battle execution (`x1_battleExec`, playing the chosen actions) and the end check (`x1_battleEndChk`).

### Who acts next

Each unit has a wait count, computed from its agility at the end of each of its turns and shortened or lengthened by some status effects (`x1_calcWct` in `calc.c`). When the battle needs the next actor and its action stock is empty, it walks the units of both sides and decrements their wait counts, by one or, three times in ten, by two. Units whose count reaches zero enter the stock, in table order, up to half the fighters still standing and at most four. The battle hands the stock out one unit at a time (`x1_actStockPick`), and the interface shows it as the turn order.

A boost lets a party member take a turn ahead of the stock. Units gather boost points during the battle, every 50 points make one boost (`x1_calcBp`), and the two boost slots of the stock are served before any stocked unit. Enemies can boost too, by a chance in their data.

### Choosing an action

At the start of a unit's turn the battle runs the turn start rules and scripts (`x1_calcTurnStart`, `x1_thinkTurnStartExec`) and moves the camera to the unit. Then:

- A confused or charmed unit acts on its own (`x1_battleCtrlConfusion`, `x1_battleCtrlJunk`).
- An enemy, or any unit flagged for automatic control, runs its attack script in the think machine (`x1_battleCtrlThink`), which picks a command and a target.
- A party member waits for the player (`x1_battleCtrlMan`). The battle interface (`menu.c`) shows the command menu. Each button press spends action points (AP) and queues a command on the unit: an attack, an ether, an item, a guard. A turn's unspent points carry over to the next turn, and certain button sequences make a Tech Attack. The END command closes the turn.

### Playing an action

Queued commands are played by the battle execution's phase machine, which runs the scenario of each action: the caster's motion, the camera, the effect, the hits on each target, the damage numbers and the reactions (`x1_scenarioBatExec` and its phases). The rules of each hit live in `calc.c`: hit and damage, AP and EP (the points ethers cost), boost points, status effects, escape rolls, the experience and money of a win. The units' own commands, one handler per kind (attack, ether, item, guard, move, damage, evade and others), are in `unit_cmd.c`, indexed by `unitCmdTbl`.

When a finished action is applied to its targets (`x1_scenarioBatEnd`), each target's damage script runs. An enemy's damage script receives the attacker and three values of the action in registers 0x8015 to 0x8017: the kind of action, the technique and the item, ether or weapon slot (`UnitDmgInfo` in `cmd.h`). This is how a boss reacts to one particular technique or ether.

### The end of a battle

`x1_battleEndChk` waits until no unit is busy, then declares a loss when no party member stands, a win when no enemy stands (or an escape, when the event flags ask for one), and an escape when the party's escape succeeded. Phase 50 ends and the end message plays. When the screen has faded out, `x1_battleProcEnd` releases the battle's objects, effects, sound banks and files. After a win or an escape the settlement screen then shows the experience, money and items gained and the level-ups (`result.c` hands over to it, see [menus](menus.md)), unless the event flags skip it. Phase 100 ends the loop and `x1_battleProc` returns.

## The think machine

The enemies' behaviour and the battle camera's choreography are programs in a small bytecode that `cmd.c` interprets. A map's think file (`data\yamamoto\think\thinkNNN.bin`) holds up to a hundred monster sets. A monster set (`MonsTblEntry` in `src/ov01/cmd.h`) names its stage, the list of enemies that spawn and the scripts that run at the battle's start, at each turn start and at each turn end. Each spawn entry (`ThinkSpawnEntry`) gives a character, a position, an attack script and a damage script. The camera scripts come from the stage's file and run on the same machine.

The machine runs several think processes at once, each with a program counter and registers, and the battle loop steps them every frame. Commands dispatch through a table of handlers (`cmdTbl`). The battle message window, which think programs open, belongs to the machine too.

## Other parts of the battle unit

| Part | Files | What it does |
| --- | --- | --- |
| Battle objects | `obj.c` | The object tasks of a battle, their work pool and command queues |
| Units | `unit_cmd.c` | The battle units (`unitTbl`) and the handlers of their commands |
| Battle data | `data_unit_org_get.c`, `data_eth_name_get.c` | Getters of the battle data file and its name tables. The main menus read them too |
| Interface | `menu.c` | Status panels, the turn order window, the command menu, cursors |
| Camera | `m_cam.c` | The battle camera |
| Movies | `m_mv.c`, `m_mv2.c` | Battle movies drawn in a rectangle (see [movies](movies.md)) |
| Effect objects | `m_ef.c`, `m_ef_create_*.c`, `m_gs.c` | Hand-written effect pieces, one creator per file (see [effects](effects.md)) |
| Sound | `snd.c` | Music sets, the sound containers of units and effects (see [sound](sound.md)) |
| Developers' screens | `debug_entry.c` and two test entries | The battle configuration screen, cheats and test entries (see [debug tools of Episode I](debug-tools.md)) |

## What the game module adds and why

### Drawing calls instead of packets

On the console the battle wrote register records for the graphics chip into a small fast memory of the processor and sent them as a packet. In the module `gr_gp_init.c` draws into the frame being built through the 2D interface of the base's renderer, and a packet carries only the frame, the state and a count. The effect objects of `m_gs.c` (the strips, line strips and textured squares of the creators) collect their points in the world, with the camera of the effect objects, and the base's world effects project them (see [effects](effects.md#draw-calls-instead-of-packets)). The base applies the original's rules for points outside the view: a triangle of a strip is drawn only when its three points are inside, a segment of a line strip when both its points are, and a textured square only when no corner is outside. The battle objects' menus, gauges, cursors and numbers are drawn by a late drawing hook of the render step that `x1_battleProc` installs, in the interface layer of the frame. See [rendering](rendering.md).

### Think data stays as read

The console patched think data in place. Here the think machine reads the think file as little-endian 16-bit words whose references are byte offsets from its start. Enemy programs run on the battle's own copy of the map's think file, so the tables that programs fill never change the file. Every access adds the base of the data and is refused when it falls outside it, and the monster set and spawn records are typed structures with static size checks. The copy is released when the battle loop ends (`x1_thinkRelease`), after the settlement screen, because a message window that a think program opened keeps drawing through it.

### File areas in game memory

The console read a battle's models and motions to fixed addresses, one area behind the other, each with a fixed size. `dataBattleBuffers` in `data_unit_org_get.c` opens a session scope of game memory and lays the areas out the same way, with the same sizes, so that a file larger than its area runs into the next one exactly as on the console. A few files of the disc are too large for their area, and three battles cannot go on because of it, on the console as in Project Zohar: the boss's motion timing is overwritten and an effect waits forever. The setting `game.x1.limit.battle_file_areas` gives every area room for the largest file of its kind. It is off by default to keep the console's behaviour, and applies at the next start.

### Sound containers

`snd.c` reads each sound container whole into its own block of game memory and finds the banks inside through accessors that check offsets against the loaded size. `x1_battleProcEnd` releases the loaded sound files and banks, which the console left in place.

### Interface pictures by palette

The battle interface reads one texture upload through several palettes: the status sheet is drawn through seven. The lookup of converted pictures by place alone cannot tell those apart, so `games/x1/port/x1_battle_ui.c` reads the twin of a texture set (its converted counterpart in the render pack, see [disc conversion](conversion.md)) and finds a picture by all of its window values, palette included. The print module of the menus (`main/end_print.c`) and the monitor unit use it too.

### The think map

The table from a map number to its think file is used by the field loader while it reads a map, without the rest of the battle unit. It lives in `games/x1/port/x1_think_map.c` (see [field and maps](field.md)).

### Starting a battle from the command line

The game argument `battle=THINK.SET[,KEY=VALUE...]` (parsed by `read_battle` in `games/x1/port/x1_boot.c`) starts the monster set `SET` of `thinkTHINK.bin`. Without `scene=` the session starts in the town `cf2130`. The first time the field gives the player control, `x1_ControlBattleRun` sets up what the developers' battle configuration screen would leave and runs the battle.

| Key | Meaning |
| --- | --- |
| `map=N` | The stage when the monster set names none, 1 by default |
| `encount=N` | How the field enemy was touched (first strike flags) |
| `event=N` | The battle's event flags |
| `party=A.B.C` | Party ids of the attack slots |
| `turns=N` | End the program when N turns of both sides are done |
| `quit=1` | End the program when the battle is over |
| `switches=P.E.I` | The configuration screen's invincible party, invincible enemies and one-hit kills, 0 or 1 each |
| `kit=1` | The items, ethers, skills and equipment the configuration screen gives |
| `level=N` | The party raised to level N (1 to 99) by the settlement screen's level-up, then HP and EP restored |
| `pilot=1` | The battle pilot plays the party |

`level=N` gives each character of the attack slots (an A.G.W.S. through its pilot) the experience it lacks to each next level, as a won battle would, so its parameters grow and its skills are learned as in play.

### The battle pilot

Unattended runs reach battles that the default party cannot win by pressing buttons at random. `games/x1/port/x1_battle_pilot.c` plays the party the way a player would, through the buttons. In each frame in which the battle asks a party member for its command, it writes the buttons it chooses into the first pad's record, and the battle's own input code does the rest. Its plan, at the start of each command:

- revive a fallen member with an item, or heal a member below 40 percent with an ether or else an item,
- guard when below 25 percent with nothing to heal,
- otherwise attack the living enemy with the fewest hit points, with a Tech Attack when the points allow, and switch to an ether when attacks leave an enemy untouched twice.

It never escapes and never boosts. Outside a command it leaves the pad to the input recording, and while the battle's scripts drive the pad (a tutorial) it waits. Every choice depends only on the battle's state and the frame count, so a run with the pilot is as repeatable as one without it.

### Reports and probes

`games/x1/port/x1_battle_report.c` writes the battle section of the run report: the outcome, frame numbers, turns and commands per side, the effects, the messages, and a log of the rules the battle applied (hits, AP, boost, status changes, the scripts queued, the settlement's gains, the pilot's plans). The game argument `effect=` plays battle effects or techniques inside a `battle=` battle (see [effects](effects.md)). The battle sweep plays every battle definition of the user's data in its own process, and starts a battle the pilot did not win again with the party 15 levels higher. See [automated runs of Episode I](automated-runs.md).

### Debugging a battle

The debug panels (opened with F1, the code calls them the overlay, `zdbg_overlay`) have a battle tester panel that starts any battle with a chosen party and level, the world drawing has layers for the battle's units, positions and camera target, and the free camera works in battles as on the field. See [debug tools of Episode I](debug-tools.md).

### Behaviours kept from the console

A few oddities of the battle are kept because they are what the game does, and are reported where they happen: a one-frame camera spline divides by a step of 0, a motion frame past the last step curve, reads in front of the battle data tables, a weapon without a technique that has no motion name in the menu, an item drop list without a bound, a battle message still open when the settlement screen starts. The defect register lists each one with what a player can observe (see [options and defects](options-and-defects.md)).

### Battle speed

The program's battle speed (`speed.battle`, see [Running the program](../guide/running.md#fast-forward-and-battle-speed)) applies by itself from the start of a battle to its end, the result screens included. The module tells the program through the descriptor's `in_battle` hook (`x1_debug_in_battle`), which is true while the game loop's mode is the battle mode (`GAME_MODE_BATTLE`). The player's fast forward works in a battle too, and the faster of the two counts.

## Where the code is

| Folder or file | What it holds |
| --- | --- |
| `games/x1/src/ov01/entry_first_init.c` | `x1_battleProc`, the entry phases, the end |
| `games/x1/src/ov01/battle_init.c`, `calc.c`, `unit_cmd.c` | Turn control, action playback, rules, unit commands |
| `games/x1/src/ov01/cmd.c` | The think machine and the battle message window |
| `games/x1/src/ov01/data_unit_org_get.c` | Battle data and file areas |
| `games/x1/port/x1_battle_ui.c`, `x1_battle_pilot.c`, `x1_battle_report.c` | Interface pictures, the pilot, the report |
| `games/x1/port/x1_think_map.c`, `x1_boot.c` | The think map and the `battle=` argument |

## How it is checked

Tests enter the tutorial battle the way the field does and check its units, rules, think programs, interface, camera, effects, sound and settlement against independent reads of the user's battle data. One test runs a whole battle from the field with the pilot and checks the settlement's experience and money against the enemies' records. See [automated checks](../guide/checks.md).
