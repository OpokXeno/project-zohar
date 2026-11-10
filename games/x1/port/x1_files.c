/* Holds the virtual file system that the game's file layer (main/xgl_cd.c) reads from. */
#include "x1_files.h"

static ZfsSystem *sFiles;

void x1_files_set_system(ZfsSystem *fs) {
    sFiles = fs;
}

ZfsSystem *x1_files_system(void) {
    return sFiles;
}
