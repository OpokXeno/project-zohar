#include "common.h"
#include "shared.h"
#include "main/Packet.h"
#include "main/nml_model_set.h"
#include "main/cur_matrix_asm.h"
#include "main/pxy_packet_state.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_2.h"
#include "gs.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/xgl_render.h"

/* GIF tag templates uploaded by pxyPacketUploadGifTemplates (PRIM words and register lists; the "Alternate" sets are
 * the untextured ones). The names say light, the contents are GIF templates. */
const unsigned char x3_pxyGifTagTemplates[256] = {
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x0e, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x0e, 0x30, 0x00, 0x80, 0x00,
    0x00, 0x00, 0x40, 0x06, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x06, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40,
    0x2e, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x2e, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x26, 0x30, 0x12,
    0x04, 0x00, 0x00, 0x00, 0xc0, 0x26, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x0e, 0x50, 0xf2, 0xf1, 0x04, 0x00,
    0x00, 0xc0, 0x0e, 0x50, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x06, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x06,
    0x50, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x2e, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x2e, 0x50, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x40, 0x26, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x26, 0x50, 0x00, 0x80, 0x00, 0x00, 0x00,
    0x40, 0x1e, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x1e, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x16, 0x30,
    0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x16, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x3e, 0x30, 0x12, 0x04, 0x00,
    0x00, 0x00, 0xc0, 0x3e, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x36, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0,
    0x36, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x1e, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x1e, 0x50, 0x00,
    0x80, 0x00, 0x00, 0x00, 0x40, 0x16, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x16, 0x50, 0x00, 0x80, 0x00, 0x00,
    0x00, 0x40, 0x3e, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x3e, 0x50, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x36,
    0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x36, 0x50,
};

const unsigned char x3_pxyGifTagTemplatesUntextured[256] = {
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x06, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x06, 0x30, 0x00, 0x80, 0x00,
    0x00, 0x00, 0x40, 0x06, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x06, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40,
    0x26, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x26, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x26, 0x30, 0x12,
    0x04, 0x00, 0x00, 0x00, 0xc0, 0x26, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x06, 0x50, 0xf2, 0xf1, 0x04, 0x00,
    0x00, 0xc0, 0x06, 0x50, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x06, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x06,
    0x50, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x26, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x26, 0x50, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x40, 0x26, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x26, 0x50, 0x00, 0x80, 0x00, 0x00, 0x00,
    0x40, 0x16, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x16, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x16, 0x30,
    0x12, 0x04, 0x00, 0x00, 0x00, 0xc0, 0x16, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x36, 0x30, 0x12, 0x04, 0x00,
    0x00, 0x00, 0xc0, 0x36, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x36, 0x30, 0x12, 0x04, 0x00, 0x00, 0x00, 0xc0,
    0x36, 0x30, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x16, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x16, 0x50, 0x00,
    0x80, 0x00, 0x00, 0x00, 0x40, 0x16, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x16, 0x50, 0x00, 0x80, 0x00, 0x00,
    0x00, 0x40, 0x36, 0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x36, 0x50, 0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x36,
    0x50, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x36, 0x50,
};

const unsigned char x3_pxyGifParamTemplates[32] = {
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x2e, 0x51, 0x2f, 0x1f, 0x04, 0x00, 0x00, 0xc0, 0x2e, 0x51,
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x26, 0x51, 0x2f, 0x1f, 0x04, 0x00, 0x00, 0xc0, 0x26, 0x51,
};

const unsigned char x3_pxyGifParamTemplatesUntextured[64] = {
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x26, 0x51, 0x2f, 0x1f, 0x04, 0x00, 0x00, 0xc0, 0x26, 0x51,
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x26, 0x51, 0x2f, 0x1f, 0x04, 0x00, 0x00, 0xc0, 0x26, 0x51,
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x2e, 0x51, 0x2f, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x2e, 0x51,
    0x00, 0x80, 0x00, 0x00, 0x00, 0x40, 0x2e, 0x51, 0xf2, 0xf1, 0x04, 0x00, 0x00, 0xc0, 0x2e, 0x51,
};

const unsigned char x3_pxyGifExtraTemplate[16] = {
    0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

extern XglRenderStateBlock x3_gRenderStateBlock;

void x3_xglPacketModeReset(void);
void x3_xglPacketInitVuState(void);
void x3_xglPacketInitVuStateArg(int value);

/* VU1 data addresses of the microprogram parameters; the unnamed ones written as numbers below have no known content.
 */
#define VU1_ADDR_CAMERA_VECTOR 0x33E
#define VU1_ADDR_LIGHT_MATRIX 0x384
#define VU1_ADDR_SECOND_LIGHT_MATRIX 0x387
#define VU1_ADDR_LIGHT_COLORS 0x38A
#define VU1_ADDR_SCREEN_MATRIX 0x396
#define VU1_ADDR_MODEL_MATRIX 0x3A7
#define VU1_ADDR_BREAKUP_MATRIX 0x3C9
#define VU1_ADDR_BREAKUP_PARAMS 0x3CD
#define VU1_ADDR_POINT_POSITIONS 0x3D4
#define VU1_ADDR_POINT_COLORS 0x3D8
#define VU1_ADDR_TRACK_VALUES 0x370  /* PxyDrawPacket.trackValues */
#define VU1_ADDR_BEST_RECORDS 0x37C  /* PxyDrawPacket.bestRecords */
#define VU1_ADDR_CONSTANTS_39C 0x39C /* PxyDrawPacket.vuConstants39C */
#define VU1_ADDR_CONSTANTS_3DB 0x3DB /* PxyDrawPacket.vuConstants3DB */
#define VU1_ADDR_STATE_FLAGS 0x3C5   /* PxyFogStateQuad: flag word, fog level, two scales */
#define VU1_ADDR_PART_STYLE 0x3C6    /* part style quadword */
#define VU1_ADDR_UNIFORM_SCALE 0x3CE /* {scale, scale, scale, 0}: the uniform scale of the model */
#define VU1_ADDR_BATCH_WORD 0x3FC    /* first word: PxyDrawWork.unk28 or 0 */
#define VIF_UNPACK_V4_32 0x6C
#define PXY_FOG_SCALE 4080.0f /* cameraFog is a 0..255 factor << 4 */

XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddCode(XglPacket *packet, unsigned int tag);
void sceVif1PkRef(XglPacket *packet, const void *data, unsigned int qwc, unsigned int a3, unsigned int a4,
                  unsigned int a5);
void sceVif1PkOpenUpkCode(XglPacket *packet, unsigned int address, unsigned int format, unsigned int a3,
                          unsigned int a4);
void sceVif1PkCloseUpkCode(XglPacket *packet);
void sceVif1PkAddUpkData128N(XglPacket *packet, const void *data, unsigned int count);
struct XglCamera;
extern int x3_xglPacketMode;
extern TxyBlock *x3_pxyTextureTableCache;
extern int x3_pxyTextureChannelCache;
extern PxyDrawPacket *x3_pxyUploadedPacket;

typedef unsigned int Quadword __attribute__((mode(TI)));

typedef union PxyQword {
    u64 reg[2];
    Vector4 vec;
} PxyQword;

void sceVif1PkAddUpkData128(XglPacket *packet, Quadword data);

/* One 16-byte A+D entry of the register list: two data words, then the register and its high word. */
typedef struct GsRegEntry {
    u32 dataDoubleword[2];
    u32 reg;
    u32 regHigh;
} GsRegEntry;

/* One 16-byte record of the five-record VU1 parameter block uploaded to 994: a count, an address, a float and a spare
 * word. */
typedef struct PxyVu1ParamBlockEntry {
    u32 qwordCount;
    u32 address;
    float floatValue;
    u32 spare;
} PxyVu1ParamBlockEntry;

static Matrix4 sPxyScratchMatrix;
static Vector4 sPxyRotationState;

/* Passes the matrix sPxyScratchMatrix to xglMatrixUnit, then clears the vector sPxyRotationState. */
void x3_pxyPacketResetRotation(void) {
    x3_xglMatrixUnit(sPxyScratchMatrix);
    QuadwordZero(&sPxyRotationState);
}

/* VU1 microprogram descriptors per xglPacketMode: program data, its qword count, and three code addresses
   (absolute link-time symbols, read as byte addresses and converted to doubleword units). */
extern char gPxyVu1MicrocodeModeZero[];
extern char gPxyVu1MicrocodeModeOne[];
extern char gPxyVu1MicrocodeModeTwo[];
extern char gPxyVu1MicrocodeModeThree[];
extern char gPxyVu1MicrocodeModeFour[];
extern s32 gPxyVu1MicrocodeModeZeroQwords[];
extern s32 gPxyVu1MicrocodeModeOneQwords[];
extern s32 gPxyVu1MicrocodeModeTwoQwords[];
extern s32 gPxyVu1MicrocodeModeThreeQwords[];
extern s32 gPxyVu1MicrocodeModeFourQwords[];
extern char D_3008[];
extern char D_31A8[];
extern char D_2BC0[];
extern char D_31C8[];
extern char D_2FC8[];
extern char D_CC0[];
extern char D_EA8[];
extern char D_C90[];
extern char D_CA8[];
extern char D_CE8[];
extern char D_ED0[];
extern char D_CB8[];
extern char D_CD0[];
/* Mode 3 has its own code labels at the same addresses as mode 0 (0xCC0, 0xCE8). Using them keeps the
   mode-3 returns distinct from mode 0, as in the original, instead of gcc cross-jumping them together. */
extern char pxyVu1Mode3Label0CC0[];
extern char pxyVu1Mode3Label0CE8[];

/* Returns one field of the VU1 microprogram for the current xglPacketMode:
   0 program data, 1 program qword count, 2..4 code addresses in doubleword units. */
s32 x3_pxyPacketGetProgramField(s32 field) {
    switch (field) {
    case 0:
        if (x3_xglPacketMode == 0)
            return (s32)gPxyVu1MicrocodeModeZero;
        if (x3_xglPacketMode == 1)
            return (s32)gPxyVu1MicrocodeModeOne;
        if (x3_xglPacketMode == 2)
            return (s32)gPxyVu1MicrocodeModeTwo;
        if (x3_xglPacketMode == 3)
            return (s32)gPxyVu1MicrocodeModeThree;
        if (x3_xglPacketMode == 4)
            return (s32)gPxyVu1MicrocodeModeFour;
        break;
    case 1:
        if (x3_xglPacketMode == 0)
            return gPxyVu1MicrocodeModeZeroQwords[0];
        if (x3_xglPacketMode == 1)
            return gPxyVu1MicrocodeModeOneQwords[0];
        if (x3_xglPacketMode == 2)
            return gPxyVu1MicrocodeModeTwoQwords[0];
        if (x3_xglPacketMode == 3)
            return gPxyVu1MicrocodeModeThreeQwords[0];
        if (x3_xglPacketMode == 4)
            return gPxyVu1MicrocodeModeFourQwords[0];
        break;
    case 2:
        if (x3_xglPacketMode == 0)
            return (u32)D_3008 >> 3;
        if (x3_xglPacketMode == 1)
            return (u32)D_31A8 >> 3;
        if (x3_xglPacketMode == 2)
            return (u32)D_2BC0 >> 3;
        if (x3_xglPacketMode == 3)
            return (u32)D_31C8 >> 3;
        if (x3_xglPacketMode == 4)
            return (u32)D_2FC8 >> 3;
        break;
    case 3:
        if (x3_xglPacketMode == 0)
            return (u32)D_CC0 >> 3;
        if (x3_xglPacketMode == 1)
            return (u32)D_EA8 >> 3;
        if (x3_xglPacketMode == 2)
            return (u32)D_C90 >> 3;
        if (x3_xglPacketMode == 3)
            return (u32)pxyVu1Mode3Label0CC0 >> 3;
        if (x3_xglPacketMode == 4)
            return (u32)D_CA8 >> 3;
        break;
    case 4:
        if (x3_xglPacketMode == 0)
            return (u32)D_CE8 >> 3;
        if (x3_xglPacketMode == 1)
            return (u32)D_ED0 >> 3;
        if (x3_xglPacketMode == 2)
            return (u32)D_CB8 >> 3;
        if (x3_xglPacketMode == 3)
            return (u32)pxyVu1Mode3Label0CE8 >> 3;
        if (x3_xglPacketMode == 4)
            return (u32)D_CD0 >> 3;
        break;
    }
    return 0;
}

extern s32 x3_pxyRotationPaused;

/* Stores rotationPaused in pxyRotationPaused: while it is nonzero the break-up rotation of pxyPacketStepRotation stands
 * still (a pause flag). */
void x3_pxyPacketSetRotationPaused(s32 rotationPaused) {
    x3_pxyRotationPaused = rotationPaused;
}

extern s32 x3_pxyAlphaRef;

/* Stores alphaRef, the alpha test reference of the next model (the model upload resets it to 0x75). */
void x3_pxyPacketSetAlphaRef(s32 alphaRef) {
    x3_pxyAlphaRef = alphaRef;
}

extern s32 x3_pxyPendingEnabled;

/* Sets pxyPendingEnabled to 1. */
void x3_pxyPacketEnablePending(void) {
    x3_pxyPendingEnabled = 1;
}

/* Clears pxyPendingEnabled. */
void x3_pxyPacketDisablePending(void) {
    x3_pxyPendingEnabled = 0;
}

extern s32 x3_pxyModeThreeEnabled;

/* Zero selects mode 0 instead of 3 inside pxyPacketSelectMode's branch where the flag at 0x551290 is zero. */
void x3_pxyPacketSetModeFlagThree(s32 modeThreeEnabled) {
    x3_pxyModeThreeEnabled = modeThreeEnabled;
}

extern s32 x3_pxyModeFourEnabled;

/* Zero makes pxyPacketSelectMode choose the mode 3/0 group instead of mode 4. */
void x3_pxyPacketSetModeFlagFour(s32 modeFourEnabled) {
    x3_pxyModeFourEnabled = modeFourEnabled;
}

static Vector4 sPxyUploadVector;

/* Copies the Vector4 at source into the file's static upload vector, which the VU1 state setup uploads to 0x341. */
void x3_pxyPacketSetUploadVector(const Vector4 *source) {
    sPxyUploadVector = *source;
}

extern s32 x3_pxyTexturesOff;
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackSave(Matrix4 matrix);

/* Advances the break-up rotation angle by 0.1 radians unless paused (wrapping at 2*pi), stores in pxyTexturesOff 1 when
 * flag is nonzero (the draw flag 0x40: textures off) and 0 otherwise, and stores the rotation matrix of the angle in
 * the scratch matrix. This function does two jobs. */
void x3_pxyPacketStepRotation(s32 flag) {
    if (flag != 0) {
        x3_pxyTexturesOff = 1;
    } else {
        x3_pxyTexturesOff = 0;
    }
    if (x3_pxyRotationPaused == 0) {
        sPxyRotationState.w += 0.1f;
    }
    if (sPxyRotationState.w >= 6.283184f) {
        sPxyRotationState.w -= 6.283184f;
    }
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotX(sinf(sPxyRotationState.w));
    x3_xglMatrixStackRotY(sPxyRotationState.w);
    x3_xglMatrixStackSave(sPxyScratchMatrix);
}

/* Sets pxyTexturesOff to 1 when testedValue is zero, otherwise to 0: the opposite polarity of the store of
 * pxyPacketStepRotation into the same flag. No other function of the model library calls it. */
void x3_pxyPacketSetTexturesOnFlag(s32 testedValue) {
    if (testedValue != 0) {
        x3_pxyTexturesOff = 0;
        return;
    }
    x3_pxyTexturesOff = 1;
}

extern s32 x3_pxyCachedCameraArg;
extern XglCamera *x3_pxyCachedCamera;
/* K&R on purpose: nml_model_set.c has the real prototype, int cameraIndex; here the call passes no argument and the
 * caller's own is still in a0. */
XglCamera *x3_xglStudioSelectGetActiveCamera();

/* Stores cameraArg and caches the active camera from xglStudioSelectGetActiveCamera in pxyCachedCamera. */
void x3_pxyPacketCacheCamera(s32 cameraArg) {
    x3_pxyCachedCameraArg = cameraArg;
    x3_pxyCachedCamera = x3_xglStudioSelectGetActiveCamera();
}

extern s32 x3_pxySecondPass;

/* Stores cacheValue in pxySecondPass, which the draw passes test against 1: it marks the second pass (the part strength
 * pass). */
void x3_pxyPacketSetSecondPass(s32 cacheValue) {
    x3_pxySecondPass = cacheValue;
}

/* Returns pxySecondPass. */
s32 x3_pxyPacketGetSecondPass(void) {
    return x3_pxySecondPass;
}

/* Forgets the cached texture table and texture channel, so the next texture transfer is sent again. */
void x3_nmlPacketClrTextureCache(void) {
    x3_pxyTextureTableCache = 0;
    x3_pxyTextureChannelCache = -1;
}

extern PxyDrawPacket *x3_pxyMatrixCache;

/* Forgets the cached joint-matrix packet, so the next matrix upload is sent again. */
void x3_nmlPacketClrMatrixCache(void) {
    x3_pxyMatrixCache = 0;
}

/* Forgets the loaded VU1 program: sets xglPacketMode to -1, so the next mode select reloads it. */
void x3_xglPacketModeReset(void) {
    x3_xglPacketMode = -1;
}

/* Forgets the uploaded model packet, so the next per-model upload is sent again. */
void x3_nmlPacketClrModelCache(void) {
    x3_pxyUploadedPacket = 0;
}

/* Wrapper with an unused int argument: runs the one-time VU1 state setup. */
void x3_xglPacketInitVuStateArg(int passIndex) {
    x3_xglPacketInitVuState();
}

/* Clears the mode, texture, model and matrix caches, then runs the VU1 state setup again. */
void x3_nmlPacketClrAll(void) {
    x3_xglPacketModeReset();
    x3_nmlPacketClrTextureCache();
    x3_nmlPacketClrModelCache();
    x3_nmlPacketClrMatrixCache();
    x3_xglPacketInitVuState();
}

/* Upload mode of the last state upload, and the part style it selected (read by the part-state uploads). */
extern s32 x3_gPxyLastUploadMode;
extern s32 x3_gPxySelectedPartStyle;
void x3_pxyUploadPartStateDefault(void);

/* renderStatus and camera read as one doubleword: the original tests the flags with ld here, which a read of the
 * 32-bit renderStatus field does not produce. A union member in PxyDrawPacket gives the same ld but puts renderStatus
 * in alias set 0, which changes the scheduling of the main/tu045 draw passes. */
#define PXY_STATUS_WIDE(pxy) (*(u64 *)&(pxy)->renderStatus)

/* GS TEST_1 with only the depth test enabled (ZTE = 1) at depth-test method ztst. */
#define TEST_ZONLY(ztst) GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, ztst)
/* Same, plus the destination alpha test (DATE, DATM = 1). */
#define TEST_ZDEST(date, ztst) GS_SET_TEST(0, 0, 0, 0, date, 1, 1, ztst)

/* Uploads the per-model VU1 constants (light, view scale, clip planes) and the GS TEST/ZBUF register list of this
 * model packet to the current VIF packet, once per model. */
void x3_pxyPacketUploadModelState(s32 mode, PxyDrawPacket *packet) {
    XglPacket *vif;
    u32 status;
    s32 *partStyle; /* gPxySelectedPartStyle written through a pointer: a direct store lets gcse store motion sink the
                     * zero store into the no-match path; the original keeps it ahead of the style chain */

    partStyle = &x3_gPxySelectedPartStyle;
    vif = x3_xglPacketGetCurrent();
    status = packet->renderStatus; /* read once, ahead of the mode/style stores */
    x3_gPxyLastUploadMode = mode;
    *partStyle = 0;
    if (status & 0x20000000) {
        *partStyle = 4;
    } else if (status & 0x10000000) {
        *partStyle = 3;
    } else if (status & 0x1000000) {
        *partStyle = 5;
    } else if (mode & 8) {
        *partStyle = 2;
    } else if (mode & 0x1000) {
        *partStyle = 6;
    } else if (mode & 2) {
        *partStyle = 6;
    }
    sceVif1PkCnt(vif, 0);
    if (x3_pxyUploadedPacket != packet) {
        if (packet->renderStatus & PXY_STATUS_FOG) {
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_CONSTANTS_39C, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128(vif, *(Quadword *)packet->vuConstants39C);
            sceVif1PkCloseUpkCode(vif);
        }
        if (packet->header->flags & PXY_HEADER_TRACK_VALUES) {
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_TRACK_VALUES, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128N(vif, packet->trackValues, 0x14);
            sceVif1PkCloseUpkCode(vif);
        }
        if (packet->header->flags & PXY_HEADER_BEST_RECORDS) {
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_BEST_RECORDS, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128N(vif, packet->bestRecords, 4);
            sceVif1PkCloseUpkCode(vif);
        }
        if (packet->renderStatus & PXY_STATUS_CONSTANTS_3DB) {
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_CONSTANTS_3DB, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128(vif, *(Quadword *)packet->vuConstants3DB);
            sceVif1PkCloseUpkCode(vif);
        }
        {
            AlignedVector4 viewConstants = {1.0f, 1.0f, 1.0f, 0.0f};
            PxyQword gsWords[6];

            sceVif1PkOpenUpkCode(vif, 0x39D, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128(vif, *(Quadword *)&viewConstants);
            sceVif1PkCloseUpkCode(vif);
            viewConstants.x = 4096.0f / (x3_gRenderStateBlock.frame_width + 4.0f);
            viewConstants.y = (4096.0f / (x3_gRenderStateBlock.frame_height + 4.0f)) / 1.4351852f;
            viewConstants.z = 1.001f;
            sceVif1PkOpenUpkCode(vif, 0x3E7, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128(vif, *(Quadword *)&viewConstants);
            sceVif1PkCloseUpkCode(vif);
            if (packet->planes != 0 &&
                ((packet->renderStatus & PXY_STATUS_FLAG_2000 && packet->renderStatus & PXY_STATUS_TRANSLUCENT) ||
                 packet->renderStatus & PXY_STATUS_FLAG_4000 || packet->renderStatus & PXY_STATUS_BREAKUP)) {
                PxyQword
                    *row; /* rows written through the union member: keeps the original order of planeCount's load */
                Vector4 *plane;

                row = gsWords;
                plane = &packet->planes->plane[0].vector;
                row[0].vec.w = packet->planes->plane[0].vector.x;
                row[1].vec.w = packet->planes->plane[0].vector.y;
                row[2].vec.w = packet->planes->plane[0].vector.z;
                row[3].vec.w = packet->planes->plane[0].vector.w;
                row[4].vec.w = packet->planes->angle[0].vector.x;
                row[5].vec.w = packet->planes->angle[0].vector.y;
                row[5].vec.z = 1.0f / packet->planes->angle[0].vector.y;
                if (packet->planeCount == 2) {
                    plane = &packet->planes->plane[1].vector;
                }
                row[0].vec.z = plane->x;
                row[1].vec.z = plane->y;
                row[2].vec.z = plane->z;
                row[3].vec.z = plane->w;
                sceVif1PkOpenUpkCode(vif, 0x352, VIF_UNPACK_V4_32, 1, 1);
                sceVif1PkAddUpkData128N(vif, gsWords, 6);
                sceVif1PkCloseUpkCode(vif);
            }
            SPR_CURRENT_PXY = packet;
            SPR_PXY_CHANNEL = 0;
            x3_pxyPacketUploadMatrices();
            x3_pxyPacketUploadFlagsAndFade(mode);
            x3_pxyUploadPartStateDefault();
            {
                s32 date;
                s32 ztst;

                date = 1;
                ztst = 2;
                if (mode & 8) {
                    date = 0;
                }
                if (packet->renderLevel & PXY_LEVEL_FLAG_200) {
                    ztst = 1;
                }
                if (packet->renderStatus & PXY_STATUS_SHADOW_CAMERA) {
                    gsWords[0].reg[0] = TEST_ZONLY(1);
                    gsWords[1].reg[0] = TEST_ZONLY(1);
                    gsWords[2].reg[0] = TEST_ZONLY(1);
                    gsWords[3].reg[0] = TEST_ZONLY(1);
                    gsWords[4].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1);
                    gsWords[5].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1);
                } else if (packet->renderStatus & PXY_STATUS_SHADOW_MAP) {
                    gsWords[0].reg[0] = TEST_ZONLY(ztst);
                    gsWords[1].reg[0] = TEST_ZONLY(ztst);
                    gsWords[2].reg[0] = TEST_ZONLY(ztst);
                    gsWords[3].reg[0] = TEST_ZONLY(ztst);
                    gsWords[4].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1);
                    gsWords[5].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1);
                } else {
                    if (mode & 8) {
                        gsWords[1].reg[0] = GS_SET_TEST(1, 5, x3_pxyAlphaRef, 0, 0, 0, 1, ztst);
                        gsWords[3].reg[0] = GS_SET_TEST(1, 5, x3_pxyAlphaRef, 0, date, 1, 1, 1);
                        gsWords[5].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 0);
                    } else if (mode & 4) {
                        gsWords[1].reg[0] = TEST_ZONLY(ztst);
                        gsWords[3].reg[0] = TEST_ZDEST(date, 1);
                        gsWords[5].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1);
                    } else if (x3_pxySecondPass == 1) {
                        gsWords[1].reg[0] = GS_SET_TEST(1, 2, x3_pxyAlphaRef, 0, 0, 0, 1, ztst);
                        gsWords[3].reg[0] = GS_SET_TEST(1, 2, x3_pxyAlphaRef, 0, date, 1, 1, 1);
                        gsWords[5].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1);
                    } else {
                        gsWords[1].reg[0] = GS_SET_TEST(1, 5, x3_pxyAlphaRef, 0, 0, 0, 1, ztst);
                        gsWords[3].reg[0] = GS_SET_TEST(1, 5, x3_pxyAlphaRef, 0, date, 1, 1, 1);
                        gsWords[5].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 0);
                    }
                    gsWords[0].reg[0] = TEST_ZONLY(ztst);
                    gsWords[2].reg[0] = TEST_ZDEST(date, ztst);
                    if (x3_pxySecondPass == 1 && !(x3_gPxyLastUploadMode & 8)) {
                        gsWords[4].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 1);
                    } else {
                        gsWords[4].reg[0] = GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, 1, 0);
                    }
                }
                gsWords[0].reg[1] = GS_TEST_1;
                gsWords[1].reg[1] = GS_TEST_1;
                gsWords[2].reg[1] = GS_TEST_1;
                gsWords[3].reg[1] = GS_TEST_1;
                gsWords[4].reg[1] = GS_ZBUF_1;
                gsWords[5].reg[1] = GS_ZBUF_1;
                sceVif1PkOpenUpkCode(vif, 0x3DC, VIF_UNPACK_V4_32, 1, 1);
                sceVif1PkAddUpkData128N(vif, gsWords, 6);
                sceVif1PkCloseUpkCode(vif);
            }
        }
        x3_pxyUploadedPacket = packet;
    }
    x3_pxyAlphaRef = 0x75;
}

/* An inline accessor, not a macro dereference: with the macro gcse hoists the 0x70000010 address into a saved
 * register across the calls; the original reloads it at every use. */
static inline PxyDrawPacket *pxyCurrentPacketReload(void) {
    return SPR_CURRENT_PXY;
}
#define PXY_RELOADED_PACKET pxyCurrentPacketReload()

/* One 4x4 float matrix as a struct, so a whole matrix copies with one assignment. */
typedef struct PxyMatrixBlock {
    Matrix4 m;
} PxyMatrixBlock;

/* A 16-byte record: the four words, the whole quadword for a by-value call, or a vector. */
typedef union PxyScratchRecord {
    Quadword quad;
    float f[4];
    Vector4 vector;
} PxyScratchRecord;

/* One row of the break-up matrix, as floats or as the flag words packed into its last column. */
typedef union PxyBreakupRow {
    float f[4];
    s32 i[4];
} PxyBreakupRow;

/* Defined in cur_matrix_asm.c and xgl_2.c with vector and Matrix pointers; the arguments here are float arrays, the
 * light set and matrix blocks, so the prototypes take untyped pointers. */
void x3__CurMatrixMul33normXYZW(float *destination, void *source);
void x3__CurTransformPoint(void *destination, const void *source);
void x3_xglMatrixInverse(void *destination, void *source);
void x3_xglMatrixMul(Matrix4 destination, Matrix4 left, Matrix4 right);
void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);

/* Takes the destination address as a parameter, which keeps it in its own register for the later row stores. */
static inline void PxyVectorSubXYZ(void *destination, void *minuend, void *subtrahend) {
    Vu0SubVectorXYZ(destination, minuend, subtrahend);
}

/* Uploads the view, light and part matrices of the current part to VU1 (addresses 0x33E..0x3D8). */
void x3_pxyPacketUploadMatrices(void) {
    XglPacket *vif;
    PxyMatrixBlock lightMatrix;
    PxyMatrixBlock viewMatrix;
    PxyScratchRecord transformed;
    Matrix worldMatrix;
    PxyMatrixBlock modelMatrix;
    PxyMatrixBlock shadowMatrix;
    void *cameraMatrix;
    PxyScratchRecord breakupParams; /* a union, so its stores force the packet pointer reload */

    vif = x3_xglPacketGetCurrent();
    sceVif1PkCnt(vif, 0);
    if (x3_pxyCachedCamera != 0) {
        worldMatrix = PXY_RELOADED_PACKET->worldMatrix;
        if (SPR_PXY_CHANNEL != 0 && (SPR_PXY_CHANNEL->flags & PXY_PART_BONE_LOCAL) != 0) {
            x3_xglMatrixInverse(&worldMatrix, &PXY_RELOADED_PACKET->boneMatrices[SPR_PXY_CHANNEL->matrixIndex]);
            x3_xglMatrixMul(worldMatrix.rows, PXY_RELOADED_PACKET->worldMatrix.rows, worldMatrix.rows);
        }
        x3__CurMatrixSet(&worldMatrix.rows);
        x3__CurMatrixMul33normXYZW(viewMatrix.m[0], PXY_RELOADED_PACKET->light);
        x3__CurTransformPoint(&transformed, &x3_pxyCachedCamera->travel.position);
        viewMatrix.m[0][3] = transformed.f[0];
        viewMatrix.m[1][3] = transformed.f[1];
        viewMatrix.m[2][3] = transformed.f[2];
        if ((PXY_RELOADED_PACKET->renderStatus & PXY_STATUS_POINT_LIGHTS) != 0) {
            x3__CurTransformPoint(lightMatrix.m[3], &PXY_RELOADED_PACKET->light->pointPositions[0]);
            lightMatrix.m[0][0] = lightMatrix.m[3][0];
            lightMatrix.m[1][0] = lightMatrix.m[3][1];
            lightMatrix.m[2][0] = lightMatrix.m[3][2];
            x3__CurTransformPoint(lightMatrix.m[3], &PXY_RELOADED_PACKET->light->pointPositions[1]);
            lightMatrix.m[0][1] = lightMatrix.m[3][0];
            lightMatrix.m[1][1] = lightMatrix.m[3][1];
            lightMatrix.m[2][1] = lightMatrix.m[3][2];
            x3__CurTransformPoint(lightMatrix.m[3], &PXY_RELOADED_PACKET->light->pointPositions[2]);
            lightMatrix.m[0][2] = lightMatrix.m[3][0];
            lightMatrix.m[1][2] = lightMatrix.m[3][1];
            lightMatrix.m[2][2] = lightMatrix.m[3][2];
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_POINT_POSITIONS, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128N(vif, &lightMatrix, 4);
            sceVif1PkCloseUpkCode(vif);
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_POINT_COLORS, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128N(vif, PXY_RELOADED_PACKET->light->pointColors, 3);
            sceVif1PkCloseUpkCode(vif);
        }
        sceVif1PkOpenUpkCode(vif, VU1_ADDR_LIGHT_MATRIX, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128N(vif, &viewMatrix, 3);
        sceVif1PkCloseUpkCode(vif);
        sceVif1PkOpenUpkCode(vif, VU1_ADDR_CAMERA_VECTOR, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128(vif, transformed.quad);
        sceVif1PkCloseUpkCode(vif);
        Vu0SubVectorXYZ(&transformed, &x3_pxyCachedCamera->travel.position, &PXY_RELOADED_PACKET->center);
        x3_xglVectorNormal(&transformed.vector, &transformed.vector);
        x3__CurMatrixSet(&worldMatrix.rows);
        x3__CurMatrixMul33normXYZW(viewMatrix.m[0], PXY_RELOADED_PACKET->light->directions[3]);
        x3__CurTransformPoint(&transformed, &transformed);
        sceVif1PkOpenUpkCode(vif, VU1_ADDR_SECOND_LIGHT_MATRIX, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128N(vif, &viewMatrix, 3);
        sceVif1PkCloseUpkCode(vif);
        PXY_RELOADED_PACKET->light->colors[0][3] = transformed.f[0];
        PXY_RELOADED_PACKET->light->colors[1][3] = transformed.f[1];
        PXY_RELOADED_PACKET->light->colors[2][3] = transformed.f[2];
        sceVif1PkOpenUpkCode(vif, VU1_ADDR_LIGHT_COLORS, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128N(vif, PXY_RELOADED_PACKET->light->colors, 8);
        sceVif1PkCloseUpkCode(vif);
        cameraMatrix = x3_pxyCachedCamera->volume[0].viewMatrix;
        if ((PXY_RELOADED_PACKET->renderStatus & PXY_STATUS_SHADOW_CAMERA) != 0) {
            cameraMatrix = &PXY_RELOADED_PACKET->shadow->project;
        }
        QuadwordCopyMatrix(&modelMatrix, PXY_RELOADED_PACKET->localMatrix);
        if (SPR_PXY_CHANNEL != 0) {
            x3_xglMatrixMul(modelMatrix.m, modelMatrix.m,
                         PXY_RELOADED_PACKET->boneMatrices[SPR_PXY_CHANNEL->matrixIndex].rows);
        }
        sceVif1PkOpenUpkCode(vif, VU1_ADDR_MODEL_MATRIX, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128N(vif, &modelMatrix, 4);
        sceVif1PkCloseUpkCode(vif);
        if ((PXY_RELOADED_PACKET->renderStatus & PXY_STATUS_SHADOW_MAP) != 0) {
            x3_xglMatrixMul(shadowMatrix.m, cameraMatrix, PXY_RELOADED_PACKET->shadowMatrix);
            x3_xglMatrixMul(modelMatrix.m, shadowMatrix.m, modelMatrix.m);
        } else {
            x3_xglMatrixMul(modelMatrix.m, cameraMatrix, modelMatrix.m);
        }
        sceVif1PkOpenUpkCode(vif, VU1_ADDR_SCREEN_MATRIX, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128N(vif, &modelMatrix, 4);
        sceVif1PkCloseUpkCode(vif);
        if ((PXY_RELOADED_PACKET->renderStatus & PXY_STATUS_BREAKUP) != 0 && PXY_RELOADED_PACKET->breakupMask != 0 &&
            SPR_PXY_CHANNEL != 0) {
            u8 *partBitmask;
            PxyBreakupRow *breakupRows;
            PxyBreakupRow *signRow;
            PxyBreakupRow *offsetRow;

            /* The matrix at 0x8E2680 (also written by pxyPacketStepRotation). The last row is addressed first and the
             * matrix base after it: this order gives the original's registers. */
            offsetRow = (PxyBreakupRow *)sPxyScratchMatrix + 3;
            PxyVectorSubXYZ(offsetRow, &PXY_RELOADED_PACKET->center, PXY_RELOADED_PACKET->localMatrix[3]);
            breakupRows = (PxyBreakupRow *)sPxyScratchMatrix;
            breakupRows[0].f[3] = PXY_RELOADED_PACKET->breakupProgress;
            signRow = &breakupRows[1];
            signRow->f[3] = 1.0f;
            if (PXY_RELOADED_PACKET->breakupMode == 2) {
                signRow->f[3] = -1.0f;
            }
            offsetRow[-1].i[3] = PXY_RELOADED_PACKET->breakupMode;
            offsetRow->i[3] = 0;
            partBitmask = PXY_RELOADED_PACKET->breakupMask;
            /* One bit per matrix index, packed into 32-bit words. */
            if ((*(u32 *)(partBitmask + ((s16)(SPR_PXY_CHANNEL->matrixIndex >> 5) << 2)) &
                 (1 << (SPR_PXY_CHANNEL->matrixIndex & 0x1F))) != 0) {
                offsetRow->i[3] = 1;
            }
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_BREAKUP_MATRIX, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128N(vif, breakupRows, 4);
            sceVif1PkCloseUpkCode(vif);
            breakupParams.f[0] = PXY_RELOADED_PACKET->breakupScale;
            if (breakupParams.f[0] < 1.0f) {
                breakupParams.f[0] = 1.0f;
            }
            breakupParams.f[1] = 1.0f / breakupParams.f[0];
            breakupParams.f[2] = PXY_RELOADED_PACKET->breakupPush;
            sceVif1PkOpenUpkCode(vif, VU1_ADDR_BREAKUP_PARAMS, VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128N(vif, &breakupParams, 1);
            sceVif1PkCloseUpkCode(vif);
        }
    }
}

/* One 16-byte VIF upload quadword built field by field: float x, int y, float z, int w. */
typedef union PxyVifUnpackQuad {
    struct {
        float x;
        s32 y;
        float z;
        s32 w;
    } field;
    struct {
        u32 x;
        s32 y;
        u32 z;
        s32 w;
    } word; /* the same quadword written with integers */
    Quadword quadword;
} PxyVifUnpackQuad;

/* Uploads the part style quadword (built from the current part's style level and the model's alpha and level flags) */
/* to VU1 0x3C6, then the batch word from pxyDrawWork->unk28 to 0x3FC. */
void x3_pxyPacketUploadPartStyle(void) {
    XglPacket *packet;
    PxyVifUnpackQuad params[2];
    PxyVifUnpackQuad *style;
    PxyDrawPacket *modelPacket;
    /* The style level reads go through the scratchpad slot of the current part (as in pxyPacketUploadFlagsAndFade): the
     * original keeps the slot load after the conditional store on the store path only. */
    PxyPart **channelSlot = &SPR_PXY_CHANNEL;

    packet = x3_xglPacketGetCurrent();
    /* Two quadwords and a pointer to the first: the second is never used, but with a single quadword the frame is
     * 48 bytes instead of the original 64. */
    style = &params[0];
    style->field.z = 4.0f;
    style->field.w = x3_gPxySelectedPartStyle;
    style->field.x = -1.0f;
    style->field.y = 0;
    if (style->field.w == 0) {
        modelPacket = SPR_CURRENT_PXY;
        if (modelPacket->alpha == 0.0f || (modelPacket->renderLevel & PXY_LEVEL_FLAG_800) != 0) {
            style->field.w = 1;
        }
    }
    if ((*channelSlot)->styleLevel < 4) {
        style->field.y = (*channelSlot)->styleLevel;
    }
    if ((*channelSlot)->styleLevel >= 2) {
        style->field.x = 1.0f;
    }
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenUpkCode(packet, VU1_ADDR_PART_STYLE, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, style->quadword);
    sceVif1PkCloseUpkCode(packet);
    style->word.x = pxyDrawWork->unk28;
    style->field.y = 0;
    style->word.z = 0;
    style->field.w = 0;
    sceVif1PkOpenUpkCode(packet, VU1_ADDR_BATCH_WORD, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, style->quadword);
    sceVif1PkCloseUpkCode(packet);
}

/* Uploads the default part-style quadword (style value in gPxySelectedPartStyle, fixed -1 and 4 terms) to VU1 0x3C6, */
/* then a zeroed quadword to the batch word at 0x3FC. */
void x3_pxyUploadPartStateDefault(void) {
    XglPacket *packet;
    PxyVifUnpackQuad unpackQuad;
    PxyVifUnpackQuad reserved; /* unused: without it the frame is 32 bytes instead of the original 48 */

    packet = x3_xglPacketGetCurrent();
    unpackQuad.field.z = 4.0f;
    unpackQuad.field.w = x3_gPxySelectedPartStyle;
    unpackQuad.field.x = -1.0f;
    unpackQuad.field.y = 0;
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenUpkCode(packet, VU1_ADDR_PART_STYLE, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, unpackQuad.quadword);
    sceVif1PkCloseUpkCode(packet);
    unpackQuad.field.x = 0.0f;
    unpackQuad.field.y = 0;
    unpackQuad.field.z = 0.0f;
    unpackQuad.field.w = 0;
    sceVif1PkOpenUpkCode(packet, VU1_ADDR_BATCH_WORD, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, unpackQuad.quadword);
    sceVif1PkCloseUpkCode(packet);
}

extern s32 x3_gPxyBlackFogFlag;
/* Quadword uploaded with the fog/flag block: flag word, fog level, the scale and a second alpha (1, the main alpha, or
 * 1 - shadowAlpha * main alpha). */
typedef union PxyFogStateQuad {
    struct {
        s32 flags;
        s32 fog;
        float scale;
        float secondAlpha;
    } field;
    Quadword quadword;
} PxyFogStateQuad;

/* Quadword copy of the four-float uniform scale vector {c, c, c, 0}. */
typedef union PxyScaleQuad {
    float vec[4];
    Quadword quadword;
} PxyScaleQuad;

/* Builds the per-packet state flags and fog/scale terms for the current model, then uploads them to VU1
 * at 0x3C5, followed by the uniform scale vector at 0x3CE. */
void x3_pxyPacketUploadFlagsAndFade(s32 flags) {
    XglPacket *packet;
    PxyFogStateQuad state;
    PxyScaleQuad uploadScale;
    PxyScaleQuad scaleVector;
    s32(*levelTable)[4];
    PxyDrawPacket *modelPacket;
    s32 fog;
    s32 *fogRow;
    PxyDrawPacket **currentSlot;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);

    fog = SPR_CURRENT_PXY->cameraFog[x3_pxyCachedCameraArg];

    state.field.secondAlpha = 1.0f;
    if ((flags & 8) == 0) {
        state.field.secondAlpha = SPR_CURRENT_PXY->mainAlpha;
    }
    if (flags & 0x1000000) {
        state.field.secondAlpha = 1.0f - SPR_CURRENT_PXY->shadowAlpha * SPR_CURRENT_PXY->mainAlpha;
    }
    state.field.scale = SPR_CURRENT_PXY->mainAlpha * SPR_CURRENT_PXY->alpha;
    modelPacket = SPR_CURRENT_PXY;
    levelTable = modelPacket->geometryFogFactors;
    if (levelTable != 0 && SPR_PXY_CHANNEL != 0) {
        /* levelTable[matrixIndex][camera] in int arithmetic: the array form compiles to different code. */
        fogRow = (s32 *)(SPR_PXY_CHANNEL->matrixIndex * 16 + (s32)levelTable);
        fog = *(s32 *)((s32)fogRow + (x3_pxyCachedCameraArg << 2));
    }

    if ((modelPacket->renderStatus & PXY_STATUS_FOG) != 0 && (modelPacket->header->flags & PXY_HEADER_FLAG_1) == 0) {
        state.field.scale = state.field.scale * ((float)fog / PXY_FOG_SCALE);
    }

    state.field.fog = fog;
    state.field.flags = 0;
    if (flags & 8) {
        state.field.flags = 4;
    }
    if (flags & 4) {
        state.field.flags |= 8;
    }
    /* The flag tests and the offset reads go through the scratchpad slot of the
     * current model, as the original code does (each read reloads the model). */
    currentSlot = &SPR_CURRENT_PXY;
    if (x3_pxySecondPass == 1) {
        state.field.flags |= 0x10;
    }
    if ((*currentSlot)->renderStatus & PXY_STATUS_FOG) {
        state.field.flags |= 2;
    }
    if ((*currentSlot)->renderStatus & PXY_STATUS_FLAG_20000000) {
        state.field.flags |= 0x20;
    }
    if ((*currentSlot)->renderStatus & PXY_STATUS_POINT_LIGHTS) {
        state.field.flags |= 0x40;
    }
    if ((*currentSlot)->renderStatus & PXY_STATUS_CONSTANTS_3DB) {
        state.field.flags |= 0x80;
    }
    if ((*currentSlot)->renderLevel & PXY_LEVEL_FLAG_1) {
        state.field.flags |= 0x100;
    }
    if ((*currentSlot)->renderStatus & (PXY_STATUS_FLAG_10000 | PXY_STATUS_FLAG_200000)) {
        state.field.flags |= 0x400;
    }
    if (x3_gPxyBlackFogFlag) {
        state.field.flags |= 0x800;
    }
    if ((*currentSlot)->renderStatus & PXY_STATUS_FLAG_2000) {
        state.field.scale = 0.0f;
    }
    if ((PXY_STATUS_WIDE(*currentSlot) & (PXY_STATUS_TRANSLUCENT | PXY_STATUS_FLAG_2000)) ==
            (PXY_STATUS_TRANSLUCENT | PXY_STATUS_FLAG_2000) ||
        ((*currentSlot)->renderStatus & PXY_STATUS_FLAG_4000)) {
        state.field.flags |= 0x200;
    }
    if ((*currentSlot)->renderStatus & PXY_STATUS_BREAKUP) {
        state.field.flags |= 0x1000;
    }

    sceVif1PkOpenUpkCode(packet, VU1_ADDR_STATE_FLAGS, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, state.quadword);
    sceVif1PkCloseUpkCode(packet);

    scaleVector.vec[0] = (*currentSlot)->uniformScale;
    scaleVector.vec[1] = (*currentSlot)->uniformScale;
    scaleVector.vec[2] = (*currentSlot)->uniformScale;
    scaleVector.vec[3] = 0.0f;
    /* Uploading a copy: uploading scaleVector itself does not match. */
    uploadScale = scaleVector;
    sceVif1PkOpenUpkCode(packet, VU1_ADDR_UNIFORM_SCALE, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, uploadScale.quadword);
    sceVif1PkCloseUpkCode(packet);
}

/* Builds the flag word, fog level and scale terms for the current model and uploads them to VU1 at 0x3C5,
 * then uploads the uniform scale vector {c, c, c, 0} at 0x3CE. The second parameter is an 8-bit strength (value/255).
 */
void x3_pxyPacketUploadFlagsWithStrength(s32 flags, u8 value) {
    XglPacket *packet;
    PxyFogStateQuad state;
    PxyScaleQuad uploadScale;
    PxyScaleQuad scaleVector;
    s32(*levelTable)[4];
    PxyDrawPacket *modelPacket;
    s32 camera;
    s32 *fogRow;
    s32 fog;
    float strength;

    packet = x3_xglPacketGetCurrent();
    strength = (float)value / 255.0f;
    sceVif1PkCnt(packet, 0);

    camera = x3_pxyCachedCameraArg;
    fog = SPR_CURRENT_PXY->cameraFog[camera];

    state.field.secondAlpha = 1.0f;
    if ((flags & 8) == 0) {
        state.field.secondAlpha = SPR_CURRENT_PXY->mainAlpha;
    }
    if (flags & 0x1000000) {
        state.field.secondAlpha = 1.0f - SPR_CURRENT_PXY->shadowAlpha * SPR_CURRENT_PXY->mainAlpha;
    }
    /* Overwritten on the next line: a dead store of the original. */
    if (flags & 4) {
        state.field.secondAlpha = strength;
    }
    state.field.secondAlpha = strength * SPR_CURRENT_PXY->mainAlpha;
    state.field.scale = strength * SPR_CURRENT_PXY->mainAlpha * SPR_CURRENT_PXY->alpha;

    state.field.flags = 0;
    if (flags & 8) {
        state.field.flags = 4;
    }
    if ((flags & 4) && value != 0xFF) {
        state.field.flags |= 8;
    }

    modelPacket = SPR_CURRENT_PXY;
    levelTable = modelPacket->geometryFogFactors;
    if (levelTable != 0) {
        if (SPR_PXY_CHANNEL != 0) {
            /* int arithmetic as in pxyPacketUploadFlagsAndFade. */
            fogRow = (s32 *)(SPR_PXY_CHANNEL->matrixIndex * 16 + (s32)levelTable);
            fog = *(s32 *)((s32)fogRow + (x3_pxyCachedCameraArg << 2));
        }
    }

    if ((modelPacket->renderStatus & PXY_STATUS_FOG) != 0 && (modelPacket->header->flags & PXY_HEADER_FLAG_1) == 0) {
        state.field.scale = state.field.scale * ((float)fog / PXY_FOG_SCALE);
    }

    /* Re-reading the current model here (the value is not used) makes the
     * flag tests below share one scratchpad address, as the original code does. */
    modelPacket = SPR_CURRENT_PXY;
    state.field.fog = fog;
    if (x3_pxySecondPass == 1) {
        state.field.flags |= 0x10;
    }
    if (SPR_CURRENT_PXY->renderStatus & PXY_STATUS_FOG) {
        state.field.flags |= 2;
    }
    if (SPR_CURRENT_PXY->renderStatus & PXY_STATUS_FLAG_20000000) {
        state.field.flags |= 0x20;
    }
    if (SPR_CURRENT_PXY->renderStatus & PXY_STATUS_POINT_LIGHTS) {
        state.field.flags |= 0x40;
    }
    if (SPR_CURRENT_PXY->renderStatus & PXY_STATUS_CONSTANTS_3DB) {
        state.field.flags |= 0x80;
    }
    if (SPR_CURRENT_PXY->renderLevel & PXY_LEVEL_FLAG_1) {
        state.field.flags |= 0x100;
    }
    if (SPR_CURRENT_PXY->renderStatus & (PXY_STATUS_FLAG_10000 | PXY_STATUS_FLAG_200000)) {
        state.field.flags |= 0x400;
    }
    if (x3_gPxyBlackFogFlag) {
        state.field.flags |= 0x800;
    }
    if ((PXY_STATUS_WIDE(SPR_CURRENT_PXY) & (PXY_STATUS_TRANSLUCENT | PXY_STATUS_FLAG_2000)) ==
            (PXY_STATUS_TRANSLUCENT | PXY_STATUS_FLAG_2000) ||
        (SPR_CURRENT_PXY->renderStatus & PXY_STATUS_FLAG_4000)) {
        state.field.flags |= 0x200;
    }
    modelPacket = SPR_CURRENT_PXY;
    if (modelPacket->renderStatus & PXY_STATUS_BREAKUP) {
        state.field.flags |= 0x1000;
    }

    sceVif1PkOpenUpkCode(packet, VU1_ADDR_STATE_FLAGS, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, state.quadword);
    sceVif1PkCloseUpkCode(packet);

    scaleVector.vec[0] = SPR_CURRENT_PXY->uniformScale;
    scaleVector.vec[1] = SPR_CURRENT_PXY->uniformScale;
    scaleVector.vec[2] = SPR_CURRENT_PXY->uniformScale;
    scaleVector.vec[3] = 0.0f;
    /* Uploading a copy: uploading scaleVector itself does not match. */
    uploadScale = scaleVector;
    sceVif1PkOpenUpkCode(packet, VU1_ADDR_UNIFORM_SCALE, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, uploadScale.quadword);
    sceVif1PkCloseUpkCode(packet);
}

/* Uploads quadwordCount quadwords at unpackData to VU1 at vifAddress (low 16 bits) as one V4-32 unpack. */
void x3_pxyPacketUploadUnpack(void *unpackData, u32 quadwordCount, s32 vifAddress) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0U);
    sceVif1PkOpenUpkCode(packet, vifAddress & 0xFFFF, VIF_UNPACK_V4_32, 1U, 1U);
    sceVif1PkAddUpkData128N(packet, unpackData, quadwordCount);
    sceVif1PkCloseUpkCode(packet);
}

/* Uploads the GIF tag templates (PRIM words and register lists) to VU1: the colour templates (0x35C), the parameter
 * templates (0x3BA) and the extra template (0x33C); the untextured set when alternate is nonzero. */
void x3_pxyPacketUploadGifTemplates(s32 alternate) {
    XglPacket *packet;
    const u8 *lightColorTable;
    const u8 *lightParamTable;

    packet = x3_xglPacketGetCurrent();
    lightColorTable = x3_pxyGifTagTemplates;
    lightParamTable = x3_pxyGifParamTemplates;
    if (alternate != 0) {
        lightColorTable = x3_pxyGifTagTemplatesUntextured;
        lightParamTable = x3_pxyGifParamTemplatesUntextured;
    }
    sceVif1PkOpenUpkCode(packet, 0x35CU, VIF_UNPACK_V4_32, 1U, 1U);
    sceVif1PkAddUpkData128N(packet, lightColorTable, 0x10U);
    sceVif1PkCloseUpkCode(packet);
    sceVif1PkOpenUpkCode(packet, 0x3BAU, VIF_UNPACK_V4_32, 1U, 1U);
    sceVif1PkAddUpkData128N(packet, lightParamTable, 2U);
    sceVif1PkCloseUpkCode(packet);
    sceVif1PkOpenUpkCode(packet, 0x33CU, VIF_UNPACK_V4_32, 1U, 1U);
    sceVif1PkAddUpkData128N(packet, x3_pxyGifExtraTemplate, 1U);
    sceVif1PkCloseUpkCode(packet);
}

/* One-time VU1 state setup: uploads the camera screen constants, the GIF tags, the GS register list and
 * the fixed VU constants, then sets the default plain mode and queues the ZBUF write and a GS flush. */
void x3_xglPacketInitVuState(void) {
    XglPacket *packet;
    GifQword gifTag[2];
    GsRegEntry regs[6];
    GsRegEntry *regList;
    s32 regCount;
    float depthScale[4];
    u64 *start;
    u64 *p;
    s32 count;
    /* The new count is stored through a pointer, as in pxyDrawBatches: this lets the scheduler place the start
     * pointer copy before the entry stores, as in the original. */
    int *queueCount = &x3_xglDirectQueueCount;
    /* Initialised at entry, not at its use: the multiply then reads 0.5 from the register the tanf argument is
     * built in ($f12) and the fov from $f0, as in the original. */
    float half = 0.5f;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenUpkCode(packet, 0x340, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, *(Quadword *)&x3_pxyCachedCamera->screen.screenOffset);
    sceVif1PkCloseUpkCode(packet);
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenUpkCode(packet, 0x33F, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128(packet, *(Quadword *)&x3_pxyCachedCamera->screen.screenScale);
    sceVif1PkCloseUpkCode(packet);
    gifTag[0].tagWords[0] = 0x8001;
    gifTag[0].tagWords[1] = 0x10000000;
    gifTag[0].tagWords[2] = 14;
    gifTag[0].tagWords[3] = 0;
    gifTag[1].reg[0] = 0;
    gifTag[1].reg[1] = 0x3F;
    sceVif1PkOpenUpkCode(packet, 0x32D, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128N(packet, gifTag, 2);
    sceVif1PkCloseUpkCode(packet);
    sceVif1PkOpenUpkCode(packet, 0x33A, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128N(packet, gifTag, 2);
    sceVif1PkCloseUpkCode(packet);
    memset(regs, 0, sizeof(regs));
    regCount = 0;
    regList = regs;
    regList[regCount++].reg = GS_TEX0_1;
    regList[regCount++].reg = GS_CLAMP_1;
    /* the high word of the third entry (written before its register number): 7 */
    regList[regCount].regHigh = 7;
    regList[regCount++].reg = GS_ALPHA_1;
    regList[regCount++].reg = GS_ALPHA_2;
    regList[regCount++].reg = GS_TEX1_1;
    regList[regCount++].reg = GS_TEX1_2;
    sceVif1PkOpenUpkCode(packet, 0x342, VIF_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128N(packet, regList, regCount);
    sceVif1PkCloseUpkCode(packet);
    depthScale[0] = 1.0f;
    depthScale[1] = 0.4f;
    {
        /* Block scope: the quad constant is copied here, and these buffers follow it on the stack. */
        union {
            float f[4];
            u64 d[2];
        } zbufQuad = {{0.0f, 128.0f, 256.0f, 0.0f}};
        u32 scissorWords[16]; /* only some words are set before the upload, as in the original */
        float fovVec[4];
        PxyVu1ParamBlockEntry vuParams[8];

        depthScale[2] = 0.4f;
        depthScale[3] = 2.5f;
        sceVif1PkOpenUpkCode(packet, 0x3BF, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128(packet, *(Quadword *)depthScale);
        sceVif1PkCloseUpkCode(packet);
        sceVif1PkOpenUpkCode(packet, 0x3C0, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128(packet, *(Quadword *)&zbufQuad);
        sceVif1PkCloseUpkCode(packet);
        x3_pxyPacketUploadGifTemplates(x3_pxyTexturesOff);
        scissorWords[3] = 0;
        scissorWords[7] = 0x6000;
        scissorWords[10] = 0xFFF;
        scissorWords[11] = 0;
        scissorWords[15] = 0x7000;
        scissorWords[14] = 0x7FFF;
        sceVif1PkOpenUpkCode(packet, 0x328, VIF_UNPACK_V4_32, 1, 1);
        sceVif1PkAddUpkData128N(packet, scissorWords, 4);
        sceVif1PkCloseUpkCode(packet);
        /* 0.69813174f and 0.34906587f are 40 and 20 degrees in radians. */
        if (x3_pxyCachedCamera->travel.fov < 0.69813174f) {
            fovVec[3] = tanf(0.34906587f) / tanf(x3_pxyCachedCamera->travel.fov * half);
        } else {
            fovVec[3] = 1.0f;
        }
        fovVec[0] = fovVec[3];
        fovVec[1] = fovVec[3];
        fovVec[2] = fovVec[3];
        x3_pxyPacketUploadUnpack(fovVec, 1, 0x339);
        x3_pxyPacketUploadUnpack(&sPxyUploadVector, 1, 0x341);
        vuParams[0].qwordCount = 2;
        vuParams[0].address = 0x820;
        vuParams[0].floatValue = -1.0f;
        vuParams[1].qwordCount = 1;
        vuParams[1].address = 0x208;
        vuParams[1].floatValue = -1.0f;
        vuParams[2].qwordCount = 1;
        vuParams[2].address = 0x104;
        vuParams[2].floatValue = 1.0f;
        vuParams[3].qwordCount = 0;
        vuParams[3].address = 0x82;
        vuParams[3].floatValue = -1.0f;
        vuParams[4].qwordCount = 0;
        vuParams[4].address = 0x41;
        vuParams[4].floatValue = 1.0f;
        x3_pxyPacketUploadUnpack(vuParams, 5, 0x3E2);
        x3_pxyPacketEnterPlainMode();
        x3_nmlPacketGsInit();
        count = x3_xglDirectQueueCount;
        p = (u64 *)&x3_xglDirectQueueBuffer[count];
        start = p;
        GS_PUT(p, GS_ZBUF_2, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, GS_PSMCT24, 1));
        /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
        *queueCount = count + (u32)((u8 *)p - (u8 *)start) / sizeof(XglDirectQueueEntry);
        x3_nmlPacketAddGsFlush();
    }
}

/* Switches VU1 to program mode 0: uploads its program with a VIF REF, starts the MSCAL at the mode 0 code */
/* entry and clears the direct queue count. */
void x3_pxyPacketEnterPlainMode(void) {
    XglPacket *packet;
    void *programData;
    s32 programQwordCount;
    s32 mscalTag;

    packet = x3_xglPacketGetCurrent();
    x3_xglPacketMode = 0;
    programData = (void *)x3_pxyPacketGetProgramField(0);
    programQwordCount = x3_pxyPacketGetProgramField(1);
    sceVif1PkRef(packet, programData, programQwordCount, 0U, 0U, 0U);
    sceVif1PkCnt(packet, 0U);
    mscalTag = x3_pxyPacketGetProgramField(3);
    sceVif1PkAddCode(packet, mscalTag | 0x14000000); /* VIF MSCAL */
    x3_xglDirectQueueCount = 0;
}

/* Selects the packet mode: packet renderStatus bit 0x8000 clear picks the mode group that tests the model header;
 * header flag bit 0x1 clear then picks mode 4 or the mode 3/0 group. */
void x3_pxyPacketSelectMode(PxyDrawPacket *modeSelector) {
    XglPacket *packet;
    s32 packetMode;
    void *programData;
    s32 programQwordCount;

    packet = x3_xglPacketGetCurrent();
    packetMode = 2;
    if (!(modeSelector->renderStatus & PXY_STATUS_BREAKUP)) {
        packetMode = 1;
        if (!(modeSelector->header->flags & PXY_HEADER_FLAG_1)) {
            packetMode = 4;
            if (x3_pxyModeFourEnabled == 0) {
                packetMode = 3;
                if (x3_pxyModeThreeEnabled == 0) {
                    packetMode = 0;
                }
            }
        }
    }
    if (x3_xglPacketMode != packetMode) {
        x3_xglPacketMode = packetMode;
        programData = (void *)x3_pxyPacketGetProgramField(0);
        programQwordCount = x3_pxyPacketGetProgramField(1);
        sceVif1PkRef(packet, programData, programQwordCount, 0U, 0U, 0U);
        sceVif1PkCnt(packet, 0U);
    }
}

/* One 32-byte record of a texture set; its data sits dataOffset bytes past the table. */
typedef struct PxyTextureRecord {
    s32 dataOffset; /* +0x00 */
    u16 destX;      /* +0x04 */
    u8 unmodeled_06[2];
    s16 width; /* +0x08 */
    u8 unmodeled_0A[2];
    s16 height; /* +0x0C */
    u8 unmodeled_0E[6];
    s32 dataQuadwordCount; /* +0x14 */
    u8 unmodeled_18[8];
} PxyTextureRecord;

/* A texture set of a txy block: its record count at +0x14, records from +0x20. */
typedef struct PxyTextureSet {
    u8 unmodeled_00[0x14];
    s32 textureRecordCount; /* +0x14 */
    u8 unmodeled_18[0x20 - 0x18];
    PxyTextureRecord records[8];
} PxyTextureSet;

/* Returns the buffer width the GS needs for a width in pixels of the given pixel format. */
s32 x3_xglPsmBufferWidth(s32 width, s32 psm);

/* Uploads the part's bone matrices (4 quadwords each) to VU1 address 0x228; skipped when this packet's matrices are
 * already there. Models with up to 0x40 matrices upload the whole table once; larger ones upload the matrices named by
 * the part's bone id list. */
void x3_pxyPacketUploadBoneMatrices(void) {
    XglPacket *packet;
    s32 i;
    s32 count;
    u8 *base;
    u8 *matrixIds;

    packet = x3_xglPacketGetCurrent();
    count = SPR_CURRENT_PXY->header->nJointMatrix;
    if (count == 0) {
        return;
    }
    if (count < 0x41) {
        if (x3_pxyMatrixCache != SPR_CURRENT_PXY && SPR_CURRENT_PXY->matrixTable != 0) {
            sceVif1PkCnt(packet, 0);
            if (count == 0x40) {
                sceVif1PkOpenUpkCode(packet, 0x228, VIF_UNPACK_V4_32, 1, 1);
                sceVif1PkAddUpkData128N(packet, SPR_CURRENT_PXY->matrixTable, 0xFC);
                sceVif1PkCloseUpkCode(packet);
                sceVif1PkOpenUpkCode(packet, 0x324, VIF_UNPACK_V4_32, 1, 1);
                sceVif1PkAddUpkData128N(packet, SPR_CURRENT_PXY->matrixTable + 0xFC0, 4);
                sceVif1PkCloseUpkCode(packet);
            } else {
                sceVif1PkOpenUpkCode(packet, 0x228, VIF_UNPACK_V4_32, 1, 1);
                sceVif1PkAddUpkData128N(packet, SPR_CURRENT_PXY->matrixTable, count * 4);
                sceVif1PkCloseUpkCode(packet);
            }
        }
        x3_pxyMatrixCache = SPR_CURRENT_PXY;
    } else {
        i = 0;
        base = SPR_CURRENT_PXY->channelTable + ((SPR_PXY_CHANNEL->matrixIndex * 7) << 4);
        matrixIds = base + 0x30;
        sceVif1PkCnt(packet, 0);
        while (*matrixIds != 0) {
            sceVif1PkOpenUpkCode(packet, (u16)(i * 4 + 0x228), VIF_UNPACK_V4_32, 1, 1);
            sceVif1PkAddUpkData128N(packet, SPR_CURRENT_PXY->matrixTable + (*matrixIds << 6) - 0x40, 4);
            sceVif1PkCloseUpkCode(packet);
            matrixIds++;
            i++;
        }
    }
}

/* VIF code DIRECT with 5 quadwords of GIF data. */
#define VIF_CODE_DIRECT_5QW 0x50000005
/* Quadwords of a PxyDirectMessage sent to the direct queue: the VIF code quadword and 5 quadwords of the block. */
#define PXY_DIRECT_MESSAGE_QWC 6

/* One direct-mode message: a quadword of VIF codes (three NOPs and a DIRECT), then the load-image block, of which the
 * first 5 quadwords are sent. */
typedef struct PxyDirectMessage {
    u32 tag[4];
    u64 block[12];
} PxyDirectMessage;

/* Loads the texture set at the given index of a txy block: for each record from last to first, sets the
 * default load image and sends it, with the record's data, to the model direct queue. */
void x3_pxyPacketSendTextureRecords(s32 slot, u8 *base, s32 index, s32 offset) {
    TxyBlock *block;
    PxyTextureSet *textureSet;
    PxyTextureRecord *record;
    PxyDirectMessage message;
    s32 recordIndex;

    block = (TxyBlock *)base;
    if (index >= block->setCount) {
        return;
    }
    textureSet = (PxyTextureSet *)(block->setOffset[index] + (u32)base);
    if (textureSet == 0) {
        return;
    }
    recordIndex = textureSet->textureRecordCount - 1;
    while (recordIndex >= 0) {
        record = &textureSet->records[recordIndex];
        /* sceGsSetDefLoadImage must be declared to return int: the call then sets v0, which changes the post-reload
         * scheduling of this function. */
        sceGsSetDefLoadImage(message.block, (s16)(record->destX + offset), (s16)x3_xglPsmBufferWidth(512, 0), 0, 0, 0,
                             record->width, record->height);
        message.block[0] &= ~0x8000; /* clear EOP in the first GIF tag */
        message.tag[3] = VIF_CODE_DIRECT_5QW;
        message.tag[0] = 0;
        message.tag[1] = 0;
        message.tag[2] = 0;
        x3_nmlModelDirectSend(slot, &message, PXY_DIRECT_MESSAGE_QWC);
        x3_nmlModelDirectSend(slot + 1, base + record->dataOffset, record->dataQuadwordCount);
        recordIndex--;
    }
}

void x3_xglPacketAddVifFlush(void);

void sceVif1PkAddDirectDataN(XglPacket *packet, const void *data, unsigned int count);
void sceVif1PkOpenDirectCode(XglPacket *packet, unsigned int mode);
void sceVif1PkCloseDirectCode(XglPacket *packet);

/* SCE libgraph; returns int (needed: the return value of the call affects scheduling in this file). */
int sceGsSetDefLoadImage(void *image, s16 fbp, s16 fbw, s16 psm, s16 x, s16 y, s16 w, s16 h);

/* Uploads a texture set's records to the packet, last record first: each record is a GS load-image block sent as
 * a direct-mode GIF packet, followed by the record's data. */
void x3_nmlPacketTextureTrans(TxyBlock *txyBlock, s32 textureSetSlot, s32 originX) {
    XglPacket *packet;
    PxyTextureSet *textureSet;
    s32 textureSetAddress;
    s32 recordIndex;
    u64 loadImage[12];
    PxyTextureRecord *textureRecord;

    textureSetAddress = txyBlock->setOffset[textureSetSlot] + (int)txyBlock;
    textureSet = (PxyTextureSet *)textureSetAddress;
    if (textureSet != 0) {
        packet = x3_xglPacketGetCurrent();
        recordIndex = textureSet->textureRecordCount - 1;
        while (recordIndex >= 0) {
            textureRecord = &textureSet->records[recordIndex];
            sceVif1PkCnt(packet, 0);
            sceVif1PkAddCode(packet, 0x11000000);
            sceGsSetDefLoadImage(loadImage, ((u16)originX + textureRecord->destX), x3_xglPsmBufferWidth(512, 0), 0, 0, 0,
                                 textureRecord->width, textureRecord->height);
            loadImage[0] &= ~0x8000;
            sceVif1PkOpenDirectCode(packet, 0);
            sceVif1PkAddDirectDataN(packet, loadImage, 5);
            sceVif1PkCloseDirectCode(packet);
            sceVif1PkRef(packet, (u8 *)txyBlock + textureRecord->dataOffset, textureRecord->dataQuadwordCount, 0, 0, 0);
            recordIndex--;
        }
        sceVif1PkCnt(packet, 0);
    }
}

extern s32 x3_pxyPacketCount;

/* Uploads the texture transfer for the packet's texture table when the table or the texture channel changed,
 * then writes the packed colour of the packet as one GS register write and a texture flush, and remembers the
 * table and channel. */
void x3_pxyPacketUploadTextureFog(void) {
    /* Scratchpad slots of the packet and the part being drawn, held in locals: re-reading each slot through one
     * address pseudo is what gives the original its branch layout (gcse inserts the part load on one edge). */
    PxyDrawPacket **packetSlot = &SPR_CURRENT_PXY;
    PxyPart **channelSlot = &SPR_PXY_CHANNEL;
    u64 *queue;
    u64 *queueStart;
    u64 colour;
    s32 count;

    if ((*packetSlot)->textureTable != 0 &&
        (x3_pxyTextureTableCache != (*packetSlot)->textureTable || x3_pxyTextureChannelCache != (*channelSlot)->layer)) {
        x3_nmlPacketTextureTrans((*packetSlot)->textureTable, (*channelSlot)->layer, x3_gRenderStateBlock.texture_base << 5);
        x3_pxyPacketCount++;
        x3_nmlPacketGsInit();
        queue = (u64 *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
        queueStart = queue;
        /* Packed fog colour. */
        colour = (u64)(u32)(*packetSlot)->fogColorR | ((u64)(u32)(*packetSlot)->fogColorG << 8) |
                 ((u64)(u32)(*packetSlot)->fogColorB << 16);
        /* The queue count is read again here, before the first store: gcse then reuses the first read through a
         * register copy, as in the original. */
        count = x3_xglDirectQueueCount;
        queue[0] = colour;
        queue[1] = GS_FOGCOL;
        queue += 2;
        GS_PUT(queue, GS_TEXFLUSH, 0);
        x3_xglDirectQueueCount = count + (((u32)queue - (u32)queueStart) >> 4);
        x3_nmlPacketAddGsFlush();
        x3_pxyTextureTableCache = (*packetSlot)->textureTable;
        x3_pxyTextureChannelCache = (*channelSlot)->layer;
    }
}

/* Flushes the pending direct-queue entries to VIF1 as one GS packet, then runs the MSCAL program 3 and a VIF flush. */
void x3_nmlPacketAddGsFlush(void) {
    XglPacket *packet;
    XglDirectQueueEntry *queue;
    s32 pendingCount;

    packet = x3_xglPacketGetCurrent();
    pendingCount = x3_xglDirectQueueCount;
    if (pendingCount >= 3) {
        packet->cursor += pendingCount << 4;
        queue = x3_xglDirectQueueBuffer;
        queue[0].tagAndHeaderWords[3] = ((pendingCount - 1) << 16) + 0x6C000330;
        queue[1].tagAndHeaderWords[0] = pendingCount + 0x7FFE;
        queue[1].tagAndHeaderWords[1] = 0x10000000;
        queue[1].tagAndHeaderWords[2] = 0xE;
        queue[0].tagAndHeaderWords[0] = 0;
        queue[0].tagAndHeaderWords[1] = 0;
        queue[0].tagAndHeaderWords[2] = 0;
        queue[1].tagAndHeaderWords[3] = 0;
        sceVif1PkRef(packet, queue, pendingCount, 0, 0, 0);
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddCode(packet, x3_pxyPacketGetProgramField(3) | 0x14000000);
        sceVif1PkAddCode(packet, 0x17000000);
        x3_xglPacketAddVifFlush();
        sceVif1PkCnt(packet, 0);
    }
    x3_xglDirectQueueCount = 0;
}

/* Same as nmlPacketAddGsFlush but runs the wide GS program (MSCAL 4, tag 0x228) and clears the matrix cache. */
void x3_nmlPacketAddGsFlushWide(void) {
    XglPacket *packet;
    XglDirectQueueEntry *queue;
    s32 pendingCount;

    packet = x3_xglPacketGetCurrent();
    pendingCount = x3_xglDirectQueueCount;
    if (pendingCount >= 3) {
        packet->cursor += pendingCount << 4;
        queue = x3_xglDirectQueueBuffer;
        queue[0].tagAndHeaderWords[3] = ((pendingCount - 1) << 16) + 0x6C000228;
        queue[1].tagAndHeaderWords[0] = pendingCount + 0x7FFE;
        queue[1].tagAndHeaderWords[1] = 0x10000000;
        queue[1].tagAndHeaderWords[2] = 0xE;
        queue[0].tagAndHeaderWords[0] = 0;
        queue[0].tagAndHeaderWords[1] = 0;
        queue[0].tagAndHeaderWords[2] = 0;
        queue[1].tagAndHeaderWords[3] = 0;
        sceVif1PkRef(packet, queue, pendingCount, 0, 0, 0);
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddCode(packet, x3_pxyPacketGetProgramField(4) | 0x14000000);
        sceVif1PkAddCode(packet, 0x17000000);
        x3_xglPacketAddVifFlush();
        sceVif1PkCnt(packet, 0);
    }
    x3_xglDirectQueueCount = 0;
    x3_nmlPacketClrMatrixCache();
}

/* Queues the default GS draw state for both contexts: Z buffer, FBA, depth test (GEQUAL), the frame buffer at the
 * display page, and ALPHA_1; then flushes it as a wide GS packet. */
void x3_pxyPacketQueueDefaultDrawState(void) {
    s32 count;
    u64 *queue;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, GS_PSMCT24, 0));
    GS_PUT(queue, GS_ZBUF_2, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, GS_PSMCT24, 0));
    GS_PUT(queue, GS_FBA_1, 0);
    GS_PUT(queue, GS_FBA_2, 0);
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    GS_PUT(queue, GS_TEST_2, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 2));
    GS_PUT(queue, GS_FRAME_1,
           GS_SET_FRAME(x3_gRenderStateBlock.display_buffer_base, x3_gRenderStateBlock.frame_width / 64,
                        x3_gRenderStateBlock.psm, 0));
    GS_PUT(queue, GS_FRAME_2,
           GS_SET_FRAME(x3_gRenderStateBlock.display_buffer_base, x3_gRenderStateBlock.frame_width / 64,
                        x3_gRenderStateBlock.psm, 0));
    GS_PUT(queue, GS_ALPHA_1, GS_SET_ALPHA(0, 2, 2, 1, 0x80));
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_nmlPacketAddGsFlushWide();
}

/* One edge of the camera's screen window (the floats at +0x60..+0x6C), as a GS scissor coordinate. The original
 * reads it through the Vector4Elements union: union reads have alias set 0, so the floats are reloaded after the
 * first entry's stores while the camera pointer stays in its register. */
#define CAMERA_WINDOW(i) ((s32)((Vector4Elements *)&camera->screen.window)->component[i])

/* With a cached camera, sets SCISSOR_1 and SCISSOR_2 to the camera's screen window and flushes the direct queue. */
void x3_pxyPacketQueueCameraScissor(void) {
    XglCamera *camera;
    s32 count;
    u64 *queue;
    u64 *queueStart;

    if (x3_pxyCachedCamera == 0) {
        return;
    }
    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    camera = x3_pxyCachedCamera;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_SCISSOR_1,
           GS_SET_SCISSOR(CAMERA_WINDOW(0), CAMERA_WINDOW(2) - 1, CAMERA_WINDOW(1), CAMERA_WINDOW(3) - 1));
    GS_PUT(queue, GS_SCISSOR_1 + 1,
           GS_SET_SCISSOR(CAMERA_WINDOW(0), CAMERA_WINDOW(2) - 1, CAMERA_WINDOW(1), CAMERA_WINDOW(3) - 1));
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_nmlPacketAddGsFlush();
}

/* Adds two GS SCISSOR_1/SCISSOR_2 writes covering the whole screen to the direct queue. */
void x3_pxyPacketQueueFullScissor(void) {
    XglDirectQueueEntry *start;
    XglDirectQueueEntry *entry;
    u64 scissor;
    s32 count;

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    entry = x3_xglDirectQueueBuffer + count;
    scissor = GS_SET_SCISSOR(0, x3_gRenderStateBlock.frame_width - 1, 0, x3_gRenderStateBlock.frame_height - 1);
    entry->registerAddress = GS_SCISSOR_1;
    entry->registerValue = scissor;
    start = entry;
    entry++;
    entry->registerValue = scissor;
    entry->registerAddress = GS_SCISSOR_1 + 1;
    entry++;
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)entry - (u8 *)start) / sizeof(XglDirectQueueEntry);
    x3_nmlPacketAddGsFlush();
}

/* Draws the current part's data: a VIF MSCAL of program 2, a REF of the part's entry in the packet header, */
/* then a VIF flush. */
void x3_pxyDrawPartData(void) {
    XglPacket *packet;
    PxyDrawWork *scratchpad;

    packet = x3_xglPacketGetCurrent();
    scratchpad = pxyDrawWork;
    sceVif1PkCnt(packet, 0U);
    sceVif1PkAddCode(packet, x3_pxyPacketGetProgramField(2) | 0x14000000);
    sceVif1PkRef(packet,
                 (u8 *)scratchpad->packet->header + scratchpad->packet->entries[scratchpad->part->entryIndex].offset,
                 scratchpad->packet->entries[scratchpad->part->entryIndex].count, 0U, 0U, 0U);
    x3_xglPacketAddVifFlush();
}

/* Queues a VIF FLUSH code with the interrupt bit (0x91000000) on the current packet. */
void x3_xglPacketAddVifFlushIrq(void) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0U);
    sceVif1PkAddCode(packet, 0x91000000U);
}

/* Queues a VIF FLUSH code (0x11000000) on the current packet. */
void x3_xglPacketAddVifFlush(void) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0U);
    sceVif1PkAddCode(packet, 0x11000000U);
}

/* Queues a VIF REF of qwc quadwords at refDmaBytes with refControlBits in the REF control field. */
void x3_xglPacketAddRefFlagged(void *refDmaBytes, u32 qwc, u32 refControlBits) {
    XglPacket *packet;
    packet = x3_xglPacketGetCurrent();
    sceVif1PkRef(packet, refDmaBytes, qwc, 0U, refControlBits, 0U);
}

/* Queues a VIF REF of qwc quadwords at refDmaBytes with no control bits. */
void x3_xglPacketAddRef(void *refDmaBytes, u32 qwc) {
    XglPacket *packet;
    packet = x3_xglPacketGetCurrent();
    sceVif1PkRef(packet, refDmaBytes, qwc, 0U, 0U, 0U);
}

/* Queues one A+D pair, not a list: walks src[1..count-1], storing each register value into the
 * same direct-queue entry. The queue pointer does not advance inside the loop, so only the value of src[count-1]
 * survives; the register address is then taken from the third word of src[count] and the queue is closed with a wide GS
 * flush. As in the original. The entry is written as an A+D pair (GsAdPair): through the u32 word view of
 * XglDirectQueueEntry gcse would reload the queue count after the loop. */
void x3_pxyPacketQueueAdPair(const GifQword *src, s32 count) {
    GsAdPair *queue;
    GsAdPair *start;
    s32 pendingCount;
    s32 i;

    x3_nmlPacketGsInit();
    queue = (GsAdPair *)&x3_xglDirectQueueBuffer[x3_xglDirectQueueCount];
    start = queue;
    for (i = 0; i < count - 1; i++) {
        queue->data = src[i + 1].reg[0];
    }
    pendingCount = x3_xglDirectQueueCount;
    queue->reg = src[i + 1].tagWords[2];
    queue++;
    x3_xglDirectQueueCount = pendingCount + (u32)((u8 *)queue - (u8 *)start) / sizeof(GsAdPair);
    x3_nmlPacketAddGsFlushWide();
}

void x3_xglDirectQueueSubmitRef(void);

/* The GS primitive coordinate origin (12.4 fixed point drawing area centre). */
#define GS_ORIGIN 0x800
/* XYZF2 vertex at (x, y) in pixels. */
#define XY(x, y) GS_SET_XYZ((x) << 4, (y) << 4, 0)
/* Last pixel row of the strip, relative to its first row. */
#define STRIP_LAST_ROW 0x3F
/* Sets the alpha MSB over the top 64 pixel rows of the screen: FBA_1 on, depth test ALWAYS, a sprite across the
 * full width, then FBA_1 off; flushed as a wide GS packet. */
void x3_pxyPacketQueueAlphaMsbSprite(void) {
    s32 count;
    u64 *queue;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_FBA_1, 1);
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    GS_PUT(queue, GS_RGBAQ, (u64)0xFE00 << 46);
    GS_PUT(queue, GS_PRIM, GS_PRIM_SPRITE);
    GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN - RENDER_HALF_WIDTH, GS_ORIGIN - RENDER_HALF_HEIGHT));
    GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN + RENDER_HALF_WIDTH, GS_ORIGIN + STRIP_LAST_ROW - RENDER_HALF_HEIGHT));
    GS_PUT(queue, GS_FBA_1, 0);
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_nmlPacketAddGsFlushWide();
}

/* Queues the render state of the frame buffer at frameBase, then a sprite in the clear colour that covers the camera
 * rectangle, and flushes it wide.
 * flags: 1 clears the colour alpha and the upper frame mask bits, 2 keeps only the alpha frame mask bits,
 * 4 clears the colour, 8 enables Z writes. */
void x3_pxyPacketQueueFrameClear(u32 frameBase, u32 flags) {
    /* queue buffer and count through local pointers (as in pxyDrawCircleShadows): required for the original load/store
     * order */
    XglDirectQueueEntry **queueBuffer = &x3_xglDirectQueueBuffer;
    int *queueCount = &x3_xglDirectQueueCount;
    s32 colour[4];
    u32 frameMask;
    u32 zMask;
    s32 count;
    u64 *queue;
    u64 *queueStart;

    frameMask = 0xFFFFFFFF;
    zMask = 1;
    /* gEnvFlags words 0x40..0x43 hold the clear colour (R, G, B, A). */
    colour[0] = x3_gEnvFlags.color.red;
    colour[1] = x3_gEnvFlags.color.green;
    colour[2] = x3_gEnvFlags.color.blue;
    colour[3] = x3_gEnvFlags.color.alpha;
    if (flags & 4) {
        memset(colour, 0, sizeof(colour));
    }
    if (flags & 2) {
        frameMask &= 0xFF000000;
    }
    if (flags & 1) {
        frameMask &= 0xFFFFFF;
        colour[3] = 0;
    }
    if (flags & 8) {
        zMask = 0;
    }

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&(*queueBuffer)[count];
    queueStart = queue;
    GS_PUT(queue, GS_FBA_1, 0);
    GS_PUT(queue, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, GS_PSMCT24, zMask));
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    GS_PUT(queue, GS_FRAME_1,
           GS_SET_FRAME(frameBase, (s16)(x3_gRenderStateBlock.frame_width / 64), x3_gRenderStateBlock.psm, frameMask));
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(colour[0], colour[1], colour[2], colour[3], GS_Q_ONE));
    GS_PUT(queue, GS_PRIM, GS_PRIM_SPRITE);
    GS_PUT(queue, GS_XYZF2,
           GS_SET_XYZ((GS_ORIGIN - x3_gRenderStateBlock.frame_width) << 4,
                      (GS_ORIGIN - x3_gRenderStateBlock.frame_height) << 4, 1));
    GS_PUT(queue, GS_XYZF2,
           GS_SET_XYZ((GS_ORIGIN + x3_gRenderStateBlock.frame_width) << 4,
                      (GS_ORIGIN + x3_gRenderStateBlock.frame_height) << 4, 1));
    GS_PUT(queue, GS_FRAME_1,
           GS_SET_FRAME(frameBase, (s16)(x3_gRenderStateBlock.frame_width / 64), x3_gRenderStateBlock.psm, 0));
    *queueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_nmlPacketAddGsFlushWide();
}

/* The rectangle corners are read through the Vector4Elements union: union reads have alias set 0, so the floats are
 * loaded after the queue stores, as in the original. */
#define RECT_ELEMENT(rect, i) (((Vector4Elements *)(rect))->component[i])
#define RECT_X(rect) RECT_ELEMENT(rect, 0)
#define RECT_Y(rect) RECT_ELEMENT(rect, 1)
#define RECT_Z(rect) RECT_ELEMENT(rect, 2)
#define RECT_W(rect) RECT_ELEMENT(rect, 3)

/* Writes the render state for drawing the texture at texBase onto the frame at frameBase, then two screen quad
 * corners: the first from the UV of srcRect (x, y) at the screen's top-left, the second from the UV (z, w) of srcRect
 * at the corner offset by dstRect (z, w); then submits the queue. */
void x3_pxyPacketQueueTextureQuad(u32 texBase, Vector4 *srcRect, u32 frameBase, Vector4 *dstRect) {
    s32 count;
    u64 *queue;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_FRAME_1,
           GS_SET_FRAME(frameBase, (s16)(x3_gRenderStateBlock.frame_width / 64), x3_gRenderStateBlock.psm, 0));
    GS_PUT(queue, GS_TEXFLUSH, 0);
    GS_PUT(queue, GS_ZBUF_1, GS_SET_ZBUF(x3_gRenderStateBlock.zbuf_base, GS_PSMCT24, 1));
    GS_PUT(queue, GS_CLAMP_1, 0);
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GS_Q_ONE));
    GS_PUT(queue, GS_TEX0_1, GS_SET_TEX0(texBase << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1));
    GS_PUT(queue, GS_TEX1_1, 0x60);
    GS_PUT(queue, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 0, 0, 1, 0, 0));
    GS_PUT(queue, GS_UV, GS_SET_UV(((s32)RECT_X(srcRect) + 1) << 4, ((s32)RECT_Y(srcRect) + 1) << 4));
    GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN - RENDER_HALF_WIDTH, GS_ORIGIN - RENDER_HALF_HEIGHT));
    GS_PUT(queue, GS_UV, GS_SET_UV((s32)RECT_Z(srcRect) << 4, (s32)RECT_W(srcRect) << 4));
    GS_PUT(queue, GS_XYZF2,
           XY(GS_ORIGIN + ((s32)RECT_Z(dstRect) - RENDER_HALF_WIDTH),
              GS_ORIGIN + ((s32)RECT_W(dstRect) - RENDER_HALF_HEIGHT)));
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_xglDirectQueueSubmitRef();
}

/* Writes the render state for drawing the texture at texBase onto the frame at frameBase, then one full-screen
 * alpha-blended sprite sampling the whole texture, and submits the queue. */
void x3_pxyPacketQueueTextureBlend(u32 texBase, u32 frameBase) {
    u64 *queue;
    u64 *queueStart;
    s32 count;

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_FRAME_1,
           GS_SET_FRAME(frameBase, (s16)(x3_gRenderStateBlock.frame_width / 64), x3_gRenderStateBlock.psm, 0));
    GS_PUT(queue, GS_TEXFLUSH, 0);
    GS_PUT(queue, GS_CLAMP_1, 0);
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    GS_PUT(queue, GS_ALPHA_2, GS_SET_ALPHA(0, 2, 2, 1, 128));
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GS_Q_ONE));
    GS_PUT(queue, GS_TEX0_1, GS_SET_TEX0(texBase << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1));
    GS_PUT(queue, GS_TEX1_1, 0);
    GS_PUT(queue, GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    GS_PUT(queue, GS_UV, 0);
    GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN - RENDER_HALF_WIDTH, GS_ORIGIN - RENDER_HALF_HEIGHT));
    GS_PUT(queue, GS_UV, GS_SET_UV(x3_gRenderStateBlock.frame_width << 4, x3_gRenderStateBlock.frame_height << 4));
    GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN + RENDER_HALF_WIDTH, GS_ORIGIN + RENDER_HALF_HEIGHT));
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_xglDirectQueueSubmitRef();
}

#define PXY_DRAW_MODE_FOG_STRIP 4 /* draw mode whose strip is darkened by the camera fog */
/* Last 0x80-pixel column of the fade strip, relative to the screen centre. */
#define SHADOW_LAST (GS_ORIGIN + 0x7F)
/* Draws the shadow fade strip in three queue flushes: a coloured sprite strip across the top rows (darkened by the
 * camera fog level in draw mode 4, otherwise faded through alpha) together with the frame/texture state for the next
 * passes, then a textured sprite pair copying the strip, then a black outline of it. */
void x3_pxyPacketQueueShadowFade(u32 frameBase, PxyDrawPacket *packet) {
    s32 count;
    s32 first;
    u64 *queue;
    u64 *queueStart;
    s32 i;
    s32 level;

    x3_nmlPacketGsInit();
    /* Codegen: a second name for the starting count indexes the buffer; the single-local form changes the code. */
    count = first = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[first];
    queueStart = queue;
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(1, 0, 0, 1, 1, 0, 1, 1));
    /* `level` is computed in both branches, not hoisted above the test: as in the original. */
    if (packet->shadowMode == PXY_DRAW_MODE_FOG_STRIP) {
        level = (s32)(packet->shadowAlpha * 128.0f * packet->mainAlpha * (float)packet->cameraFog[x3_pxyCachedCameraArg] /
                      PXY_FOG_SCALE);
        GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(level, level, level, 0x80, GS_Q_ONE));
    } else {
        level = (s32)(packet->shadowAlpha * 128.0f * packet->mainAlpha * (float)packet->cameraFog[x3_pxyCachedCameraArg] /
                      PXY_FOG_SCALE);
        GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80 - level, GS_Q_ONE));
    }
    GS_PUT(queue, GS_PRIM, GS_PRIM_SPRITE);
    GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN - RENDER_HALF_WIDTH, GS_ORIGIN - RENDER_HALF_HEIGHT));
    GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN, GS_ORIGIN + STRIP_LAST_ROW - RENDER_HALF_HEIGHT));
    GS_PUT(queue, GS_FRAME_1,
           GS_SET_FRAME(frameBase, (s16)(x3_gRenderStateBlock.frame_width / 64), x3_gRenderStateBlock.psm, 0));
    GS_PUT(queue, GS_TEX0_1, GS_SET_TEX0(frameBase << 5, 8, 0, 9, 9, 1, 0, 0, 0, 0, 0, 1));
    GS_PUT(queue, GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(1, 0, 0, 1, 0, 0, 1, 1));
    GS_PUT(queue, GS_CLAMP_1, 0);
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, GS_Q_ONE));
    count += (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_xglDirectQueueCount = count;
    x3_nmlPacketAddGsFlushWide();

    /* One pass only, as in the original. */
    for (i = 0; i < 1; i++) {
        x3_nmlPacketGsInit();
        {
            s32 index;
            u64 *queue;
            u64 *queueStart;

            index = x3_xglDirectQueueCount;
            queue = (u64 *)&x3_xglDirectQueueBuffer[index];
            queueStart = queue;
            GS_PUT(queue, GS_TEXFLUSH, 0);
            GS_PUT(queue, GS_PRIM, GS_SET_PRIM(GS_PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
            GS_PUT(queue, GS_UV, GS_SET_UV(0x10, 0x10));
            GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN + 1, GS_ORIGIN + 1 - RENDER_HALF_HEIGHT));
            GS_PUT(queue, GS_UV, GS_SET_UV(0x7F0, 0x3F0));
            GS_PUT(queue, GS_XYZF2, XY(SHADOW_LAST, GS_ORIGIN + STRIP_LAST_ROW - RENDER_HALF_HEIGHT));
            GS_PUT(queue, GS_TEXFLUSH, 0);
            GS_PUT(queue, GS_PRIM, GS_SET_PRIM(GS_PRIM_SPRITE, 0, 1, 0, 0, 0, 1, 0, 0));
            GS_PUT(queue, GS_UV, GS_SET_UV((RENDER_HALF_WIDTH + 1) << 4, 0x10));
            GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN + 1 - RENDER_HALF_WIDTH, GS_ORIGIN + 1 - RENDER_HALF_HEIGHT));
            GS_PUT(queue, GS_UV, GS_SET_UV((RENDER_HALF_WIDTH + 0x7F) << 4, 0x3F0));
            GS_PUT(queue, GS_XYZF2,
                   XY(SHADOW_LAST - RENDER_HALF_WIDTH, GS_ORIGIN + STRIP_LAST_ROW - RENDER_HALF_HEIGHT));
            count = index + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
            x3_xglDirectQueueCount = count;
        }
        x3_nmlPacketAddGsFlushWide();
    }

    x3_nmlPacketGsInit();
    {
        s32 index;
        u64 *queue;
        u64 *queueStart;

        index = x3_xglDirectQueueCount;
        queue = (u64 *)&x3_xglDirectQueueBuffer[index];
        queueStart = queue;
        GS_PUT(queue, GS_TEXFLUSH, 0);
        GS_PUT(queue, GS_TEST_1, GS_SET_TEST(1, 0, 0, 1, 0, 0, 1, 1));
        GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0, 0, 0, 0x80, GS_Q_ONE));
        GS_PUT(queue, GS_PRIM, GS_SET_PRIM(2, 0, 0, 0, 0, 0, 0, 0, 0)); /* line strip */
        GS_PUT(queue, GS_XYZF2, XY(SHADOW_LAST - RENDER_HALF_WIDTH, GS_ORIGIN - RENDER_HALF_HEIGHT));
        GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN - RENDER_HALF_WIDTH, GS_ORIGIN - RENDER_HALF_HEIGHT));
        GS_PUT(queue, GS_XYZF2, XY(GS_ORIGIN - RENDER_HALF_WIDTH, GS_ORIGIN + STRIP_LAST_ROW - RENDER_HALF_HEIGHT));
        GS_PUT(queue, GS_XYZF2, XY(SHADOW_LAST - RENDER_HALF_WIDTH, GS_ORIGIN + STRIP_LAST_ROW - RENDER_HALF_HEIGHT));
        GS_PUT(queue, GS_XYZF2, XY(SHADOW_LAST - RENDER_HALF_WIDTH, GS_ORIGIN - RENDER_HALF_HEIGHT));
        /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
        count = index + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
        x3_xglDirectQueueCount = count;
    }
    x3_nmlPacketAddGsFlushWide();
}

/* Queues a full-screen GS local-to-local copy (PSMZ24) from the Z buffer to the page at unk_0E. */
void x3_pxyPacketQueueZbufferSave(void) {
    s32 count;
    u64 *queue;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_BITBLTBUF,
           GS_SET_BITBLTBUF(x3_gRenderStateBlock.zbuf_base << 5, 8, GS_PSMZ24, x3_gRenderStateBlock.work_buffer_base << 5, 8,
                            GS_PSMZ24));
    GS_PUT(queue, GS_TRXPOS, 0);
    GS_PUT(queue, GS_TRXREG, GS_SET_TRXREG(x3_gRenderStateBlock.frame_width, x3_gRenderStateBlock.frame_height));
    GS_PUT(queue, GS_TRXDIR, GS_TRXDIR_LOCAL_TO_LOCAL);
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_nmlPacketAddGsFlush();
}

/* Queues a full-screen GS local-to-local copy (PSMZ24) from the page at unk_0E back to the Z buffer. */
void x3_pxyPacketQueueZbufferRestore(void) {
    s32 count;
    u64 *queue;
    u64 *queueStart;

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_BITBLTBUF,
           GS_SET_BITBLTBUF(x3_gRenderStateBlock.work_buffer_base << 5, 8, GS_PSMZ24, x3_gRenderStateBlock.zbuf_base << 5, 8,
                            GS_PSMZ24));
    GS_PUT(queue, GS_TRXPOS, 0);
    GS_PUT(queue, GS_TRXREG, GS_SET_TRXREG(x3_gRenderStateBlock.frame_width, x3_gRenderStateBlock.frame_height));
    GS_PUT(queue, GS_TRXDIR, GS_TRXDIR_LOCAL_TO_LOCAL);
    /* Byte distance divided by the entry size: keeps the runtime subtract/shift of the original. */
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_nmlPacketAddGsFlush();
}


/* Copies byteLength bytes into the packet at its write cursor, advances the cursor, and returns the start of the copy.
 */
u8 *x3_xglPacketCopyBytes(const void *packetSourceBytes, s32 byteLength) {
    XglPacket *packet;
    u8 *newCursor;

    packet = x3_xglPacketGetCurrent();
    memcpy(packet->cursor, packetSourceBytes, byteLength);
    newCursor = &packet->cursor[byteLength];
    packet->cursor = newCursor;
    return newCursor - byteLength;
}

/* Appends a 64-byte matrix to the packet and returns where it was written. */
u8 *x3_pxyPacketAppendMatrix(const void *matrix) {
    XglPacket *packet = x3_xglPacketGetCurrent();
    u8 *dst = packet->cursor;
    u8 *start;

    QuadwordCopyMatrix(dst, matrix);
    start = packet->cursor; /* reread after the asm memory clobber */
    packet->cursor = start + 0x40;
    return start;
}

void x3_xglMemCopy64(u8 *dest, const void *src, s32 count);

/* Copies sixtyFourByteBlockCount 64-byte blocks into the packet at its cursor and returns the start of the copy. */
u8 *x3_xglPacketCopy64(const void *packetSourceBytes, s32 sixtyFourByteBlockCount) {
    XglPacket *packet;
    s32 copiedBytes;
    u8 *newCursor;

    packet = x3_xglPacketGetCurrent();
    copiedBytes = sixtyFourByteBlockCount << 6;
    x3_xglMemCopy64(packet->cursor, packetSourceBytes, sixtyFourByteBlockCount);
    newCursor = packet->cursor + copiedBytes;
    packet->cursor = newCursor;
    return newCursor - copiedBytes;
}

void x3_xglMemCopy16(u8 *dest, const void *src, s32 count);

/* Copies quadwordCount quadwords into the packet at its cursor and returns the start of the copy. */
void *x3_xglPacketCopy16(const void *packetSourceBytes, s32 quadwordCount) {
    XglPacket *packet;
    s32 copiedBytes;
    u8 *newCursor;

    packet = x3_xglPacketGetCurrent();
    copiedBytes = quadwordCount * 0x10;
    x3_xglMemCopy16(packet->cursor, packetSourceBytes, quadwordCount);
    newCursor = packet->cursor + copiedBytes;
    packet->cursor = newCursor;
    return newCursor - copiedBytes;
}

/* Reserves count quadwords plus one in the current packet and returns the old write cursor, or 0 when the
 * reservation would run past the packet's top region. */
void *x3_xglPacketReserve(int quadwordCount) {
    XglPacket *packet;
    u8 *cursor;
    u8 *newCursor;
    u32 reservedBytes;
    u32 packetTop;
    u32 limit;
    const XglPacket *constPacket; /* const view of the packet for the size computation below */

    packet = x3_xglPacketGetCurrent();
    constPacket = packet;
    limit = constPacket->limit;
    packetTop = constPacket->buffer + constPacket->bufferSize;
    cursor = packet->cursor;
    if (packetTop - limit - 0x8010 - (quadwordCount << 4) <= (u32)cursor - limit) {
        return 0;
    }
    reservedBytes = (quadwordCount << 4) + 16;
    newCursor = cursor + reservedBytes;
    packet->cursor = newCursor;
    return cursor;
}

/* Rounds requestedCount up to a power of two for counts 3 to 0x800; counts below 3 give 2, counts above 0x800 give 1.
 */
s32 x3_xglPacketRoundUpToPowerOfTwo(s32 requestedCount) {
    if (!(requestedCount >= 3)) {
        return 2;
    }
    if (!(requestedCount >= 5)) {
        return 4;
    }
    if (!(requestedCount >= 9)) {
        return 8;
    }
    if (!(requestedCount >= 0x11)) {
        return 0x10;
    }
    if (!(requestedCount >= 0x21)) {
        return 0x20;
    }
    if (!(requestedCount >= 0x41)) {
        return 0x40;
    }
    if (!(requestedCount >= 0x81)) {
        return 0x80;
    }
    if (!(requestedCount >= 0x101)) {
        return 0x100;
    }
    if (!(requestedCount >= 0x201)) {
        return 0x200;
    }
    if (!(requestedCount >= 0x401)) {
        return 0x400;
    }
    if (!(requestedCount >= 0x801)) {
        return 0x800;
    }
    return 1;
}

/* Returns ceil(log2(requestedCount)) for counts 3 to 0x800; counts below 3 and above 0x800 give 1. */
s32 x3_xglPacketCeilLogTwo(s32 requestedCount) {
    if (!(requestedCount >= 3)) {
        return 1;
    }
    if (!(requestedCount >= 5)) {
        return 2;
    }
    if (!(requestedCount >= 9)) {
        return 3;
    }
    if (!(requestedCount >= 0x11)) {
        return 4;
    }
    if (!(requestedCount >= 0x21)) {
        return 5;
    }
    if (!(requestedCount >= 0x41)) {
        return 6;
    }
    if (!(requestedCount >= 0x81)) {
        return 7;
    }
    if (!(requestedCount >= 0x101)) {
        return 8;
    }
    if (!(requestedCount >= 0x201)) {
        return 9;
    }
    if (!(requestedCount >= 0x401)) {
        return 0xA;
    }
    if (!(requestedCount >= 0x801)) {
        return 0xB;
    }
    return 1;
}

/* Returns the buffer width in pages for byteLength in psm 0, 19 or 20, rounded up to an even count; */
/* other formats give 1. */
s32 x3_xglPsmBufferWidthEven(s32 byteLength, s32 psm) {
    s32 result;

    result = 1;
    switch (psm) {
    case 20:
        result = byteLength / 128 * 2;
        if ((byteLength & 0x7F) != 0) {
            result += 2;
        }
        break;
    case 19:
        result = byteLength / 128 * 2;
        if ((byteLength & 0x7F) != 0) {
            result += 2;
        }
        break;
    case 0:
        result = byteLength / 128 * 2;
        if ((byteLength & 0x7F) != 0) {
            result += 2;
        }
        break;
    }
    return result;
}

s32 x3_xglPsmBufferWidth(s32 width, s32 psm) {
    s32 pageCount;

    pageCount = 1;
    switch (psm) {
    case 20: pageCount = width / 256 + 1; break;
    case 19: pageCount = width / 128 + 1; break;
    case 0:
        pageCount = width / 64;
        if ((width & 0x3F) != 0) {
            pageCount += 1;
        }
        break;
    }
    return pageCount;
}

/* Starts a new direct-queue batch at the packet cursor: a zeroed tag entry, then a GIF A+D entry (register 0x0E) */
/* with the value 0x1000000000008000. */
void x3_nmlPacketGsInit(void) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    x3_xglDirectQueueBuffer = (XglDirectQueueEntry *)packet->cursor;
    x3_xglDirectQueueCount = 0;
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount].tagAndHeaderWords[0] = 0;
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount].tagAndHeaderWords[1] = 0;
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount].tagAndHeaderWords[2] = 0;
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount++].tagAndHeaderWords[3] = 0x50000000;
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount].registerValue = 0x1000000000008000ULL;
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount++].registerAddress = 14;
}

/* Appends one direct-queue entry with the given register address and register value. */
void x3_xglDirectQueueAddRegister(u64 registerAddress, u64 registerValue) {
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount].registerValue = registerValue;
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount++].registerAddress = registerAddress;
}

/* Appends a copy of the direct-queue entry at entry. */
void x3_xglDirectQueueAddEntry(const XglDirectQueueEntry *entry) {
    x3_xglDirectQueueBuffer[x3_xglDirectQueueCount++] = *entry;
}

extern s32 x3_pxySecondaryCount;

/* Writes the queue's two header words, sends the queued entries through nmlModelDirectSendFull with sendFlag and */
/* the secondary count, advances the packet cursor, and resets the queue and the secondary count. */
void x3_xglDirectQueueDefer(s32 sendFlag, s32 key) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    x3_xglDirectQueueBuffer[0].tagAndHeaderWords[3] = x3_xglDirectQueueCount + 0x4fffffff;
    x3_xglDirectQueueBuffer[1].tagAndHeaderWords[0] = x3_xglDirectQueueCount + 0x7ffe;
    x3_nmlModelDirectSendFull(key | 1, x3_xglDirectQueueBuffer, x3_xglDirectQueueCount, sendFlag, x3_pxySecondaryCount);
    packet->cursor += x3_xglDirectQueueCount << 4;
    x3_xglDirectQueueCount = 0;
    x3_pxySecondaryCount = 0;
}

/* Stores the secondary count that the next direct-queue reference sends. */
void x3_pxyPacketSetSecondCount(s32 secondaryCount) {
    x3_pxySecondaryCount = secondaryCount;
}

/* Writes the queue's two header words, submits the queued entries as one VIF REF with the secondary count, */
/* advances the packet cursor, and resets the queue and the secondary count. */
void x3_xglDirectQueueSubmitRef(void) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    x3_xglDirectQueueBuffer[0].tagAndHeaderWords[3] = x3_xglDirectQueueCount + 0x4fffffff;
    x3_xglDirectQueueBuffer[1].tagAndHeaderWords[0] = x3_xglDirectQueueCount + 0x7ffe;
    sceVif1PkRef(packet, x3_xglDirectQueueBuffer, x3_xglDirectQueueCount, 0U, x3_pxySecondaryCount, 0U);
    packet->cursor += x3_xglDirectQueueCount << 4;
    x3_xglDirectQueueCount = 0;
    x3_pxySecondaryCount = 0;
}

/* Resets pxyPacketCount to zero. */
void x3_pxyPacketResetCount(void) {
    x3_pxyPacketCount = 0;
}

/* Returns pxyPacketCount. */
s32 x3_pxyPacketGetCount(void) {
    return x3_pxyPacketCount;
}

u32 sceVif1PkSize(const XglPacket *packet);

/* Percentage of the packet buffer currently in use: the queued quadwords against the buffer span. */
float x3_xglPacketUsedPercentBySize(void) {
    XglPacket *packet;
    u32 usedBytes;

    packet = x3_xglPacketGetCurrent();
    usedBytes = sceVif1PkSize(packet) << 4;
    return (float)usedBytes / (float)(packet->limit - packet->buffer) * 100.0f;
}

/* Percentage of the packet buffer in use, measured from the write cursor against the limit. */
float x3_xglPacketUsedPercentByCursor(void) {
    XglPacket *packet;
    u32 usedBytes;

    packet = x3_xglPacketGetCurrent();
    usedBytes = (u32)packet->cursor - packet->limit;
    return (float)usedBytes / (float)(packet->buffer + packet->bufferSize - packet->limit) * 100.0f;
}

/* Sign pattern of the quad corners: each corner is at centre +/- extent * 0.35 on X and Z. */
/* Four corner signs of the marker, viewed as floats by index or copied by value as two doublewords (ld/sd). */
typedef union MarkerSigns {
    float component[4];
    u64 words[2];
} MarkerSigns;

typedef struct PxyMarkerZSignsRecord {
    MarkerSigns signs;
    char heapName[8];
} PxyMarkerZSignsRecord;

/* Draws the ground quad of the packet: four corners around the centre, projected through the camera and written as a
 * textured triangle strip into the direct queue. pxyDrawCircleShadows (nml_model_set.c) uses it for the circle shadow.
 */
void x3_pxyDrawCircleShadowQuad(PxyDrawPacket *packet) {
    union {
        Vector4 v[4];
        float f[4][4];
    } worldCorner;
    union {
        Vector4 v[4];
        float f[4][4];
        s32 words[4][4];
    } texCoord;
    union {
        ScreenVector4 v[4];
        float f[4][4];
        s32 words[4][4];
    } screen;
    MarkerSigns xSign = {{-1.0f, 1.0f, -1.0f, 1.0f}};
    /* Corner signs {-1, -1, 1, 1}: the first 16 bytes of pxyMarkerZSignsRecord (defined at the end of this file),
     * viewed as MarkerSigns; a plain member access compiled differently. */
    extern const PxyMarkerZSignsRecord x3_pxyMarkerZSignsRecord;
    MarkerSigns zSign = *(MarkerSigns *)&x3_pxyMarkerZSignsRecord;
    PxyModelHeader *bounds;
    XglCamera *camera;
    int i;
    s32 count;
    float extent;
    u64 *queue;
    u64 *queueStart;

    camera = x3_pxyCachedCamera;
    if (camera == 0) {
        return;
    }
    bounds = packet->header;
    extent = (bounds->maxX - bounds->minX) + (bounds->maxZ - bounds->minZ);
    texCoord.f[0][0] = 0.0f;
    texCoord.f[0][1] = 0.0f;
    texCoord.f[0][2] = 1.0f;
    texCoord.f[1][0] = 1.0f;
    texCoord.f[1][1] = 0.0f;
    texCoord.f[1][2] = 1.0f;
    texCoord.f[2][0] = 0.0f;
    texCoord.f[2][1] = 1.0f;
    texCoord.f[2][2] = 1.0f;
    texCoord.f[3][0] = 1.0f;
    texCoord.f[3][1] = 1.0f;
    texCoord.f[3][2] = 1.0f;
    x3__CurMatrixSet(&camera->volume[0].viewMatrix);
    x3__CurSetViewScaleTrans(&x3_pxyCachedCamera->screen.screenScale, &x3_pxyCachedCamera->screen.screenOffset);
    for (i = 0; i < 4; i++) {
        worldCorner.f[i][0] = packet->center.x + xSign.component[i] * extent * 0.35f;
        worldCorner.f[i][1] = packet->shadowY + 0.005f;
        worldCorner.f[i][2] = packet->center.z + zSign.component[i] * extent * 0.35f;
        if (x3__CurRotTransPersClipScreen(&screen.v[i], &worldCorner.v[i]) != 0) {
            x3_xglVectorScaleXYZ(&texCoord.v[i], &texCoord.v[i], screen.f[i][3]);
            texCoord.words[i][3] = GS_XYZ3;
        } else {
            x3_xglVectorScaleXYZ(&texCoord.v[i], &texCoord.v[i], screen.f[i][3]);
            texCoord.words[i][3] = GS_XYZF2;
        }
    }
    if (texCoord.words[2][3] == GS_XYZ3) {
        texCoord.words[3][3] = GS_XYZ3;
    }
    if (texCoord.words[1][3] == GS_XYZ3) {
        texCoord.words[2][3] = GS_XYZ3;
        texCoord.words[3][3] = GS_XYZ3;
    }
    if (texCoord.words[0][3] == GS_XYZ3) {
        texCoord.words[1][3] = GS_XYZ3;
        texCoord.words[2][3] = GS_XYZ3;
    }

    x3_nmlPacketGsInit();
    count = x3_xglDirectQueueCount;
    queue = (u64 *)&x3_xglDirectQueueBuffer[count];
    queueStart = queue;
    GS_PUT(queue, GS_TEXFLUSH, 0);
    GS_PUT(queue, GS_TEX0_1,
           GS_SET_TEX0(x3_gRenderStateBlock.texture_base << 5, 1, GS_PSMT8, 6, 6, 1, 0,
                       (x3_gRenderStateBlock.texture_base << 5) + 128, 0, 0, 0, 1));
    GS_PUT(queue, GS_TEX1_1, GS_SET_TEX1(0, 0, 1, 1, 0, 0, 0));
    GS_PUT(queue, GS_TEST_1, GS_SET_TEST(1, 0, 0, 1, 0, 0, 1, 3));
    GS_PUT(queue, GS_CLAMP_1, 0);
    GS_PUT(queue, GS_ALPHA_1, GS_SET_ALPHA(1, 2, 0, 2, 0));
    GS_PUT(queue, GS_PRIM, GS_SET_PRIM(4, 1, 1, 0, 1, 0, 0, 0, 0));
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, screen.words[0][3]));
    GS_PUT(queue, GS_ST, GS_SET_ST(texCoord.words[0][0], texCoord.words[0][1]));
    GS_PUT(queue, texCoord.words[0][3], GS_SET_XYZ(screen.v[0].x, screen.v[0].y, (s32)((float)screen.v[0].z * 1.01f)));
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, screen.words[1][3]));
    GS_PUT(queue, GS_ST, GS_SET_ST(texCoord.words[1][0], texCoord.words[1][1]));
    GS_PUT(queue, texCoord.words[1][3], GS_SET_XYZ(screen.v[1].x, screen.v[1].y, (s32)((float)screen.v[1].z * 1.01f)));
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, screen.words[2][3]));
    GS_PUT(queue, GS_ST, GS_SET_ST(texCoord.words[2][0], texCoord.words[2][1]));
    GS_PUT(queue, texCoord.words[2][3], GS_SET_XYZ(screen.v[2].x, screen.v[2].y, (s32)((float)screen.v[2].z * 1.01f)));
    GS_PUT(queue, GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, screen.words[3][3]));
    /* S is passed for T too (the other corners pass words 0 and 1): as in the original. */
    GS_PUT(queue, GS_ST, GS_SET_ST(texCoord.words[3][0], texCoord.words[3][0]));
    GS_PUT(queue, texCoord.words[3][3], GS_SET_XYZ(screen.v[3].x, screen.v[3].y, (s32)((float)screen.v[3].z * 1.01f)));
    x3_xglDirectQueueCount = count + (u32)((u8 *)queue - (u8 *)queueStart) / sizeof(XglDirectQueueEntry);
    x3_xglDirectQueueSubmitRef();
}

/* .bss, autobss: the uninitialized data of this file, in address order. */
static Vector4 sPxyUploadVector;
static Matrix4 sPxyScratchMatrix;
static Vector4 sPxyRotationState;

/* .rodata after the last function: the marker's corner signs and the string stored after them. */
const PxyMarkerZSignsRecord x3_pxyMarkerZSignsRecord = {{{-1.0f, -1.0f, 1.0f, 1.0f}}, "PxyHeap"};

/* .sdata: the small data of this file, in address order. */
s32 x3_pxyCachedCameraArg = 0;
s32 x3_pxySecondPass = 0;
XglCamera *x3_pxyCachedCamera = 0;
int x3_xglPacketMode = -1;
PxyDrawPacket *x3_pxyMatrixCache = 0;
TxyBlock *x3_pxyTextureTableCache = 0;
int x3_pxyTextureChannelCache = -1;
PxyDrawPacket *x3_pxyUploadedPacket = 0;
s32 x3_gPxyLastUploadMode = 0;
s32 x3_gPxySelectedPartStyle = 0;
s32 x3_pxyPacketCount = 0;
s32 x3_pxySecondaryCount = 0;
s32 x3_pxyTexturesOff = 0;
s32 x3_gPxyBlackFogFlag = 0;
s32 x3_pxyPendingEnabled = 0;
s32 x3_pxyModeThreeEnabled = 0;
s32 x3_pxyModeFourEnabled = 0;
s32 x3_pxyAlphaRef = 0x75;
s32 x3_pxyRotationPaused = 0;
int x3_xglDirectQueueCount = 0;
XglDirectQueueEntry *x3_xglDirectQueueBuffer = 0;
