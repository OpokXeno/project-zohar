/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_OV04_MINIGAME_MAIN_H
#define INCLUDE_OV04_MINIGAME_MAIN_H

#include "shared.h"

struct XglPacket;

/* PORT: exported final-packet callback so xgl_render.c re-runs placed records with interpolation on draw runs. */
void x3_placedRecordsDrawCallback(struct XglPacket *packet);

/* The OV04 text table: entry n is the string at gTextData + gTextOffsets[n]. */
extern int *x3_gTextOffsets;
extern unsigned char *x3_gTextData;
/* The default position of each entry; below -1022 there is none (-2048: centred). */
extern s16 *x3_gTextDefaultX;
extern s16 *x3_gTextDefaultY;
#define TEXT_ENTRY(entry) ((char *)(x3_gTextData + x3_gTextOffsets[entry]))

extern s16 *x3_gTextAlignments; /* 1 right-aligned text, 2 right and up, 3 up (messageShowEntry) */

/* The files the loading screen reads, in the order of gResourcePaths: the text table, the font, the World.Dat table
   (stage groups), then a model and a texture for each board cell kind. */
#define RESOURCE_COUNT 107
#define RESOURCE_MODEL(kind) (3 + (kind) * 2)
#define RESOURCE_TEXTURE(kind) (4 + (kind) * 2)
extern void *x3_gLoadedResources[RESOURCE_COUNT];
extern const char *x3_gResourcePaths[RESOURCE_COUNT];

/* Functions of ov04/minigame_main.c that other OV04 files call. */
int x3_messageShow(char *text, s16 kind, s16 x, s16 y, s16 actor, s16 transform, Vector4 *world, Vector4 *screen,
                f32 scale, signed char flag, int color);
void x3_messageSlotsReset(s16 selection);
void x3_messageLogAdd(const char *text);
void x3_messageCloseKind(s16 kind);
int x3_messageShowEntry(s16 entry, s16 kind, s16 x, s16 y, s16 actor, s16 transform, Vector4 *world, Vector4 *screen,
                     f32 scale, signed char flag, int color);
void x3_messageLogAddEntry(s16 entryId);
s16 x3_messageFindKind(s16 kind);
void x3_messageLogDefaultsSet(void);

void x3_messageLogInit(void);

void x3_soundBankLoad(int bank, s16 fileNumber, signed char loaded);
void x3_minigameMainLoop(void);
void x3_loadingScreenRun(void);
void x3_boardPlayUpdate(void);
void x3_messageTableUpdate(void);
void x3_messageLogUpdate(void);
void x3_messageTableClear(void);

/* Constants of ov04/minigame_main.c. */
#define TEXT_ALIGNMENTS_OFFSET 0x400 /* the text table (gTextOffsets) is read at these word offsets */
#define TEXT_DEFAULT_X_OFFSET 0x600
#define TEXT_DEFAULT_Y_OFFSET 0x800
#define TEXT_DATA_OFFSET 0xA00
#define TEXT_DEFAULT_LIMIT -1022   /* a default x or y below this means the entry has none */
#define TEXT_DEFAULT_CENTRED -2048 /* a default x of this centres the message */
#define TEXT_ALIGN_RIGHT 1         /* gTextAlignments: the message ends at x */
#define TEXT_ALIGN_BOTTOM_RIGHT 2  /* ends at x and at y */
#define TEXT_ALIGN_BOTTOM 3        /* ends at y */

#endif
