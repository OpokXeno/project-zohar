/* Stand-ins that the save screen (main/file.c) needs from files that are not ported yet.
 *
 * Each one is a weak definition, as in x1_pending.c: the real function replaces it at link
 * time when its file joins the build, and the stand-in is then deleted from this file. The two
 * map name functions of main/menu_1.c do what the original's do, so that the save list shows
 * the names of the maps before that file is in the build. */
#include "x1_port.h"
#include "x1_run_report.h"

#include "main/window_tex_load.h"

#include <string.h>

#define X1_PENDING __attribute__((weak))

/* ---- The save map names (main/menu_1.c) ---- */

/* data\endou\savemap.bin: entries of two 33-byte name lines, the map number and two bytes. */
#define SAVEMAP_BUFFER_SIZE 0x1000
#define SAVEMAP_ENTRY_COUNT 0x25
#define SAVEMAP_NAME_SIZE 0x21

typedef struct PendingSaveMapName {
    unsigned char names[2][SAVEMAP_NAME_SIZE];
    short map_id;
    unsigned char unknown[2];
} PendingSaveMapName;

static PendingSaveMapName *sSaveMapText;

void x1_MenuLoadFile(const char *name, void *buffer);

/* Loads savemap.bin into a 16-byte-aligned buffer at work and returns the end of the buffer. */
X1_PENDING void *x1_MenuSaveMapTextLoad(void *work, int mode) {
    static char name[23] = "data\\endou\\savemap.bin";
    unsigned char *aligned = __builtin_align_up((unsigned char *)work, 16);

    X1_PENDING_CALLED();
    (void)mode;
    sSaveMapText = (PendingSaveMapName *)aligned;
    memset(aligned, 0, SAVEMAP_BUFFER_SIZE);
    x1_MenuLoadFile(name, aligned);
    return aligned + SAVEMAP_BUFFER_SIZE;
}

/* The name lines of the map, or those of the first entry when no entry has the map. */
X1_PENDING const unsigned char *x1_MenuSaveMapNameGet(int mapId) {
    static const unsigned char none[2 * SAVEMAP_NAME_SIZE];
    int i;

    X1_PENDING_CALLED();
    if (sSaveMapText == 0)
        return none;
    for (i = 0; i < SAVEMAP_ENTRY_COUNT; i++) {
        if (sSaveMapText[i].map_id == mapId)
            return sSaveMapText[i].names[0];
    }
    return sSaveMapText[0].names[0];
}
