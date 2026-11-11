#include "common.h"
#include "shared.h"
#include "sc_wait_parse_script.h"
#include "main/srs.h"
#include "main/sv_get_image_item.h"
#include "x1_run_report.h"

#define MISSILE_END_FRAME 1024 /* entry frame that ends the command block */
#define MISSILE_IMAGE_PAIR_COUNT 3

/* MissileCommandData.command_kind values with their own handling. */
#define MISSILE_COMMAND_ALL_TARGETS 5  /* targets every enemy (sefCaclAllTarget) */
#define MISSILE_COMMAND_BY_SUBTYPE 529 /* picks 527 or 528 from missile_subtype */
#define MISSILE_COMMAND_SUBTYPE_HIGH 527
#define MISSILE_COMMAND_SUBTYPE_LOW 528
#define MISSILE_SUBTYPE_HIGH_FIRST 2
#define MISSILE_SPAWN_DEFAULT 22 /* spawn.command_type of unlisted kinds */

static int scWaitParseNopScript(ScriptTaskWaitView *script);
static int scWaitParseCntScript(ScriptTaskWaitView *script);
static int scWaitParseEveScript(ScriptTaskWaitView *script);
static int scWaitParseEftScript(ScriptTaskWaitView *script);
static int scWaitParseMovieScript(ScriptTaskWaitView *script);
static int scWaitParseMovScript(ScriptTaskWaitView *script);
static int scWaitMissileScript(ScriptTaskWaitView *script);
extern void x1_sefCaclAllTarget(Vector4 *target);
extern int x1_sefIsDeadSchduler(unsigned int scheduler_index);
extern int x1_sefSearchMapperIndex(int effect_id);

/* Returns MEfCreate's allocation status; the missile caller ignores it. */
extern int x1_MEfCreate(MissileSpawn *spawn);

static int scWaitParseNopScript(ScriptTaskWaitView *script) {
    return 1;
}

static int scWaitParseCntScript(ScriptTaskWaitView *script) {
    int remaining_frames = script->wait_frames - 1;

    script->wait_frames = remaining_frames;
    return remaining_frames < 1;
}

static int scWaitParseEveScript(ScriptTaskWaitView *script) {
    ScriptTask *event_task = x1_scGetTaskAdr(x1__nowScript, script->wait_operand);

    return event_task == 0 || event_task->flags == 0;
}

/* Returns nonzero once the effect scheduler is dead; then sets the ambient state for the effect. */
static int scWaitParseEftScript(ScriptTaskWaitView *script) {
    int scheduler_dead = x1_sefIsDeadSchduler(script->wait_operand);

    if (scheduler_dead) {
        short amb_effect_no = script->parameters.effect_no;

        if (script->flags & SCRIPT_TASK_FADE_ON)
            x1_sdvSetAmbState2(2, amb_effect_no);
        else
            x1_sdvSetAmbState(2, amb_effect_no);
    }

    return (short)scheduler_dead;
}

static int scWaitParseMovieScript(ScriptTaskWaitView *script) {
    return X1_OVERLAY_CALL(1, x1_MMvIsPlaying)() == 0;
}

static int scWaitParseMovScript(ScriptTaskWaitView *script) {
    return ((script->flags >> 5) ^ 1) & 1;
}

/*
 * Runs the handler for the task's wait kind.  Returns nonzero, and clears
 * SCRIPT_TASK_WAITING, once the wait is over.
 */
int x1_scWaitParseScript(ScriptTaskWaitView *script) {

    /* WAITNOP: no condition to wait on; the command finishes on its first visit. */

    /*
     * WAITCNT: the wait is over once `wait_frames`, decremented once per visit,
     * has run out.
     */

    /*
     * WAITEVE: the wait is over once the event task the command names has gone
     * away or stopped running.  `wait_operand` is the task index scWAITEVEScript
     * stored when it parsed the command, and scGetTaskAdr returns 0 for a negative
     * one, which counts as finished.
     */

    /*
     * WAITEFT: the wait is over once the effect scheduler scWAITEFTScript named
     * (`wait_operand`) has died.  Once it has, this also restores the ambient
     * state the effect's own SETAMB command replaced: bit 8 of `flags` picks
     * sdvSetAmbState2 over sdvSetAmbState, both given `amb_effect_no` as the
     * effect index.
     */

    /* WAITMOVIE: the wait is over once the movie player reports it stopped. */

    /* WAITMOV: the wait is over while `flags` bit 5 is clear. */

    static int (*waitHandlerTbl[SCRIPT_WAIT_MODE_COUNT])(ScriptTaskWaitView *) = {
        scWaitParseNopScript, scWaitParseCntScript,   scWaitParseEveScript,
        scWaitParseEftScript, scWaitParseMovieScript, scWaitParseMovScript};

    unsigned short wait_kind = script->wait_mode;
    int result;

    if (wait_kind >= SCRIPT_WAIT_MODE_COUNT) {
        script->wait_mode = 0;
        return 1;
    }

    result = waitHandlerTbl[(short)wait_kind](script);
    if (result != 0)
        script->flags &= ~SCRIPT_TASK_WAITING;

    return (short)result;
}

/*
 * Spawns the missile records whose frame has been reached, one call per record.
 * Returns 1 when the command block is finished, 0 while it still runs.
 */
static int scWaitMissileScript(ScriptTaskWaitView *script) {
    const float position_scale = 0.01f;
    MissileCommandData *data;
    int spawned;
    int frame;

    frame = script->missile_wait_frames;
    data = script->missile_data;
    if (data == 0)
        return 1;

    do {
        int record_index = script->missile_record_index;
        MissileCommandEntry *entry = &data->entries[record_index];

        spawned = 0;
        if (entry->frame >= MISSILE_END_FRAME)
            return 1;

        if (frame >= entry->frame) {
            MissileSpawn spawn;
            MissileImage *primary;
            MissileImage *secondary;
            int mapper_index;
            const void *primary_data = 0;
            const void *secondary_data = 0;
            MissileImagePair *pair;
            int i;
            short primary_index;
            int command_type;
            void *context2;
            void *context0;

            /* Resolve the command's primary and secondary images and their texture words. */
            mapper_index = x1_sefSearchMapperIndex(script->parameters.effect_no);
            primary = data->primary_image_index > 0 ? x1_svGetImageListItem(mapper_index, data->primary_image_index) : 0;
            secondary = 0;
            if (data->secondary_image_index > 0)
                secondary = x1_svGetImageListItem(mapper_index, data->secondary_image_index);

            memset(&spawn, 0, sizeof(MissileSpawn));
            if (primary != 0)
                primary_data = primary->data;
            if (secondary != 0)
                secondary_data = secondary->data;

            /* Each image pair is an image and its colour table. A pair counts only when
             * both are loaded. */
            for (i = 0, pair = data->image_pairs; i < MISSILE_IMAGE_PAIR_COUNT; i++, pair++) {
                primary_index = pair->primary_index;
                primary = primary_index > 0 ? x1_svGetImageListItem(mapper_index, primary_index) : 0;
                secondary = pair->secondary_index > 0 ? x1_svGetImageListItem(mapper_index, pair->secondary_index) : 0;
                if (primary != 0 && secondary != 0) {
                    spawn.pair_images[i][0] = primary;
                    spawn.pair_images[i][1] = secondary;
                }
            }

            /* The common fields, with the z position and the parameter of the block's
             * first entry. */
            spawn.command_value = data->command_value;
            spawn.tail_parameters[0] = data->entries[0].position_z;
            spawn.tail_parameters[1] = data->entries[0].spawn_parameter;
            spawn.primary_image_data = primary_data;
            context0 = script->parameters.source;
            spawn.spawn_parameter = entry->spawn_parameter;
            context2 = script->parameters.parent;
            spawn.secondary_image_data = secondary_data;
            spawn.spawn_context2 = context2;
            spawn.spawn_context0 = context0;

            if (entry->flags & 0x400) {
                spawn.spawn_context2 = context2;
                spawn.command_flag = (short)entry->flags - 1024;
            } else if (entry->flags & 0x100) {
                spawn.spawn_context2 = context0;
                spawn.command_flag = (short)entry->flags - 249;
            }

            spawn.spawn_context1 = script->parameters.target;
            command_type = data->command_kind;
            if (command_type == MISSILE_COMMAND_BY_SUBTYPE)
                command_type = script->parameters.missile_subtype >= MISSILE_SUBTYPE_HIGH_FIRST ? MISSILE_COMMAND_SUBTYPE_HIGH
                                                                                     : MISSILE_COMMAND_SUBTYPE_LOW;
            if (command_type & 0x200)
                spawn.command_type = command_type - 505;
            else if (command_type & 0x100)
                spawn.command_type = command_type - 249;
            else if (command_type & 0x400)
                spawn.command_type = command_type - 1024;
            else if (command_type == MISSILE_COMMAND_ALL_TARGETS)
                x1_sefCaclAllTarget((Vector4 *)spawn.target);
            else
                spawn.command_type = MISSILE_SPAWN_DEFAULT;

            spawn.position[0] = entry->position_x * position_scale;
            spawn.position[3] = 1.0f;
            spawn.position[1] = entry->position_y * position_scale;
            spawn.position[2] = entry->position_z * position_scale;
            /* The port's run report notes the object's type and effect. */
            x1_run_report_battle_event(X1_BATTLE_EVENT_OBJECT, spawn.command_value, script->parameters.effect_no, 0);
            X1_OVERLAY_CALL(1, x1_MEfCreate)(&spawn);
            script->missile_record_index = ++record_index;
            spawned = 1;
        }
    } while (spawned);

    script->missile_wait_frames = ++frame;
    return 0;
}

/*
 * Runs the handler for the task's move kind (0 = nop, 1 = missile command).
 * Returns nonzero, and clears SCRIPT_TASK_MISSILE, once the move is over.
 */
int x1_scMoveParseScript(ScriptTaskWaitView *script) {
    static int (*moveHandlerTbl[])(ScriptTaskWaitView *) = {scWaitParseNopScript, scWaitMissileScript};

    unsigned short move_kind = script->move_kind;
    int result;

    if (move_kind >= 2) {
        script->move_kind = 0;
        return 1;
    }

    result = moveHandlerTbl[(short)move_kind](script);
    if (result != 0)
        script->flags &= ~SCRIPT_TASK_MISSILE;

    return (short)result;
}
