/* header_harvest: hand-maintained (the functions of ov02/kaogura). */
#ifndef INCLUDE_OV02_KAOGURA_H
#define INCLUDE_OV02_KAOGURA_H

#include "shared.h"

/* The face picture of a cut-in: bat\\bat_face\\<name>.jpg. */
typedef struct FaceCutInImage {
    const char *name;
    float unk_04; /* copied to the cut-in record's unk_84 */
} FaceCutInImage;

/* flags argument of faceCutInStart: the side the face cut-in is placed on. */
#define FACE_CUT_IN_FLAG_LEFT 1
#define FACE_CUT_IN_FLAG_RIGHT 2

/* Starts face cut-in index: shows image (if any) and loads the caption text of captionName (if any). */
void x3_faceCutInStart(int index, const FaceCutInImage *image, const char **captionName, int flags);
void x3_faceCutInsShutdown(void);
s32 x3_faceCutInsAllFree(void);
void x3_letterboxOn(void);
void x3_letterboxOff(void);
void x3_faceCutInsInit(void);

#endif /* INCLUDE_OV02_KAOGURA_H */
