/* What a game module gives the program: one descriptor per game.
 *
 * A session is one run of a game in a process of its own. The program sets up memory,
 * files, the window, rendering and input, then calls the module's run function on the
 * main thread. The function returns an exit reason when the game ends. */
#ifndef ZOHAR_ZGAME_H
#define ZOHAR_ZGAME_H

#include "zohar/zbase.h"
#include "zohar/zcfg.h"
#include "zohar/zd.h"
#include "zohar/zdbg.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zr.h"

ZOHAR_EXTERN_C_BEGIN

enum { Z_EXIT_QUIT = 0, Z_EXIT_TO_LAUNCHER = 1, Z_EXIT_ERROR = 2 };

typedef struct ZGameDiscSpec {
    const char *label;         /* neutral label, for example "disc 1" */
    const char *boot_file;     /* name of the boot program on the disc */
    const char *data_set_id;   /* for example "SLUS-20469" */
    int field_rate_millihertz; /* 59940 for 60 Hz data */
    /* For a game whose discs are converted one by one: the file name of the pack that holds what
     * only this disc has, beside the main pack. Its entries carry the disc's number as their tag
     * (1 for the first disc of the list), and the game selects the disc in play with
     * zfs_set_disc. Null when the main pack holds everything. */
    const char *pack;
} ZGameDiscSpec;

/* ---- Conversion ----
 *
 * A game's discs are converted one by one, in any order, into the packs of the game's data
 * folder: the main pack, the pack of each disc that has one (ZGameDiscSpec.pack) and the render
 * pack, which the converter builds from the packs it reads its twins from. A game's converter
 * gives the steps that know the game's discs. The program runs them in order (app/conversion.h,
 * for the launcher and zconv alike): it identifies a disc with the converter of every game,
 * converts it with its own game's, checks each pack that was written, and builds the render pack
 * when the one in the folder is missing or was built from other data. */

typedef struct ZGameDiscIdentity {
    /* The disc of the game's list (0 for the first) that the boot program on the disc names, or
     * -1 for a disc that is not one of the game's. */
    int disc;
    bool known;            /* the disc holds the data set the project knows for that disc */
    char data_set[32];     /* that data set's label, for example "SLUS-20892"; empty for -1 */
    char difference[1024]; /* for a disc of the game that is not known: what differs, in the converter's words */
} ZGameDiscIdentity;

typedef struct ZGameConvertProgress {
    /* "convert" while the disc is read into packs, "verify" while a written pack is checked,
     * "render" while the render pack is built. */
    const char *stage;
    const char *current; /* the file worked on, "" for none */
    uint64_t files_done, files_total;
    uint64_t bytes_done, bytes_total;
} ZGameConvertProgress;

enum { ZGAME_CONVERT_MAX_PACKS = 4 };

typedef struct ZGameConvertJob {
    const char *folder;      /* the game's data folder: the packs are read and written there */
    bool allow_unknown_disc; /* convert a disc of the game that does not hold a known data set */
    /* Called on the converting thread, between files. Both may be null. A stop request leaves
     * what was written for the next run to continue from. */
    void (*progress)(void *user, const ZGameConvertProgress *progress);
    bool (*stop_requested)(void *user);
    void *user;
    /* Filled by the converter: the packs this run wrote (a pack that was complete and kept as
     * it was is not listed), the files written and those kept from an interrupted run, and the
     * converter's words for a failure. */
    char packs[ZGAME_CONVERT_MAX_PACKS][1024];
    int pack_count;
    uint64_t files_written, files_resumed;
    char error[1024];
} ZGameConvertJob;

typedef struct ZGameConverter {
    /* Fills out for a disc. Z_OK when the disc could be looked at, out->disc -1 for a disc of
     * another game; another ZError when the disc cannot be read. */
    int (*identify)(ZdDisc *disc, ZGameDiscIdentity *out);
    /* Writes the packs of one disc into job->folder. Z_ERROR_BUSY when stopped (the next call
     * continues), Z_ERROR_NOT_FOUND for a disc of another game, Z_ERROR_UNSUPPORTED for a disc
     * that is not known when job->allow_unknown_disc is false. */
    int (*convert_disc)(ZdDisc *disc, ZGameConvertJob *job);
    /* Writes the render pack into job->folder from the packs there. A stopped build leaves no
     * file and returns Z_ERROR_BUSY. */
    int (*build_render_pack)(ZGameConvertJob *job);
    /* True when the render pack in the folder was built by this converter from the packs that
     * are there now. */
    bool (*render_pack_current)(const char *folder);
} ZGameConverter;

typedef struct ZGameRunArgs {
    ZfsSystem *files;     /* the game's packs are mounted */
    ZcfgRegistry *config;
    ZrContext *render;
    ZdbgOverlay *overlay; /* null in a session without a window */
    /* Called by the game once per round of its threads, on the main thread: the program
     * handles window events, input and the overlay there. Returns false when the user
     * asked to quit. */
    bool (*service)(void *user);
    void *service_user;
    /* For a game that keeps one pack per disc (ZGameDiscSpec.pack): looks again in the data folder
     * for the packs of the discs that were not there, mounts each one that is complete now (a pack
     * that is still being written is never mounted), and returns the discs that are mounted:
     * bit n for disc n of the game's list, set for a disc without a pack of its own too. The program
     * looks at most about once a second, whatever the game's call rate, and in a deterministic run
     * counts that second in the frames that have run; between looks it returns the last answer. The
     * game calls it only where the original polled the drive for a disc that is not there, from
     * the game's threads. Called with service_user. Null when the game has no disc packs. */
    unsigned (*look_for_discs)(void *user);
    /* While the game waits for a disc, it tells the program which one (1 for the first disc of the
     * list), and the program shows a line over the game's screen in the interface language: the
     * disc is converted in the launcher and the game goes on by itself. 0 takes the line away.
     * Called with service_user, from the game's threads; may be called every frame. */
    void (*wait_for_disc)(void *user, int disc);
    /* A break request for the game's own debugger, for example the name of a script method
     * (--script-break). Null for none. */
    const char *debug_break;
    int frame_limit; /* for automated runs: stop after this many frames, 0 for none */
    /* The game's own arguments (--game-arg): argv[0] is the game's id, then one KEY=VALUE
     * per option, in the order given. */
    int argc;
    const char *const *argv;
    /* For automated runs: a file where the game writes at exit what the run met (faults,
     * missing parts, what was drawn), as one JSON object. Null for none. */
    const char *report_path;
    /* Whether the automatic save is on now (ZGameModule.autosave_write): a game's save and load
     * screens show the autosave entry while it is on or while an autosave exists. Called with
     * service_user, from the game's threads. Null when the program has no automatic save. */
    bool (*autosave_on)(void *user);
    /* Whether the player may save away from the game's save points (the setting saves.save_anywhere):
     * the game's menu then offers its save screen wherever the menu opens. Called with service_user, from
     * the game's threads. Null when the program has no such setting. */
    bool (*save_anywhere_on)(void *user);
} ZGameRunArgs;

typedef struct ZGameModule {
    const char *id;    /* "x1" */
    const char *label; /* neutral label shown before any data is converted */
    const ZGameDiscSpec *discs;
    int disc_count;
    const char *main_pack; /* file name of the main pack inside the game's data folder */
    int (*run)(const ZGameRunArgs *args);
    void (*register_options)(ZcfgRegistry *registry);
    /* The lines of --help that describe the game's arguments (--game-arg), null for none. */
    const char *argument_help;
    /* The game's controls with the names and labels of its remapping screen and settings file,
     * null for the console pad's table of the input module. */
    const ZiAction *input_actions;
    int input_action_count;
    /* Writes a short line of the game's own counters (tasks, memory) for the program's periodic
     * statistics (--stats-every), on the main thread. Null for none. The text before a '|', when
     * there is one, names the game's state (a mode, a scene): with the statistics on, the
     * program asks for the line every frame and logs each change of that state with its time,
     * which is how load and transition times are measured. */
    void (*stats_text)(char *buffer, int size);
    /* Declares the game's debug content (zdbg_content.h): panels, actions, watch values and
     * detectors. The program calls it once per session, before run, after the overlay exists and
     * also in a session without a window. Null for none. */
    void (*register_debug)(void);
    /* Writes where the play is, in one sentence for a problem report or a tester's note: "field
     * place cf2130 (Kukai Foundation), the player in control", "battle 12.3, turn 4". Main
     * thread. Null for none. */
    void (*where_text)(char *buffer, int size);
    /* Writes the game's state in one sentence for the Performance panel (detail 1) or as a short
     * label for the statistics line's state changes (detail 0): "field cf2130". Main thread.
     * Null for none. */
    void (*state_text)(char *buffer, int size, int detail);
    /* Display fields per logic frame of the game: 2 for a game that advances once every second
     * field. 0 is taken as 2. */
    int fields_per_frame;
    /* How the game's discs become its data. The order of its discs is that of discs above. */
    const ZGameConverter *converter;
    /* True while a battle runs, from its start to its end, the fight and its result screens: the
     * program's battle speed (app/speed_control.h) applies while it is. Main thread, at the
     * program's turn between two rounds of the game's threads, which wait meanwhile. Null for a
     * game without battles. */
    bool (*in_battle)(void);
    /* The automatic save. The program counts the play time and, when a save is due, asks the game at
     * its main turn, while the game's threads wait. autosave_wait_reason returns null when the game is
     * at a moment its own save screen could save from and the save would load back cleanly (a field
     * with the player in control: no battle, event, movie, menu or place change), otherwise the key of
     * the reason in the interface strings; the program then asks again at the next turns.
     * autosave_write writes the save data that the game's save screen would write into the autosave
     * slot of the game's store (zsv.h, ZSV_SLOT_AUTOSAVE) and leaves the game's state as it was: Z_OK
     * or the error. Main thread. Both null for a game without the automatic save. */
    const char *(*autosave_wait_reason)(void);
    int (*autosave_write)(void);
} ZGameModule;

ZOHAR_EXTERN_C_END

#endif
