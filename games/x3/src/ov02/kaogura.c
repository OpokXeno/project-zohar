/*
 * Original TU 65 of the battle overlay: 0x00a9d888..0x00a9e668 (31 functions)
 *
 * The face cut-ins ("kao" is Japanese for face): a character's face picture (JPEG), its voice and its caption are shown
 * together over the battle, and the letterbox band of the camera window is switched on and off. The old "sound slot"
 * names are cut-in records.
 */
#include "common.h"
#include "main/runtime.h"
#include "main/sound_driver.h"
#include "main/xglCdReadQueue.h"
#include "main/xgl_jpeg.h"
#include "ov02/kaogura.h"
#include "main/assert_fail.h"
#include "main/xglDebugFile.h"
#include "main/xgl_2.h"
#include "main/xgl_matrix_stack.h"

typedef signed char s8;

typedef int s32;

typedef short s16;

typedef unsigned int u32;

typedef unsigned char u8;

/* One face cut-in record: 0x90 bytes. gFaceCutIns (the cut-in table) holds two of them. */
#define FACE_CUT_IN_SIZE 0x90
#define FACE_CUT_IN_COUNT 2

/* One entry of gFaceCutInPlacements: the cut-in's model transform. */
typedef struct FaceCutInPlacement {
    Vector4 translation;
    Vector4 rotation; /* x: yaw (xglMatrixStackRotY), y: pitch (xglMatrixStackRotX) */
} FaceCutInPlacement;

/* The gFaceCutInPlacements index the SOUND_SLOT_FLAG_* flags of faceCutInStart select (centre, left, right). */
enum { FACE_CUT_IN_PLACEMENT_CENTER, FACE_CUT_IN_PLACEMENT_LEFT, FACE_CUT_IN_PLACEMENT_RIGHT };

typedef struct FaceCutInRecord {
    float matrix[4][4];          /* +0x00 */
    Vector4 unk_40;              /* +0x40 */
    s32 inUse;                   /* +0x50 */
    const FaceCutInImage *image; /* +0x54: cleared by faceCutInEnable */
    const char **captionName;    /* +0x58: written by faceCutInSetCaptionName */
    s32 tag;                     /* +0x5C: written by faceCutInSetTag */
    u8 *jpegBytes;               /* +0x60: file buffer of the CD read, decoded by faceCutInJpegReadDone */
    u8 *decodedBuffer;           /* +0x64: JpegDecodeControl.decodedBuffer */
    s32 enabled;                 /* +0x68: set by faceCutInEnable */
    s32 playState;               /* +0x6C: 2 and 3 count as finished (faceCutInIsFinished) */
    s32 timer;                   /* +0x70: compared with the limit while playState is 1 */
    s32 unk_74;                  /* +0x74 */
    s32 unk_78;                  /* +0x78 */
    f32 unk_7C;                  /* +0x7C */
    f32 unk_80;                  /* +0x80 */
    f32 unk_84;                  /* +0x84: float argument of faceCutInJpegLoad */
    u8 unk_88[FACE_CUT_IN_SIZE - 0x88];
} FaceCutInRecord;

/* gFaceCutIns, 0x140 bytes: the two cut-in records, then the state of the caption file read. */
typedef struct FaceCutInTable {
    FaceCutInRecord cutIns[FACE_CUT_IN_COUNT]; /* +0x00 */
    u8 *workBuffer;                            /* +0x120 */
    s32 startConfirmState;                     /* +0x124: 1 becomes 2 in captionConfirmStart */
    s32 unk_128;                               /* +0x128: cleared by musicQueueReset */
    s32 sampleAverage;                         /* +0x12C: written by faceCutInVoiceLevelSample */
    s32 paused;                                /* +0x130: written by faceCutInVoiceSetPaused */
    u8 unk_134[0x140 - 0x134];
} FaceCutInTable;

/* Fixed work memory below the overlay: a picture file buffer and a decode buffer per cut-in, then the caption file
 * buffer. */
#define FACE_CUT_IN0_FILE_ADDRESS 0x00A58000
#define FACE_CUT_IN1_FILE_ADDRESS 0x00A5BC00
#define FACE_CUT_IN0_DECODE_ADDRESS 0x00A5F800
#define FACE_CUT_IN1_DECODE_ADDRESS 0x00A6F800
#define CAPTION_WORK_BUFFER_ADDRESS 0x00A7F800
/* Camera window rectangles: the whole 512x448 frame, and the horizontal band set by cameraWindowSetBand. */
#define CAMERA_WINDOW_WIDTH 0x200
#define CAMERA_WINDOW_HEIGHT 0x1C0
#define CAMERA_BAND_TOP 0x45
#define CAMERA_BAND_BOTTOM 0x17B
/* FaceCutInRecord.playState: 1 is timed (the timer runs against its limit), 2 a requested stop and 3 a released cut-in;
 * faceCutInIsFinished counts 2 and 3 as finished. */
#define FACE_CUT_IN_VOICE_SLOT 1

#define FACE_CUT_IN_RELEASED 3
/* gFaceCutIns.startConfirmState: 1 while the confirm read runs, 2 once captionConfirmStart has run. */
#define CAPTION_CONFIRM_IDLE 0

/* Sound slot 1 plays the cut-in voice: faceCutInVoicePlay and faceCutInVoiceSetPaused play and pause it (it is a sound
 * driver slot, not a cut-in). */

static FaceCutInTable gFaceCutIns;
extern s32 x3_gLetterboxFlag;

/* Read-only tables of this TU (read by asm functions and by the C ones below), in address order. */
const FaceCutInPlacement x3_gFaceCutInPlacements[3] = {
    {{0.0f, 1.5f, -10.0f, 1.0f}, {0.0f, 0.34906587f, 0.0f, 0.0f}},
    {{-2.79999995f, 0.0f, -10.0f, 1.0f}, {0.261799395f, 0.0f, 0.0f, 0.0f}},
    {{2.79999995f, 0.0f, -10.0f, 1.0f}, {-0.261799395f, 0.0f, 0.0f, 0.0f}}};

const f32 x3_gFaceCutInKeyframes[36] = {
    0.5f,         0.00999999978f, 1.0f,          0.75f, 0.00999999978f, 1.0f,          1.0f,         0.0149999997f,
    1.0f,         1.25f,          0.0199999996f, 1.0f,  1.5f,           0.0250000004f, 1.0f,         1.20000005f,
    0.100000001f, 0.5f,           1.10000002f,   0.5f,  0.699999988f,   1.0f,          0.800000012f, 0.800000012f,
    1.0f,         0.899999976f,   0.899999976f,  1.0f,  0.939999998f,   1.0f,          1.0f,         0.980000019f,
    1.0f,         1.0f,           1.0f,          1.0f};

const f32 x3_gFaceCutInColourKeys[16] = {1.0f, 1.0f,         1.0f,         1.0f, 0.699999988f, 0.800000012f,
                                      1.0f, 0.600000024f, 0.600000024f, 1.0f, 0.400000006f, 0.400000006f,
                                      1.0f, 0.200000003f, 0.200000003f, 0.0f};

typedef struct GifAdTexInfo {
    s32 values[6];
} GifAdTexInfo;

const GifAdTexInfo x3_gFaceCutInTextureSize = {{0, 0, 256, 128, 0, 0}};

const char x3_gCaptionControlCodes[120] =
    "$bg3;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;$xx6,1;$alpha0,2,0,2,0,0x80;$shadow+1,+1,01000000;$col707070;\x12"
    "\x10"
    "\x10"
    "";

const DoublewordVector4 x3_gFaceCutInDefaultRect = {{0.0f, 0.0f, 0.300000012f, 1.0f}};

void x3_xglCameraSetWindow(struct XglCamera *camera, s32 left, s32 top, s32 right, s32 bottom);

void x3_faceCutInSetState(FaceCutInRecord *cutIn, s32 newPlayState) {
    cutIn->timer = 0;
    cutIn->playState = newPlayState;
}

void x3_faceCutInVoiceLevelSample(s32 unused_arg0, s32 unused_arg1, s16 *samples) {
    FaceCutInTable *cutInTable;
    s16 *sampleCursor;
    s16 runningAverage;
    s16 sampleValue;
    s32 sampleIndex;
    u32 sampleSum;
    s32 scaledSum;

    cutInTable = &gFaceCutIns;
    runningAverage = samples[0];
    sampleCursor = samples + 1;
    for (sampleIndex = 0; sampleIndex < 7; sampleIndex++) {
        sampleValue = *sampleCursor;
        sampleCursor += 1;
        sampleSum = runningAverage + sampleValue;
        scaledSum = (sampleSum + (sampleSum >> 0x1F)) << 0xF;
        runningAverage = scaledSum >> 0x10;
    }

    cutInTable->sampleAverage = runningAverage;
}

void x3_letterboxOff(void);
/* void: with an s32 return the buffer stores of faceCutInsInit are scheduled differently (6 words). */
void soundVoiceSetSampleCallback(s32 value, void (*callback)(s32, s32, s16 *), s32 zeroB);
extern s32 gSoundVoices[];

void x3_faceCutInsInit(void) {
    memset(&gFaceCutIns, 0, sizeof(FaceCutInTable));
    gFaceCutIns.cutIns[0].jpegBytes = (u8 *)FACE_CUT_IN0_FILE_ADDRESS;
    gFaceCutIns.cutIns[1].jpegBytes = (u8 *)FACE_CUT_IN1_FILE_ADDRESS;
    gFaceCutIns.cutIns[0].decodedBuffer = (u8 *)FACE_CUT_IN0_DECODE_ADDRESS;
    gFaceCutIns.cutIns[1].decodedBuffer = (u8 *)FACE_CUT_IN1_DECODE_ADDRESS;
    gFaceCutIns.workBuffer = (u8 *)CAPTION_WORK_BUFFER_ADDRESS;
    soundVoiceSetSampleCallback(gSoundVoices[4], x3_faceCutInVoiceLevelSample, 0);
    x3_gLetterboxFlag = 1;
}

void x3_faceCutInsShutdown(void) {
    x3_letterboxOff();
    soundVoiceSetSampleCallback(gSoundVoices[4], 0, 0);
}

/* CD read callback set up by faceCutInJpegLoad: the argument is the cut-in record; decodes the JPEG face picture just
 * read. */
void x3_faceCutInJpegReadDone(void *argument) {
    CdFileRequest *fileRequest = argument;
    JpegDecodeControl decodeControl;
    FaceCutInRecord *cutIn;
    u8 *jpegBytes;

    cutIn = (FaceCutInRecord *)fileRequest->callbackParam;
    cutIn->enabled = 1;
    memset(&decodeControl, 0, sizeof(JpegDecodeControl));
    /* jpegBytes is read before decodedBuffer is stored: two direct member assignments differ by 2 words. */
    jpegBytes = cutIn->jpegBytes;
    decodeControl.decodedBuffer = cutIn->decodedBuffer;
    decodeControl.jpegBytes = jpegBytes;
    x3_xglJpegDecode(&decodeControl);
    x3_seVoiceStartDefault(0x27);
}

void x3_captionConfirmStart(void *unused) {
    if (gFaceCutIns.startConfirmState == FACE_CUT_IN_VOICE_SLOT) {
        gFaceCutIns.startConfirmState = FACE_CUT_IN_COUNT;
    }
}

#include "gs.h"

typedef long long s64;

void x3_faceCutInVoicePlay(const char **voiceName);
s32 x3_faceCutInsAllFree(void);
int x3_soundSlotStatus(int cutInNumber);
void x3_caption_begin(s8 *text);
s32 x3_faceCutInVoiceBusy(s32 value);
void x3_captionTableReset(void);

/* Returns the cut-in record number slotNumber of cutInTable. */
static inline FaceCutInRecord *faceCutInAt(FaceCutInTable *cutInTable, s32 slotNumber) {
    return &cutInTable->cutIns[slotNumber];
}

/* Per-frame update of the face cut-ins (gFaceCutIns): pops the pictures in and out with the keyframe tables, starts the
 * caption and the voice, samples the voice level into unk_128, and updates the tags of the in-use cut-ins once every
 * cut-in is idle and the voice is done. */
void x3_faceCutInsUpdate(void) {
    FaceCutInTable *cutInTable;
    FaceCutInRecord *cutIn;
    s32 voiceSlotStatus;
    s32 allIdle;
    s32 slotIndex;
    s32 voiceLevel;
    f32 scaleX;
    f32 scaleY;
    f32 fade;

    cutInTable = &gFaceCutIns;
    allIdle = 1;
    voiceSlotStatus = x3_soundSlotStatus(FACE_CUT_IN_VOICE_SLOT);
    if (cutInTable->paused != 0) {
        return;
    }
    for (slotIndex = 0; slotIndex < FACE_CUT_IN_COUNT; slotIndex++) {
        if (faceCutInAt(cutInTable, slotIndex)->inUse != 0 && faceCutInAt(cutInTable, slotIndex)->playState == 0) {
            allIdle = 0;
            break;
        }
    }
    if (cutInTable->startConfirmState == FACE_CUT_IN_COUNT) {
        x3_caption_begin((char *)cutInTable->workBuffer);
        cutInTable->startConfirmState = 3;
    }
    if (cutInTable->startConfirmState == 3 && x3_faceCutInVoiceBusy(voiceSlotStatus) != 0) {
        voiceLevel = soundVoiceGetLevel(gSoundVoices[4]);
        cutInTable->unk_128 = voiceLevel * 30 / 100;
    }
    if (allIdle != 0 && x3_faceCutInVoiceBusy(voiceSlotStatus) == 0) {
        for (slotIndex = 0; slotIndex < FACE_CUT_IN_COUNT; slotIndex++) {
            cutIn = &cutInTable->cutIns[slotIndex];
            if (cutIn->inUse != 0) {
                if (cutIn->tag & 0x1000) {
                    cutIn->tag = (cutIn->tag & ~0x1000) | 0x400;
                }
                if (cutIn->playState == FACE_CUT_IN_VOICE_SLOT && (cutIn->tag & 0x10000) == 0) {
                    x3_faceCutInSetState(cutIn, FACE_CUT_IN_COUNT);
                }
            }
        }
        x3_captionTableReset();
    }
    x3_faceCutInsAllFree();
    cutIn = cutInTable->cutIns;
    for (slotIndex = 0; slotIndex < FACE_CUT_IN_COUNT; slotIndex++, cutIn++) {
        if (cutIn->inUse != 0 && cutIn->enabled == 1) {
            if (cutIn->playState == 0) {
                if (cutIn->timer < 12) {
                    scaleX = x3_gFaceCutInKeyframes[cutIn->timer * 3];
                    scaleY = (&x3_gFaceCutInKeyframes[1])[cutIn->timer * 3];
                    fade = (&x3_gFaceCutInKeyframes[2])[cutIn->timer * 3];
                    cutIn->unk_40.x = scaleX;
                    cutIn->unk_40.y = scaleY;
                    cutIn->unk_7C = fade;
                } else if (cutInTable->startConfirmState != FACE_CUT_IN_VOICE_SLOT) {
                    x3_faceCutInVoicePlay(cutIn->captionName);
                    cutIn->unk_40.z = 1.0f;
                    cutIn->unk_40.y = 1.0f;
                    cutIn->unk_40.x = 1.0f;
                    cutIn->unk_7C = 1.0f;
                    x3_faceCutInSetState(cutIn, FACE_CUT_IN_VOICE_SLOT);
                }
            } else if (cutIn->playState == FACE_CUT_IN_COUNT) {
                if (cutIn->timer < 5) {
                    scaleX = x3_gFaceCutInColourKeys[cutIn->timer * 3];
                    scaleY = (&x3_gFaceCutInColourKeys[1])[cutIn->timer * 3];
                    fade = (&x3_gFaceCutInColourKeys[2])[cutIn->timer * 3];
                    cutIn->unk_40.x = scaleX;
                    cutIn->unk_40.y = scaleY;
                    cutIn->unk_7C = fade;
                } else {
                    x3_faceCutInSetState(cutIn, FACE_CUT_IN_RELEASED);
                    cutIn->inUse = 0;
                }
            }
            cutIn->timer++;
        }
    }
}

s32 x3_soundSlotStatus(s32 slotNumber);

void x3_faceCutInVoiceSetPaused(s32 paused) {
    FaceCutInTable *cutInTable = &gFaceCutIns;

    if (x3_soundSlotStatus(FACE_CUT_IN_VOICE_SLOT) != 0) {
        if (paused != 0) {
            x3_soundSlotSetPause(FACE_CUT_IN_VOICE_SLOT, 1);
        } else {
            x3_soundSlotSetPause(FACE_CUT_IN_VOICE_SLOT, 0);
        }
    }
    cutInTable->paused = paused;
}

/* Frame of faceCutInsDraw: the texture-size copy, the GS packet, two saved matrices and the default rect. */
typedef struct GifQuad {
    float x0;
    float y0;
    float x1;
    float y1;
    u8 color[4];
    u8 pad[12];
} GifQuad;

typedef struct GifAdRectPrim {
    float left;
    float top;
    float right;
    float bottom;
    s16 offsetX;
    s16 offsetY;
    s16 extentX;
    s16 extentY;
    u8 color[4];
    GifAdTexInfo *texInfo;
} GifAdRectPrim;

extern u8 x3_gFaceCutInTextureDescriptors[];
void x3_gsPacketBegin(void);
void x3_gsPacketResetContextState(void);
void x3_gsPacketAddAD(s64 gsRegister, s64 gsRegisterValue);
void x3_gsPacketEnd(void);
void x3_gsTextureTransfer(const u8 *descriptor, u8 *buffer);
void x3_gifAdDrawRectPrim(void *quad, void *matrix);
void x3_captionPlayIndex(s32 index);
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);
void x3_xglMatrixStackScale(const Vector4 *vector);

/* Draws the caption text and each face cut-in that is in use, enabled and has an image: a textured quad transformed by
 * the camera, the cut-in's matrix, its scale and its translation. The caption control codes are drawn while
 * startConfirmState is 3. */
void x3_faceCutInsDraw(void) {
    GifAdTexInfo texInfo;
    GifQuad colorQuad;
    GifAdRectPrim rectPrim;
    Matrix4 savedMatrix;
    Matrix4 unitSavedMatrix;
    DoublewordVector4 defaultRect;
    FaceCutInRecord *cutIn;
    struct XglCamera *camera;
    FaceCutInTable *cutInTable;
    s32 slotIndex;
    s32 alpha;
    f32 fade;
    f32 level;
    s32 colorRed;
    s32 colorGreen;
    u64 rectHi;

    texInfo = x3_gFaceCutInTextureSize;
    cutInTable = &gFaceCutIns;
    camera = x3_xglStudioGetCamera2(0);
    if (cutInTable->startConfirmState == 3) {
        x3_xglFontPrint(0, 0, 0xFFFFFF, x3_gCaptionControlCodes);
        x3_captionPlayIndex(cutInTable->unk_128);
    }
    x3_gsPacketBegin();
    x3_gsPacketResetContextState();
    x3_gsPacketAddAD(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
    x3_gsPacketAddAD(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gsPacketEnd();

    for (slotIndex = 0; slotIndex < FACE_CUT_IN_COUNT; slotIndex++) {
        cutIn = &cutInTable->cutIns[slotIndex];
        if (cutIn->inUse != 0 && cutIn->enabled == 1 && cutIn->image != 0) {
            /* kept: the zero-index stores and the arithmetic on cutIn decide the register allocation. */
            defaultRect.words[0] = x3_gFaceCutInDefaultRect.words[0];
            colorGreen = 0x40 + (((s32)cutIn->image & 0xFF) >> 8);
            colorRed = 0x20 + (((s32)cutIn & 0xFF) >> 8);
            colorQuad.color[0] = colorRed;
            rectHi = x3_gFaceCutInDefaultRect.words[1];
            fade = cutIn->unk_7C;
            level = cutIn->unk_80;
            alpha = level * fade;
            defaultRect.words[1] = rectHi;
            colorQuad.x0 = -1.0f;
            colorQuad.y0 = 1.0f;
            colorQuad.x1 = 1.0f;
            colorQuad.y1 = -1.0f;
            colorQuad.color[1] = colorGreen;
            (&colorQuad.x0)[((((s32)cutIn + 4) & 0xFF) >> 8)] = -1.0f;
            (&colorQuad.y0)[((((s32)cutIn + 5) & 0xFF) >> 8)] = 1.0f;
            (&colorQuad.x1)[((((s32)cutIn + 6) & 0xFF) >> 8)] = 1.0f;
            (&colorQuad.y1)[((((s32)cutIn + 7) & 0xFF) >> 8)] = -1.0f;
            /* kept: the empty do/while(0) decides the emitted order. */
            do {
            } while (0);
            colorQuad.color[2] = 0x80;
            (&defaultRect.words[1])[((((s32)cutIn + 2) & 0xFF) >> 8)] = rectHi;
            rectHi = (&defaultRect.words[1])[((alpha & 0xFF) >> 8)];
            defaultRect.words[1] = rectHi;
            (&colorQuad.color[1])[((((s32)cutIn + 3) & 0xFF) >> 8)] = colorGreen;
            colorQuad.color[3] = alpha;
            rectPrim.left = -1.0f;
            rectPrim.top = 1.0f;
            rectPrim.right = 1.0f;
            rectPrim.bottom = -1.0f;
            rectPrim.offsetX = 0;
            rectPrim.offsetY = 0;
            rectPrim.extentX = 0x80;
            (&colorQuad.color[0])[((((s32)cutIn + 1) & 0xFF) >> 8)] = colorRed;
            rectPrim.extentY = 0x80;
            /* kept: the empty do/while(0) decides the emitted order. */
            do {
            } while (0);
            rectPrim.color[3] = alpha;
            rectPrim.color[0] = 0x80;
            rectPrim.color[1] = 0x80;
            rectPrim.color[2] = 0x80;
            rectPrim.texInfo = &texInfo;
            x3_xglMatrixStackUnit();
            x3_xglMatrixStackMul(camera->travel.transform.rows);
            x3_xglMatrixStackMul(cutIn->matrix);
            x3_xglMatrixStackScale(&cutIn->unk_40);
            x3_xglMatrixStackSave(unitSavedMatrix);
            x3_xglMatrixStackTrans(&defaultRect.vector);
            x3_xglMatrixStackSave(savedMatrix);
            x3_gsPacketBegin();
            x3_gsTextureTransfer(x3_gFaceCutInTextureDescriptors, cutIn->decodedBuffer);
            x3_gifAdDrawRectPrim(&rectPrim, savedMatrix);
            x3_gsPacketEnd();
        }
    }
}

extern const FaceCutInPlacement x3_gFaceCutInPlacements[];
/* indexed by FACE_CUT_IN_PLACEMENT_* */
static char gFaceCutInPathBuffer[128];
static char gFaceCutInLanguageCode[16];
int x3_xglCdGetFileSize(const char *path);
void x3_faceCutInJpegLoad(FaceCutInRecord *cutIn, const char *path, f32 value);
void x3_faceCutInEnable(FaceCutInRecord *cutIn);
void x3_captionConfirmLoad(const char *path);

void x3_faceCutInStart(s32 slotNumber, const FaceCutInImage *image, const char **captionName, s32 soundFlags) {
    FaceCutInRecord *cutIn = &gFaceCutIns.cutIns[slotNumber];
    const Vector4 *rotation;
    u32 placementOffset;
    s32 placement;

    cutIn->inUse = 1;
    cutIn->tag = soundFlags;
    cutIn->image = image;
    cutIn->captionName = captionName;
    cutIn->playState = 0;
    cutIn->timer = 0;
    cutIn->unk_40.x = 1.0f;
    cutIn->unk_40.y = 0.0f;
    cutIn->unk_40.z = 1.0f;
    cutIn->unk_40.w = 1.0f;
    cutIn->unk_7C = 1.0f;
    cutIn->unk_80 = 100.0f;
    cutIn->unk_84 = 80.0f;
    cutIn->unk_74 = 0;
    cutIn->unk_78 = 2;

    if (soundFlags & FACE_CUT_IN_FLAG_LEFT) {
        placement = FACE_CUT_IN_PLACEMENT_LEFT;
    } else if (soundFlags & FACE_CUT_IN_FLAG_RIGHT) {
        placement = FACE_CUT_IN_PLACEMENT_RIGHT;
    } else {
        placement = FACE_CUT_IN_PLACEMENT_CENTER;
    }

    x3_xglMatrixStackUnit();
    /* A byte offset advanced in place: &gFaceCutInPlacements[placement].translation / .rotation was compiled and keeps
     * the same 118 words but adds 16 to the table address and swaps s0/s1 (12 words). */
    placementOffset = placement * sizeof(FaceCutInPlacement);
    x3_xglMatrixStackTrans((const Vector4 *)((const u8 *)x3_gFaceCutInPlacements + placementOffset));
    placementOffset += sizeof(Vector4);
    rotation = (const Vector4 *)((const u8 *)x3_gFaceCutInPlacements + placementOffset);
    x3_xglMatrixStackRotY(rotation->x);
    x3_xglMatrixStackRotX(rotation->y);
    x3_xglMatrixStackSave(cutIn->matrix);

    if (image != 0) {
        sprintf(gFaceCutInPathBuffer, "bat\\bat_face\\%s.jpg", image->name);
        x3_faceCutInJpegLoad(cutIn, gFaceCutInPathBuffer, image->unk_04);
    } else {
        x3_faceCutInEnable(cutIn);
    }
    if (captionName != 0) {
        x3_xglGetLanguageCode(gFaceCutInLanguageCode);
        sprintf(gFaceCutInPathBuffer, "mov/%s/bat/%s.txt", gFaceCutInLanguageCode, *captionName);
        if (x3_xglCdGetFileSize(gFaceCutInPathBuffer) > 0) {
            x3_captionConfirmLoad(gFaceCutInPathBuffer);
        } else {
            x3_captionTableReset();
        }
    }
}

static char gFaceCutInVoiceNameBuffer[128];

void x3_faceCutInVoicePlay(const char **voiceName) {
    if (voiceName != 0) {
        sprintf(gFaceCutInVoiceNameBuffer, "bat_voice\\%s", *voiceName);
        x3_soundSlotStartNumbered(FACE_CUT_IN_VOICE_SLOT, gFaceCutInVoiceNameBuffer);
    }
}

void x3_faceCutInVoiceStop(void) {
    x3_soundSlotStop(FACE_CUT_IN_VOICE_SLOT);
}

s32 x3_faceCutInVoiceBusy(s32 value) {
    if (value == 5 || value == 0 || value == 6) {
        return 0;
    }
    return 1;
}

void x3_faceCutInJpegLoad(FaceCutInRecord *cutIn, const char *path, f32 value) {
    CdFileRequest cdRequest;

    cutIn->unk_84 = value;
    cutIn->enabled = 0;
    x3_xglCdFileRequestClear(&cdRequest);
    cdRequest.path = path;
    cdRequest.fileBuffer = cutIn->jpegBytes;
    cdRequest.callback = x3_faceCutInJpegReadDone;
    cdRequest.callbackParam = (int)cutIn;
    cdRequest.channel = 0;
    if (x3_xglCdReadRecordPrepare(&cdRequest) == 0) {
        x3_assertFailed("bSuccess", "kaogura.euc.c", 0x2B2);
    }
}

void x3_faceCutInEnable(FaceCutInRecord *cutIn) {
    cutIn->image = 0;
    cutIn->enabled = 1;
}

void x3_cameraWindowSetBand(s32 flag);

/* Reads path into the work buffer; captionConfirmStart is the completion callback. */
void x3_captionConfirmLoad(const char *path) {
    CdFileRequest cdRequest;

    gFaceCutIns.startConfirmState = FACE_CUT_IN_VOICE_SLOT;
    gFaceCutIns.unk_128 = 0;
    x3_cameraWindowSetBand(1);
    x3_xglCdFileRequestClear(&cdRequest);
    cdRequest.path = path;
    cdRequest.fileBuffer = gFaceCutIns.workBuffer;
    cdRequest.callback = x3_captionConfirmStart;
    cdRequest.callbackParam = (int)&gFaceCutIns;
    cdRequest.channel = 0;
    x3_caption_begin(0);
    if (x3_xglCdReadRecordPrepare(&cdRequest) == 0) {
        x3_assertFailed("bSuccess", "kaogura.euc.c", 0x2D3);
    }
}

void x3_cameraWindowSetFull(s32 flag);

void x3_captionTableReset(void) {
    gFaceCutIns.startConfirmState = CAPTION_CONFIRM_IDLE;
    gFaceCutIns.unk_128 = 0;
    x3_cameraWindowSetFull(0);
    x3_caption_begin(0);
}

void x3_faceCutInVoiceStop();

void x3_faceCutInRequestStop(s32 cutInNumber) {
    FaceCutInRecord *cutIn;

    cutIn = &gFaceCutIns.cutIns[cutInNumber];
    if ((cutIn->inUse != 0) && (cutIn->playState != FACE_CUT_IN_COUNT)) {
        x3_faceCutInVoiceStop();
        x3_faceCutInSetState(cutIn, FACE_CUT_IN_COUNT);
    }
}

void x3_faceCutInSetTag(s32 cutInNumber, s32 tag) {
    gFaceCutIns.cutIns[cutInNumber].tag = tag;
}

void x3_faceCutInRelease(s32 cutInNumber) {
    FaceCutInRecord *cutIn;

    cutIn = &gFaceCutIns.cutIns[cutInNumber];
    x3_faceCutInSetState(cutIn, FACE_CUT_IN_RELEASED);
    cutIn->inUse = 0;
}

/* Returns inUse (+0x50), not the tag member (+0x5C) that faceCutInSetTag writes. */
s32 x3_faceCutInGetInUse(s32 cutInNumber) {
    return gFaceCutIns.cutIns[cutInNumber].inUse;
}

s32 x3_faceCutInIsFinished(s32 cutInNumber, s32 timerLimit) {
    s32 playState;
    u32 stateMinusTwo;
    FaceCutInRecord *cutIn;

    cutIn = &gFaceCutIns.cutIns[cutInNumber];
    playState = cutIn->playState;
    stateMinusTwo = playState - 2;
    if ((stateMinusTwo < 2U) || ((playState == FACE_CUT_IN_VOICE_SLOT) && (cutIn->timer >= timerLimit))) {
        return 1;
    }
    return 0;
}

s32 x3_faceCutInsAllFree(void) {
    s32 slotIndex;

    for (slotIndex = 0; slotIndex < FACE_CUT_IN_COUNT; slotIndex++) {
        if (gFaceCutIns.cutIns[slotIndex].inUse != 0) {
            return 0;
        }
    }
    return 1;
}

void x3_faceCutInSetCaptionName(s32 cutInNumber, const char **captionName) {
    gFaceCutIns.cutIns[cutInNumber].captionName = captionName;
}

void x3_faceCutInsReset(void) {
    gFaceCutIns.cutIns[0].captionName = 0;
    gFaceCutIns.cutIns[1].captionName = 0;
    x3_faceCutInVoiceStop();
}

void x3_letterboxFlagClear();

void x3_letterboxOn(void) {
    x3_cameraWindowSetBand(1);
    x3_letterboxFlagClear();
}

void x3_letterboxFlagSet();

void x3_letterboxOff(void) {
    x3_cameraWindowSetFull(1);
    x3_letterboxFlagSet();
}

void x3_cameraWindowSetBand(s32 flag) {
    struct XglCamera *camera;

    if (flag != 0 || x3_gLetterboxFlag != 0) {
        camera = x3_xglStudioSelectGetActiveCamera(0);
        x3_xglCameraSetWindow(camera, 0, CAMERA_BAND_TOP, CAMERA_WINDOW_WIDTH, CAMERA_BAND_BOTTOM);
    }
}

void x3_cameraWindowSetFull(s32 flag) {
    struct XglCamera *camera;

    if (flag != 0 || x3_gLetterboxFlag != 0) {
        camera = x3_xglStudioSelectGetActiveCamera(0);
        x3_xglCameraSetWindow(camera, 0, 0, CAMERA_WINDOW_WIDTH, CAMERA_WINDOW_HEIGHT);
    }
}

void x3_letterboxFlagSet(void) {
    x3_gLetterboxFlag = 1;
}

void x3_letterboxFlagClear(void) {
    x3_gLetterboxFlag = 0;
}

s32 x3_gLetterboxFlag = 1;
