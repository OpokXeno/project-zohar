#include "common.h"
#include "main/xgl_hdd.h"
#include "main/xgl_cd.h"
#include "ov02/title_hdd_install.h"

/*
 * The hard disk unit.
 *
 * The original could copy the disc to the console's hard disk unit and keep saves on it. In this
 * release its probe of the unit (xglHddCheckCore) reported "no unit" whatever was connected, so
 * every request ended at its first check. What is left here is that outcome of each request: the
 * title and the save screens ask as before and find no unit. The mounting, the install and the
 * save files of the unit, which no path of this release reached, are not carried over.
 */

/* What the probe of the unit reports. */
#define HDD_NO_UNIT (-1)

/* The state xglHddActivate keeps: 0 or 1 idle, 2 locked, 3 an error to show. */
static unsigned char HddActive;

/* Checks the unit for a request that reads or writes it. */
int x2_xglHddCheck2(void) {
    return HDD_NO_UNIT;
}

/* Checks the unit. */
int x2_xglHddCheck(void) {
    return HDD_NO_UNIT;
}

/* The screen of a failed load from the unit: nothing reaches it without a unit. */
void x2_xglHddErrorScreen(void) {
}

/* Looks for saves on the unit. */
int x2_xglHddMcExist(struct HddExistRequest *request) {
    (void)request;
    return -1;
}

int x2_xglHddMcLoad(void *save) {
    (void)save;
    return -1;
}

int x2_xglHddMcSave(const struct HddSaveRequest *save) {
    (void)save;
    return -1;
}

int x2_xglHddMcCreate(struct HddCheckState *state) {
    (void)state;
    return -1;
}

int x2_xglHddInstall(HddInstallCallback *callback, void *param) {
    (void)callback;
    (void)param;
    return -1;
}

int x2_xglHddUninstall(void) {
    return -1;
}

/* Sets the state unless it is locked (state -1 only asks) and returns the one before; a state
 * below HDD_ACTIVATE_NO_ARC_CHECK also has the disc's archives checked again. */
int x2_xglHddActivate(int state) {
    int previous = HddActive;

    if (state != -1) {
        if (previous != 2 && (state & 0xff) < 4 && (state & 0xff) >= 0) {
            HddActive = (unsigned char)state;
            if (state < HDD_ACTIVATE_NO_ARC_CHECK)
                x2_xglCdArcCheck();
        }
    }
    return previous < 2 ? previous : 0;
}

/* Mounts the game's copy on the unit: -1, there is none. */
int x2_xglHddMount(void) {
    if (HddActive >= 2) {
        return -1;
    }
    HddActive = 0;
    return x2_xglHddCheck();
}
