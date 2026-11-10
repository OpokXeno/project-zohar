/* The think map of overlay 1 (src/ov01/data_unit_org_get.c).
 *
 * The field loader of the main unit asks for a map's think file while it reads the map's
 * files (RES_loadMap in src/main/res_get_path.c) and installs the think data when the map
 * starts (MapReset in src/main/map_1.c). The table and the three functions that read it
 * live here so that the main unit has them without the rest of the overlay. */
#include "shared.h"
#include "main/sdv.h"
#include "ov01/cmd.h"
#include "zohar/zmem.h"

#include <string.h>

#define THINK_MAP_COUNT 100

/* Map number to think file number: the index of the first entry equal to a map number is
 * the number of its file. The first 99 values are the words of the original's thinkMapTbl
 * as src/ov01/data_unit_org_get_data.inc records them. The search covers 100 entries, and
 * the 100th word it reads in the original is the first word of the following table specTbl,
 * 0x2D (the documentation of the map formats, "map think data"). Entry 0 is map 0, which
 * has no files, so a search for 0 always stops there. */
static const int thinkMapTbl[THINK_MAP_COUNT] = {
    0x0000, 0x0024, 0x0026, 0x0027, 0x0028, 0x0029, 0x002F, 0x0030, 0x0032, 0x0036, 0x0039, 0x044C, 0x044D,
    0x044F, 0x0450, 0x0451, 0x0075, 0x0076, 0x0077, 0x007A, 0x007B, 0x05DE, 0x05DF, 0x05E0, 0x05E1, 0x05E4,
    0x06A4, 0x06A5, 0x06A6, 0x06A7, 0x06A8, 0x06A9, 0x06AA, 0x06AB, 0x06AD, 0x06AE, 0x06AF, 0x04B2, 0x04B3,
    0x04B7, 0x04BB, 0x04BC, 0x04BD, 0x04BE, 0x04BF, 0x04C0, 0x04C2, 0x04C3, 0x04CE, 0x0523, 0x0524, 0x0525,
    0x0526, 0x0527, 0x0528, 0x0529, 0x052A, 0x0384, 0x0385, 0x0386, 0x0387, 0x0388, 0x0389, 0x038A, 0x038B,
    0x038C, 0x038D, 0x0390, 0x0324, 0x0329, 0x032B, 0x032C, 0x032D, 0x032E, 0x032F, 0x0579, 0x057B, 0x0580,
    0x0581, 0x0582, 0x0583, 0x0584, 0x0585, 0x0589, 0x058A, 0x058B, 0x058D, 0x058F, 0x0331, 0x0517, 0x0037,
    0x0327, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x002D,
};

static const char thinkNameBase[] = "data\\yamamoto\\think\\";
static const char thinkName[] = "think";
static const char thinkNameExt[] = ".bin";

/* The battle overlay's selection of the current think file (src/ov01/battle_init.c). */
void x1_thinkNoSet(int no);

/* Returns the index of mapNo in thinkMapTbl, or -1 when it is not mapped. */
int x1_thinkMapGet(int mapNo) {
    int i;
    for (i = 0; i < THINK_MAP_COUNT; i++) {
        if (mapNo == thinkMapTbl[i])
            return i;
    }
    return -1;
}

/* Builds the think file name of map thinkNo into name and returns 1, or clears name and
 * returns 0 when the map has no think file. */
int x1_dataThinkNameGet(char *name, int thinkNo) {
    char num[16];
    int mappedNo;

    mappedNo = x1_thinkMapGet(thinkNo);
    if (mappedNo != -1) {
        strcpy(name, thinkNameBase);
        strcat(name, thinkName);
        sprintf(num, "%03d", mappedNo);
        strcat(name, num);
        strcat(name, thinkNameExt);
        return 1;
    }
    name[0] = '\0';
    return 0;
}

/* Installs the think data of map thinkNo and selects its file number. The original copies
 * the whole 16 KiB block whatever the file's size. The copy here stops at the end of the
 * allocation the file was read into, clears the rest of the block, and names the bytes copied
 * as the think file of the next battle (x1_thinkFileSet). */
int x1_dataThinkDataSet(int thinkNo, const void *data) {
    int mappedNo;
    size_t size;
    const unsigned char *base;

    mappedNo = x1_thinkMapGet(thinkNo);
    if (mappedNo != -1 && data != 0) {
        size = sizeof(x1_thinkBuf);
        base = zmem_block_base(data);
        if (base != 0) {
            size_t available = zmem_block_size(data) - (size_t)((const unsigned char *)data - base);
            if (available < size)
                size = available;
        }
        memcpy(x1_thinkBuf, data, size);
        memset(x1_thinkBuf + size, 0, sizeof(x1_thinkBuf) - size);
        x1_thinkFileSet(x1_thinkBuf, (int)size);
        x1_thinkNoSet(mappedNo);
        return 1;
    }
    return 0;
}
