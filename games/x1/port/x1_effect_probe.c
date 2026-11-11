/* The effect probe of the port (x1_boot.h, game argument effect=): plays battle effects one
 * after another inside a battle started with battle=, through the game's own effect calls, so
 * that a step run with captures shows each effect from its start to its end. It follows the
 * original's effect viewer (seffectDebugBattle of main/set_path.c): the owner's effect data is
 * set up when no unit of the battle owns the effect, the effect file is loaded and the effect is
 * started with sefCreateEffect. The request is filled from a caster unit and a target unit the
 * way scenarioEffCall fills it for an action. With an effect list no command is queued and no
 * rule of the battle runs for the probe: the battle stays in the party's command input while
 * the effects play. With a technique list the probe gives each acting unit that owns a
 * technique of the list that technique as its action, the way the battle control queues the
 * action of a confused unit, and the battle plays it through its own scenario. */
#include "x1_boot.h"

#include "common.h"
#include "main/m_ef_obj.h"
#include "main/sc_get.h"
#include "main/sef.h"
#include "ov01/actor.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/data_unit_org_get.h"
#include "x1_effect.h"
#include "x1_run_report.h"
#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Functions of the game that their headers do not declare. */
char *x1_srsAnalyzeEftNo(int effectNo, int *charNo, int *effectType);
char *x1_srsGetEsdData2(int effectNo);
short x1_srsEftNo2WeaponID(int effectNo);
void x1_sefSetupPlayer(int character_id, int setup_value_1, int setup_value_2, int setup_value_3);
void x1_sefSetupEnemy(int character_id);
void x1_sefLoadEffect(int effect_no, int character_id);
int x1_sefCheckLoad(void);
void x1_sefCreateEffect(SefEffectRequest *request);
void x1_sefKillEffect(int effect_no);
int x1_sefIsFinishEffect(int effect_no);
void x1_sefReleaseID(int effect_id);
int x1_unitTblGet(int side, BattleUnit ***table);
int x1_cfEventGet(void);
TecRecord *x1_dataTecGet(int entry);

/* Effect numbers 1 to 32 of srsAnalyzeEftNo's owners are party characters (set_path.c). */
#define PROBE_PLAYER_CHARA_COUNT 32
#define PROBE_MAX_EFFECTS 4096
/* The A.G.W.S. weapon effects of the effect viewer (set_path.c EFFECT_WEAPON_BASE). */
#define PROBE_WEAPON_EFFECT_FIRST 2800
#define PROBE_WEAPON_EFFECT_COUNT 200
#define PROBE_LOAD_FRAMES 300
#define PROBE_SETTLE_FRAMES 4
#define PROBE_MIN_FRAMES 8

typedef enum ProbePhase {
    PHASE_OFF,
    PHASE_WAIT,
    PHASE_LOAD,
    PHASE_PLAY,
    PHASE_GAP,
    PHASE_DONE
} ProbePhase;

typedef enum ProbeFrom {
    FROM_AUTO,
    FROM_PARTY,
    FROM_ENEMY
} ProbeFrom;

static struct {
    int parsed;
    int techniques; /* the list holds technique ids that acting units are given */
    int done[PROBE_MAX_EFFECTS];
    ProbePhase phase;
    int effects[PROBE_MAX_EFFECTS];
    int count;
    int next;
    int wait;
    int slot;
    int gap;
    int quit;
    int hit;
    int slotFreed; /* the probe gave the last party member's effect slot back */
    int caster; /* technique list: the character id that takes every technique, 0 for the owners */
    ProbeFrom from;
    int frame;      /* battle frames the probe has seen */
    int phaseFrame; /* frames in the current phase */
    /* The effect in progress. */
    int effect;
    int owner;
    int ownerKind;
    int ownerPresent;
    int setUp;
    unsigned long startFrame;
    int baseSchedulers;
    int baseObjects;
    int peakSchedulers;
    int peakParticles;
    int peakObjects;
    int quiet;
    unsigned int objectTypes; /* bit per MEfCreate type */
} probe;

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x1.effect_probe");
    return channel;
}

static int add_effect(int effect) {
    if (probe.count >= PROBE_MAX_EFFECTS || effect <= 0 || effect > 0x7FFF)
        return 0;
    probe.effects[probe.count++] = effect;
    return 1;
}

/* Reads LIST[,KEY=VALUE...]. Returns 0 when it is not understood. */
static int parse(const char *spec) {
    char *copy = strdup(spec);
    char *field, *next, *item, *after;
    int first = 1;
    int ok = copy != 0;

    probe.wait = 600;
    probe.slot = 360;
    probe.gap = 20;
    probe.from = FROM_AUTO;
    probe.hit = 1;
    for (field = copy; ok && field; field = next, first = 0) {
        next = strchr(field, ',');
        if (next)
            *next++ = 0;
        if (first) {
            if (field[0] == 't') {
                probe.techniques = 1;
                field++;
            }
            for (item = field; ok && item; item = after) {
                char *end = 0;
                long low, high;

                after = strchr(item, '+');
                if (after)
                    *after++ = 0;
                /* A technique list may name every item with its t. */
                if (probe.techniques && item[0] == 't')
                    item++;
                low = strtol(item, &end, 10);
                high = low;
                if (end != item && *end == '-') {
                    char *start = end + 1;
                    high = strtol(start, &end, 10);
                    if (end == start)
                        ok = 0;
                }
                if (end == item || *end != 0 || low <= 0 || high < low || high - low > PROBE_MAX_EFFECTS)
                    ok = 0;
                for (; ok && low <= high; low++)
                    ok = add_effect((int)low);
            }
            continue;
        }
        if (strncmp(field, "wait=", 5) == 0)
            probe.wait = atoi(field + 5);
        else if (strncmp(field, "slot=", 5) == 0)
            probe.slot = atoi(field + 5);
        else if (strncmp(field, "gap=", 4) == 0)
            probe.gap = atoi(field + 4);
        else if (strcmp(field, "hit=0") == 0 || strcmp(field, "hit=1") == 0)
            probe.hit = field[4] - '0';
        else if (strncmp(field, "caster=", 7) == 0)
            probe.caster = atoi(field + 7);
        else if (strcmp(field, "quit=1") == 0)
            probe.quit = 1;
        else if (strcmp(field, "from=party") == 0)
            probe.from = FROM_PARTY;
        else if (strcmp(field, "from=enemy") == 0)
            probe.from = FROM_ENEMY;
        else if (strcmp(field, "from=auto") == 0)
            probe.from = FROM_AUTO;
        else
            ok = 0;
    }
    free(copy);
    if (probe.slot < PROBE_MIN_FRAMES || probe.wait < 0 || probe.gap < 0)
        ok = 0;
    return ok && probe.count > 0;
}

/* The first live unit of a side, preferring one whose character is `chara`. */
static BattleUnit *side_unit(int side, int chara) {
    BattleUnit **table;
    BattleUnit *first = 0;
    int count = x1_unitTblGet(side, &table);
    int i;

    for (i = 0; i < count; i++) {
        BattleUnit *unit = table[i];

        if (unit == 0 || unit->x1_actor == 0 || (unit->work->flags & ACTOR_FLAG_DEAD))
            continue;
        if (chara > 0 && x1_calcUPGet(unit)->charaId == chara)
            return unit;
        if (first == 0)
            first = unit;
    }
    return chara > 0 ? 0 : first;
}

/* Whether a script of the effect still has tasks (sc_get.c's script records). */
static int script_running(int effect) {
    int script;

    for (script = 0; script < SCRIPT_COUNT; script++) {
        if (x1__scriptWork[script].dataTable != 0 && x1__scriptWork[script].event == effect &&
            x1__scriptWork[script].activeTasks != 0)
            return 1;
    }
    return 0;
}

static int enemy_owner(void) {
    return probe.owner > PROBE_PLAYER_CHARA_COUNT;
}

/* Sets up the owner's effect data as the effect viewer does, when no unit of the battle owns
 * the effect. */
static void set_up_owner(void) {
    int side = enemy_owner() ? 1 : 0;

    probe.ownerPresent = probe.owner <= 0 || side_unit(side, probe.owner) != 0;
    probe.setUp = 0;
    if (probe.ownerPresent)
        return;
    if (probe.owner > 0 && probe.owner <= PROBE_PLAYER_CHARA_COUNT) {
        /* An A.G.W.S. weapon effect: the viewer's character 17 with the weapon of the effect
         * (srsEftNo2WeaponID), whose effect file is then loaded into the weapon slot. */
        int weapon = 0;

        if ((unsigned int)(probe.effect - PROBE_WEAPON_EFFECT_FIRST) < PROBE_WEAPON_EFFECT_COUNT)
            weapon = x1_srsEftNo2WeaponID(probe.effect);
        /* The viewer starts with free player slots. In a battle all three hold the party, so
         * the last party member's slot is given back once (its own effects then no longer
         * play, which the probe does not need). */
        if (!probe.slotFreed) {
            BattleUnit **table;

            if (x1_unitTblGet(0, &table) >= 3 && table[2] != 0)
                x1_sefReleaseID(x1_calcUPGet(table[2])->charaId);
            probe.slotFreed = 1;
        }
        x1_sefSetupPlayer(probe.owner, weapon, 0, 0);
        probe.setUp = 1;
    } else if (enemy_owner()) {
        x1_sefSetupEnemy(probe.owner);
        probe.setUp = 1;
    }
}

static void start_effect(void) {
    SefEffectRequest request;
    BattleUnit *caster, *target;
    int casterSide;
    X1EffectCounts counts;

    if (probe.from == FROM_PARTY)
        casterSide = 0;
    else if (probe.from == FROM_ENEMY)
        casterSide = 1;
    else
        casterSide = enemy_owner() ? 1 : 0;
    caster = side_unit(casterSide, probe.owner);
    if (caster == 0)
        caster = side_unit(casterSide, 0);
    target = side_unit(1 - casterSide, 0);

    memset(&request, 0, sizeof(request));
    if (caster != 0) {
        request.source = caster->x1_actor;
        request.parent = (struct MapUnitRecord *)caster->weapon[0];
        request.size = x1_calcUPGet(caster)->sizeClass;
        request.character_id = (unsigned short)x1_calcUPGet(caster)->charaId;
    }
    if (target != 0) {
        request.target = target->x1_actor;
        request.size_copy = x1_calcUPGet(target)->sizeClass;
        request.character_id_copy = (unsigned short)x1_calcUPGet(target)->charaId;
        request.flags = x1_calcUPGet(target)->flags;
    }
    if (probe.owner > 0 && probe.setUp)
        request.character_id = (short)probe.owner;
    request.effect_no = (short)probe.effect;
    /* A hit, as the effect viewer asks for one (its special 1): the parts of an effect that
     * wait for the hit word (SEF_CATEGORY_WAIT_SPECIAL) play instead of ending. */
    request.special = probe.hit;
    request.reactionGate = (unsigned short)x1_cfEventGet();

    x1_sefGetCounts(&counts);
    probe.baseSchedulers = counts.schedulers;
    probe.baseObjects = x1_MEfObjActiveCount();
    probe.peakSchedulers = 0;
    probe.peakParticles = 0;
    probe.peakObjects = 0;
    (void)x1_run_report_battle_take_object_types();
    probe.objectTypes = 0;
    probe.quiet = 0;
    probe.startFrame = (unsigned long)zrt_clock_frame_count();
    x1_sefCreateEffect(&request);
    zlog_write(log_channel(), ZLOG_INFO, "effect %d start frame %lu caster %d target %d", probe.effect, probe.startFrame,
               caster != 0 ? x1_calcUPGet(caster)->charaId : -1, target != 0 ? x1_calcUPGet(target)->charaId : -1);
}

static void finish_effect(const char *how) {
    char types[64];
    char *out = types;
    int type;
    const char *name = x1_srsGetEsdData2(probe.effect);

    types[0] = 0;
    probe.objectTypes |= x1_run_report_battle_take_object_types();
    for (type = 0; type < 32; type++) {
        if (probe.objectTypes & (1u << type))
            out += snprintf(out, sizeof(types) - (size_t)(out - types), "%s%d", out == types ? "" : "+", type);
    }
    zlog_write(log_channel(), ZLOG_INFO,
               "effect %d name '%s' owner %d kind %d present %d setup %d start %lu end %lu frames %lu %s "
               "schedulers %d particles %d objects %d types %s",
               probe.effect, name != 0 ? name : "", probe.owner, probe.ownerKind, probe.ownerPresent, probe.setUp,
               probe.startFrame, (unsigned long)zrt_clock_frame_count(),
               (unsigned long)zrt_clock_frame_count() - probe.startFrame, how, probe.peakSchedulers, probe.peakParticles,
               probe.peakObjects, types[0] ? types : "-");
}


/* Ends the log of the technique in progress. */
static void close_technique(const char *how) {
    if (probe.phase != PHASE_PLAY)
        return;
    finish_effect(how);
    probe.phase = PHASE_GAP;
    probe.phaseFrame = 0;
}

/* The effect owner of a technique (srsAnalyzeEftNo of its effect), 0 for a common effect. */
static int technique_owner(int technique, int *effect) {
    TecRecord *record = x1_dataTecGet(technique);
    int owner = 0, kind = 0;

    *effect = record != 0 ? record->effectNo : 0;
    if (*effect > 0)
        x1_srsAnalyzeEftNo(*effect, &owner, &kind);
    return owner;
}

/* Whether some live unit of the battle can take the technique: its owner. A technique of a
 * common effect goes to a party unit. */
static int technique_caster(int technique, BattleUnit *unit) {
    int effect;
    int owner = technique_owner(technique, &effect);
    int enemy = (unit->work->flags & ACTOR_FLAG_ENEMY) != 0;

    if (probe.caster > 0)
        return x1_calcUPGet(unit)->charaId == probe.caster;
    if (owner <= 0)
        return !enemy;
    return x1_calcUPGet(unit)->charaId == owner;
}

int x1_effect_probe_command(BattleUnit *unit, int *technique, BattleUnit **target, int *slot) {
    int i, any, chosen = -1;
    BattleUnit **table;
    int count, k;

    if (!probe.techniques || probe.phase == PHASE_OFF || probe.phase == PHASE_DONE || probe.frame < probe.wait)
        return 0;
    close_technique("next_turn");
    for (i = 0; i < probe.count && chosen < 0; i++) {
        if (!probe.done[i] && technique_caster(probe.effects[i], unit))
            chosen = i;
    }
    if (chosen < 0) {
        /* Nothing for this unit: does any live unit still have a technique to take? */
        any = 0;
        count = x1_unitTblGet(2, &table);
        for (i = 0; i < probe.count && !any; i++) {
            if (probe.done[i])
                continue;
            for (k = 0; k < count && !any; k++) {
                if (table[k] != 0 && !(table[k]->work->flags & ACTOR_FLAG_DEAD) &&
                    technique_caster(probe.effects[i], table[k]))
                    any = 1;
            }
        }
        if (!any) {
            for (i = 0; i < probe.count; i++) {
                if (!probe.done[i])
                    zlog_write(log_channel(), ZLOG_INFO, "technique %d no caster in this battle", probe.effects[i]);
            }
            probe.phase = PHASE_DONE;
            zlog_write(log_channel(), ZLOG_INFO, "the probe played its techniques");
            if (probe.quit)
                zrt_coop_request_exit(Z_EXIT_QUIT);
            return 0;
        }
        /* A party unit without a technique ends its turn, so that the battle does not wait
         * for the pad. An enemy acts by its own program. */
        if (unit->work->flags & ACTOR_FLAG_ENEMY)
            return 0;
        *technique = 0;
        return 2;
    }
    probe.done[chosen] = 1;
    *technique = probe.effects[chosen];
    probe.owner = technique_owner(*technique, &probe.effect);
    probe.ownerKind = *technique; /* the technique, in the log's kind column */
    probe.ownerPresent = 1;
    probe.setUp = 0;
    *target = side_unit((unit->work->flags & ACTOR_FLAG_ENEMY) ? 0 : 1, 0);
    if (*target == 0)
        return 0;
    /* The weapon slot as the confused unit's turn gives it: none for an enemy or a unit
     * without a weapon. */
    *slot = ((unit->work->flags & ACTOR_FLAG_ENEMY) || x1_calcUPGet(unit)->weaponId[0] == 0) ? -1 : 0;
    probe.peakSchedulers = probe.peakParticles = probe.peakObjects = 0;
    (void)x1_run_report_battle_take_object_types();
    probe.objectTypes = 0;
    probe.startFrame = (unsigned long)zrt_clock_frame_count();
    probe.phase = PHASE_PLAY;
    probe.phaseFrame = 0;
    zlog_write(log_channel(), ZLOG_INFO, "technique %d effect %d start frame %lu caster %d target %d", *technique,
               probe.effect, probe.startFrame, x1_calcUPGet(unit)->charaId, x1_calcUPGet(*target)->charaId);
    return 1;
}

void x1_effect_probe_frame(void) {
    X1EffectCounts counts;
    int objects;

    if (!probe.parsed) {
        const char *spec = x1_boot_effect_probe_spec();

        probe.parsed = 1;
        if (spec == 0)
            return;
        if (!parse(spec)) {
            zlog_write(log_channel(), ZLOG_WARN,
                       "the game argument 'effect=%s' is not effect=N[+N|A-B...][,wait=N,slot=N,gap=N,from=party|enemy|auto,"
                       "quit=1], ignored",
                       spec);
            return;
        }
        probe.phase = PHASE_WAIT;
        zlog_write(log_channel(), ZLOG_INFO, "the probe plays %d effects after %d battle frames", probe.count,
                   probe.wait);
    }
    if (probe.phase == PHASE_OFF || probe.phase == PHASE_DONE)
        return;
    probe.frame++;
    probe.phaseFrame++;
    if (probe.techniques) {
        /* The acting units take the techniques (x1_effect_probe_command). The peaks of the
         * technique in progress are kept here. */
        if (probe.phase == PHASE_PLAY) {
            probe.objectTypes |= x1_run_report_battle_take_object_types();
            x1_sefGetCounts(&counts);
            objects = x1_MEfObjActiveCount();
            if (counts.schedulers > probe.peakSchedulers)
                probe.peakSchedulers = counts.schedulers;
            if (counts.particles > probe.peakParticles)
                probe.peakParticles = counts.particles;
            if (objects > probe.peakObjects)
                probe.peakObjects = objects;
            if (probe.phaseFrame >= probe.slot)
                close_technique("slot");
        }
        return;
    }
    switch (probe.phase) {
    case PHASE_WAIT:
        if (probe.frame < probe.wait)
            return;
        /* fall through: the next effect */
    case PHASE_GAP:
        if (probe.phase == PHASE_GAP && probe.phaseFrame < probe.gap)
            return;
        if (probe.next >= probe.count) {
            probe.phase = PHASE_DONE;
            zlog_write(log_channel(), ZLOG_INFO, "the probe played %d effects", probe.count);
            if (probe.quit)
                zrt_coop_request_exit(Z_EXIT_QUIT);
            return;
        }
        probe.effect = probe.effects[probe.next++];
        x1_srsAnalyzeEftNo(probe.effect, &probe.owner, &probe.ownerKind);
        set_up_owner();
        x1_sefLoadEffect(probe.effect, probe.owner > 0 ? probe.owner : 1);
        probe.phase = PHASE_LOAD;
        probe.phaseFrame = 0;
        return;
    case PHASE_LOAD:
        if (x1_sefCheckLoad() != 0 && probe.phaseFrame < PROBE_LOAD_FRAMES)
            return;
        if (x1_sefCheckLoad() != 0) {
            finish_effect("load_timeout");
            probe.phase = PHASE_GAP;
            probe.phaseFrame = 0;
            return;
        }
        probe.phase = PHASE_PLAY;
        probe.phaseFrame = 0;
        start_effect();
        return;
    case PHASE_PLAY:
        probe.objectTypes |= x1_run_report_battle_take_object_types();
        x1_sefGetCounts(&counts);
        objects = x1_MEfObjActiveCount();
        if (counts.schedulers - probe.baseSchedulers > probe.peakSchedulers)
            probe.peakSchedulers = counts.schedulers - probe.baseSchedulers;
        if (counts.particles > probe.peakParticles)
            probe.peakParticles = counts.particles;
        if (objects - probe.baseObjects > probe.peakObjects)
            probe.peakObjects = objects - probe.baseObjects;
        /* Over when the battle's own wait (sefIsFinishEffect, scenarioBatExecPhase50) passes, no
         * script of the effect runs any more and no new battle effect object is alive. */
        if (x1_sefIsFinishEffect(probe.effect) && !script_running(probe.effect) && objects <= probe.baseObjects &&
            counts.schedulers <= probe.baseSchedulers)
            probe.quiet++;
        else
            probe.quiet = 0;
        if (probe.phaseFrame >= PROBE_MIN_FRAMES && probe.quiet >= PROBE_SETTLE_FRAMES) {
            finish_effect("ended");
        } else if (probe.phaseFrame >= probe.slot) {
            /* The viewer's SQUARE: the effect's schedulers are killed so that the next starts alone. */
            finish_effect("slot");
            x1_sefKillEffect(probe.effect);
        } else {
            return;
        }
        /* An owner the probe set up gives its slot back, as the viewer's exit does. */
        if (probe.setUp)
            x1_sefReleaseID(probe.owner);
        probe.phase = PHASE_GAP;
        probe.phaseFrame = 0;
        return;
    default:
        return;
    }
}
