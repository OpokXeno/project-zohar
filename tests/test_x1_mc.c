/* The game's memory card module on the save store: the request sequences of the title screen,
 * the boot check and the save screen, with the card states and results those callers test. */
#include "shared.h"
#include "main/xgl_mc.h"
#include "xgl_mc.h"
#include "x1_saves.h"
#include "zohar/zsv.h"

/* Removes an empty folder. Declared here: the host's own header for it clashes with names of the game's headers. */
#ifdef _WIN32
int _rmdir(const char *path);
#define remove_folder _rmdir
#else
int rmdir(const char *path);
#define remove_folder rmdir
#endif

#undef printf

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

/* Stand-ins for game functions of files that this test does not link. */
static int random_draws;
float x1_xglFRand(void) {
    random_draws++;
    return 1.5f;
}
unsigned int x1_xglClockDayTime2UInt(XglClock *clock) {
    return ((((clock->year - 2000u) * 12 + clock->month) * 31 + clock->day) * 24 + clock->hour) * 3600 +
           clock->minute * 60 + clock->second;
}

/* The two halves of the status word, as the callers split it. */
static int port_status[2];
static void frame(void) {
    unsigned int word = (unsigned int)x1_xglMcMain();
    port_status[0] = word & 0xFFFF;
    port_status[1] = word >> 16;
}

static int busy(void) {
    return port_status[0] == MC_STATUS_BUSY || port_status[0] == MC_STATUS_ERROR || port_status[1] == MC_STATUS_BUSY ||
           port_status[1] == MC_STATUS_ERROR;
}

/* Polls the way the title and the card check do: once per frame until neither port is busy and
 * no request waits in the queue. Returns the frames taken. */
static int wait_ready(void) {
    int frames = 0;
    do {
        frame();
        frames++;
    } while ((busy() || x1_xglMcQueued()) && frames < 1000);
    CHECK(frames < 1000);
    return frames;
}

static unsigned char found[256];
static unsigned char loaded[MC_SAVE_DATA_SIZE];

static int directory(int card, int *result) {
    McRequestArguments request = {0};
    request.slot = -1;
    request.buffer = found;
    memset(found, 0xEE, sizeof(found));
    x1_xglMcRequest(card, MC_REQUEST_DIRECTORY, &request, result);
    return wait_ready();
}

/* The save screen's two steps of a save: create the folder, then write the block. */
static void save_slot(int slot) {
    McRequestArguments request = {0};
    int create_result = -99, save_result = -99, free_space = -99;
    int frames, last = 0, steps_seen = 0;

    request.slot = slot;
    x1_xglMcRequest(0, MC_REQUEST_CREATE, &request, &create_result);
    CHECK(create_result == 0);
    for (frames = 0; frames < 100; frames++) {
        frame();
        if (port_status[0] != MC_STATUS_BUSY)
            break;
        /* The result counts the steps for the gauge and never goes back. */
        CHECK(create_result >= last && create_result <= 7);
        if (create_result != last)
            steps_seen++;
        last = create_result;
    }
    CHECK(port_status[0] == MC_STATUS_READY);
    CHECK(create_result == 6 && steps_seen >= 5);
    printf("create slot %d: %d frames, result %d\n", slot, frames + 1, create_result);

    request.buffer = x1_SaveData;
    request.size = MC_SAVE_DATA_SIZE;
    x1_xglMcRequest(0, MC_REQUEST_SAVE, &request, &save_result);
    x1_xglMcRequest(0, MC_REQUEST_FREE_SPACE, 0, &free_space);
    CHECK(save_result == 0 && free_space == 0);
    frame();
    CHECK(port_status[0] == MC_STATUS_BUSY);
    /* As in the original, the status is READY when the save ends, with the free space request
     * still queued: the save screen plays its sound there and finishes on the next READY. */
    frames = 1;
    do {
        frame();
        frames++;
    } while (busy() && frames < 1000);
    CHECK(port_status[0] == MC_STATUS_READY && x1_xglMcQueued() && save_result == 0 && free_space == 0);
    frames += wait_ready();
    CHECK(port_status[0] == MC_STATUS_READY && save_result == 0 && free_space >= 165);
    printf("save slot %d: %d frames, result %d\n", slot, frames, save_result);
}

static int load_slot(int card, int slot, int *result) {
    McRequestArguments request = {0};
    request.slot = slot;
    request.buffer = loaded;
    request.size = MC_SAVE_DATA_SIZE;
    memset(loaded, 0, sizeof(loaded));
    x1_xglMcRequest(card, MC_REQUEST_LOAD, &request, result);
    return wait_ready();
}

int main(int argc, char **argv) {
    char folder[1024], file[1100];
    McRequestArguments request = {0};
    ZsvSlotInfo info;
    int result[2], free_space[2], frames, i;

    snprintf(folder, sizeof(folder), "%s/test_x1_mc_saves", argc > 1 ? argv[1] : ".");
    ZsvStore *store = zsv_store_open(folder, "x1", "SLUS-20469", MC_SAVE_SLOT_COUNT);
    if (!store) {
        fprintf(stderr, "cannot open a store in %s\n", folder);
        return 1;
    }
    x1_saves_set_store(store);
    CHECK(x1_saves_store() == store);

    /* Boot: the module starts and the boot check lets the card polls settle. */
    x1_xglMcInitial();
    for (i = 0; i < 8; i++)
        frame();
    CHECK(port_status[0] == MC_STATUS_READY && port_status[1] == MC_STATUS_NONE);
    printf("settled: port 1 status %d, port 2 status %d\n", port_status[0], port_status[1]);

    /* Boot check (ov02/logo.c): free space and directory of both ports. */
    result[0] = result[1] = free_space[0] = free_space[1] = -99;
    request.slot = -1;
    request.buffer = found;
    x1_xglMcRequest(0, MC_REQUEST_FREE_SPACE, 0, &free_space[0]);
    x1_xglMcRequest(1, MC_REQUEST_FREE_SPACE, 0, &free_space[1]);
    x1_xglMcRequest(0, MC_REQUEST_DIRECTORY, &request, &result[0]);
    x1_xglMcRequest(1, MC_REQUEST_DIRECTORY, &request, &result[1]);
    frames = wait_ready();
    for (i = 0; i < 8; i++)
        frame();
    /* Port 1 is ready with room for a save, which is the case in which the check shows no warning. */
    CHECK(port_status[0] == MC_STATUS_READY && port_status[1] == MC_STATUS_NONE);
    CHECK(result[0] == 0 && free_space[0] >= 165 && result[1] < 0 && free_space[1] == 0);
    printf("boot check: %d frames, free %d and %d, directory %d and %d\n", frames, free_space[0], free_space[1],
           result[0], result[1]);

    /* Title screen (ov02/title.c): directory of both ports, then "continue" is offered if either is positive. */
    result[0] = result[1] = -99;
    memset(found, 0xEE, sizeof(found));
    x1_xglMcRequest(0, MC_REQUEST_DIRECTORY, &request, &result[0]);
    x1_xglMcRequest(1, MC_REQUEST_DIRECTORY, &request, &result[1]);
    /* The request call only queues: the result is cleared and the buffer is untouched. */
    CHECK(result[0] == 0 && result[1] == 0 && found[0] == 0xEE);
    frame();
    CHECK(busy() && found[0] == 0xEE);
    frames = 1 + wait_ready();
    /* Both requests are done when the status stops being busy and the queue is empty. */
    CHECK(result[0] == 0 && result[1] < 0);
    CHECK(port_status[0] == MC_STATUS_READY && port_status[1] == MC_STATUS_NONE);
    for (i = 0; i <= MC_LATEST_SLOT_INDEX; i++)
        CHECK(found[i] == 0);
    CHECK(found[MC_LATEST_SLOT_INDEX + 1] == 0xEE);
    printf("title, empty store: %d frames, directory %d and %d\n", frames, result[0], result[1]);

    /* Save screen (main/file.c), save mode: free space and directory, create, write. */
    x1_xglMcRequest(0, MC_REQUEST_FREE_SPACE, 0, &free_space[0]);
    frames = directory(0, &result[0]);
    CHECK(result[0] == 0 && free_space[0] >= 165 * MC_SAVE_SLOT_COUNT);
    for (i = 0; i < MC_SAVE_DATA_SIZE; i++)
        x1_SaveData[i] = (unsigned char)(i * 7 + (i >> 8) + 3);
    save_slot(5);
    CHECK(random_draws == 1);
    CHECK(zsv_slot_info(store, 5, &info) == Z_OK && info.state == ZSV_SLOT_VALID && info.size == MC_SAVE_DATA_SIZE);
    x1_SaveData[0] ^= 0xFF;
    save_slot(12);
    x1_SaveData[0] ^= 0xFF;

    /* The directory now lists both saves, and the title screen would offer "continue". */
    frames = directory(0, &result[0]);
    CHECK(result[0] == 2);
    for (i = 0; i < MC_SAVE_SLOT_COUNT; i++)
        CHECK(found[i] == (i == 5 || i == 12));
    CHECK(found[MC_LATEST_SLOT_INDEX] == 5 || found[MC_LATEST_SLOT_INDEX] == 12);
    printf("directory: %d frames, %d saves, latest slot %d\n", frames, result[0], found[MC_LATEST_SLOT_INDEX]);

    /* The existence check of one slot. */
    request.slot = 12;
    x1_xglMcRequest(0, MC_REQUEST_DIRECTORY, &request, &result[0]);
    wait_ready();
    request.slot = 30;
    x1_xglMcRequest(0, MC_REQUEST_DIRECTORY, &request, &result[1]);
    wait_ready();
    CHECK(result[0] >= 0 && result[1] < 0);

    /* Load into a cleared block restores the bytes. */
    result[0] = -99;
    frames = load_slot(0, 5, &result[0]);
    CHECK(port_status[0] == MC_STATUS_READY && result[0] == 0);
    CHECK(memcmp(loaded, x1_SaveData, MC_SAVE_DATA_SIZE) == 0);
    printf("load slot 5: %d frames, result %d, block %s\n", frames, result[0],
           memcmp(loaded, x1_SaveData, MC_SAVE_DATA_SIZE) == 0 ? "restored" : "DIFFERENT");
    load_slot(0, 12, &result[0]);
    CHECK(result[0] == 0 && loaded[0] == (unsigned char)(x1_SaveData[0] ^ 0xFF) && loaded[1] == x1_SaveData[1]);

    /* The blocking load of the debug menu reads the same file by its full path. */
    memset(loaded, 0, sizeof(loaded));
    CHECK(x1_xglMcEasyLoad(x1_xglMcSetFullPath(5, 0), loaded, MC_SAVE_DATA_SIZE) == MC_SAVE_DATA_SIZE);
    CHECK(memcmp(loaded, x1_SaveData, MC_SAVE_DATA_SIZE) == 0);
    CHECK(strcmp(x1_xglMcSetFullPath(5, 0), "/BASLUS-20469Xeno05/BASLUS-20469Xeno05") == 0);
    CHECK(strcmp(x1_xglMcSetFullPath(-1, -1), "/BASLUS-20469Xeno*") == 0);
    CHECK(x1_xglMcEasySave("/BISLPS-99999Dummy", loaded, 16) == -1);

    /* A load of an empty slot fails with a negative result, and the status comes back to ready. */
    frames = load_slot(0, 7, &result[0]);
    CHECK(result[0] < 0 && port_status[0] == MC_STATUS_READY && port_status[1] == MC_STATUS_NONE);
    printf("load empty slot 7: %d frames, result %d\n", frames, result[0]);

    /* Delete: creating a folder again removes its old save data, as before an overwrite. */
    request.slot = 5;
    x1_xglMcRequest(0, MC_REQUEST_CREATE, &request, &result[0]);
    frames = wait_ready();
    CHECK(result[0] == 6 && port_status[0] == MC_STATUS_READY);
    CHECK(zsv_slot_info(store, 5, &info) == Z_OK && info.state == ZSV_SLOT_ABSENT);
    directory(0, &result[0]);
    CHECK(result[0] == 1 && found[5] == 0 && found[12] == 1 && found[MC_LATEST_SLOT_INDEX] == 12);
    printf("delete slot 5: %d frames, directory now %d\n", frames, result[0]);

    /* No card in port 2: every request fails and the port reports no card. */
    x1_xglMcRequest(1, MC_REQUEST_FREE_SPACE, 0, &free_space[1]);
    frames = directory(1, &result[1]);
    CHECK(result[1] < 0 && free_space[1] == 0 && port_status[1] == MC_STATUS_NONE);
    for (i = 0; i <= MC_LATEST_SLOT_INDEX; i++)
        CHECK(found[i] == 0);
    printf("port 2 directory: %d frames, result %d, status %d\n", frames, result[1], port_status[1]);
    load_slot(1, 12, &result[1]);
    CHECK(result[1] < 0 && port_status[1] == MC_STATUS_NONE && loaded[0] == 0);
    request.slot = 3;
    request.buffer = x1_SaveData;
    request.size = MC_SAVE_DATA_SIZE;
    x1_xglMcRequest(1, MC_REQUEST_CREATE, &request, &result[1]);
    wait_ready();
    CHECK(result[1] < 0 && port_status[1] == MC_STATUS_NONE && port_status[0] == MC_STATUS_READY);
    x1_xglMcRequest(1, MC_REQUEST_SAVE, &request, &result[1]);
    wait_ready();
    CHECK(result[1] < 0 && port_status[1] == MC_STATUS_NONE && port_status[0] == MC_STATUS_READY);
    CHECK(zsv_slot_info(store, 3, &info) == Z_OK && info.state == ZSV_SLOT_ABSENT);
    printf("port 2 create and save: result %d\n", result[1]);

    /* Format and unformat succeed and keep the saves. */
    x1_xglMcRequest(0, MC_REQUEST_FORMAT, 0, &result[0]);
    x1_xglMcRequest(0, MC_REQUEST_UNFORMAT, 0, &result[1]);
    wait_ready();
    for (i = 0; i < 4; i++)
        frame();
    CHECK(result[0] == 0 && result[1] == 0 && port_status[0] == MC_STATUS_READY);
    directory(0, &result[0]);
    CHECK(result[0] == 1 && found[12] == 1);

    x1_saves_set_store(0);
    zsv_store_close(store);
    for (i = 0; i < MC_SAVE_SLOT_COUNT; i++) {
        snprintf(file, sizeof(file), "%s/slot%03d.zsav", folder, i);
        remove(file);
        snprintf(file, sizeof(file), "%s/slot%03d.zsav.bak", folder, i);
        remove(file);
    }
    CHECK(remove_folder(folder) == 0);

    if (failures) {
        fprintf(stderr, "test_x1_mc: %d failures\n", failures);
        return 1;
    }
    printf("test_x1_mc: ok\n");
    return 0;
}
