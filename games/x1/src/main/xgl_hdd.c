/* The hard disk layer of the game without a hard disk.
 *
 * The original could install the main archive on the console's hard disk, read it from
 * there, and keep saves in the disk's shared area. The port has no such device: files come
 * from the packs and saves go to the save folder. Every function here answers as the
 * original did on a console whose hard disk is not connected, so the callers take their
 * existing "no hard disk" paths. */
#include "common.h"
#include "shared.h"
#include "main/xgl_hdd.h"
#include "xgl_hdd.h"
#include "zohar/zlog.h"

/* The device status the original read: 3 meant that no disk is connected, and
 * xglHddCheckCore turned it into this result. */
#define HDD_NOT_CONNECTED (-1)
/* Result of xglHddCheckCore() once the disk is switched off for the session. */
#define HDD_NOT_READY (-5)

/* xglHddMcUmount(): the save area was not mounted. */
#define HDD_UMOUNT_FAILED (-2)
/* xglHddMcLoadCore(): the save file cannot be opened. */
#define HDD_LOAD_ERR_OPEN (-6)
/* xglHddUninstall(): the game's partition cannot be removed. */
#define HDD_UNINSTALL_FAILED (-5)
/* The error the console's file functions gave for a device that does not exist. */
#define HDD_ERR_NODEV (-19)

/* Whether the hard disk may be used: 0 not in use, 1 in use, 2 disabled for the rest of
 * the session, 3 an error that still has to be shown. Without a disk it never becomes 1
 * through the game's own checks, because xglHddMount never reports an installed copy. */
static u8 HddActive;

static int xglHddDummyCB(int event, int value, void *param) {
    (void)event;
    (void)value;
    (void)param;
    return 0;
}

/* The device check. The original asked the device for its status and flushed it. */
static int xglHddCheckCore(void) {
    if (HddActive >= 2)
        return HDD_NOT_READY;
    return HDD_NOT_CONNECTED;
}

/* Runs the device check without the error screen. */
int x1_xglHddCheck2(void) {
    return xglHddCheckCore();
}

/*
 * Checks the hard disk. A state of 3 showed the error screen first and disabled the disk
 * for the session, which stays.
 */
int x1_xglHddCheck(void) {
    if (HddActive == 3) {
        x1_xglHddErrorScreen();
        x1_xglHddActivate(0);
        x1_xglHddActivate(0x102);
    }
    return xglHddCheckCore();
}

/* Showed the text "the application data on the hard disk cannot be read" until the player
 * confirmed. No read comes from a hard disk now, so nothing can raise it. */
void x1_xglHddErrorScreen(void) {
    zlog_write(zlog_channel("x1.hdd"), ZLOG_WARN, "the hard disk error screen was requested");
}

/* Mounted the shared area read-only for the save functions. Returns -1: no hard disk. */
int x1_xglHddMcLoadMount(void) {
    return x1_xglHddCheck2() != 0 ? -1 : 0;
}

/* Unmounted the shared area. Nothing is mounted, which the original reported as -2. */
int x1_xglHddMcUmount(void) {
    return HDD_UMOUNT_FAILED;
}

/*
 * Looked for saves on the hard disk. With card >= 0 it tested one slot, with card < 0 it
 * marked each save in found[] and returned their number. Returns the mount failure and
 * leaves found[] alone, as the original did when the mount failed.
 */
int x1_xglHddMcExist(struct HddExistRequest *request) {
    (void)request;
    return x1_xglHddMcLoadMount();
}

/* Read a save file of the mounted shared area. Returns the code for a file that cannot be opened. */
int x1_xglHddMcLoadCore(void *save) {
    (void)save;
    return HDD_LOAD_ERR_OPEN;
}

/* Mounted the shared area, loaded a save and unmounted. Returns the mount failure. */
int x1_xglHddMcLoad(void *save) {
    (void)save;
    return x1_xglHddMcLoadMount();
}

/* Checked whether the shared area can take a save. Returns -1: the hard disk is not ready. */
int x1_xglHddMcCheck(struct HddCheckState *state) {
    (void)state;
    return -1;
}

/* Returned the free save space in KB. Returns the mount failure. */
int x1_xglHddMcGetFree(void) {
    return x1_xglHddMcLoadMount();
}

/* Created a save folder with its icon and data files. Returns -1: the shared area cannot be mounted. */
int x1_xglHddMcCreate(struct HddCheckState *state) {
    (void)state;
    return -1;
}

/* Wrote a save's data file. Returns -1: the hard disk is not ready. */
int x1_xglHddMcSave(const struct HddSaveRequest *save) {
    (void)save;
    return -1;
}

/* Removed the game's partition. Switches the disk off as the original did and returns the
 * code for a partition that cannot be removed. */
int x1_xglHddUninstall(void) {
    x1_xglHddActivate(0);
    return HDD_UNINSTALL_FAILED;
}

/*
 * Installed the game data on the hard disk and reported each stage and failure through
 * callback. The first step that needs the disk is the creation of the partition, so the
 * sequence of reports is the one of the original up to that failure. Returns -1.
 *
 * param goes to the callback unchanged. The original declared it as an integer and the one
 * caller passes the address of its status word, so it is a pointer here.
 */
int x1_xglHddInstall(int (*callback)(int stage, int value, void *param), void *param) {
    if (callback == 0)
        callback = xglHddDummyCB;
    callback(HDD_INSTALL_STAGE_BEGIN, 0, param);
    callback(HDD_INSTALL_STAGE_RESOURCE_READ, 0, param);
    callback(HDD_INSTALL_FAIL_PARTITION_OPEN, HDD_ERR_NODEV, param);
    return -1;
}

/*
 * Sets HddActive to state (0 to 3) unless it is already 2. A state of -1 only queries.
 * Returns the previous state, or 0 when it was 2 or more. The original also read the
 * archive directories again when state was below 0x100.
 */
int x1_xglHddActivate(int state) {
    int previous = HddActive;

    if (state != -1) {
        if (previous != 2 && (state & 0xff) < 4 && (state & 0xff) >= 0)
            HddActive = (u8)state;
    }
    return previous < 2 ? previous : 0;
}

/*
 * Decided at start whether the installed copy can be used: 1 when it is valid, 0 when the
 * game is not installed and the disk has room, or a negative code. Returns -1, the result
 * for a hard disk that is not connected or is switched off.
 */
int x1_xglHddMount(void) {
    if (HddActive >= 2)
        return -1;
    HddActive = 0;
    x1_xglHddCheck();
    return -1;
}
