/* Start-up of the game in the port: where the title screen leads, and the pictures of a
 * standalone texture set.
 *
 * The original title screen returned the entry address of the next screen packed with the
 * number of the overlay that holds it, and the control thread loaded that overlay and
 * jumped to the address. Here the title returns one of the values below and the control
 * thread looks up what it stands for. */
#ifndef X1_BOOT_H
#define X1_BOOT_H

#include "zohar/zr.h"

/* What the title screen returns: the live destinations of the original. Its table of
 * entries for the developers' test programs follows below (X1_TITLE_SELECT_TEST). */
typedef enum X1TitleSelection {
    X1_TITLE_SELECT_NONE = 0, /* stay on the title screen (the original's 0) */
    X1_TITLE_SELECT_GAME = 1, /* the play session Game, with overlay 1 resident */
    X1_TITLE_SELECT_LOGO = 2, /* the logo movies Logo of overlay 2, after the timeout */
    X1_TITLE_SELECT_COUNT
} X1TitleSelection;

typedef struct X1TitleDestination {
    int overlay;         /* the overlay to load before the call */
    void (*entry)(void); /* null for a selection that stays on the title screen */
    const char *name;    /* for the log */
} X1TitleDestination;

/* The destination of a selection. Null for a value that is no selection. */
const X1TitleDestination *x1_title_destination(int selection);

/* ---- The developers' test programs ----
 *
 * Next to the title code the original kept a table of 21 more title results
 * (title_dummy_table of ov02/title.c), each the overlay and the entry of a test program
 * (EndouTest, YajimaTest, KarakamaTest and others). Nothing in the retail game read it: it
 * was the item list of a developer title menu that was not shipped. The values here are
 * those entries in the table's order: X1_TITLE_SELECT_TEST + index is a selection like the
 * others, and the control thread loads its overlay, calls its entry and shows the title
 * again when the test returns, as it did with the value the title returned. A slot whose
 * program is not in this build (index 0, 15 and 20 are empty, 14 and 16 to 19 named code of
 * overlays that were not on the disc) reports that when chosen.
 *
 * The game argument test=NAME or test=INDEX (NAME as in the table, EndouTest, or its index)
 * makes the control thread take that selection once in place of what the title returns.
 * It also switches the font's debug print on (as debug=1 does), since every test program
 * writes its screen with it and the retail build silences it. Without the argument
 * nothing changes. */
#define X1_TITLE_SELECT_TEST 0x100
#define X1_TITLE_TEST_COUNT 21

/* True once when test= asked for a test program: *selection receives its title selection. */
int x1_boot_take_test_selection(int *selection);
/* The index of the table slot for a test name or number, -1 when there is none. */
int x1_boot_test_index(const char *text);

/* ---- A session that starts in a chosen scene ----
 *
 * The game argument scene=ID[,ENTRANCE] (--game-arg) starts the play session in the scene ID
 * instead of showing the logos and the title screen. ID is a scene resource script name,
 * cfNNNN for a field place or evNNNN for a cutscene, or a number that is taken as the event
 * id itself (0x100003E8 for ev1000). ENTRANCE is the entrance of a field place, as the second
 * argument of Runtime.jumpCF gives it, 0 when it is left out.
 *
 * The control thread then does what the title screen's own entries do (TitleGameInit, the
 * event id and a resume kind of 0) and calls Game, which jumps to the scene with the jump of
 * the scripts (Runtime jump_sub). The state is that of a New Game (the game flags cleared,
 * the party and the save record of PartyDataInit) with the party of the original's battle
 * test paths (PartyDataInit2: Shion, chaos and KOS-MOS recruited and in the attack slots),
 * with the leader of New Game kept (the battle test clears it). */

/* Reads the game's arguments. Unknown keys and bad values are logged and ignored. */
void x1_boot_read_arguments(int argc, const char *const *argv);
/* True when a start scene was asked for and not used yet. The scene is then marked used: a
 * session that returns to the title shows the title. */
int x1_boot_take_start_scene(int *event_id, int *entrance);
/* The event id of a scene resource script name (cfNNNN, evNNNN) or of a number. -1 when the
 * text is neither. */
int x1_boot_scene_event_id(const char *text);

/* ---- A session that opens the U.M.N. terminal ----
 *
 * The game argument terminal=1 opens the U.M.N. terminal the way the game reaches it: the play
 * session starts as for scene=ID (the scene given with it, or else cf0210, the first field),
 * and the first time the field would open the main menu for Triangle (game.c, with all of its
 * conditions: the player controls the leader, no script or window holds him) it opens it
 * without the button. The main menu then enters its U.M.N. level at once, where the top
 * menu's U.M.N. command leads (MainMenu, UmnInterface, then UmnMain of overlay 2), and leaves
 * the menu when the terminal is closed, back to the field. The top menu's own lock of the
 * command (in the prologue and until the friend flag is set) is passed over.
 *
 * terminal=database does the same and also offers the database in the terminal's top menu, with
 * its cursor there, and shows every entry of the database as read, whatever the game state:
 * a way to reach the database and all its pages in an automated run. */

/* The minigame the program was asked to start with --game-arg minigame=N (12 the shooting
 * game, 13 the card game, 14 the minigame of overlay 11), once, or 0. */
int x1_boot_take_minigame(void);

/* ---- The sound probe (x1_sound_probe.c) ----
 *
 * The game argument sound=SPEC plays one sound in isolation through the game's own sound
 * calls, in place of the logos and the title, and then holds the frame loop until the run
 * ends with --frames. It exists for the comparison of the mixer with reference recordings
 * (a step run with --audio-out records it alone). SPEC is one of:
 *   effect,BANK,INDEX[,REPEAT]   effect INDEX of data\sound\sed\BANK (REGIST is the resident
 *                                system bank), replayed every REPEAT frames when given
 *   battle,FILE,PAIR,INDEX[,REPEAT]  effect INDEX of pair PAIR of the battle container
 *                                data\yamamoto\snd\sed\FILE.bin
 *   music,PATH[,swd=PATH][,env=BANK][,volume=N]  the sequence PATH.SMD with the wave bank
 *                                PATH.SWD (or the one swd= names), an environment bank in
 *                                effect slot 3, at volume N (0 to 127, default 127)
 *   stream,ID                    the stream of Sound.streamPlay(ID) at 48 kHz
 *   movie,NAME                   data\movie\mpeg2\NAME.pss with its sound
 *   sweep,effect|battle,NAME+NAME...[,FRAMES]  every playable effect of the named banks of
 *                                data\sound\sed (effect) or containers of data\yamamoto\snd\sed
 *                                (battle, all pairs) one after another, each alone for FRAMES
 *                                frames (default 45), with one log line per effect: key-ons,
 *                                key-ons with a volume, frames heard, output peak, entry bytes
 * Paths are game paths without the extension, and forward slashes stand for backslashes. */
/* Reads SPEC. Returns 0 and logs when it is not understood. */
int x1_boot_read_sound_probe(const char *spec);
/* True when sound= was given. */
int x1_boot_take_sound_probe(void);
/* Runs the probe. Does not return. */
void x1_sound_probe_run(void);

/* True while the terminal was asked for and the field has not opened the menu for it yet. */
int x1_boot_terminal_pending(void);
/* True once, the first time the field asks, when the terminal was asked for. From then on
 * x1_boot_terminal_running is true. */
int x1_boot_terminal_menu_due(void);
/* The main menu ends the terminal entry when the terminal returns. */
void x1_boot_terminal_set_running(int running);
/* True while the main menu runs for the terminal entry: it then starts on its U.M.N. level and
 * quits when the terminal returns. */
int x1_boot_terminal_running(void);
/* True when terminal=database was given. */
int x1_boot_terminal_database(void);

/* ---- A session that starts a battle ----
 *
 * The game argument battle=THINK.SET[,KEY=VALUE...] starts one battle definition of the game:
 * the monster set SET of the think file data\yamamoto\think\thinkTHINK.bin (both decimal, the
 * think file is the file number, not the field map). A battle definition is such a pair: the
 * monster set names the enemies of its spawn list with their positions and AI scripts, the
 * battle stage and the scripts of the set, the think file holds the AI code they run.
 *
 * The play session starts as for scene=ID (the scene given with it, or else cf2130, a town
 * where the player has control at once). The first time the field accepts the menu buttons (the conditions of game.c that the
 * terminal entry uses) the battle starts the way the original's battle test starts one: what the
 * battle configuration screen leaves set when it starts a battle (debugBattleConfig of
 * ov01/debug_entry.c: think number, monster set, stage, cfEncount, cfEvent and the party slots,
 * then dataThinkLoad), then the Run battle row of the field's debug menu (GameDebugMenu: the
 * light game state saved, the battle mode, battleProc, the state restored). Keys:
 *   map=N      the stage when the monster set names none (its mapNo 0), 1 by default as after
 *              entryFirstInit
 *   encount=N  cfEncount, how the field enemy was touched (0x01, 0x02, 0x04), 0 by default
 *   event=N    cfEvent, the battle's event flags (0x01 to 0x40), 0 by default
 *   party=A.B.C  the party ids of the three attack slots (PartyDataInit2's party by default)
 *   turns=N    end the program when N turns (of both sides) are done: when the next starts
 *   quit=1     end the program when the battle is over
 *   switches=P.E.I, kit=1  the configuration screen's switches and gifts (control_entry.c)
 *   level=N    the characters of the party's attack slots, and the pilots of A.G.W.S. among
 *              them, raised to level N by the experience the settlement screen gives
 *              (calcLvSet, calcLvUp: the parameters and specs of each level), then HP and EP
 *              restored as a save point does (CharactorAllRecovery, AgwsAllRecovery)
 *   pilot=1    the battle pilot plays the party (x1_battle_pilot.h) */
typedef struct X1BootBattle {
    int think;    /* think file number, 0 to 99 */
    int set;      /* monster set of that file */
    int map;      /* stage for a set without one */
    int encount;  /* cfEncount */
    int event;    /* cfEvent */
    int party[3]; /* party ids of the attack slots, -1 to keep a slot */
    int turns;    /* turn limit, 0 for none */
    int quit;     /* end the program at the end of the battle */
    int switches[3]; /* the configuration screen's PL MUTEKI, EN MUTEKI and PL ICHIGEKI rows */
    int kit;      /* 1: the items, ethers, skills and equipment the configuration screen gives */
    int level;    /* 1 to 99: the party's characters raised to this level, 0 to keep them */
    int pilot;    /* 1: the battle pilot plays the party (x1_battle_pilot.h) */
} X1BootBattle;

/* True while a battle was asked for and the field has not started it yet. */
int x1_boot_battle_pending(void);
/* True once, the first time the field asks, when a battle was asked for: *battle receives it. */
int x1_boot_take_battle(X1BootBattle *battle);
/* Reads THINK.SET into think and set. 0 when the text is not such a pair. */
int x1_boot_battle_id(const char *text, int *think, int *set);
/* Starts the battle that was asked for, from the field (control_entry.c). Nothing when none
 * was asked for or it has started already. Returns 1 when a battle ran. */
int x1_ControlBattleRun(void);

/* ---- The effect probe (x1_effect_probe.c) ----
 *
 * The game argument effect=LIST[,KEY=VALUE...], given with battle=, plays battle effects one
 * after another inside that battle through the game's own effect calls, the way the
 * original's effect viewer (seffectDebugBattle of main/set_path.c) plays one: the effect file
 * is loaded with sefLoadEffect, its owner's effect data with sefSetupPlayer or sefSetupEnemy
 * when no unit of the battle owns it, and the effect is started with sefCreateEffect from a
 * caster unit to a target unit as scenarioEffCall fills the request. The probe starts once the
 * battle has run `wait` frames (the party then waits for its command), gives each effect at
 * most `slot` frames and writes one log line per effect (channel x1.effect_probe): its owner,
 * the frames it started and ended at, the most schedulers, particles and battle effect objects
 * it held and the battle effect object types it created. LIST is effect numbers separated by
 * '+', A-B for a range. Keys: wait=N (default 600), slot=N (most frames of an effect, default
 * 360), gap=N (frames between two effects, default 20), from=party|enemy|auto (the caster,
 * auto: an enemy for an effect an enemy owns), hit=0|1 (the request's hit word, 1 by default
 * as the viewer gives it), quit=1 (end the program after the last). A LIST that starts with t
 * (t12+40-45) holds technique ids instead: from the battle frame `wait` on, each acting unit
 * that owns the effect of a technique of the list is given it as its action, which then plays
 * through the battle's own scenario (motion, camera, effect, hit and damage); a party unit
 * with no technique left ends its turn; caster=N gives every technique to the unit of
 * character N instead. Run such a battle with switches=1.1.0.
 * With an effect list no command is queued and no damage is applied. */
const char *x1_boot_effect_probe_spec(void);
/* Called by battleProc once per battle frame, after the effects have run. Does nothing when
 * no probe was asked for. */
void x1_effect_probe_frame(void);
/* Called by the battle control when a unit is to choose its action. With a list of techniques
 * (effect=tLIST) the probe gives the unit the first technique of the list whose effect it owns:
 * returns 1 with the technique, the target and the weapon slot, 2 when the unit is to end its
 * turn (a party unit with nothing to take), 0 when the unit acts as usual. */
struct BattleUnit;
int x1_effect_probe_command(struct BattleUnit *unit, int *technique, struct BattleUnit **target, int *slot);


/* The control thread notes each end of a play session (Game returned to the title). */
void x1_boot_note_session_end(void);
unsigned int x1_boot_session_ends(void);

/* ---- The pictures of a standalone texture set ----
 *
 * A texture set file holds uploads for the console's texture memory. The converter decodes
 * the pictures that the drawing code takes from them into the set's twin (see
 * games/x1/convert/x1_texture_twin.h for the layout), which the render pack holds under the
 * content key of the file, with an entry "twin:<game path>" that gives the key. */
typedef struct ZgsTextureSet X1TextureSet;

/* The pixel formats of a window of the original texture memory. */
#define X1_TEXTURE_FORMAT_32 0x00
#define X1_TEXTURE_FORMAT_INDEX_8 0x13
#define X1_TEXTURE_FORMAT_INDEX_4 0x14

/* Opens the twin of the set at game_path. Null when the render pack has none or it cannot
 * be read, which is logged. */
X1TextureSet *x1_texture_set_open(const char *game_path);
/* Number of images of the set. */
int x1_texture_set_count(const X1TextureSet *set);
/* The image that the original sampled with these values: the texture base in blocks
 * counted from the address the set was loaded to, the buffer width in units of 64 pixels
 * and the pixel format. width and height receive its size when they are not null. The
 * image is created at the first use and belongs to the set. Null when the set has no such
 * image or there is no session. */
ZrImage *x1_texture_set_image(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                              unsigned int pixel_format, int *width, int *height);
/* The palette block of a window without a palette. */
#define X1_TEXTURE_NO_PALETTE 0xFFFFFFFFu
/* The same with the palette among the keys: an indexed window that the original read through
 * several palettes has one image per palette. palette_block is the palette's base in blocks,
 * counted like base_block, or X1_TEXTURE_NO_PALETTE. x1_texture_set_image takes the first
 * image of the window whatever its palette. */
ZrImage *x1_texture_set_image_palette(X1TextureSet *set, unsigned int base_block, unsigned int buffer_width,
                                      unsigned int pixel_format, unsigned int palette_block, int *width,
                                      int *height);
/* Destroys the images and releases the twin. Null does nothing. */
void x1_texture_set_close(X1TextureSet *set);

#endif
