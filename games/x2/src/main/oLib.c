#include "common.h"
#include "main/res_get_path.h"
#include "main/test_128.h"
#include "main/oLib.h"
#include "main/assert_fail.h"
#include "main/game_camera.h"
#include "main/xenoActor.h"

/* Source file name passed with the allocation and free calls. */
static const char oLibSourceFile[16] = "../oLib.euc.c";
/* Fixed EE RAM address of the object library heap. */
#define OLIB_HEAP_BASE ((void *)0x01000000)
extern void *x2_oLibHandle;

/* Object library setup: the handle for the oLib file goes into oLibHandle. */
void x2_oLibInit(void) {
    struct RgHeap *setup_heap;
    void *handle;

    setup_heap = x2_InstanceOfRgHeapById(4);
    x2_InitRgHeap(setup_heap, OLIB_HEAP_BASE, 0x01200000);
    handle = x2_RgHeapAllocById(4, 0x800010, oLibSourceFile, 118);
    x2_oLibHandle = handle;
    x2_GameResourceInit(handle, 0x800000);
}

/* Object library teardown: frees the handle in oLibHandle. */
void x2_oLibExit(void) {
    x2_GameResourceReset();
    x2_RgHeapFree(x2_oLibHandle, oLibSourceFile, 134);
}

/* Loads the object resource Id (asserted at line 157) and creates the actor from its
 * resource table (model, texture, hierarchy, motion table, lookLink) as uwamonoLoadPlayer does. */
void x2_oLibLoadObject(struct XenoActor **object, int Id) {
    void *SrcData;
    int *values;
    struct XenoActor *actor;

    SrcData = 0;
    if (x2_GameResLoadID(Id, &SrcData, 0, 0) == -1) {
        x2_assertFailed("GameResLoadID(Id, &SrcData, NULL, NULL) != -1", oLibSourceFile, 157);
    }
    values = SrcData;
    actor = x2_XenoActorAlloc();
    ((XenoActorKindView *)actor)->kind = (void *)Id;
    actor->rsrc[XAct_Rsrc_MDL] = values[0];
    actor->shadowType = 1;
    *object = actor;
    actor->rsrc[XAct_Rsrc_TEX] = values[1];
    actor->rsrc[XAct_Rsrc_XHR] = values[2];
    actor->rsrc[XAct_Rsrc_XAP] = values[4];
    actor->rsrc[XAct_Rsrc_EntryTableC] = values[3];
    x2_XenoActorAllocMatrices(actor);
    x2_XenoActorSetBlendFrames(*object, 0.0f);
    x2_XenoActorSetModeInSlot(*object, 0, 0);
    x2_XenoActorSetBlendFramesB(*object, 0.0f);
    x2_XenoActorSetSelector(*object, 0);
}

/* The .sdata flags xglCosDegTableReady and xglSinDegTableReady precede oLibHandle. */

/* Converts an x coordinate to 12.4 fixed point, offset into the GS display area. */
int x2_gsVertexX(int x) {
    int magnitude = (x >= 0) ? x : -x;

    if (x > 0) {
        return (x << 4) + 0x7008;
    }
    return -(magnitude << 4) - 0x7008;
}

/* Converts a y coordinate to 12.4 fixed point, offset into the GS display area. */
int x2_gsVertexY(int y) {
    int magnitude = (y >= 0) ? y : -y;

    if (y > 0) {
        return (y << 4) + 0x7208;
    }
    return -(magnitude << 4) - 0x7208;
}

/* Converts a coordinate to 12.4 fixed point with half-unit rounding by sign (gsRoundCoord). */
int x2_gsRoundCoord(int coordinate) {
    int zero;
    int magnitude;
    zero = 0;
    magnitude = coordinate;
    if (coordinate < zero) {
        magnitude = -magnitude;
    }
    if (zero < coordinate) {
        return (coordinate * 0x10) + 8;
    }
    return (-(magnitude * 0x10)) - 8;
}

/* Converts a coordinate to 12.4 fixed point with half-unit rounding by sign: (value << 4) + 8 above zero, else
   -(|value| << 4) - 8, so 0 gives -8; the same conversion as gsRoundCoord. The absolute value is taken
   at entry as the original does: written as (value << 4) - 8 in the branch, fd.sh gives 6 insns for the 11. */
int x2_xglRoundCoord(int value) {
    int magnitude = (value >= 0) ? value : -value;

    if (value > 0) {
        return (value << 4) + 8;
    }
    return -(magnitude << 4) - 8;
}


/* Distance between two points, truncated to an integer: the float sum of squares goes through the
 * soft-float double conversions (fptodp, the double sqrt, dptoli). */
int x2_xglPointDistanceInt(Vector4 *from, Vector4 *to) {
    float dx = to->x - from->x;
    float dy = to->y - from->y;
    float dz = to->z - from->z;

    return sqrt(dx * dx + dy * dy + dz * dz);
}

extern int x2_xglCosDegTableReady;
static float xglCosDegTable[38];
void x2_xglCosDegTableInit(void);

/* Cosine of an angle in degrees from the 10-degree table (built on first use); the table is
 * indexed by |degrees| % 360 rounded down to a 10-degree step. */
float x2_xglCosDeg(int degrees) {
    if (!x2_xglCosDegTableReady) {
        x2_xglCosDegTableInit();
        x2_xglCosDegTableReady = 1;
    }
    /* |degrees| taken in place: with a separate local gcc moves the abs after the init call
     * (bgez/negu there instead of bltzl/negu at entry). */
    degrees = (degrees >= 0) ? degrees : -degrees;
    return xglCosDegTable[(degrees % 360) / 10];
}


void x2_xglCosDegTableInit(void) {
    float degToRad = 0.017453289f;
    int i;

    for (i = 0; i < 37; i++) {
        xglCosDegTable[i] = cosf((float)(i * 10) * degToRad);
    }
}

extern int x2_xglSinDegTableReady;
static float xglSinDegTable[38];
void x2_xglSinDegTableInit(void);

/* Sine of |degrees| from the 10-degree table (built on first use): a negative angle returns the
 * table entry of the positive angle, not its negated sine. */
float x2_xglSinDeg(int degrees) {
    if (!x2_xglSinDegTableReady) {
        x2_xglSinDegTableInit();
        x2_xglSinDegTableReady = 1;
    }
    /* |degrees| taken in place, as in xglCosDeg. */
    degrees = (degrees >= 0) ? degrees : -degrees;
    return xglSinDegTable[(degrees % 360) / 10];
}


void x2_xglSinDegTableInit(void) {
    float degToRad = 0.017453289f;
    int i;

    for (i = 0; i < 37; i++) {
        xglSinDegTable[i] = sinf((float)(i * 10) * degToRad);
    }
}

/* Small .sdata flags and handles, in address order: the table-ready flags of xglCosDeg/xglSinDeg, the oLib handle,
 * then recordUpdatePaused (used by other TUs, so it stays a global). */
int x2_xglCosDegTableReady = 0;
int x2_xglSinDegTableReady = 0;
void *x2_oLibHandle = 0;
int x2_recordUpdatePaused = 0;
