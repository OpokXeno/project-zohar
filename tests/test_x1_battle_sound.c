/* Battle sound of ov01/snd.c on the game's sound module and driver, against the user's pack.
 *
 * Two units of the tutorial battle: the party member of character 2 (sound files "km")
 * and the tutorial enemy 115 (sound files "mons005"). Their registrations and their base
 * containers are loaded through snd.c's own entry points (dataSndSeRegLoad, then
 * dataSndSeRegLoad2 once the reads are done), and the banks inside the containers are checked
 * against an independent read of the container header written here from
 * documentation/formats/sound.md ("Battle sound containers"): the number of offset words,
 * the file size, then the SED and SWD offset of each bank.
 *
 * Then the party member's voice bank (sound type 0x17) and the enemy's damage bank (type 2)
 * go to the driver through sndSeTrans, into the banks sndBankGet selects (1, and the first
 * damage bank 4 claimed for the enemy), and sndSePlay starts a sound of each. The test pulls
 * two seconds of mixed samples from the voice bank without a device, writes them to a wave
 * file and checks they are not silent. A second damage sound on the same bank is dropped.
 * sndRelease must clear the driver's banks and free every loaded container.
 *
 * Exit code 77 means that the pack is not there. */
#include "main/ssd_1.h"
#include "main/ssd_2.h"
#include "main/ssd_3.h"
#include "main/ssd_init.h"
#include "ssd/ssd_init.h"
#include "main/xgl_cd.h"
#include "main/xgl_sound.h"
#include "ov01/actor.h"
#include "ov01/calc.h"
#include "ov01/data_unit_org_get.h"
#include "ov01/snd.h"
#include "snd.h" /* src/ov01/snd.h: the sound records */
#include "x1_files.h"
#include "x1_sound_hw.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define OUTPUT_DIR X1_TEST_OUTPUT("battle-sound-check")
#define FRAME_FRAMES 480
#define SECONDS 2
#define GAME_FRAMES (SECONDS * ZA_OUTPUT_RATE / FRAME_FRAMES)
#define TOTAL_FRAMES (GAME_FRAMES * FRAME_FRAMES)

#define PARTY_CHARACTER 2
#define ENEMY_CHARACTER 115
#define SE_VOICE 0x17
#define SE_DAMAGE 2

/* Functions of the ported files that no shared header declares. */
void x1_xglSoundInitial(void);
void x1_xglSendSePacket(void);
extern int x1_dmgBankOffs[3];
extern int x1_dmgBankStat[3];
extern SndSeRegDat x1_sndSeRegDat[];
int x1_sndSePlay(BattleUnit *unit, int id, int no);

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (long long)(actual);                                                                  \
        long long expected_value = (long long)(expected);                                                              \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for game symbols of files that this test does not link ---- */
#define STAND_IN __attribute__((weak))

unsigned char x1_PadData[0x68];
unsigned char *x1_WorkEnd;
struct {
    unsigned char unmodeled_00[4];
    void *player;
} x1_GameLoopState;
static unsigned int random_state = 1;
void x1_xglRenderEntry(void) {}
void x1_xglStudioEntry(void) {}
void x1_ControlEntry(void) {}
unsigned short x1_xglSRand(void) {
    random_state = random_state * 1103515245u + 12345u;
    return (unsigned short)(random_state >> 16);
}
int x1_F2I(float value) {
    return (int)value;
}
void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    (void)x;
    (void)y;
    (void)format;
}

static BattleUnit units[2];
static BattleWork works[2];
static CalcUnitParam params[2];
static int reads;

STAND_IN int zgs_printf(const char *format, ...) {
    va_list arguments;

    if (getenv("SND_TRACE")) {
        va_start(arguments, format);
        vprintf(format, arguments);
        va_end(arguments);
    }
    return 0;
}
STAND_IN CalcUnitParam *x1_calcUPGet(BattleUnit *unit) {
    return unit == &units[0] ? &params[0] : unit == &units[1] ? &params[1] : 0;
}
/* The battle's non-blocking read, done at once: the file layer reads the whole file. */
STAND_IN int x1_dataFileLoadNB(const char *filename, void *destination) {
    reads++;
    return x1_xglCdReadFile(filename, destination, 0, 0) > 0;
}
STAND_IN int x1_calcStatGet(BattleUnit *unit, int category, int flag) {
    (void)unit;
    (void)category;
    (void)flag;
    return 0;
}
STAND_IN int x1_calcIdol2Chk(BattleUnit *unit) {
    (void)unit;
    return 0;
}
STAND_IN int x1_dataNormIdxGet(BattleUnit *unit, int tecId) {
    (void)unit;
    (void)tecId;
    return -1;
}
STAND_IN int x1_dataBakpBaseGet(int charaId) {
    (void)charaId;
    return 0;
}
STAND_IN int x1_dataSpecBaseGet(int charaId) {
    (void)charaId;
    return 0;
}
STAND_IN int x1_dataEtherLearnGet(int cid, int id) {
    (void)cid;
    (void)id;
    return 0;
}
STAND_IN TecRecord *x1_dataTecGet(int tecId) {
    (void)tecId;
    return 0;
}
STAND_IN WpnRecord *x1_dataWpnGet(int index) {
    (void)index;
    return 0;
}
STAND_IN struct ItmRecord *x1_dataItmGet(int index) {
    (void)index;
    return 0;
}
STAND_IN UnitInitData *x1_dataUnitInitGet(int entry) {
    static UnitInitData data;

    (void)entry;
    return &data;
}
STAND_IN char *x1_sefGetEffectName(int effectNo) {
    (void)effectNo;
    return "";
}
STAND_IN int x1_MenuScenarioNoGet(void) {
    return 0;
}
STAND_IN int x1_monsSetNoGet(void) {
    return 3;
}
STAND_IN void *x1_thinkMonsTblGet(int monsSetNo) {
    static short list[4] = {ENEMY_CHARACTER, 13, 0, 0};

    (void)monsSetNo;
    return list;
}
STAND_IN int x1_unitIdChk(int side, int id) {
    (void)side;
    (void)id;
    return 0;
}
STAND_IN int x1_unitTblGet(int side, BattleUnit ***table) {
    static BattleUnit *party[1] = {&units[0]};
    static BattleUnit *enemies[1] = {&units[1]};

    *table = side == 0 ? party : enemies;
    return 1;
}
STAND_IN int x1_rnd(int max) {
    (void)max;
    return 0;
}
STAND_IN ObjectTask *x1_objEntryPure(int (*callback)(XglTaskPrefix *task)) {
    static unsigned char slot[0x80] __attribute__((aligned(16)));

    (void)callback;
    memset(slot, 0, sizeof(slot));
    return (ObjectTask *)slot;
}
STAND_IN void x1_objRemovePure(ObjectTask *task) {
    (void)task;
}

/* ---- An independent read of a battle sound container ---- */

static unsigned int u32_at(const unsigned char *bytes, int offset) {
    return bytes[offset] | (bytes[offset + 1] << 8) | (bytes[offset + 2] << 16) | ((unsigned int)bytes[offset + 3] << 24);
}

typedef struct Container {
    unsigned char *bytes;
    int size;
    int banks;
    unsigned int sed[5];
    unsigned int swd[5];
} Container;

static int read_container(const char *name, Container *container) {
    char path[128];

    snprintf(path, sizeof(path), "data\\yamamoto\\snd\\sed\\%s.bin", name);
    memset(container, 0, sizeof(*container));
    container->size = x1_xglCdGetFileSize(path);
    if (container->size <= 0)
        return 0;
    /* The file layer reads whole sectors. */
    container->bytes = calloc((size_t)((container->size + 2047) & ~2047), 1);
    x1_xglCdReadFile(path, container->bytes, 0, 0);
    container->banks = (int)(u32_at(container->bytes, 0) / 2);
    CHECK_INT(u32_at(container->bytes, 4), container->size);
    CHECK(container->banks >= 1 && container->banks <= 5);
    for (int i = 0; i < container->banks && i < 5; i++) {
        container->sed[i] = u32_at(container->bytes, 8 + i * 8);
        container->swd[i] = u32_at(container->bytes, 12 + i * 8);
        CHECK(memcmp(container->bytes + container->sed[i], "seds", 4) == 0);
        CHECK(memcmp(container->bytes + container->swd[i], "swdm", 4) == 0);
        /* Each block's size takes it exactly to the next block. */
        CHECK_INT(container->sed[i] + u32_at(container->bytes, container->sed[i] + 8), container->swd[i]);
    }
    CHECK_INT(container->sed[0], 8 + container->banks * 8);
    return 1;
}

/* The bank records of a loaded registration against the container read here: bank i points
 * at the SED and SWD of pair i inside the unit's own copy of the file. */
static void check_registration(int charaId, const Container *container) {
    SndSeRegDat *record = 0;
    const unsigned char *base;
    int i;

    for (i = 0; i < SND_SE_REG_COUNT; i++)
        if (x1_sndSeRegDat[i].id == charaId)
            record = &x1_sndSeRegDat[i];
    CHECK(record != 0);
    if (!record)
        return;
    base = record->bank[0].work.dest;
    CHECK(base != 0);
    CHECK_INT(record->bank[0].work.fileSize, container->size);
    CHECK_INT(record->bank[0].work.size, (container->size + 2047) & ~2047);
    CHECK(base != 0 && memcmp(base, container->bytes, (size_t)container->size) == 0);
    for (i = 0; i < container->banks; i++) {
        CHECK(record->bank[i].sed == base + container->sed[i]);
        CHECK(record->bank[i].swd == base + container->swd[i]);
        CHECK_INT(record->bank[i].work.seType, i + 1);
    }
    /* The registrations of the party use slots 0 to 2, those of the others 3 to 5. */
    CHECK((record - x1_sndSeRegDat < 3) == (charaId < 0x21));
}

/* ---- Rendering ---- */

static int write_wave_file(const char *path, const int16_t *samples, int frames) {
    FILE *file = fopen(path, "wb");
    unsigned int value;
    int index;

    if (file == NULL)
        return -1;
#define PUT(v, n)                                                                                                      \
    do {                                                                                                               \
        value = (unsigned int)(v);                                                                                     \
        for (int b_ = 0; b_ < (n); b_++, value >>= 8)                                                                  \
            fputc(value & 0xff, file);                                                                                 \
    } while (0)
    fwrite("RIFF", 1, 4, file);
    PUT(36 + frames * 4, 4);
    fwrite("WAVEfmt ", 1, 8, file);
    PUT(16, 4);
    PUT(1, 2);
    PUT(2, 2);
    PUT(ZA_OUTPUT_RATE, 4);
    PUT(ZA_OUTPUT_RATE * 4, 4);
    PUT(4, 2);
    PUT(16, 2);
    fwrite("data", 1, 4, file);
    PUT(frames * 4, 4);
    for (index = 0; index < frames * 2; index++)
        PUT((uint16_t)samples[index], 2);
#undef PUT
    return fclose(file);
}

typedef struct Level {
    int peak;
    double rms;
} Level;

static Level level_of(const int16_t *samples, int count) {
    Level level = {0, 0.0};
    double sum = 0.0;
    int i;

    for (i = 0; i < count; i++) {
        int magnitude = samples[i] < 0 ? -samples[i] : samples[i];

        if (magnitude > level.peak)
            level.peak = magnitude;
        sum += (double)samples[i] * samples[i];
    }
    level.rms = count > 0 ? sqrt(sum / count) : 0.0;
    return level;
}

/* Plays sound `no` of id for unit and renders two seconds. */
static Level play_and_render(ZaBank *bank, BattleUnit *unit, int id, int no, const char *wave_name) {
    int16_t *samples = calloc((size_t)TOTAL_FRAMES * 2, sizeof(int16_t));
    char path[256];
    Level level;
    int frame;

    CHECK_INT(x1_sndSePlay(unit, id, no), 1);
    for (frame = 0; frame < GAME_FRAMES; frame++) {
        x1_xglSendSePacket();
        za_bank_render(bank, samples + (size_t)frame * FRAME_FRAMES * 2, FRAME_FRAMES);
    }
    level = level_of(samples, TOTAL_FRAMES * 2);
    snprintf(path, sizeof(path), "%s/%s", OUTPUT_DIR, wave_name);
    if (write_wave_file(path, samples, TOTAL_FRAMES) == 0)
        printf("wrote %s: peak %d, RMS %.1f\n", path, level.peak, level.rms);
    free(samples);
    return level;
}

static int loaded_wave_bank(int id) {
    int value = -9;

    x1_SsdCheckWaveData(id);
    x1_SsdGetResultValue(&value);
    return value;
}

int main(void) {
    FILE *probe = fopen(PACK_PATH, "rb");
    ZfsSystem *files;
    ZaBank *bank;
    Container party_file;
    Container enemy_file;
    ZmemInfo before;
    ZmemInfo loaded;
    ZmemInfo after;
    int party_bank;
    int enemy_bank;
    int voice_handle;
    int damage_handle;
    Level voice;
    Level hit;
    int b;

    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    CHECK_INT(zmem_reserve((size_t)64 << 20), Z_OK);
    x1_files_set_system(files);
    x1_xglCdInitial();
    mkdir(ZOHAR_TEST_OUTPUT_DIR, 0755);
    mkdir(OUTPUT_DIR, 0755);

    /* The sound start of the game on a voice bank of the test. */
    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);
    CHECK_INT(x1_sound_hw_start_with_bank(bank), 0);
    memset(&x1_SsdWork, 0, sizeof(x1_SsdWork));
    x1_xglSoundInitial();

    /* The two units. */
    memset(units, 0, sizeof(units));
    memset(works, 0, sizeof(works));
    memset(params, 0, sizeof(params));
    units[0].work = &works[0];
    units[1].work = &works[1];
    params[0].charaId = PARTY_CHARACTER;
    params[1].charaId = ENEMY_CHARACTER;
    works[1].flags = ACTOR_FLAG_ENEMY;

    CHECK(read_container("km", &party_file));
    CHECK(read_container("mons005", &enemy_file));
    printf("km.bin: %d bytes, %d banks; mons005.bin: %d bytes, %d banks\n", party_file.size, party_file.banks,
           enemy_file.size, enemy_file.banks);

    zmem_info(&before);
    x1_sndInit();
    x1_sndInit2();
    CHECK_INT(x1_dataSndSeRegLoad(&units[0]), 1);
    CHECK_INT(x1_dataSndSeRegLoad(&units[1]), 1);
    CHECK_INT(reads, 2);
    /* A second load of a registered unit is skipped. */
    CHECK_INT(x1_dataSndSeRegLoad(&units[0]), 1);
    CHECK_INT(reads, 2);
    x1_dataSndSeRegLoad2(&units[0]);
    x1_dataSndSeRegLoad2(&units[1]);
    zmem_info(&loaded);
    /* Both containers are in the game memory, each in a block of whole sectors. */
    CHECK_INT(loaded.live_bytes - before.live_bytes,
              ((party_file.size + 2047) & ~2047) + ((enemy_file.size + 2047) & ~2047));
    check_registration(PARTY_CHARACTER, &party_file);
    check_registration(ENEMY_CHARACTER, &enemy_file);

    /* Bank selection: the voice of a party member goes to bank 1, the damage sound of an
     * enemy to the first damage bank, which it claims. */
    party_bank = x1_sndBankGet(&units[0], SE_VOICE);
    CHECK_INT(party_bank, 1);
    CHECK_INT(x1_sndSeTrans(&units[0], SE_VOICE), 1);
    voice_handle = x1_SoundWork.effect_banks[party_bank].handle;
    CHECK(voice_handle != SOUND_HANDLE_NONE);
    CHECK(x1_SoundWork.effect_banks[party_bank].file_handle != SOUND_HANDLE_NONE);
    /* The voice bank is the fifth bank of km.bin (sndConvRegNo: 0x17 -> record 4). */
    CHECK_INT(voice_handle, party_file.bytes[party_file.swd[4] + 0x12] | (party_file.bytes[party_file.swd[4] + 0x13] << 8));

    CHECK_INT(x1_sndSeTrans(&units[1], SE_DAMAGE), 1);
    enemy_bank = 4;
    CHECK_INT(x1_dmgBankOffs[0], ENEMY_CHARACTER);
    CHECK_INT(x1_sndBankGet(&units[1], SE_DAMAGE), enemy_bank);
    damage_handle = x1_SoundWork.effect_banks[enemy_bank].handle;
    CHECK(damage_handle != SOUND_HANDLE_NONE);
    /* The damage bank is the second bank of mons005.bin (sndConvRegNo: 2 -> record 1). */
    CHECK_INT(damage_handle, enemy_file.bytes[enemy_file.swd[1] + 0x12] | (enemy_file.bytes[enemy_file.swd[1] + 0x13] << 8));
    CHECK_INT(loaded_wave_bank(voice_handle), voice_handle);
    CHECK_INT(loaded_wave_bank(damage_handle), damage_handle);

    /* The attack voice and the hit sound, two seconds each, with the sound numbers the battle
     * passes (sndSeTransPlay(unit, 0x17, 8) in battle_init.c, sndSeTransPlay(unit, 2, 4) in
     * unit_cmd.c). Numbers 1 to 3 of these two banks are empty placeholder effects. */
    voice = play_and_render(bank, &units[0], SE_VOICE, 8, "kosmos_voice.wav");
    hit = play_and_render(bank, &units[1], SE_DAMAGE, 4, "enemy_hit.wav");
    CHECK(voice.peak > 1000);
    CHECK(voice.rms > 50.0);
    CHECK(hit.peak > 1000);
    CHECK(hit.rms > 50.0);
    /* A damage sound plays once per damage bank until sndInit2. */
    CHECK_INT(x1_dmgBankStat[0], 1);
    CHECK_INT(x1_sndSePlay(&units[1], SE_DAMAGE, 4), 0);
    CHECK_INT(x1_sndSeTrans(&units[1], SE_DAMAGE), 0);

    /* The release clears the driver's banks and frees the containers. */
    x1_sndRelease();
    for (b = 1; b <= 6; b++) {
        CHECK_INT(x1_SoundWork.effect_banks[b].handle, SOUND_HANDLE_NONE);
        CHECK_INT(x1_SoundWork.effect_banks[b].file_handle, SOUND_HANDLE_NONE);
    }
    CHECK_INT(loaded_wave_bank(voice_handle), -1);
    CHECK_INT(loaded_wave_bank(damage_handle), -1);
    zmem_info(&after);
    CHECK_INT(after.live_bytes, before.live_bytes);
    /* Without a loaded bank nothing is sent. */
    CHECK_INT(x1_sndSeTrans(&units[0], SE_VOICE), 0);
    printf("release: driver banks 1 to 6 cleared, game memory %zu bytes live (%zu with the containers)\n",
           after.live_bytes, loaded.live_bytes);

    x1_SsdQuit();
    x1_sound_hw_stop();
    za_bank_destroy(bank);
    free(party_file.bytes);
    free(enemy_file.bytes);
    x1_files_set_system(NULL);
    zfs_destroy(files);
    printf("%d checks, %d failures\n", checks, failures);
    if (failures != 0)
        return 1;
    printf("test_x1_battle_sound: all checks passed\n");
    return 0;
}
