/* The game's tester actions of the debug overlay (x2_debug_actions.h).
 *
 * Every action that touches the game's records runs at the field gate and does what the game's
 * own code does for the same change:
 *   travel       the place change of the scripts (runtime.c) and of the map objects: the next place
 *                and the entry key are written, the field loop leaves for the place
 *   flag         xglFlagsSet, as the script native setFlag
 *   event_flag   gameWork.eventFlags, as the event natives
 *   money        msgBalanceSet
 *   recover      the party members' slots of the battle slot table, to the maxima of
 *                calcTotalParaMenu
 *   debug_text   x2_debug_tools_set_enabled, which runs between two frames
 *   flags_copy   a copy of the flag area of the save image (gameSaveData.scriptFlags), kept and put back
 *   travel_back  the place the last travel left, with the entry key it was entered by
 *   display      the world layers of the overlay (the original's drawers of the map objects draw nothing)
 *   the look     light, map_color, clear_color, fog, wind, light_hold, light_restore and light_text: the
 *                values the scripts' light, map colour and fog calls write (gameWork.lights,
 *                gameWork.mapColor, gameWork.fogDist and fogColor, the clear colour of the render
 *                services) and the wind table of the dynamics. They are plain records that the draws read,
 *                so they run between two frames, not at the gate. The field's gate also keeps the held
 *                values (x2_debug_light_frame) */
#include "x2_debug_actions.h"

#include "x2_boot.h"
#include "x2_debug_content.h"
#include "x2_debug_tools.h"
#include "main/game_data.h"
#include "main/msg_balance.h"
#include "main/pt_member.h"
#include "main/TiWindBase.h"
#include "main/xenoActor.h"
#include "main/xgl_flags.h"
#include "main/xgl_render.h"
#include "main/undulate.h"
#include "main/ytachi_test.h"
#include "ov01/calc.h"
#include "ov01/unit_cmd.h"

#include "x2_files.h"
#include "zohar/zfs.h"
#include "zohar/zdbg_content.h"
#include "zohar/zlog.h"
#include "zohar/zstr.h"
#include "zohar/zdbg.h"
#include "zohar/zdbg_world.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* The flag area of the save image: the bytes the script's flag calls address. */
#define FLAG_AREA_BITS (0x100 * 8)
/* Widest field the flag call takes: a count of 32 gives an empty mask in the original's code. */
#define FLAG_FIELD_MAX 31
#define EVENT_FLAG_COUNT 512
/* The value msgBalanceReset starts a new game with. */
#define BALANCE_MAX 10000000
/* Bits of gameWork.control that keep the player from the field: a cut scene, a script, the
 * bits the field's menu check refuses (0x40008400), and the map that has just loaded. */
#define CONTROL_NO_FIELD (CONTROL_CFE_SCENE | 0x40008400)

extern int x2_uwamonoCurrentIndex;

/* ---- The gate ---- */

static int sInGate;
static int sGateTaken;
static int sOriginMap = -1, sOriginEntry = -1;

static void x2_debug_light_frame(void);

int x2_debug_gate(void) {
    x2_debug_light_frame();
    if (zdbg_actions_pending_count() <= 0)
        return 0;
    sInGate = 1;
    sGateTaken = 0;
    zdbg_actions_run_pending(ZDBG_AT_GAME_GATE);
    sInGate = 0;
    return sGateTaken;
}

const char *x2_debug_gate_wait_reason(void) {
    if (!x2_debug_in_game())
        return "x2.debug.wait.not_field";
    if (x2_gameWork.encounterReaction != -1)
        return "x2.debug.wait.battle";
    if (x2_gameWork.nextMap != -1)
        return "x2.debug.wait.leaving";
    if (x2_gameWork.control & CONTROL_PAUSED)
        return "x2.debug.wait.paused";
    if (x2_gameWork.control & CONTROL_MAP_LOADED)
        return "x2.debug.wait.loading";
    if (x2_gameWork.control & CONTROL_NO_FIELD)
        return "x2.debug.wait.script";
    if (x2_uwamonoCurrentIndex < 0)
        return "x2.debug.wait.no_player";
    return 0;
}

/* The actions' condition at the gate: an action that took the frame (a travel) leaves the next
 * ones for the next frame of the field. */
static const char *at_gate(void *user) {
    (void)user;
    if (!sInGate)
        return "x2.debug.wait.gate";
    if (sGateTaken)
        return "x2.debug.wait.taken";
    return x2_debug_gate_wait_reason();
}

const char *x2_debug_action_at_gate(void *user) {
    return at_gate(user);
}

void x2_debug_action_take_frame(void) {
    sGateTaken = 1;
}

static void result_text(char *result, size_t size, const char *key, const char *const *args, int count) {
    x2_debug_format(result, size, 1, key, args, count);
}

static void number_text(char *out, size_t size, int value) {
    snprintf(out, size, "%d", value);
}

/* ---- The places ---- */

/* The places of the data (a place script cf\scNNNN.sb), found once per set of discs. */
#define PLACE_CHOICES_MAX 512
static ZdbgChoice sPlaceChoices[PLACE_CHOICES_MAX];
static char sPlaceNames[PLACE_CHOICES_MAX][8];
static int sPlaceCount, sPlaceDiscs = -1;

int x2_debug_place_choices(ZdbgChoice *out, int max) {
    int discs = x2_files_discs(), place, i;

    if (x2_files_system() == 0)
        return 0;
    if (sPlaceDiscs != discs) {
        sPlaceDiscs = discs;
        sPlaceCount = 0;
        for (place = 0; place <= 9999 && sPlaceCount < PLACE_CHOICES_MAX; place++) {
            if (!x2_boot_place_exists(place))
                continue;
            snprintf(sPlaceNames[sPlaceCount], sizeof(sPlaceNames[0]), "%04d", place);
            sPlaceChoices[sPlaceCount].value = place;
            sPlaceChoices[sPlaceCount].name = sPlaceNames[sPlaceCount];
            sPlaceChoices[sPlaceCount].label = 0;
            sPlaceCount++;
        }
    }
    for (i = 0; i < sPlaceCount && i < max; i++)
        out[i] = sPlaceChoices[i];
    return sPlaceCount;
}

/* ---- Maps alone ---- */

/* The game's table of map models: entry 0 is the folder, then one name per map number. */
extern char *x2_xglCdMapModelNames[362];
u8 *x2_resParseFileGroup(u8 *text, int kind, int *out);
#define MAP_TABLE_SIZE 362
/* The entry key x2.map asks for when it wants the map's first entry: no map has it. */
#define MAP_FIRST_ENTRY 0x7fff
static ZdbgChoice sMapChoices[MAP_TABLE_SIZE];
static int sMapCount, sMapDiscs = -1;
static const char *sMapSwap;
static int sMapFallback;

static int map_on_disc(const char *name) {
    char path[64];
    ZfsFile *file;

    /* The model (.pxy): a set with only its script image (.bin), as E2_EVE63 to E2_EVE85, draws nothing. */
    snprintf(path, sizeof(path), "model\\map\\%s.pxy", name);
    file = zfs_open(x2_files_system(), path);
    if (file == 0)
        return 0;
    zfs_close(file);
    return 1;
}

int x2_debug_map_choices(ZdbgChoice *out, int max) {
    int discs = x2_files_discs(), i;

    if (x2_files_system() == 0)
        return 0;
    if (sMapDiscs != discs) {
        sMapDiscs = discs;
        sMapCount = 0;
        for (i = 1; i < MAP_TABLE_SIZE && x2_xglCdMapModelNames[i] != 0; i++) {
            if (!map_on_disc(x2_xglCdMapModelNames[i]))
                continue;
            sMapChoices[sMapCount].value = i;
            sMapChoices[sMapCount].name = x2_xglCdMapModelNames[i];
            sMapChoices[sMapCount].label = 0;
            sMapCount++;
        }
    }
    for (i = 0; i < sMapCount && i < max; i++)
        out[i] = sMapChoices[i];
    return sMapCount;
}

static int map_choices(void *user, ZdbgChoice *out, int max) {
    (void)user;
    return x2_debug_map_choices(out, max);
}

int x2_debug_map_swap(int id) {
    const char *name = sMapSwap;
    int swapped = id;

    if (name == 0)
        return id;
    sMapSwap = 0;
    sMapFallback = 1;
    /* The resource id of a map is its group's base and its number in the table, as the resource lists name it. */
    x2_resParseFileGroup((u8 *)name, 0x20000, &swapped);
    zlog_write(zlog_channel("x2.debug"), ZLOG_INFO, "place %04d loads the map %s (resource 0x%x) in place of 0x%x",
               x2_gameWork.mapId, name, (unsigned)swapped, (unsigned)id);
    return swapped;
}

int x2_debug_map_entry_fallback(void) {
    int fallback = sMapFallback;

    sMapFallback = 0;
    if (!fallback || x2_uwamonoEntryCountPtr == 0 || x2_uwamonoEntryCountPtr->recordCount == 0)
        return -1;
    return 0;
}

/* ---- The actions ---- */

static int run_travel(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char place[16], entry[16];
    const char *args[2] = {place, entry};
    (void)user;
    (void)texts;

    /* A place without a script cannot load: the script machine has no image to start for it. */
    if (!x2_boot_place_exists(values[0])) {
        number_text(place, sizeof(place), values[0]);
        result_text(result, size, "x2.debug.travel.no_place", args, 1);
        return Z_ERROR_NOT_FOUND;
    }
    /* The way back: the place the travel leaves and the entry key it was entered by. */
    if (x2_gameWork.mapId != values[0] || x2_gameWork.entryKey != values[1]) {
        sOriginMap = x2_gameWork.mapId;
        sOriginEntry = x2_gameWork.entryKey;
    }
    x2_gameWork.nextMap = values[0];
    x2_gameWork.entryKey = values[1];
    sMapSwap = 0;
    sGateTaken = 1;
    number_text(place, sizeof(place), values[0]);
    number_text(entry, sizeof(entry), values[1]);
    result_text(result, size, "x2.debug.travel.done", args, 2);
    return Z_OK;
}

/* The original debug menu's map change, in Episode II's terms: the place that runs loads again, with the chosen
 * map in place of its first one (x2_resCmdMap), and the player at the map's entry. */
static int run_map(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char place[16];
    const char *args[2];
    (void)user;
    (void)texts;

    if (values[0] < 1 || values[0] >= MAP_TABLE_SIZE || x2_xglCdMapModelNames[values[0]] == 0)
        return Z_ERROR_INVALID_ARGUMENT;
    sMapSwap = x2_xglCdMapModelNames[values[0]];
    sMapFallback = 0;
    x2_gameWork.nextMap = x2_gameWork.mapId;
    x2_gameWork.entryKey = values[1] < 0 ? MAP_FIRST_ENTRY : values[1];
    sGateTaken = 1;
    number_text(place, sizeof(place), x2_gameWork.mapId);
    args[0] = sMapSwap;
    args[1] = place;
    result_text(result, size, "x2.debug.map.done", args, 2);
    return Z_OK;
}

static int run_flag(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char offset[16], width[16], before[16], after[16];
    const char *args[4] = {offset, width, before, after};
    int old;
    (void)user;
    (void)texts;

    if (values[0] + values[1] > FLAG_AREA_BITS) {
        char last[16];
        const char *range[2] = {offset, last};

        number_text(offset, sizeof(offset), values[0]);
        number_text(last, sizeof(last), values[0] + values[1] - 1);
        result_text(result, size, "x2.debug.flag.range", range, 2);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    old = x2_xglFlagsSet(values[0], values[1], values[2]);
    number_text(offset, sizeof(offset), values[0]);
    number_text(width, sizeof(width), values[1]);
    number_text(before, sizeof(before), old);
    number_text(after, sizeof(after), x2_xglFlagsGet(values[0], values[1]));
    result_text(result, size, "x2.debug.flag.done", args, 4);
    return Z_OK;
}

static int run_event_flag(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char index[16], before[16], after[16];
    const char *args[3] = {index, before, after};
    (void)user;
    (void)texts;

    number_text(index, sizeof(index), values[0]);
    number_text(before, sizeof(before), x2_gameWork.eventFlags[values[0]]);
    x2_gameWork.eventFlags[values[0]] = (signed char)values[1];
    number_text(after, sizeof(after), x2_gameWork.eventFlags[values[0]]);
    result_text(result, size, "x2.debug.event_flag.done", args, 3);
    return Z_OK;
}

static int run_money(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char before[16], after[16];
    const char *args[2] = {before, after};
    (void)user;
    (void)texts;

    number_text(before, sizeof(before), x2_msgBalanceGet());
    x2_msgBalanceSet(values[0]);
    number_text(after, sizeof(after), x2_msgBalanceGet());
    result_text(result, size, "x2.debug.money.done", args, 2);
    return Z_OK;
}

static int run_recover(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char count[16];
    const char *args[1] = {count};
    int slot, members = 0;
    (void)user;
    (void)values;
    (void)texts;

    for (slot = 0; slot < PARTY_SLOTS; slot++) {
        const PartyMember *member = x2_ptState.slots[slot];
        StatBlock *total, *held;

        if (member == 0)
            continue;
        /* The block with the maxima that equipment and level give (the menus' figures), and the
         * slot that keeps the member's HP and EP between the field and the battles. */
        total = x2_calcTotalParaMenu(member->id);
        held = x2_battleSlotGet(member->id);
        if (total == 0 || held == 0)
            continue;
        held->hp = total->maxHp;
        held->ep = total->maxEp;
        members++;
    }
    number_text(count, sizeof(count), members);
    result_text(result, size, "x2.debug.recover.done", args, 1);
    return Z_OK;
}

static int run_debug_text(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char state[32];
    const char *args[1] = {state};
    (void)user;
    (void)texts;

    x2_debug_tools_set_enabled(values[0]);
    snprintf(state, sizeof(state), "%s", zstr_english(values[0] ? "x2.debug.on" : "x2.debug.off"));
    result_text(result, size, "x2.debug.debug_text.done", args, 1);
    return Z_OK;
}

/* ---- The place a travel left ---- */

int x2_debug_travel_origin(int *place, int *entry) {
    if (sOriginMap < 0)
        return 0;
    *place = sOriginMap;
    *entry = sOriginEntry;
    return 1;
}

static int run_travel_back(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char place[16], entry[16];
    const char *args[2] = {place, entry};
    (void)user;
    (void)values;
    (void)texts;

    if (sOriginMap < 0) {
        result_text(result, size, "x2.debug.travel_back.none", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    /* The same change of place as the travel action: the next place and the entry key. */
    number_text(place, sizeof(place), sOriginMap);
    number_text(entry, sizeof(entry), sOriginEntry);
    x2_gameWork.nextMap = sOriginMap;
    x2_gameWork.entryKey = sOriginEntry;
    sMapSwap = 0;
    sGateTaken = 1;
    result_text(result, size, "x2.debug.travel_back.done", args, 2);
    return Z_OK;
}

/* ---- Flags ---- */

static unsigned char sFlagCopy[sizeof(x2_SaveData.scriptFlags)];
static int sFlagCopyKept;

static int run_flags_copy(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;

    if (values[0]) {
        memcpy(sFlagCopy, x2_SaveData.scriptFlags, sizeof(sFlagCopy));
        sFlagCopyKept = 1;
        result_text(result, size, "x2.debug.flags_copy.kept", 0, 0);
        return Z_OK;
    }
    if (!sFlagCopyKept) {
        result_text(result, size, "x2.debug.flags_copy.none", 0, 0);
        return Z_ERROR_NOT_FOUND;
    }
    memcpy(x2_SaveData.scriptFlags, sFlagCopy, sizeof(sFlagCopy));
    result_text(result, size, "x2.debug.flags_copy.restored", 0, 0);
    return Z_OK;
}

int x2_debug_flags_copy_kept(void) {
    return sFlagCopyKept;
}

/* ---- The world layers ---- */

static int run_display(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    static const char *const layers[4] = {"x2.actors", "x2.objects", "x2.entries", "x2.camera"};
    char shown[8];
    const char *args[1] = {shown};
    int i, count = 0;
    (void)user;
    (void)texts;

    for (i = 0; i < 4; i++) {
        zdbg_world_layer_set(layers[i], values[i] != 0);
        count += values[i] != 0;
    }
    number_text(shown, sizeof(shown), count);
    result_text(result, size, "x2.debug.display.done", args, 1);
    return Z_OK;
}

/* ---- The look of the scene ---- */

/* The kinds of value the look actions change. Before the first change of a kind the values of that kind are
 * kept; light_restore writes them back. */
enum { LOOK_LIGHT = 1, LOOK_MAP = 2, LOOK_CLEAR = 4, LOOK_FOG = 8, LOOK_WIND = 16 };
#define LIGHT_SETS 16
#define WIND_SLOTS 4
#define LOOK_HOLDABLE (LOOK_LIGHT | LOOK_MAP | LOOK_CLEAR | LOOK_FOG)

typedef struct Look {
    GameWorkLights lights;
    Vector4 map_color;
    DoublewordAlignedVector4 fog_dist;
    Vector4 fog_color;
    unsigned clear;
} Look;

/* A wind the action wrote. The collision sets' wind animation writes the table every frame, so the gate writes
 * the wind of the action again each frame until light_restore. */
typedef struct WindEntry {
    int used, on, speed, dx, dy, dz, global;
} WindEntry;

typedef struct SavedActorFog {
    struct XenoActor *actor;
    DoublewordAlignedVector4 fog_dist;
    DoublewordAlignedVector4 fog_color;
    int draw_flags;
} SavedActorFog;

static Look sSaved;  /* the scene's own values, kind by kind, before the first change */
static Look sTester; /* the values as the last change left them */
static SavedActorFog sSavedActorFog[MAP_RECORD_COUNT];
static unsigned sSavedKinds;
static int sHoldOn; /* the hold is on: the kinds changed so far, and those changed later, are written every frame */
static WindEntry sWind[2][WIND_SLOTS]; /* [0] directional, [1] point */

/* The look actions wait for a place that has loaded: a scene start writes the light, the map colour and the fog
 * of the place (and an event of the place its own), so values written before it would be lost. */
static const char *need_game(void *user) {
    (void)user;
    if (!x2_debug_in_game())
        return "x2.debug.wait.not_field";
    if (x2_gameWork.control & CONTROL_MAP_LOADED)
        return "x2.debug.wait.loading";
    return 0;
}

static unsigned clear_color_get(void) {
    return (unsigned)x2_ClearEnv.value.color_r | (unsigned)x2_ClearEnv.value.color_g << 8 |
           (unsigned)x2_ClearEnv.value.color_b << 16 | (unsigned)x2_ClearEnv.value.color_a << 24;
}

/* Keeps the live values of the kinds that were not kept yet, and notes the live values of kind as the tester's. */
static void look_keep(unsigned kind) {
    if (!(sSavedKinds & kind)) {
        if (kind == LOOK_LIGHT)
            sSaved.lights = x2_gameWork.lights;
        if (kind == LOOK_MAP)
            sSaved.map_color = x2_gameWork.mapColor;
        if (kind == LOOK_CLEAR)
            sSaved.clear = clear_color_get();
        if (kind == LOOK_FOG) {
            int i;

            sSaved.fog_dist = x2_gameWork.fogDist;
            sSaved.fog_color = x2_gameWork.fogColor;
            for (i = 0; i < MAP_RECORD_COUNT; i++) {
                struct XenoActor *actor = x2_uwamonoRecords[i].body.actor;

                sSavedActorFog[i].actor = actor;
                if (actor != 0) {
                    sSavedActorFog[i].fog_dist = actor->fogDist;
                    sSavedActorFog[i].fog_color = actor->fogColor;
                    sSavedActorFog[i].draw_flags = actor->drawFlags;
                }
            }
        }
        sSavedKinds |= kind;
    }
}

static void look_note(unsigned kind) {
    if (kind == LOOK_LIGHT)
        sTester.lights = x2_gameWork.lights;
    if (kind == LOOK_MAP)
        sTester.map_color = x2_gameWork.mapColor;
    if (kind == LOOK_CLEAR)
        sTester.clear = clear_color_get();
    if (kind == LOOK_FOG) {
        sTester.fog_dist = x2_gameWork.fogDist;
        sTester.fog_color = x2_gameWork.fogColor;
    }
}

static void look_write(const Look *look, unsigned kinds) {
    if (kinds & LOOK_LIGHT)
        x2_gameWork.lights = look->lights;
    if (kinds & LOOK_MAP)
        x2_gameWork.mapColor = look->map_color;
    if (kinds & LOOK_CLEAR)
        x2_xglRenderClearColor(look->clear);
    if (kinds & LOOK_FOG) {
        x2_gameWork.fogDist = look->fog_dist;
        x2_gameWork.fogColor = look->fog_color;
    }
}

/* The map objects blend their light to the light set of the area they stand in when the area changes
 * (uwamonoStartAreaBlend runs when a record's lightArea differs from the area). Setting the area to -1 makes the
 * records that use set start that blend again. A set of -1 means every record. */
static void lights_refresh(int set) {
    int i;

    for (i = 0; i < MAP_RECORD_COUNT; i++) {
        if (x2_uwamonoRecords[i].body.actor != 0 && (set < 0 || x2_uwamonoRecords[i].lightArea == set))
            x2_uwamonoRecords[i].lightArea = -1;
    }
}

static void wind_write(int point, int index) {
    const WindEntry *w = &sWind[point][index];

    if (!w->used)
        return;
    if (point) {
        x2_tiWindPointSetEnabled((u32)index, w->on);
        if (w->on) {
            x2_tiWindPointSetSpeed((u32)index, (float)w->speed / 100.0f);
            x2_tiWindPointSetRadius((u32)index, 0.0f, w->global);
        }
    } else {
        x2_tiWindDirSetEnabled((u32)index, w->on);
        if (w->on) {
            x2_tiWindDirSetDirection((u32)index, (float)w->dx / 100.0f, (float)w->dy / 100.0f, (float)w->dz / 100.0f);
            x2_tiWindDirSetSpeed((u32)index, (float)w->speed / 100.0f);
            x2_tiWindDirSetRadius((u32)index, 0.0f, w->global);
        }
    }
}

/* Called by the field's gate every frame of the field, before anything else: writes the held kinds and the winds
 * of the actions again, as the game's own code writes them again at the start of a scene or a frame. */
static void x2_debug_light_frame(void) {
    int point, index;

    if (sHoldOn && (sSavedKinds & LOOK_HOLDABLE))
        look_write(&sTester, sSavedKinds & LOOK_HOLDABLE);
    for (point = 0; point < 2; point++) {
        for (index = 0; index < WIND_SLOTS; index++)
            wind_write(point, index);
    }
}

static void normalize3(float v[3]) {
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    if (length > 0.0f) {
        v[0] /= length;
        v[1] /= length;
        v[2] /= length;
    }
}

static const char *const kLightKinds[5] = {"ambient", "light1", "light2", "light3", "fourth"};

static int run_light(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int set = values[0], kind = values[1];
    char set_text[8];
    const char *args[2] = {set_text, kLightKinds[kind]};
    float color[3], direction[3];
    GameWorkLights *lights = &x2_gameWork.lights;
    int i;
    (void)user;
    (void)texts;

    look_keep(LOOK_LIGHT);
    /* What the script call setLight writes: the colour out of 256, the direction out of 100, normalised. */
    for (i = 0; i < 3; i++) {
        color[i] = (float)values[2 + i] / 256.0f;
        direction[i] = (float)values[5 + i] / 100.0f;
    }
    normalize3(direction);
    if (kind == 0) {
        for (i = 0; i < 3; i++)
            lights->ambient[set][i] = color[i];
    } else if (kind <= 3) {
        for (i = 0; i < 3; i++) {
            lights->direction[set][kind - 1][i] = direction[i];
            lights->color[set][kind - 1][i] = color[i];
        }
        lights->direction[set][kind - 1][3] = 1.0f;
        lights->color[set][kind - 1][3] = 1.0f;
    } else {
        if (values[5] == 0 && values[6] == 0 && values[7] == 0) {
            lights->type4Direction[set][3] = 0.0f;
        } else {
            for (i = 0; i < 3; i++)
                lights->type4Direction[set][i] = direction[i];
            lights->type4Direction[set][3] = 1.0f;
        }
        lights->type4Value[set] = values[2] == 0 && values[3] == 0 && values[4] == 0 ? 0.2f : color[0];
    }
    look_note(LOOK_LIGHT);
    lights_refresh(set);
    number_text(set_text, sizeof(set_text), set);
    result_text(result, size, "x2.debug.light.done", args, 2);
    return Z_OK;
}

static int run_map_color(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char r[16], g[16], b[16];
    const char *args[3] = {r, g, b};
    (void)user;
    (void)texts;

    look_keep(LOOK_MAP);
    /* Stage setColor: out of 255. */
    x2_gameWork.mapColor.x = (float)values[0] / 255.0f;
    x2_gameWork.mapColor.y = (float)values[1] / 255.0f;
    x2_gameWork.mapColor.z = (float)values[2] / 255.0f;
    look_note(LOOK_MAP);
    number_text(r, sizeof(r), values[0]);
    number_text(g, sizeof(g), values[1]);
    number_text(b, sizeof(b), values[2]);
    result_text(result, size, "x2.debug.map_color.done", args, 3);
    return Z_OK;
}

static int run_clear_color(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char r[16], g[16], b[16];
    const char *args[3] = {r, g, b};
    (void)user;
    (void)texts;

    look_keep(LOOK_CLEAR);
    x2_xglRenderClearColor((unsigned)values[0] | (unsigned)values[1] << 8 | (unsigned)values[2] << 16 |
                           (unsigned)x2_ClearEnv.value.color_a << 24);
    look_note(LOOK_CLEAR);
    number_text(r, sizeof(r), values[0]);
    number_text(g, sizeof(g), values[1]);
    number_text(b, sizeof(b), values[2]);
    result_text(result, size, "x2.debug.clear_color.done", args, 3);
    return Z_OK;
}

static int run_fog(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char near_text[16], far_text[16];
    const char *args[2] = {near_text, far_text};
    int i;
    (void)user;
    (void)texts;

    look_keep(LOOK_FOG);
    /* The script call setFog with the key -1: the map's fog and the fog of every model of a map record.
     * The distances are out of 100, the colour out of 256. */
    x2_gameWork.fogDist.x = (float)values[0] / 100.0f;
    x2_gameWork.fogDist.y = (float)values[1] / 100.0f;
    x2_gameWork.fogDist.z = (float)values[2] / 100.0f;
    x2_gameWork.fogDist.w = (float)values[3] / 100.0f;
    x2_gameWork.fogColor.x = (float)values[4];
    x2_gameWork.fogColor.y = (float)values[5];
    x2_gameWork.fogColor.z = (float)values[6];
    for (i = 0; i < MAP_RECORD_COUNT; i++) {
        struct XenoActor *actor = x2_uwamonoRecords[i].body.actor;

        if (actor == 0)
            continue;
        actor->fogDist.x = x2_gameWork.fogDist.x;
        actor->fogDist.y = x2_gameWork.fogDist.y;
        actor->fogDist.z = x2_gameWork.fogDist.z;
        actor->fogDist.w = x2_gameWork.fogDist.w;
        actor->fogColor.x = x2_gameWork.fogColor.x;
        actor->fogColor.y = x2_gameWork.fogColor.y;
        actor->fogColor.z = x2_gameWork.fogColor.z;
        actor->drawFlags |= 0x1; /* XENO_DRAW_COLOR: apply the colour block, as setFog sets it */
    }
    look_note(LOOK_FOG);
    number_text(near_text, sizeof(near_text), values[0]);
    number_text(far_text, sizeof(far_text), values[1]);
    result_text(result, size, values[0] == 0 || values[1] == 0 ? "x2.debug.fog.off" : "x2.debug.fog.done", args, 2);
    return Z_OK;
}

static int run_wind(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    const int point = values[0] != 0, index = values[1];
    WindEntry *w = &sWind[point][index];
    char slot[8];
    const char *args[2] = {point ? "point" : "directional", slot};
    (void)user;
    (void)texts;

    w->used = 1;
    w->on = values[2] != 0;
    w->speed = values[3];
    w->dx = values[4];
    w->dy = values[5];
    w->dz = values[6];
    w->global = values[7] != 0;
    sSavedKinds |= LOOK_WIND;
    wind_write(point, index);
    number_text(slot, sizeof(slot), index);
    result_text(result, size, w->on ? "x2.debug.wind.on" : "x2.debug.wind.off", args, 2);
    return Z_OK;
}

static int run_light_hold(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;

    sHoldOn = values[0] != 0;
    result_text(result, size, sHoldOn ? "x2.debug.light_hold.on" : "x2.debug.light_hold.off", 0, 0);
    return Z_OK;
}

static int run_light_restore(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int point, index;
    (void)user;
    (void)values;
    (void)texts;

    if (!sSavedKinds) {
        result_text(result, size, "x2.debug.light_restore.none", 0, 0);
        return Z_OK;
    }
    look_write(&sSaved, sSavedKinds & LOOK_HOLDABLE);
    if (sSavedKinds & LOOK_LIGHT)
        lights_refresh(-1);
    if (sSavedKinds & LOOK_FOG) {
        int i;

        for (i = 0; i < MAP_RECORD_COUNT; i++) {
            struct XenoActor *actor = x2_uwamonoRecords[i].body.actor;

            if (actor == 0)
                continue;
            if (sSavedActorFog[i].actor == actor) {
                actor->fogDist = sSavedActorFog[i].fog_dist;
                actor->fogColor = sSavedActorFog[i].fog_color;
                actor->drawFlags = (actor->drawFlags & ~0x1) | (sSavedActorFog[i].draw_flags & 0x1);
            } else {
                actor->fogDist = x2_gameWork.fogDist;
                actor->fogColor.x = x2_gameWork.fogColor.x;
                actor->fogColor.y = x2_gameWork.fogColor.y;
                actor->fogColor.z = x2_gameWork.fogColor.z;
            }
        }
    }
    for (point = 0; point < 2; point++) {
        for (index = 0; index < WIND_SLOTS; index++) {
            if (sWind[point][index].used) {
                sWind[point][index].on = 0;
                wind_write(point, index);
                sWind[point][index].used = 0;
            }
        }
    }
    sSavedKinds = 0;
    sHoldOn = 0;
    result_text(result, size, "x2.debug.light_restore.done", 0, 0);
    return Z_OK;
}

static int channel_of(void) {
    static int channel = -1;

    if (channel < 0)
        channel = zlog_channel("x2");
    return channel;
}

static int to_percent(float value, float scale) {
    return (int)lroundf(value * scale);
}

/* The look as the lines that make it again: the console lines of the actions, or the script calls. Only the
 * kinds the actions changed are written, and of the light sets only those that differ from the kept ones. */
static void look_text(int script) {
    const GameWorkLights *now = &x2_gameWork.lights, *was = &sSaved.lights;
    int set, kind, wrote = 0;

    if (sSavedKinds & LOOK_LIGHT) {
        for (set = 0; set < LIGHT_SETS; set++) {
            if (memcmp(now->ambient[set], was->ambient[set], sizeof(now->ambient[set])) != 0) {
                int r = to_percent(now->ambient[set][0], 256), g = to_percent(now->ambient[set][1], 256),
                    b = to_percent(now->ambient[set][2], 256);

                zlog_write(channel_of(), ZLOG_INFO, script ? "look: setLight(%d, 0, %d, %d, %d, 0, 0, 0);"
                                                            : "look: x2.light set=%d kind=ambient r=%d g=%d b=%d",
                           set, r, g, b);
                wrote++;
            }
            for (kind = 1; kind <= 3; kind++) {
                if (memcmp(now->direction[set][kind - 1], was->direction[set][kind - 1], 16) != 0 ||
                    memcmp(now->color[set][kind - 1], was->color[set][kind - 1], 16) != 0) {
                    const float *c = now->color[set][kind - 1], *d = now->direction[set][kind - 1];

                    if (script)
                        zlog_write(channel_of(), ZLOG_INFO, "look: setLight(%d, %d, %d, %d, %d, %d, %d, %d);", set, kind,
                                   to_percent(c[0], 256), to_percent(c[1], 256), to_percent(c[2], 256),
                                   to_percent(d[0], 100), to_percent(d[1], 100), to_percent(d[2], 100));
                    else
                        zlog_write(channel_of(), ZLOG_INFO,
                                   "look: x2.light set=%d kind=%s r=%d g=%d b=%d dx=%d dy=%d dz=%d", set,
                                   kLightKinds[kind], to_percent(c[0], 256), to_percent(c[1], 256),
                                   to_percent(c[2], 256), to_percent(d[0], 100), to_percent(d[1], 100),
                                   to_percent(d[2], 100));
                    wrote++;
                }
            }
            if (memcmp(now->type4Direction[set], was->type4Direction[set], sizeof(now->type4Direction[set])) != 0 ||
                now->type4Value[set] != was->type4Value[set]) {
                const float *d = now->type4Direction[set];
                const int r = to_percent(now->type4Value[set], 256);
                const int dx = d[3] != 0.0f ? to_percent(d[0], 100) : 0;
                const int dy = d[3] != 0.0f ? to_percent(d[1], 100) : 0;
                const int dz = d[3] != 0.0f ? to_percent(d[2], 100) : 0;

                if (script)
                    zlog_write(channel_of(), ZLOG_INFO, "look: setLight(%d, 4, %d, 0, 0, %d, %d, %d);", set, r, dx, dy,
                               dz);
                else
                    zlog_write(channel_of(), ZLOG_INFO,
                               "look: x2.light set=%d kind=%s r=%d g=0 b=0 dx=%d dy=%d dz=%d", set, kLightKinds[4], r,
                               dx, dy, dz);
                wrote++;
            }
        }
    }
    if (sSavedKinds & LOOK_MAP) {
        const int r = to_percent(x2_gameWork.mapColor.x, 255), g = to_percent(x2_gameWork.mapColor.y, 255),
                  b = to_percent(x2_gameWork.mapColor.z, 255);

        zlog_write(channel_of(), ZLOG_INFO, script ? "look: setMapColor(%d, %d, %d);" : "look: x2.map_color r=%d g=%d b=%d",
                   r, g, b);
        wrote++;
    }
    if (sSavedKinds & LOOK_CLEAR) {
        const unsigned c = clear_color_get();

        zlog_write(channel_of(), ZLOG_INFO, "look: x2.clear_color r=%u g=%u b=%u", c & 0xff, (c >> 8) & 0xff,
                   (c >> 16) & 0xff);
        wrote++;
    }
    if (sSavedKinds & LOOK_FOG) {
        const DoublewordAlignedVector4 *d = &x2_gameWork.fogDist;
        const Vector4 *c = &x2_gameWork.fogColor;
        const int v[7] = {to_percent(d->x, 100), to_percent(d->y, 100), to_percent(d->z, 100), to_percent(d->w, 100),
                          to_percent(c->x, 1),   to_percent(c->y, 1),   to_percent(c->z, 1)};

        zlog_write(channel_of(), ZLOG_INFO,
                   script ? "look: setFog(-1, %d, %d, %d, %d, %d, %d, %d);"
                          : "look: x2.fog near=%d far=%d min=%d max=%d r=%d g=%d b=%d",
                   v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
        wrote++;
    }
    if (!wrote)
        zlog_write(channel_of(), ZLOG_INFO, "look: nothing was changed");
}

static int run_light_text(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)texts;

    look_text(values[0]);
    result_text(result, size, "x2.debug.light_text.done", 0, 0);
    return Z_OK;
}

/* For tests: the kinds kept and the kinds held. */
unsigned x2_debug_light_state(unsigned *held) {
    if (held)
        *held = sHoldOn ? sSavedKinds & LOOK_HOLDABLE : 0;
    return sSavedKinds;
}

/* ---- Registration ---- */

static void add(const char *id, const char *label_key, const char *help_key, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), ZdbgSafePoint point,
                unsigned flags) {
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = id;
    a.label_key = label_key;
    a.help_key = help_key;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = point;
    a.unavailable = point == ZDBG_AT_GAME_GATE ? at_gate : 0;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

static void add_free(const char *id, const char *label_key, const char *help_key, const ZdbgParam *params,
                     int count, int (*run)(void *, const int *, const char *const *, char *, size_t),
                     unsigned flags) {
    ZdbgActionDesc a;

    memset(&a, 0, sizeof(a));
    a.id = id;
    a.label_key = label_key;
    a.help_key = help_key;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = ZDBG_AT_ANY_FRAME;
    a.unavailable = need_game;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

static int light_kind_choices(void *user, ZdbgChoice *out, int max) {
    int i;
    (void)user;

    for (i = 0; i < 5 && i < max; i++) {
        out[i].value = i;
        out[i].name = kLightKinds[i];
        out[i].label = 0;
    }
    return 5;
}

static int wind_kind_choices(void *user, ZdbgChoice *out, int max) {
    static const char *const names[2] = {"directional", "point"};
    int i;
    (void)user;

    for (i = 0; i < 2 && i < max; i++) {
        out[i].value = i;
        out[i].name = names[i];
        out[i].label = 0;
    }
    return 2;
}

static int text_form_choices(void *user, ZdbgChoice *out, int max) {
    static const char *const names[2] = {"actions", "script"};
    int i;
    (void)user;

    for (i = 0; i < 2 && i < max; i++) {
        out[i].value = i;
        out[i].name = names[i];
        out[i].label = 0;
    }
    return 2;
}

void x2_debug_actions_register(void) {
    static const ZdbgParam travel[] = {
        {"map", ZDBG_PARAM_INT, 1, 9999, 1010, 0},
        {"entry", ZDBG_PARAM_INT, -2, 32767, -1, 0},
    };
    static const ZdbgParam map[] = {
        {"map", ZDBG_PARAM_CHOICE, 0, 0, 0, map_choices},
        {"entry", ZDBG_PARAM_INT, -1, 32767, -1, 0},
    };
    static const ZdbgParam flag[] = {
        {"offset", ZDBG_PARAM_INT, 0, FLAG_AREA_BITS - 1, 0, 0},
        {"count", ZDBG_PARAM_INT, 1, FLAG_FIELD_MAX, 1, 0},
        {"value", ZDBG_PARAM_INT, 0, 0x7fffffff, 1, 0},
    };
    static const ZdbgParam event_flag[] = {
        {"index", ZDBG_PARAM_INT, 0, EVENT_FLAG_COUNT - 1, 0, 0},
        {"value", ZDBG_PARAM_INT, -128, 127, 1, 0},
    };
    static const ZdbgParam money[] = {
        {"amount", ZDBG_PARAM_INT, 0, BALANCE_MAX, 100000, 0},
    };
    static const ZdbgParam debug_text[] = {
        {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam flags_copy[] = {
        {"keep", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam display[] = {
        {"actors", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"objects", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"entries", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"camera", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
    };
    static const ZdbgParam light[] = {
        {"set", ZDBG_PARAM_INT, 0, LIGHT_SETS - 1, 0, 0},
        {"kind", ZDBG_PARAM_CHOICE, 0, 0, 1, light_kind_choices},
        {"r", ZDBG_PARAM_INT, 0, 255, 128, 0},
        {"g", ZDBG_PARAM_INT, 0, 255, 128, 0},
        {"b", ZDBG_PARAM_INT, 0, 255, 128, 0},
        {"dx", ZDBG_PARAM_INT, -100, 100, 0, 0},
        {"dy", ZDBG_PARAM_INT, -100, 100, -100, 0},
        {"dz", ZDBG_PARAM_INT, -100, 100, 0, 0},
    };
    static const ZdbgParam map_color[] = {
        {"r", ZDBG_PARAM_INT, 0, 2550, 255, 0},
        {"g", ZDBG_PARAM_INT, 0, 2550, 255, 0},
        {"b", ZDBG_PARAM_INT, 0, 2550, 255, 0},
    };
    static const ZdbgParam clear_color[] = {
        {"r", ZDBG_PARAM_INT, 0, 255, 0, 0},
        {"g", ZDBG_PARAM_INT, 0, 255, 0, 0},
        {"b", ZDBG_PARAM_INT, 0, 255, 0, 0},
    };
    static const ZdbgParam fog[] = {
        {"near", ZDBG_PARAM_INT, 0, 99999999, 50000, 0},
        {"far", ZDBG_PARAM_INT, 0, 99999999, 200000, 0},
        {"min", ZDBG_PARAM_INT, 0, 100000, 0, 0},
        {"max", ZDBG_PARAM_INT, 0, 100000, 100, 0},
        {"r", ZDBG_PARAM_INT, 0, 255, 128, 0},
        {"g", ZDBG_PARAM_INT, 0, 255, 128, 0},
        {"b", ZDBG_PARAM_INT, 0, 255, 128, 0},
    };
    static const ZdbgParam wind[] = {
        {"kind", ZDBG_PARAM_CHOICE, 0, 0, 0, wind_kind_choices},
        {"index", ZDBG_PARAM_INT, 0, WIND_SLOTS - 1, 0, 0},
        {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
        {"speed", ZDBG_PARAM_INT, -100000, 100000, 100, 0},
        {"dx", ZDBG_PARAM_INT, -100, 100, 100, 0},
        {"dy", ZDBG_PARAM_INT, -100, 100, 0, 0},
        {"dz", ZDBG_PARAM_INT, -100, 100, 0, 0},
        {"global", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam hold[] = {
        {"on", ZDBG_PARAM_BOOL, 0, 0, 1, 0},
    };
    static const ZdbgParam text_form[] = {
        {"form", ZDBG_PARAM_CHOICE, 0, 0, 0, text_form_choices},
    };

    add("x2.travel", "x2.debug.action.travel", "x2.debug.action.travel.help", travel, 2, run_travel,
        ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.map", "x2.debug.action.map", "x2.debug.action.map.help", map, 2, run_map, ZDBG_AT_GAME_GATE,
        ZDBG_CHANGES_GAME);
    add("x2.flag", "x2.debug.action.flag", "x2.debug.action.flag.help", flag, 3, run_flag, ZDBG_AT_GAME_GATE,
        ZDBG_CHANGES_GAME);
    add("x2.event_flag", "x2.debug.action.event_flag", "x2.debug.action.event_flag.help", event_flag, 2,
        run_event_flag, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.money", "x2.debug.action.money", "x2.debug.action.money.help", money, 1, run_money, ZDBG_AT_GAME_GATE,
        ZDBG_CHANGES_GAME);
    add("x2.recover", "x2.debug.action.recover", "x2.debug.action.recover.help", 0, 0, run_recover,
        ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    /* The font's switch touches no record of the game's play: it runs between two frames. */
    add("x2.flags_copy", "x2.debug.action.flags_copy", "x2.debug.action.flags_copy.help", flags_copy, 1,
        run_flags_copy, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.travel_back", "x2.debug.action.travel_back", "x2.debug.action.travel_back.help", 0, 0, run_travel_back,
        ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add_free("x2.display", "x2.debug.action.display", "x2.debug.action.display.help", display, 4, run_display, 0);
    add_free("x2.light", "x2.debug.action.light", "x2.debug.action.light.help", light, 8, run_light, ZDBG_CHANGES_GAME);
    add_free("x2.map_color", "x2.debug.action.map_color", "x2.debug.action.map_color.help", map_color, 3,
             run_map_color, ZDBG_CHANGES_GAME);
    add_free("x2.clear_color", "x2.debug.action.clear_color", "x2.debug.action.clear_color.help", clear_color, 3,
             run_clear_color, ZDBG_CHANGES_GAME);
    add_free("x2.fog", "x2.debug.action.fog", "x2.debug.action.fog.help", fog, 7, run_fog, ZDBG_CHANGES_GAME);
    add_free("x2.wind", "x2.debug.action.wind", "x2.debug.action.wind.help", wind, 8, run_wind, ZDBG_CHANGES_GAME);
    add_free("x2.light_hold", "x2.debug.action.light_hold", "x2.debug.action.light_hold.help", hold, 1,
             run_light_hold, ZDBG_CHANGES_GAME);
    add_free("x2.light_restore", "x2.debug.action.light_restore", "x2.debug.action.light_restore.help", 0, 0,
             run_light_restore, ZDBG_CHANGES_GAME);
    add_free("x2.light_text", "x2.debug.action.light_text", "x2.debug.action.light_text.help", text_form, 1,
             run_light_text, 0);
    add("x2.debug_text", "x2.debug.action.debug_text", "x2.debug.action.debug_text.help", debug_text, 1,
        run_debug_text, ZDBG_AT_ANY_FRAME, 0);
}
