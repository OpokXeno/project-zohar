/* The effect probe of the port, see x2_effect_probe.h. */
#include "x2_effect_probe.h"

#include "main/sef.h"
#include "ov01/choice_menu.h"
#include "ov01/think_dispatch.h"
#include "ov01/unit_cmd.h"
#include "ov01/unit_tbl.h"

#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Starts effect (group, record) on the unit's actor (ov01/cmd_exec.c). */
void x2_unitEffectStart(BattleUnit *object, int keyHigh, int keyLow);

/* Effect records: the key is the group above bit 12 and the record below it. */
#define EFFECT_GROUP_SHIFT 12
#define EFFECT_RECORD_MASK 0xFFF
#define EFFECT_GROUP_MAX 0x7FFF
#define PROBE_MAX_EFFECTS 4096
#define PROBE_LOAD_FRAMES 300
#define PROBE_DEFAULT_WAIT 300
#define PROBE_DEFAULT_SLOT 150
#define PROBE_DEFAULT_GAP 20
/* The cursor stage of the target selection: the party has the input. */
#define STAGE_CURSOR 0x4
#define PARTY_KEY_LIMIT 16

typedef enum Phase { PHASE_OFF, PHASE_WAIT, PHASE_LOAD, PHASE_PLAY, PHASE_GAP, PHASE_DONE } Phase;

static struct {
    int asked;
    int keys[PROBE_MAX_EFFECTS];
    int count;
    int next;
    int wait, slot, gap;
    int enemy;
    int quit;
    Phase phase;
    unsigned long frame;
    int phase_frame;
    int load_frames;
    unsigned long start_frame;
    BattleUnit *caster;
} probe;

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x2.effect_probe");
    return channel;
}

static int number(const char *text, long low, long high, long *out) {
    char *end = 0;
    long value;

    if (!text || !*text)
        return 0;
    value = strtol(text, &end, 0);
    if (*end != 0 || value < low || value > high)
        return 0;
    *out = value;
    return 1;
}

static int add_key(int group, int record) {
    if (probe.count >= PROBE_MAX_EFFECTS)
        return 0;
    probe.keys[probe.count++] = (group << EFFECT_GROUP_SHIFT) | record;
    return 1;
}

/* One item of the list: GROUP.RECORD, GROUP or A-B. */
static int read_item(char *item) {
    char *dash = strchr(item, '-');
    char *dot = strchr(item, '.');
    long group, record, last, g;

    if (dash && !dot) {
        *dash++ = 0;
        if (!number(item, 1, EFFECT_GROUP_MAX, &group) || !number(dash, group, EFFECT_GROUP_MAX, &last))
            return 0;
        for (g = group; g <= last; g++) {
            if (!add_key((int)g, 1))
                return 0;
        }
        return 1;
    }
    record = 1;
    if (dot) {
        *dot++ = 0;
        if (!number(dot, 0, EFFECT_RECORD_MASK, &record))
            return 0;
    }
    return number(item, 1, EFFECT_GROUP_MAX, &group) && add_key((int)group, (int)record);
}

int x2_effect_probe_read(const char *spec) {
    char copy[1024];
    char *field, *next, *item, *after;
    int first = 1, ok = 1;

    memset(&probe, 0, sizeof(probe));
    probe.wait = PROBE_DEFAULT_WAIT;
    probe.slot = PROBE_DEFAULT_SLOT;
    probe.gap = PROBE_DEFAULT_GAP;
    if (strlen(spec) >= sizeof(copy))
        ok = 0;
    else
        strcpy(copy, spec);
    for (field = ok ? copy : 0; ok && field; field = next, first = 0) {
        next = strchr(field, ',');
        if (next)
            *next++ = 0;
        if (first) {
            for (item = field; ok && item; item = after) {
                after = strchr(item, '+');
                if (after)
                    *after++ = 0;
                ok = read_item(item);
            }
        } else {
            long value;

            if (strncmp(field, "wait=", 5) == 0)
                ok = number(field + 5, 0, 100000000, &value) && ((probe.wait = (int)value), 1);
            else if (strncmp(field, "slot=", 5) == 0)
                ok = number(field + 5, 1, 100000000, &value) && ((probe.slot = (int)value), 1);
            else if (strncmp(field, "gap=", 4) == 0)
                ok = number(field + 4, 0, 100000000, &value) && ((probe.gap = (int)value), 1);
            else if (strncmp(field, "from=", 5) == 0) {
                ok = strcmp(field + 5, "party") == 0 || strcmp(field + 5, "enemy") == 0;
                probe.enemy = strcmp(field + 5, "enemy") == 0;
            } else if (strcmp(field, "quit=1") == 0)
                probe.quit = 1;
            else if (strcmp(field, "quit=0") != 0)
                ok = 0;
        }
    }
    if (!ok || probe.count == 0) {
        zlog_write(log_channel(), ZLOG_WARN,
                   "the game argument 'effect=%s' is not effect=GROUP[.RECORD]|A-B joined by +[,wait=N][,slot=N][,gap=N]"
                   "[,from=party|enemy][,quit=1], ignored",
                   spec);
        memset(&probe, 0, sizeof(probe));
        return 0;
    }
    probe.asked = 1;
    probe.phase = PHASE_WAIT;
    zlog_write(log_channel(), ZLOG_INFO, "the battle plays %d effects one after another (effect=%s)", probe.count, spec);
    return 1;
}

int x2_effect_probe_asked(void) {
    return probe.asked;
}

int x2_effect_probe_count(void) {
    return probe.count;
}

int x2_effect_probe_key(int index) {
    return index >= 0 && index < probe.count ? probe.keys[index] : -1;
}

/* The unit that casts: the first living unit of the side. */
static BattleUnit *pick_caster(void) {
    BattleUnit **units;
    int count = x2_unitTblGet(probe.enemy ? 1 : 0, &units);
    int i;

    for (i = 0; i < count; i++) {
        if (units[i] && units[i]->unit && !(units[i]->flags & UNIT_FLAG_DOWN))
            return units[i];
    }
    return 0;
}

static void next_phase(Phase phase) {
    probe.phase = phase;
    probe.phase_frame = 0;
}

void x2_effect_probe_frame(void) {
    const BattleState *state;
    const int key = probe.next < probe.count ? probe.keys[probe.next] : 0;
    const int group = key >> EFFECT_GROUP_SHIFT;
    const int record = key & EFFECT_RECORD_MASK;

    if (!probe.asked || probe.phase == PHASE_OFF || probe.phase == PHASE_DONE)
        return;
    probe.frame++;
    probe.phase_frame++;
    state = x2_manWorkGet();
    switch (probe.phase) {
    case PHASE_WAIT:
        /* The battle is loaded and a unit has the input. */
        if (probe.frame < (unsigned long)probe.wait || !(state->flags & STAGE_CURSOR))
            break;
        probe.caster = pick_caster();
        if (!probe.caster)
            break;
        next_phase(PHASE_LOAD);
        probe.load_frames = 0;
        x2_sefLoadEffect(key, group);
        break;
    case PHASE_LOAD:
        probe.load_frames++;
        if (x2_sefCheckLoad() == 0 || probe.load_frames >= PROBE_LOAD_FRAMES) {
            if (x2_sefCheckLoad() != 0)
                zlog_write(log_channel(), ZLOG_WARN, "effect probe: effect %d.%d did not finish loading in %d frames",
                           group, record, probe.load_frames);
            probe.caster = pick_caster();
            if (!probe.caster) {
                next_phase(PHASE_GAP);
                break;
            }
            probe.start_frame = probe.frame;
            x2_unitEffectStart(probe.caster, group, record);
            next_phase(PHASE_PLAY);
        }
        break;
    case PHASE_PLAY:
        if (probe.phase_frame >= probe.slot) {
            zlog_write(log_channel(), ZLOG_INFO,
                       "effect probe: effect %d.%d (key 0x%x) of unit %d: loaded in %d frames, started at frame %lu, "
                       "played %d frames",
                       group, record, key, probe.caster ? probe.caster->stats->key : -1, probe.load_frames,
                       probe.start_frame, probe.phase_frame);
            x2_sefKillEffect(-1);
            probe.next++;
            next_phase(PHASE_GAP);
        }
        break;
    case PHASE_GAP:
        if (probe.phase_frame < probe.gap)
            break;
        if (probe.next >= probe.count) {
            probe.phase = PHASE_DONE;
            zlog_write(log_channel(), ZLOG_INFO, "effect probe: the list of %d effects is done", probe.count);
            if (probe.quit)
                zrt_coop_request_exit(Z_EXIT_QUIT);
            break;
        }
        next_phase(PHASE_LOAD);
        probe.load_frames = 0;
        x2_sefLoadEffect(probe.keys[probe.next], probe.keys[probe.next] >> EFFECT_GROUP_SHIFT);
        break;
    default: break;
    }
}
