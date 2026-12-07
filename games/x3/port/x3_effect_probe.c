/* The effect probe of the port, see x3_effect_probe.h. */
#include "x3_effect_probe.h"

#include "x3_battle_pilot.h"
#include "main/poolBlock.h"
#include "main/srs.h"
#include "main/xglCdReadQueue.h"
#include "ov02/battle_sef.h"
#include "ov02/unit_tbl.h"

#include "zohar/zgame.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdlib.h>
#include <string.h>

/* Stops the effects of a unit with the category and event (battle_sef.c). */
void x3_unitReleaseSef(BattleUnit *battleUnit, s32 category, s32 event);

/* Effect keys: the category above bit 12 and the event below it (unitSpawnSef). */
#define EFFECT_CATEGORY_SHIFT 12
#define EFFECT_EVENT_MASK 0xFFF
#define EFFECT_CATEGORY_MAX 0x3FFFF
#define PROBE_MAX_EFFECTS 4096
#define PROBE_LOAD_FRAMES 300
#define PROBE_DEFAULT_WAIT 300
#define PROBE_DEFAULT_SLOT 150
#define PROBE_DEFAULT_GAP 20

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
    void *file;   /* the pool block of the effect file being read or played, null for none */
    int serial;   /* the read the completion belongs to */
    int arrived;  /* the read of serial has ended and the file is registered */
    void *orphan; /* a block whose read was still running when the battle ended */
} probe;

static int log_channel(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x3.effect_probe");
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

static int add_key(long category, long event) {
    if (probe.count >= PROBE_MAX_EFFECTS)
        return 0;
    probe.keys[probe.count++] = (int)((category << EFFECT_CATEGORY_SHIFT) | event);
    return 1;
}

/* One item of the list: CATEGORY.EVENT, CATEGORY or A-B. */
static int read_item(char *item) {
    char *dash = strchr(item, '-');
    char *dot = strchr(item, '.');
    long category, event, last, c;

    if (dash && !dot) {
        *dash++ = 0;
        if (!number(item, 1, EFFECT_CATEGORY_MAX, &category) || !number(dash, category, EFFECT_CATEGORY_MAX, &last))
            return 0;
        for (c = category; c <= last; c++) {
            if (!add_key(c, 1))
                return 0;
        }
        return 1;
    }
    event = 1;
    if (dot) {
        *dot++ = 0;
        if (!number(dot, 0, EFFECT_EVENT_MASK, &event))
            return 0;
    }
    return number(item, 1, EFFECT_CATEGORY_MAX, &category) && add_key(category, event);
}

void x3_effect_probe_reset(void) {
    memset(&probe, 0, sizeof(probe));
}

int x3_effect_probe_read(const char *spec) {
    char copy[1024];
    char *field, *next, *item, *after;
    int first = 1, ok = 1;

    memset(&probe, 0, sizeof(probe));
    probe.wait = PROBE_DEFAULT_WAIT;
    probe.slot = PROBE_DEFAULT_SLOT;
    probe.gap = PROBE_DEFAULT_GAP;
    if (!spec || strlen(spec) >= sizeof(copy))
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
                   "the game argument 'effect=%s' is not effect=CATEGORY[.EVENT]|A-B joined by +[,wait=N][,slot=N]"
                   "[,gap=N][,from=party|enemy][,quit=1], ignored",
                   spec ? spec : "");
        memset(&probe, 0, sizeof(probe));
        return 0;
    }
    probe.asked = 1;
    probe.phase = PHASE_WAIT;
    zlog_write(log_channel(), ZLOG_INFO, "the battle plays %d effects one after another (effect=%s)", probe.count,
               spec);
    return 1;
}

int x3_effect_probe_asked(void) {
    return probe.asked;
}

int x3_effect_probe_count(void) {
    return probe.count;
}

int x3_effect_probe_key(int index) {
    return index >= 0 && index < probe.count ? probe.keys[index] : -1;
}

/* The unit the effect starts on: the first living unit of the side. */
static BattleUnit *pick_caster(void) {
    BattleUnit **units;
    const int count = x3_unitTblGet(probe.enemy ? 1 : 0, &units);
    int i;

    for (i = 0; i < count; i++) {
        if (units[i] && units[i]->stats && units[i]->motionActor &&
            !(units[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE) && units[i]->stats->hp > 0)
            return units[i];
    }
    return 0;
}

static void next_phase(Phase phase) {
    probe.phase = phase;
    probe.phase_frame = 0;
}

/* The read of an effect file has ended (the disc queue's callback): the file is registered as the place's lists
 * register theirs (sceneListEffectParamReadDone). */
static void file_arrived(void *request) {
    CdFileRequest *read = request;

    if (read->fileBuffer == probe.orphan) {
        /* The battle ended while it was read. */
        probe.orphan = 0;
        x3_poolBlockFree(read->fileBuffer);
        return;
    }
    if (read->callbackParam != probe.serial)
        return;
    /* The read may end inside xglCdReadRecordAllocate, before start_load has the block. */
    probe.file = read->fileBuffer;
    x3_srsStartResourceLoad(read->fileBuffer, 0);
    probe.arrived = 1;
}

/* Gives the file of the last effect back: its image list and its pool block. */
static void release_file(void) {
    if (!probe.file)
        return;
    if (probe.arrived) {
        x3_srsReleaseEffectRecordsByResource(probe.file, 1);
        x3_poolBlockFree(probe.file);
    } else {
        probe.orphan = probe.file;
    }
    probe.file = 0;
    probe.arrived = 0;
}

/* Starts the read of the effect's file. Returns 0 when it has no file or the read could not start. */
static int start_load(int key) {
    CdFileRequest read;
    const char *path = (const char *)x3_srsEffectPrepare(key);

    if (!path)
        return 0;
    x3_xglCdFileRequestClear(&read);
    read.path = path;
    read.callback = file_arrived;
    read.callbackParam = ++probe.serial;
    read.channel = 0;
    probe.arrived = 0;
    probe.file = x3_xglCdReadRecordAllocate(&read);
    return probe.file != 0;
}

static void begin_load(void) {
    const int key = probe.keys[probe.next];

    probe.load_frames = 0;
    next_phase(PHASE_LOAD);
    if (!start_load(key)) {
        zlog_write(log_channel(), ZLOG_INFO, "effect probe: effect 0x%x.%d has no file to read, started as it is",
                   key >> EFFECT_CATEGORY_SHIFT, key & EFFECT_EVENT_MASK);
        probe.arrived = 1;
    }
}

void x3_effect_probe_battle_end(void) {
    if (!probe.asked)
        return;
    if (probe.caster && probe.phase == PHASE_PLAY) {
        const int key = probe.keys[probe.next];

        x3_unitReleaseSef(probe.caster, key >> EFFECT_CATEGORY_SHIFT, key & EFFECT_EVENT_MASK);
    }
    release_file();
    probe.caster = 0;
    if (probe.phase != PHASE_DONE)
        zlog_write(log_channel(), ZLOG_WARN, "effect probe: the battle ended with %d of %d effects played", probe.next,
                   probe.count);
    probe.phase = probe.phase == PHASE_DONE ? PHASE_DONE : PHASE_WAIT;
    probe.frame = 0;
}

void x3_effect_probe_frame(void) {
    const int key = probe.next < probe.count ? probe.keys[probe.next] : 0;
    const int category = key >> EFFECT_CATEGORY_SHIFT;
    const int event = key & EFFECT_EVENT_MASK;

    if (!probe.asked || probe.phase == PHASE_OFF || probe.phase == PHASE_DONE)
        return;
    probe.frame++;
    probe.phase_frame++;
    switch (probe.phase) {
    case PHASE_WAIT:
        /* The battle is set up and a party unit has the command input. */
        if (probe.frame < (unsigned long)probe.wait || !x3_battle_pilot_input_unit())
            break;
        if (!pick_caster())
            break;
        begin_load();
        break;
    case PHASE_LOAD:
        probe.load_frames++;
        if (probe.arrived || probe.load_frames >= PROBE_LOAD_FRAMES) {
            if (!probe.arrived)
                zlog_write(log_channel(), ZLOG_WARN,
                           "effect probe: the file of effect 0x%x.%d did not arrive in %d frames", category, event,
                           probe.load_frames);
            probe.caster = pick_caster();
            if (!probe.caster) {
                release_file();
                probe.next++;
                next_phase(PHASE_GAP);
                break;
            }
            probe.start_frame = probe.frame;
            x3_unitSpawnSef(probe.caster, category, event);
            next_phase(PHASE_PLAY);
        }
        break;
    case PHASE_PLAY:
        if (probe.phase_frame >= probe.slot) {
            zlog_write(log_channel(), ZLOG_INFO,
                       "effect probe: effect 0x%x.%d (key 0x%x) on unit %d: loaded in %d frames, started at frame %lu, "
                       "played %d frames",
                       category, event, key, probe.caster && probe.caster->stats ? probe.caster->stats->lookupKey : -1,
                       probe.load_frames, probe.start_frame, probe.phase_frame);
            if (probe.caster)
                x3_unitReleaseSef(probe.caster, category, event);
            release_file();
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
        begin_load();
        break;
    default: break;
    }
}
