/* Holds the virtual file system that the game's file layer (main/xgl_cd.c) reads from. */
#include "x2_files.h"

#include "zohar/zlog.h"

static ZfsSystem *sFiles;
static int sDiscs;
static unsigned (*sLook)(void *user);
static void (*sWait)(void *user, int disc);
static void *sUser;

void x2_files_set_disc_service(unsigned (*look)(void *user), void (*wait)(void *user, int disc), void *user) {
    sLook = look;
    sWait = wait;
    sUser = user;
}

void x2_files_look_for_discs(void) {
    if (sLook != 0)
        sLook(sUser);
    x2_files_refresh_discs();
}

void x2_files_wait_for_disc(int disc) {
    if (sWait != 0)
        sWait(sUser, disc);
}

void x2_files_set_system(ZfsSystem *fs) {
    sFiles = fs;
    sDiscs = 0;
    if (fs != 0)
        x2_files_refresh_discs();
}

ZfsSystem *x2_files_system(void) {
    return sFiles;
}

static int present(const char *name) {
    ZfsFile *file = zfs_open(sFiles, name);

    if (file == 0)
        return 0;
    zfs_close(file);
    return 1;
}

void x2_files_refresh_discs(void) {
    int discs = 0;

    if (sFiles == 0)
        return;
    zfs_set_disc(sFiles, ZFS_DISC_ALL);
    if (present(".disc1"))
        discs |= 1;
    if (present(".disc2"))
        discs |= 2;
    if (discs == 1 || discs == 2)
        zfs_set_disc(sFiles, (uint32_t)discs);
    if (discs != sDiscs)
        zlog_write(zlog_channel("x2.cd"), ZLOG_INFO, "converted discs: %s%s%s", discs & 1 ? "1" : "",
                   discs == 3 ? " and " : "", discs & 2 ? "2" : discs ? "" : "none");
    sDiscs = discs;
}

int x2_files_discs(void) {
    return sDiscs;
}
