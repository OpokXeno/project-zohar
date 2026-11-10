/*
 * Declarations that only src/main/mdl.c and its callers inside the actor code use.
 */

#ifndef SRC_MAIN_MDL_H
#define SRC_MAIN_MDL_H

#include "shared.h"
#include "main/mdl.h"
#include "main/nml_model_set.h"

typedef struct MdlPart MdlPart;

/*
 * The start of a model file as far as MDL_create and the visibility functions
 * read it: the part count and four vectors of the header. The layout is the
 * file's and has no pointers.
 */
typedef struct MdlResource {
    unsigned char unmodeled_00[0x40];
    int partCount;                    /* +0x40 */
    unsigned char unmodeled_44[0x1c]; /* +0x44..+0x5f */
    Vector4 copiedData[4];            /* +0x60..+0x9f */
} MdlResource;
_Static_assert(offsetof(MdlResource, partCount) == 0x40, "model file layout");
_Static_assert(offsetof(MdlResource, copiedData) == 0x60, "model file layout");
_Static_assert(sizeof(MdlResource) == 0xa0, "model file layout");

/*
 * One 0x40-byte part-table entry. The selected visibility functions read the
 * group word at +0x30 and the two name words at +0x38 and +0x3c.
 */
struct MdlPart {
    unsigned char unmodeled_00[0x30];
    int group;
    unsigned char unmodeled_34[4];
    int name[2];
};
_Static_assert(sizeof(struct MdlPart) == 0x40, "part table layout");

void x1_MDL_create(MdlHandle *model, const MdlResource *resource);
void x1_MDL_draw(MdlHandle *model, Matrix4 *place);

/* The model library takes the model file as its own record of it. */
extern void x1_nmlModelSetPartsVisible(NmlModel *model, int partId, int visible);
extern void x1_nmlModelEntry(NmlModel *model);

#endif /* SRC_MAIN_MDL_H */
