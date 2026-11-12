/* The game's panels of the debug overlay, drawn with the overlay's C calls (zohar/zdbg.h). */
#include "x1_debug_panels.h"

#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/res_get_path.h"
#include "main/script.h"
#include "main/xgl_flags.h"
#include "main/xgl_mc.h"
#include "x1_script_debug.h"
#include "x1_sound_hw.h"
#include "ssd/ssd_init.h"
#include "ssd/ssd_wave.h"

#include "zohar/za.h"
#include "zohar/zdbg_content.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* main/res_get_path.c */
extern GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT];

/* main/xgl_flags.c */
int x1_xglFlagsGet(int bit_offset, int bit_count);

/* The flag area: the bytes of the save block that the script's flag calls address. */
#define FLAG_AREA_OFFSET 0x74
#define FLAG_AREA_BYTES 0x10000
#define FLAG_AREA_BITS (FLAG_AREA_BYTES * 8)
#define FLAGS_PER_PAGE 256
#define FLAG_LOG_SIZE 256

/* The resource table is worth a look from 90 % of its slots on. */
#define RESOURCE_SLOTS_WARNING (GAME_RESOURCE_COUNT * 9 / 10)

/* ---- Audio ---- */

static float sPeakHold[2];
static float sPeakHistory[120];
static int sPeakNext;
static int sOnlyActive = 1;
static bool sAudioDetails;

static const char *phase_name(int phase) {
    static const char *const names[] = {"off", "attack", "decay", "sustain", "release"};

    return phase >= 0 && phase < 5 ? names[phase] : "?";
}

static void peak_bar(const char *side, int peak, float *hold) {
    char text[64];
    float level = (float)peak / 32768.0f;
    float db = peak > 0 ? 20.0f * (float)log10((double)level) : -99.0f;

    if (level > *hold)
        *hold = level;
    else
        *hold *= 0.97f;
    snprintf(text, sizeof(text), "%s %6.1f dB  (recent peak %.0f %%)", side, (double)db, (double)(*hold * 100.0f));
    zdbg_progress_bar(level > 1.0f ? 1.0f : level, 0, text);
}

/* What a voice plays: the wave bank of the sound driver whose sound memory holds the voice's
 * sample start, and the sample of that bank that starts there. Returns 0 when no bank holds it. */
static int voice_source(const ZaVoiceInfo *info, int *bank_id, int *sample, const char **name) {
    const SsdWaveBank *bank;

    for (bank = x1_SsdWork.wave_banks; bank != 0; bank = bank->next) {
        unsigned int offset;
        int i;

        if (info->sample_start < bank->spu_address || info->sample_start >= bank->spu_address + bank->body_size)
            continue;
        offset = info->sample_start - bank->spu_address;
        *bank_id = bank->bank_id;
        *sample = -1;
        *name = "";
        for (i = 0; bank->samples != 0 && i < bank->sample_count; i++) {
            if (bank->samples[i].body_offset == offset) {
                *sample = i;
                *name = bank->samples[i].name;
                break;
            }
        }
        return 1;
    }
    return 0;
}

static void draw_audio(void *user) {
    ZaBank *bank = x1_sound_hw_bank();
    int peak[2];
    int voices;
    int active = 0;
    int v;
    int stream;
    bool only_active = sOnlyActive != 0;

    (void)user;
    if (bank == 0) {
        zdbg_text("The sound driver has not started: no sound plays yet.");
        return;
    }
    voices = za_bank_voice_count(bank);
    za_bank_take_peak(bank, &peak[0], &peak[1]);
    peak_bar("left ", peak[0], &sPeakHold[0]);
    zdbg_tooltip("The loudest sample of the mix since the last look, in decibels below full scale (0 dB is the "
                 "loudest the output can play). The recent peak falls back slowly.");
    peak_bar("right", peak[1], &sPeakHold[1]);
    sPeakHistory[sPeakNext] = (float)(peak[0] > peak[1] ? peak[0] : peak[1]) / 32768.0f;
    sPeakNext = (sPeakNext + 1) % 120;
    zdbg_plot_lines("##peak", sPeakHistory, 120, sPeakNext, 0.0f, 1.0f, 40.0f);
    zdbg_tooltip("The peak of the mix over the last looks, from silence at the bottom to full scale at the top.");
    for (stream = 0; stream < ZA_PCM_STREAMS; stream++) {
        ZaPcmStreamInfo info;

        za_pcm_stream_info(bank, stream, &info);
        if (info.pulled)
            zdbg_text("Streamed sound %d: playing, fed by the sound driver from the disc as it plays, volume %.0f %%",
                      stream + 1, 100.0 * (double)info.volume_left / ZA_PCM_VOLUME_UNITY);
        else if (info.queued > 0)
            zdbg_text("Streamed sound %d: playing, %.2f s buffered, volume %.0f %%", stream + 1,
                      (double)info.queued / 48000.0, 100.0 * (double)info.volume_left / ZA_PCM_VOLUME_UNITY);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "Streamed sound %d: not playing", stream + 1);
        zdbg_tooltip("Sound that does not come from the voices: movies, streamed speech and music read from the "
                     "disc as it plays.");
    }
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;

        za_voice_info(bank, v, &info);
        if (info.active)
            active++;
    }
    zdbg_text("%d of %d voices playing", active, voices);
    zdbg_tooltip("The console's sound chip plays at most 48 sounds at once, one per voice. A sound that finds no "
                 "free voice is not played, in the original as here.");
    if (zdbg_checkbox("only the voices playing", &only_active))
        sOnlyActive = only_active;
    zdbg_same_line();
    zdbg_checkbox("details (sound memory addresses, raw values)", &sAudioDetails);
    if (!zdbg_begin_table("voices", sAudioDetails ? 9 : 6, 0))
        return;
    zdbg_table_column("voice");
    zdbg_table_column("plays");
    zdbg_table_column("envelope");
    zdbg_table_column("pitch");
    zdbg_table_column("volume left");
    zdbg_table_column("volume right");
    if (sAudioDetails) {
        zdbg_table_column("block");
        zdbg_table_column("sample start");
        zdbg_table_column("last sample");
    }
    zdbg_table_headers();
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;
        char text[64];
        int bank_id, sample;
        const char *name;
        double ratio;

        za_voice_info(bank, v, &info);
        if (sOnlyActive && !info.active && info.phase == ZA_PHASE_OFF)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", v);
        zdbg_table_next_column();
        if (voice_source(&info, &bank_id, &sample, &name)) {
            if (sample >= 0)
                zdbg_text("bank %d, sample %d %.16s", bank_id, sample, name);
            else
                zdbg_text("bank %d", bank_id);
        } else {
            zdbg_text_state(ZDBG_STATE_INACTIVE, "no bank");
        }
        zdbg_tooltip("The sound driver's wave bank that holds the voice's sound, and the sample of the bank with its "
                     "name in the bank file.");
        zdbg_table_next_column();
        snprintf(text, sizeof(text), "%s %.0f %%", info.active ? phase_name(info.phase) : "idle",
                 100.0 * (double)info.envelope / ZA_ENVELOPE_MAX);
        zdbg_push_id(v);
        zdbg_progress_bar((float)info.envelope / (float)ZA_ENVELOPE_MAX, 140.0f, text);
        zdbg_pop_id();
        zdbg_tooltip("The loudness curve of the note: attack, decay, sustain while held, release after the key is "
                     "let go, and its level now.");
        zdbg_table_next_column();
        ratio = (double)info.pitch / (double)ZA_PITCH_UNITY;
        if (ratio > 0)
            zdbg_text("%.2f x (%+.1f semitones)", ratio, 12.0 * log2(ratio));
        else
            zdbg_text("0");
        zdbg_tooltip("The speed the sample is played at, against its recorded speed: 2 x is an octave higher.");
        zdbg_table_next_column();
        zdbg_text("%.0f %%", 100.0 * fabs((double)info.volume_left) / 0x7FFF);
        zdbg_table_next_column();
        zdbg_text("%.0f %%", 100.0 * fabs((double)info.volume_right) / 0x7FFF);
        if (sAudioDetails) {
            zdbg_table_next_column();
            zdbg_text("0x%06x +%d", (unsigned int)info.block_address, info.sample_index);
            zdbg_table_next_column();
            zdbg_text("0x%06x", (unsigned int)info.sample_start);
            zdbg_table_next_column();
            zdbg_text("%d", (int)info.sample);
        }
    }
    zdbg_end_table();
    if (sAudioDetails)
        zdbg_text("%llu frames of sound mixed since the start (48000 a second)",
                  (unsigned long long)za_bank_frames_rendered(bank));
}

/* ---- Events and flags ---- */

typedef struct FlagChange {
    unsigned long long frame;
    int flag;
    int value;
} FlagChange;

static unsigned char sFlagCopy[FLAG_AREA_BYTES];
static int sFlagCopyValid;
static FlagChange sFlagLog[FLAG_LOG_SIZE];
static unsigned int sFlagLogTotal;
static int sFlagPage;
static int sFlagSearch;
static int sFlagField[2] = {0, 1};
static bool sFlagDetails;

/* Finds the flags that changed since the last look and logs them with the game frame. Runs at
 * the program's turn whether the panel is shown or not, so that no change is missed: it only
 * reads the flag area. */
static void flags_track(void *user, const ZdbgDetectorContext *context) {
    const unsigned char *now = &x1_SaveData[FLAG_AREA_OFFSET];
    int byte;

    (void)user;
    if (!sFlagCopyValid) {
        memcpy(sFlagCopy, now, FLAG_AREA_BYTES);
        sFlagCopyValid = 1;
        return;
    }
    if (memcmp(sFlagCopy, now, FLAG_AREA_BYTES) == 0)
        return;
    for (byte = 0; byte < FLAG_AREA_BYTES; byte++) {
        unsigned int diff = (unsigned int)(sFlagCopy[byte] ^ now[byte]);
        int bit;

        for (bit = 0; diff != 0 && bit < 8; bit++) {
            if (diff & (1u << bit)) {
                FlagChange *change = &sFlagLog[sFlagLogTotal % FLAG_LOG_SIZE];

                change->frame = (unsigned long long)context->frame;
                change->flag = byte * 8 + bit;
                change->value = (now[byte] >> bit) & 1;
                sFlagLogTotal++;
            }
        }
    }
    memcpy(sFlagCopy, now, FLAG_AREA_BYTES);
}

static int flag_get(int number) {
    return (x1_SaveData[FLAG_AREA_OFFSET + (number >> 3)] >> (number & 7)) & 1;
}

/* What the game loop is doing, from GameLoopState.kind. */
static const char *game_mode_text(int kind) {
    switch (kind) {
    case GAME_MODE_INIT: return "starting the next mode";
    case GAME_MODE_PAUSE: return "the pause menu";
    case GAME_MODE_CF_MAIN: return "the field";
    case GAME_MODE_CF_EVENT: return "an event in the field";
    case GAME_MODE_BATTLE: return "a battle";
    case GAME_MODE_EVT_DEBUG: return "the event debugger";
    case GAME_MODE_EVT_TOOLS: return "the event tools";
    case GAME_MODE_DEBUG_MENU: return "the debug menu";
    default: return "an unknown mode";
    }
}

static void draw_flags(void *user) {
    int total_set = 0;
    int highest = -1;
    int row;
    int col;
    int page_set = 0;
    unsigned int i;
    char line[160];
    X1ScriptSlotInfo slot;
    int id = x1_GameLoopState.current_event_id;
    unsigned long long now = (unsigned long long)zrt_clock_frame_count();

    (void)user;
    x1_SCRIPT_getSlot(0, &slot);
    if (id & 0x10000000)
        zdbg_text("Event scene ev%04d, entrance %d.", id & 0x0FFFFFFF, (int)x1_GameLoopState.entrance);
    else
        zdbg_text("Field place cf%04d, map %d, entrance %d.", id & 0x0FFFFFFF, (int)x1_GameLoopState.map_number,
                  (int)x1_GameLoopState.entrance);
    zdbg_text("The game is in %s%s. Scene script: %s.", game_mode_text(x1_GameLoopState.kind),
              x1_GameLoopState.kind == GAME_MODE_CF_MAIN && x1_GameLoopState.controlled_actor != 0
                  ? ", the player in control"
                  : "",
              slot.active != 0 ? slot.active : "none");
    zdbg_checkbox("details (mode and loop words)", &sFlagDetails);
    if (sFlagDetails)
        zdbg_text("mode %u, mode detail %u, sub id %u, loop flags 0x%08x", (unsigned int)x1_GameLoopState.kind,
                  (unsigned int)x1_GameLoopState.kindDetail, (unsigned int)x1_GameLoopState.event_sub_id,
                  (unsigned int)x1_GameLoopState.flags);
    zdbg_separator();

    for (i = 0; i < FLAG_AREA_BYTES; i++) {
        unsigned int b = x1_SaveData[FLAG_AREA_OFFSET + i];
        int bit = 0;

        while (b != 0) {
            if (b & 1) {
                total_set++;
                highest = (int)i * 8 + bit;
            }
            b >>= 1;
            bit++;
        }
    }
    if (total_set > 0)
        zdbg_text("%d story flags are set; the highest set is flag %d.", total_set, highest);
    else
        zdbg_text("No story flag is set.");
    zdbg_tooltip("The story flags are the bits of a 64 KiB area of the saved game (524288 flags) that the scripts "
                 "set and test. A flag has only a number.");
    zdbg_input_int("flag number##search", &sFlagSearch);
    if (sFlagSearch < 0)
        sFlagSearch = 0;
    if (sFlagSearch >= FLAG_AREA_BITS)
        sFlagSearch = FLAG_AREA_BITS - 1;
    zdbg_same_line();
    if (zdbg_button("show its page"))
        sFlagPage = sFlagSearch / FLAGS_PER_PAGE;
    zdbg_text_state(flag_get(sFlagSearch) ? ZDBG_STATE_GOOD : ZDBG_STATE_INACTIVE, "flag %d is %s", sFlagSearch,
                    flag_get(sFlagSearch) ? "set" : "clear");
    zdbg_input_int("page##page", &sFlagPage);
    if (sFlagPage < 0)
        sFlagPage = 0;
    if (sFlagPage >= FLAG_AREA_BITS / FLAGS_PER_PAGE)
        sFlagPage = FLAG_AREA_BITS / FLAGS_PER_PAGE - 1;
    zdbg_tooltip("A page shows 256 flags, # for a set flag and . for a clear one.");
    for (row = 0; row < FLAGS_PER_PAGE / 16; row++) {
        size_t used = 0;
        int base = sFlagPage * FLAGS_PER_PAGE + row * 16;

        used += (size_t)snprintf(line + used, sizeof(line) - used, "%6d ", base);
        for (col = 0; col < 16; col++) {
            int value = flag_get(base + col);

            page_set += value;
            used += (size_t)snprintf(line + used, sizeof(line) - used, "%c%s", value ? '#' : '.', col == 7 ? "  " : " ");
        }
        zdbg_text("%s", line);
    }
    zdbg_text("%d set on this page (flags %d to %d)", page_set, sFlagPage * FLAGS_PER_PAGE,
              sFlagPage * FLAGS_PER_PAGE + FLAGS_PER_PAGE - 1);
    zdbg_input_int("first flag of a number##fo", &sFlagField[0]);
    zdbg_input_int("flags in the number##fb", &sFlagField[1]);
    zdbg_tooltip("Scripts also keep counters in several flags in a row: this reads them as one number, the first "
                 "flag the lowest bit.");
    if (sFlagField[0] < 0)
        sFlagField[0] = 0;
    if (sFlagField[1] < 1)
        sFlagField[1] = 1;
    if (sFlagField[1] > 32)
        sFlagField[1] = 32;
    if (sFlagField[0] + sFlagField[1] <= FLAG_AREA_BITS)
        zdbg_text("their number is %d (0x%x)", x1_xglFlagsGet(sFlagField[0], sFlagField[1]),
                  (unsigned int)x1_xglFlagsGet(sFlagField[0], sFlagField[1]));
    zdbg_separator();

    zdbg_text("Changes of the story flags: %u since the session started, newest first (game frame %llu now)",
              sFlagLogTotal, now);
    zdbg_tooltip("Watched at every game turn, also while this panel is closed. A star marks the changes of the last "
                 "four seconds.");
    if (zdbg_begin_child("flaglog", 0, 120)) {
        unsigned int first = sFlagLogTotal > FLAG_LOG_SIZE ? sFlagLogTotal - FLAG_LOG_SIZE : 0;
        unsigned int n;

        for (n = sFlagLogTotal; n > first; n--) {
            const FlagChange *change = &sFlagLog[(n - 1) % FLAG_LOG_SIZE];

            zdbg_text("frame %llu: flag %d %s%s", change->frame, change->flag, change->value ? "set" : "cleared",
                      now - change->frame < 120 ? "  *" : "");
        }
        if (sFlagLogTotal == 0)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "no change yet");
    }
    zdbg_end_child();
}

/* ---- Resource table ---- */

static const char *resource_kind(int state) {
    static const char *const names[] = {"model",  "map",    "motion", "motion (named)", "model (no joints)", "file",
                                        "effect", "joints", "enemy preset", "block", "movie", "texture"};

    if (state == GAME_RESOURCE_FREE)
        return "free";
    return state >= 0 && state < (int)(sizeof(names) / sizeof(names[0])) ? names[state] : "?";
}

/* The slots of the resource table in use: the watch value of the original's limit. */
static int resources_in_use(long long *bytes) {
    int slot;
    int loaded = 0;

    if (bytes != 0)
        *bytes = 0;
    for (slot = 0; slot < GAME_RESOURCE_COUNT; slot++) {
        if (x1_GameResource[slot].state != GAME_RESOURCE_FREE && x1_GameResource[slot].address != 0) {
            loaded++;
            if (bytes != 0)
                *bytes += x1_GameResource[slot].size;
        }
    }
    return loaded;
}

static double resource_slots_watch(void *user) {
    (void)user;
    return (double)resources_in_use(0);
}

static void draw_resources(void *user) {
    int slot;
    long long bytes;
    int loaded = resources_in_use(&bytes);
    char size[64];

    (void)user;
    zdbg_meter("Slots in use", (double)loaded, (double)GAME_RESOURCE_COUNT, ZDBG_UNIT_COUNT,
               loaded >= GAME_RESOURCE_COUNT     ? ZDBG_STATE_ERROR
               : loaded >= RESOURCE_SLOTS_WARNING ? ZDBG_STATE_WARNING
                                                  : ZDBG_STATE_GOOD);
    zdbg_tooltip("The original's table of loaded models, maps, motions and files has 128 slots and no more. Yellow "
                 "from 90 % on, red when it is full.");
    zdbg_format_value((double)bytes, ZDBG_UNIT_BYTES, size, sizeof(size));
    zdbg_text("%s loaded (the sizes as the original counted them)", size);
    if (!zdbg_begin_table("resources", 5, 0))
        return;
    zdbg_table_column("slot");
    zdbg_table_column("kind");
    zdbg_table_column("id");
    zdbg_table_column("size");
    zdbg_table_column("file");
    zdbg_table_headers();
    for (slot = 0; slot < GAME_RESOURCE_COUNT; slot++) {
        const GameResourceEntry *entry = &x1_GameResource[slot];
        const char *name;

        if (entry->state == GAME_RESOURCE_FREE || entry->address == 0)
            continue;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", slot);
        zdbg_table_next_column();
        zdbg_text("%s", resource_kind(entry->state));
        zdbg_table_next_column();
        zdbg_text("0x%x", (unsigned int)entry->handle);
        zdbg_tooltip("The id the game asked for the resource by: a file id or the id of a block made in memory.");
        zdbg_table_next_column();
        zdbg_format_value((double)entry->size, ZDBG_UNIT_BYTES, size, sizeof(size));
        zdbg_text("%s", size);
        zdbg_table_next_column();
        name = x1_GameResourceName(slot);
        if (name != 0 && name[0])
            zdbg_text("%s", name);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "no file name");
    }
    zdbg_end_table();
}

/* One developer panel: its id, English title, group and help. */
static void add_panel(const char *id, const char *title, const char *group, const char *help,
                      void (*draw)(void *user)) {
    ZdbgPanelDesc desc = {0};

    desc.id = id;
    desc.title_key = title;
    desc.group = group;
    desc.audience = ZDBG_FOR_DEVELOPER;
    desc.help_key = help;
    desc.draw = draw;
    zdbg_add_panel(&desc);
}

void x1_debug_panels_register(void) {
    ZdbgDetectorDesc detector = {0};
    ZdbgWatchDesc watch = {0};

    /* The script panels are the base's, fed by the script machine's inspection table. */
    x1_script_debug_register_panels();
    add_panel("x1.audio", "Audio", ZDBG_GROUP_SOUND,
              "The level of the mix, the streamed sounds and what each of the sound chip's 48 voices plays.",
              draw_audio);
    add_panel("x1.flags", "Event and flags", ZDBG_GROUP_STATE,
              "Where the game is, the story flags and their changes since the session started.", draw_flags);
    add_panel("x1.resources", "Resource table", ZDBG_GROUP_STATE,
              "The original's table of loaded resources (models, maps, motions, files), 128 slots.", draw_resources);

    /* A check of the program's turn that only reads: the flag changes. */
    detector.id = "x1.flags.changes";
    detector.label_key = "Records the changes of the story flags for the Event and flags panel";
    detector.audience = ZDBG_FOR_DEVELOPER;
    detector.check = flags_track;
    zdbg_add_detector(&detector);

    watch.id = "x1.resource_slots";
    watch.label_key = "Resource table slots in use";
    watch.group = ZDBG_GROUP_STATE;
    watch.unit = ZDBG_UNIT_COUNT;
    watch.warn_at = RESOURCE_SLOTS_WARNING;
    watch.error_at = GAME_RESOURCE_COUNT;
    watch.limit = GAME_RESOURCE_COUNT;
    watch.get = resource_slots_watch;
    zdbg_add_watch(&watch);
}
