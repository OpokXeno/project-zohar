#ifndef MAIN_SV_GET_IMAGE_ITEM_H
#define MAIN_SV_GET_IMAGE_ITEM_H
#include "main/sv_get_image_item.h"

void x1_svDeleteImageMapperID(int id);
void x1_svDeleteImageMapperData(int data);

/* The image mapper, for the data side of the effect library (srs.c, sc_get.c). chunk is a
 * list of addresses whose first entry is the effect file in memory. */
void x1_svInitImageMapper(void);
void x1_svAddImageMapper(int type, int width, void *chunk, int height);
void x1_svDeleteImageMapper(int type);
SvTypeListEntry *x1_svGetScript(int effectId);
int x1_svFileLoadScript(int cfId, int effectNo);
void *x1_svGetImageItem(int index);
void x1_svImageListCreate(void);

/* The three draw passes of the effects (see sef.md, Drawing). */
void x1_svDrawScheduler(void);
void x1_svDrawScheduler3D(void);
void x1_svDrawScheduler2D(void);

#endif
