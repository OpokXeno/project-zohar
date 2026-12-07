#include "common.h"
#include "main/sound_driver.h"

#include "gs.h"
#include "main/Packet.h"
#include "main/xgl_render.h"
#include "main/xgl_pad.h"
#include "main/pxyProfile.h"

/* One value of the scratchpad block at 0x70000000 (the effect work area). */
#define SEF_SCRATCHPAD(type, offset) (*(type *)(0x70000000 + (offset)))
typedef signed char s8;

typedef int s32;

typedef unsigned int u32;

typedef float f32;

typedef unsigned char u8;

extern s8 x3_gNarrEvPictureAlpha;

/* Stores alpha in gNarrEvPictureAlpha, the fade alpha of the narrated-event picture (not a disc status). */
void x3_narrEvSetPictureAlpha(s8 alpha) {
    x3_gNarrEvPictureAlpha = alpha;
}

extern u64 x3_gNarrEvPushGifPacket[];
extern u64 x3_gNarrEvPushDmaTagHead[];
extern u64 x3_gNarrEvPushDmaTagTail[];
extern u16 x3_gRenderStateBlock[];
/* The render state block at 0x004C8390 (include/main/xgl_render.h). */
#define gRenderState (*(XglRenderStateBlock *)&x3_gRenderStateBlock)

/* Stride of one NarrEv entry (the NarrEvEntryTable records) and of one 0x7EC-byte text block of entryTextBlock. */
#define NARR_EV_ENTRY_SIZE 0x290
#define NARR_EV_TEXT_STRIDE 0x7EC
extern s32 x3_gNarrEvOriginX;
extern s32 x3_gNarrEvOriginY;
extern s32 x3_gNarrEvSpriteOffsetX;
extern s32 x3_gNarrEvSpriteOffsetY;
extern s32 x3_gNarrEvPictureWidth;
extern s32 x3_gNarrEvPictureHeight;
XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(void *packet, u32 count);
void sceVif1PkAddDataN(void *packet, void *data, u32 qwc);
void sceVif1PkRef(void *packet, void *data, u32 qwc, u32 a, u32 b, u32 c);
void sceVif1PkOpenDirectHLCode(void *packet, u32 count);
void sceVif1PkCloseDirectHLCode(void *packet);
void x3_gifStateReset(void);
void x3_gifStateAddReg(s32 gifAddress, u64 gifData);
void x3_gifStateFlush(void);
s32 x3_narrEvPushPictureGif(s32 status);

/* Sends one GIF packet that shows the two picture pages at imageAddress (the second one 0x70000 further on), then
 * advances the 8-bit picture alpha in gNarrEvPictureAlpha by 3, wrapping to -128 once it passes 128. */
s32 x3_narrEvPushPictureGif(s32 imageAddress) {
    void *packet;
    s32 nextAlpha;
    u64 *gifHeader;

    gifHeader = x3_gNarrEvPushGifPacket;
    packet = x3_xglPacketGetCurrent();
    gifHeader[4] = ((u64)gRenderState.work_buffer_base << 37) | ((u64)0x8000 << 36);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, gifHeader, 24);
    {
        u32 zeroWord = 0;
        sceVif1PkRef(packet, x3_gNarrEvPushDmaTagHead, 2, zeroWord, zeroWord, zeroWord);
    }
    sceVif1PkRef(packet, (void *)imageAddress, 28672, 0, 0x51007000, 0);
    sceVif1PkRef(packet, x3_gNarrEvPushDmaTagHead, 2, 0, 0, 0);
    sceVif1PkRef(packet, (void *)(imageAddress + 0x70000), 28672, 0, 0x51007000, 0);
    sceVif1PkRef(packet, x3_gNarrEvPushDmaTagTail, 3, 0, 0, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
    x3_gifStateAddReg(GS_TEST_1, GS_TEST_ZTE_ALWAYS);
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, (u8)x3_gNarrEvPictureAlpha));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(gRenderState.display_buffer_base, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEX0_1,
                   GS_SET_TEX0(gRenderState.work_buffer_base << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000));
    x3_gifStateAddReg(GS_PRIM, GS_PRIM_TEXTURED_SPRITE);
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(((x3_gNarrEvOriginX + x3_gNarrEvSpriteOffsetX) << 4) - 8,
                                        ((x3_gNarrEvOriginY + x3_gNarrEvSpriteOffsetY) << 4) - 9, 0xFFFFFF));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(512 * 16, 448 * 16));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(((x3_gNarrEvOriginX + x3_gNarrEvPictureWidth) << 4) - 8,
                                        ((x3_gNarrEvOriginY + x3_gNarrEvPictureHeight) << 4) - 9, 0xFFFFFF));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
    nextAlpha = (u8)x3_gNarrEvPictureAlpha + 3;
    if ((u8)nextAlpha >= 129) {
        x3_gNarrEvPictureAlpha = -128;
    } else {
        x3_gNarrEvPictureAlpha = nextAlpha;
    }
}

extern unsigned char x3_gNarrEvReadJob[];

/* The 0x38-byte read-and-decode job of the narrated-event pictures (gNarrEvReadJob). narrEvReadJobReset resets it,
 * narrEvReadFileBlocking waits for it and reads loadTarget and completionFlags, and narrEvReadJobDecodeNext hands it to
 * xglJpegDecode once the read is done. */
typedef struct NarrEvReadJob {
    s32 jpegSource; /* +0x00: the request word xglJpegDecode reads, set to loadTarget */
    s32 unk_04;     /* +0x04: set to 0xE00000 by narrEvReadJobReset */
    u8 unk_08[0x18];
    s32 pageBufferAddress[2]; /* +0x20: the two page buffers, picked by pageBufferIndex */
    s32 loadTarget;           /* +0x28 */
    u8 unk_2C[4];
    s32 pageBufferIndex; /* +0x30: toggled 0 / 1 after every decode */
    s32 completionFlags; /* +0x34: bit 0 = the read finished */
} NarrEvReadJob;

#define narrEvReadJob (*(NarrEvReadJob *)x3_gNarrEvReadJob)

/* Resets the read request block and points it at the two page buffers (0xEE0000, 0xFC0000). */
void x3_narrEvReadJobReset(void) {
    memset(x3_gNarrEvReadJob, 0, 0x38);
    narrEvReadJob.pageBufferAddress[0] = 0xEE0000;
    narrEvReadJob.pageBufferAddress[1] = 0xFC0000;
    narrEvReadJob.unk_04 = 0xE00000;
    narrEvReadJob.loadTarget = *(s32 *)&narrEvReadJob.pageBufferAddress[0];
    narrEvReadJob.pageBufferIndex = 0;
    narrEvReadJob.completionFlags = 0;
}

s32 x3_xglCdReadFile(s32 fileId, s32 destination, s32 mode, s32 notify);
s32 x3_xglCdServiceIfPending();

/* Waits until the CD service is idle, starts the read of fileId into the load address and marks the request done. */
void x3_narrEvReadFileBlocking(s32 fileId) {
    while (x3_xglCdServiceIfPending() != 0) {
    }
    x3_xglCdReadFile(fileId, narrEvReadJob.loadTarget, 1, 0);
    narrEvReadJob.completionFlags |= 1;
}

s32 x3_xglJpegDecode(s32 *request);

/* Once the CD read is done, decodes the JPEG it loaded, flips the page buffer and points the next read at it. */
void x3_narrEvReadJobDecodeNext(void) {
    s32 pageBufferIndex;
    s32 nextPage;
    NarrEvReadJob *job;

    if (x3_xglCdServiceIfPending() == 0 && (narrEvReadJob.completionFlags & 1) != 0) {
        narrEvReadJob.jpegSource = narrEvReadJob.loadTarget;
        x3_pxyProfileBegin("DecodeJpeg");
        x3_xglJpegDecode((s32 *)&narrEvReadJob);
        x3_pxyProfileEnd("DecodeJpeg");
        if (narrEvReadJob.pageBufferIndex != 0) {
            narrEvReadJob.pageBufferIndex = 0;
        } else {
            narrEvReadJob.pageBufferIndex = 1;
        }
        job = &narrEvReadJob;
        pageBufferIndex = job->pageBufferIndex;
        nextPage = job->pageBufferAddress[pageBufferIndex];
        job->completionFlags &= ~1;
        job->loadTarget = nextPage;
        x3_narrEvSetPictureAlpha(0);
        /* kept: the empty do-while(0) fixes the instruction order around the flag update */
        do {
        } while (0);
    }
}

/* Sends the picture GIF packet for the image address in word 1 of the picture read job (gNarrEvReadJob). */
void x3_narrEvPushJobPicture(void) {
    x3_narrEvPushPictureGif(((s32 *)x3_gNarrEvReadJob)[1]);
}

/* The pad record PadData up to its button words: buttons.allButtons is the doubleword of the four button halfwords,
 * buttons.buttonHalves[1] the newly pressed ones (kept apart: the union member decides the load width). */
typedef struct PadRecordButtons {
    u8 unk_00[0x28];
    union {
        u64 allButtons;
        u16 buttonHalves[4];
    } buttons;
} PadRecordButtons;

extern s32 x3_gNarrEvTypeCount;
extern s32 x3_gNarrEvUseAlternateText;
extern PadRecordButtons x3_PadData;
extern const char x3_gNarrEvTestTextDefault[];
extern const char x3_gNarrEvTestTextAlternate[];
extern const char x3_gNarrEvTextStyle[];
extern u8 x3_gNarrEvTestTextBuffer[];
s32 x3_xglSleep();
void x3_xglRenderClearDepth(void);
void x3_xglFontPrint(s32 x, s32 y, s32 color, const u8 *text);
void x3_xglFontPrintDirect(const u8 *text);

/* Test loop of the cat pictures (_prog/iwase): clears the screen, then streams cat.jpg and cat2.jpg while it types
 * the test text (gNarrEvTestTextDefault or gNarrEvTestTextAlternate) into gNarrEvTestTextBuffer, until the buttons of
 * mask 0x08000100 are pressed. */
void x3_narrEvCatPictureTest(void) {
    XglPacket *packet;
    s32 frameCounter;
    s32 i;
    char *sourceText;
    char *visibleText;
    char *defaultText;
    char *alternateText;
    u64 depthBits;

    defaultText = x3_gNarrEvTestTextDefault;
    alternateText = x3_gNarrEvTestTextAlternate;
    depthBits = (u64)-1 << 40 >> 8;
    frameCounter = 0;
    x3_xglPacketGetCurrent();
    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_FRAME_1, gRenderState.display_buffer_base | ((0xFF000000ULL << 16 | 8) << 16));
    x3_gifStateAddReg(1, (u64)0xFE00 << 46);
    x3_gifStateAddReg(GS_PRIM, GS_PRIM_SPRITE);
    x3_gifStateAddReg(GS_XYZF2, ((x3_gNarrEvOriginX * 16) - 8) | (((u64)((x3_gNarrEvOriginY * 16) - 9)) << 16) | depthBits);
    x3_gifStateAddReg(GS_XYZF2,
                   ((x3_gNarrEvOriginX * 16) + 0x1FF8) | (((u64)((x3_gNarrEvOriginY * 16) + 0x1BF7)) << 16) | depthBits);
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
    x3_xglSleep();
    x3_xglRenderClearDepth();
    x3_narrEvReadJobReset();
    x3_narrEvReadFileBlocking((s32) "_prog/iwase/cat.jpg");
    if ((x3_PadData.buttons.allButtons & 0x08000100) != 0x08000100) {
        do {
            if (frameCounter == 60) {
                x3_narrEvReadFileBlocking((s32) "_prog/iwase/cat2.jpg");
            } else if (frameCounter == 0) {
                x3_narrEvReadFileBlocking((s32) "_prog/iwase/cat.jpg");
            }
            frameCounter += 1;
            if (frameCounter >= 121) {
                frameCounter = 0;
            }
            if (x3_PadData.buttons.buttonHalves[1] & 0x10) {
                x3_narrEvReadFileBlocking((s32) "_prog/iwase/cat.jpg");
            }
            if (x3_PadData.buttons.buttonHalves[1] & 0x40) {
                x3_narrEvReadFileBlocking((s32) "_prog/iwase/cat2.jpg");
            }
            visibleText = x3_gNarrEvTestTextBuffer;
            x3_narrEvReadJobDecodeNext();
            x3_narrEvPushJobPicture();
            sourceText = alternateText;
            if (x3_gNarrEvUseAlternateText == 0) {
                sourceText = defaultText;
            }
            memset(visibleText, 0, 256);
            for (i = 0; i < x3_gNarrEvTypeCount; i++) {
                if (*sourceText == 0) {
                    *visibleText = *sourceText;
                    break;
                }
                if (*sourceText == '\n') {
                    *visibleText++ = *sourceText++;
                } else {
                    *visibleText++ = *sourceText++;
                    *visibleText++ = *sourceText++;
                }
            }
            x3_xglFontPrint(20, 30, 0xFFFFFF, x3_gNarrEvTextStyle);
            x3_xglFontPrintDirect(x3_gNarrEvTestTextBuffer);
            x3_gNarrEvTypeCount++;
            if (x3_gNarrEvTypeCount >= 64) {
                x3_gNarrEvTypeCount = 0;
                if (x3_gNarrEvUseAlternateText != 0) {
                    x3_gNarrEvUseAlternateText = 0;
                } else {
                    x3_gNarrEvUseAlternateText = 1;
                }
            }
            x3_xglSleep();
        } while ((x3_PadData.buttons.allButtons & 0x08000100) != 0x08000100);
    }
}

const char x3_gNarrEvTestTextDefault[40] = {186, 199, 182, 175, 164, 206, 192, 239, 187, 206, 164, 203, 161, 162,
                                         10,  186, 199, 182, 175, 164, 206, 165, 181, 165, 208, 165, 164, 165,
                                         208, 165, 235, 165, 213, 161, 188, 165, 201, 161, 163, 0};
const char x3_gNarrEvTestTextAlternate[72] = {165, 171, 165, 237, 165, 234, 161, 188, 165, 225, 165, 164, 165, 200, 10,
                                           192, 184, 164, 173, 200, 180, 164, 173, 164, 191, 164, 164, 164, 202, 164,
                                           233, 161, 162, 191, 169, 164, 217, 164, 235, 164, 179, 164, 200, 164, 192,
                                           161, 163, 10,  10,  165, 202, 165, 236, 164, 206, 165, 198, 165, 185, 165,
                                           200, 164, 199, 164, 185, 161, 163, 0,   0,   0,   0,   0};
const char x3_gNarrEvTextStyle[48] = "$bg3;$prop1;$han1;$xx0,36;$xx1,8;$xx2,0;";

/* Returns the number of CR LF line ends in the zero-terminated script text. */
s32 x3_narrEvCountLineEnds(s8 *text) {
    s32 lineEndCount;

    lineEndCount = 0;
    while (*text != 0) {
        if (*text == 13) {
            if (text[1] == 10) {
                lineEndCount++;
            }
        }
        text++;
    }
    return lineEndCount;
}

extern const u8 x3_gNarrEvEmptyString[];

typedef struct EnvelopeRecordView {
    AlignedVector4 head;
    u8 unmodeled_10[0x20];
    s32 unk_30;
    s32 unk_34;
    f32 pictureWidth;  /* 512: the picture size narrEvDrawEnvelopeSprite draws */
    f32 pictureHeight; /* 448 */
    s32 time;
    f32 rate;
    s32 level;
    u8 unk_4C;
    u8 unmodeled_4D[0x43];
} EnvelopeRecordView;

typedef struct EnvelopeTableView {
    s32 activeSteps;
    u8 unmodeled_04[0xC];
    EnvelopeRecordView envelopeRecords[4];
} EnvelopeTableView;

/* Resets the envelope table: four records at 512x448 with rate 25.6 and level 0. */
void x3_narrEvResetEnvelopeTable(EnvelopeTableView *envelopeTable) {
    s32 recordNumber;
    f32 pictureWidth = 512.0f;
    f32 pictureHeight = 448.0f;
    f32 defaultRate = 25.6f;

    envelopeTable->activeSteps = 0;
    for (recordNumber = 0; recordNumber < 4; recordNumber++) {
        envelopeTable->envelopeRecords[recordNumber].head.x = 0.0f;
        envelopeTable->envelopeRecords[recordNumber].unk_34 = 0;
        envelopeTable->envelopeRecords[recordNumber].pictureWidth = pictureWidth;
        envelopeTable->envelopeRecords[recordNumber].pictureHeight = pictureHeight;
        envelopeTable->envelopeRecords[recordNumber].unk_30 = 0;
        envelopeTable->envelopeRecords[recordNumber].rate = defaultRate;
        envelopeTable->envelopeRecords[recordNumber].level = 0;
        envelopeTable->envelopeRecords[recordNumber].time = 0;
        envelopeTable->envelopeRecords[recordNumber].unk_4C = x3_gNarrEvEmptyString[0];
    }
}

typedef struct NarrEvEntryTableView {
    s32 elapsedTicks; /* 0x00, advanced by narrEvIncrementCounter */
    s32 unk_04;
    s32 narrEntryCount;           /* 0x08 */
    unsigned char *narrEntryBase; /* 0x0C */
    unsigned char unk_10[4];
    unsigned char unk_14; /* 0x14, reset from gNarrEvEmptyString */
    unsigned char unk_15[0x4B];
    s32 timer; /* 0x60 */
    unsigned char unk_64[4];
    s32 unk_68;
    s32 paused; /* 0x6C */
    s32 unk_70; /* 0x70 */
} NarrEvEntryTableView;

/* Resets the NarrEv entry table to its start state (the mode comes from gNarrEvEmptyString). */
void x3_narrEvResetEntryTable(NarrEvEntryTableView *narrTable) {
    narrTable->elapsedTicks = 0;
    narrTable->unk_04 = 0;
    narrTable->narrEntryCount = 0;
    narrTable->narrEntryBase = 0;
    narrTable->timer = 0;
    narrTable->unk_68 = 0;
    narrTable->paused = 0;
    narrTable->unk_70 = 0;
    narrTable->unk_14 = x3_gNarrEvEmptyString[0];
}

extern u64 x3_gNarrEvUploadBitbltPacket[];
extern u64 x3_gNarrEvUploadDmaTagHead[];
extern u64 x3_gNarrEvUploadDmaTagTail[];

/* Uploads one picture: a BITBLT packet that copies the pixel block behind pictureHeader (its offset is the u16 at
 * +0x1C) into the work page, then sets the GS state for drawing it. */
void x3_narrEvUploadPicture(u8 *pictureHeader) {
    XglPacket *packet;
    u8 *pictureData;
    u64 *bitbltPacket;

    bitbltPacket = x3_gNarrEvUploadBitbltPacket;
    pictureData = pictureHeader + 16;
    pictureData += *(u16 *)(pictureData + 12);
    packet = x3_xglPacketGetCurrent();
    bitbltPacket[4] = ((u64)gRenderState.work_buffer_base << 37) | (0x8000ULL << 36);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, bitbltPacket, 0x18);
    sceVif1PkRef(packet, x3_gNarrEvUploadDmaTagHead, 2, 0, 0, 0);
    sceVif1PkRef(packet, pictureData, 0x7000, 0, 0x51007000, 0);
    sceVif1PkRef(packet, x3_gNarrEvUploadDmaTagTail, 3, 0, 0, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 0, 1, 0x80));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(gRenderState.display_buffer_base, 8, GS_PSMCT32, 0xFF000000));
    x3_gifStateAddReg(GS_TEX0_1,
                   GS_SET_TEX0(gRenderState.work_buffer_base << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ((x3_gNarrEvOriginX << 4) + 72, (x3_gNarrEvOriginY << 4) + 5735, 0xFFFFFF));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0x880, 0x5A0));
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ((x3_gNarrEvOriginX << 4) + 2248, (x3_gNarrEvOriginY << 4) + 7175, 0xFFFFFF));
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

int __fixunssfdi(f32 value);
extern u64 x3_gNarrEvSpriteBitbltPacket[];
extern u64 x3_gNarrEvSpriteDmaTagHead[];
extern u64 x3_gNarrEvSpriteDmaTagTail[];

typedef struct SpriteRect {
    u8 unk_00[0x30];
    f32 offsetX0; /* +0x30 */
    f32 offsetY0; /* +0x34 */
    f32 offsetX1; /* +0x38 */
    f32 offsetY1; /* +0x3C */
    u8 unk_40[8];
    f32 alpha; /* +0x48 */
} SpriteRect;

void x3_narrEvDrawEnvelopeSprite(s32 id, void *payload);

/* Draws one envelope sprite: the two pages at imageAddress as a BITBLT, then the textured sprite whose corners
 * come from the SpriteRect payload (offsets at +0x30..+0x3C, alpha at +0x48). */
void x3_narrEvDrawEnvelopeSprite(s32 imageAddress, void *spriteRecord) {
    XglPacket *packet;
    u8 *imageData;
    SpriteRect *sprite;
    u64 *bitbltPacket;
    u64 xyCoords;
    s32 workPageBase;

    imageData = (u8 *)imageAddress;
    sprite = spriteRecord;
    bitbltPacket = x3_gNarrEvSpriteBitbltPacket;
    packet = x3_xglPacketGetCurrent();
    bitbltPacket[4] = ((u64)gRenderState.work_buffer_base << 37) | (0x8000ULL << 36);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, bitbltPacket, 0x18);
    sceVif1PkRef(packet, x3_gNarrEvSpriteDmaTagHead, 2, 0, 0, 0);
    sceVif1PkRef(packet, imageData, 0x7000, 0, 0x51007000, 0);
    sceVif1PkRef(packet, x3_gNarrEvSpriteDmaTagHead, 2, 0, 0, 0);
    sceVif1PkRef(packet, imageData + 0x70000, 0x7000, 0, 0x51007000, 0);
    sceVif1PkRef(packet, x3_gNarrEvSpriteDmaTagTail, 3, 0, 0, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(GS_TEXFLUSH, 0);
    x3_gifStateAddReg(GS_ZBUF_1, GS_SET_ZBUF(0, GS_PSMZ24, 1));
    x3_gifStateAddReg(GS_CLAMP_1, GS_SET_CLAMP(1, 1, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_TEST_1, GS_SET_TEST(0, 0, 0, 0, 0, 0, 1, 1));
    x3_gifStateAddReg(GS_ALPHA_1, GS_SET_ALPHA(0, 1, 2, 1, (s32)sprite->alpha));
    x3_gifStateAddReg(GS_FRAME_1, GS_SET_FRAME(gRenderState.display_buffer_base, 8, GS_PSMCT32, 0xFF000000));
    workPageBase = gRenderState.work_buffer_base;
    x3_gifStateAddReg(GS_TEX0_1, GS_SET_TEX0(workPageBase << 5, 8, GS_PSMCT32, 9, 9, 1, 0, 0, 0, 0, 0, 0));
    x3_gifStateAddReg(GS_RGBAQ, GS_SET_RGBAQ(0x80, 0x80, 0x80, 0x80, 0x3F800000));
    x3_gifStateAddReg(GS_PRIM, GS_SET_PRIM(6, 0, 1, 0, 1, 0, 1, 0, 0));
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0, 0));
    xyCoords = __fixunssfdi(((f32)x3_gNarrEvOriginX + sprite->offsetX0) * 16.0f - 8.0f);
    xyCoords |= (u64)__fixunssfdi(((f32)x3_gNarrEvOriginY + sprite->offsetY0) * 16.0f - 9.0f) << 16;
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(0, 0, 0xFFFFFF) | xyCoords);
    x3_gifStateAddReg(GS_UV, GS_SET_UV(0x2000, 0x1C00));
    xyCoords = __fixunssfdi(((f32)x3_gNarrEvOriginX + sprite->offsetX1) * 16.0f - 8.0f);
    xyCoords |= (u64)__fixunssfdi(((f32)x3_gNarrEvOriginY + sprite->offsetY1) * 16.0f - 9.0f) << 16;
    x3_gifStateAddReg(GS_XYZF2, GS_SET_XYZ(0, 0, 0xFFFFFF) | xyCoords);
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
}

/* One 0x90-byte envelope record. The view starts at the timing words (+0x40 of the record), so the record's own
 * payload and id live at the tail of the previous view. */
typedef struct EnvelopeEntry {
    s32 time;
    f32 rate;
    f32 level;
    u8 unk_0C[0x68];
    s32 id;
    u8 unk_78[0x18];
} EnvelopeEntry;

typedef struct EnvelopePayload {
    u8 envelopeBytes[0x90];
} EnvelopePayload;

/* Count-prefixed table: the same records seen from the payload start (+0x10) and from the timing words (+0x50). */
typedef struct EnvelopeTable {
    u32 activeSteps;
    u8 unk_04[0xC];
    union {
        EnvelopePayload payloads[1];
        struct {
            u8 unk_00[0x40];
            EnvelopeEntry envelopeEntries[1];
        } timing;
    } envelopeSteps;
} EnvelopeTable;

/* Steps the envelope table at time: each active step whose time has been reached draws its sprite (with the image
 * address of the entry before it) and raises its level by rate, clamped to 128. */
void x3_narrEvEnvelopeTableUpdate(EnvelopeTable *envelopeTable, s32 time) {
    f32 level;
    u32 envelopeStepIndex;
    EnvelopeEntry *envelopeEntry;
    EnvelopePayload *envelopePayload;

    envelopeStepIndex = 0;
    if (envelopeTable->activeSteps != 0) {
        envelopePayload = envelopeTable->envelopeSteps.payloads;
        envelopeEntry = envelopeTable->envelopeSteps.timing.envelopeEntries;
        do {
            if (time >= envelopeEntry->time) {
                x3_narrEvDrawEnvelopeSprite(envelopeEntry[-1].id, envelopePayload);
                level = envelopeEntry->level + envelopeEntry->rate;
                envelopeEntry->level = level;
                if (level > 128.0f) {
                    envelopeEntry->level = 128.0f;
                }
            }
            envelopeStepIndex += 1;
            envelopePayload += 1;
            envelopeEntry += 1;
        } while (envelopeStepIndex < envelopeTable->activeSteps);
    }
}

void x3_poolBlockFree(int handle);

typedef struct NarrEvSlot {
    int primaryHandle;              /* +0 */
    s32 decodeRequest[8];           /* 4..35: decode buffer, words 0 and 1 written after the memset */
    int secondaryHandle;            /* +36 */
    unsigned char unmodeled_28[32]; /* 40..71 */
    int unk_48;                     /* +72 */
    unsigned char unmodeled_4C[68]; /* 76..143 */
} NarrEvSlot;

#define NARR_EV_SLOT_COUNT 4

typedef struct NarrEvState {
    unsigned char unmodeled_00[16];             /* 0..15 */
    NarrEvSlot decodeSlots[NARR_EV_SLOT_COUNT]; /* 16..591 */
} NarrEvState;

/* Frees both handles of every occupied decode slot of the state and clears the slot. */
void x3_narrEvReleaseSlots(NarrEvState *narrState) {
    int i;

    for (i = 0; i < NARR_EV_SLOT_COUNT; i++) {
        NarrEvSlot *decodeSlot = &narrState->decodeSlots[i];
        if (decodeSlot->primaryHandle != 0) {
            x3_poolBlockFree(decodeSlot->primaryHandle);
            decodeSlot->primaryHandle = 0;
            x3_poolBlockFree(decodeSlot->secondaryHandle);
            decodeSlot->secondaryHandle = 0;
            decodeSlot->unk_48 = 0;
        }
    }
}

void x3_assertFailed(const char *message, const char *file, int line);
s32 x3_poolBlockAlloc(s32);
s32 x3_xglCdGetFileSize(s32);
s32 x3_xglCdReadFile(s32, s32, s32, s32);

/* Allocates a buffer for the file (rounded up to 2 KiB), stores its address in *outLoadedAddr and reads the file in. */
void x3_narrEvLoadFile(s32 *outLoadedAddr, s32 fileHandle) {
    s32 loadedAddr;
    s32 fileSize;

    fileSize = x3_xglCdGetFileSize(fileHandle);
    loadedAddr = x3_poolBlockAlloc((fileSize + 0x800) & ~0x7FF);
    *outLoadedAddr = loadedAddr;
    if (loadedAddr == 0) {
        x3_assertFailed("(*ppLogoImage)", "NarrEv.euc.c", 0x260);
    }
    x3_xglCdReadFile(fileHandle, *outLoadedAddr, 0, 0);
}

/* Builds the two-word decode request of an occupied slot and runs the JPEG decoder on it. */
void x3_narrEvDecodeSlot(NarrEvSlot *decodeSlot) {
    s32 secondaryHandle;
    s32 primaryHandle;

    if (decodeSlot->primaryHandle != 0) {
        memset(decodeSlot->decodeRequest, 0, 0x20);
        primaryHandle = decodeSlot->primaryHandle;
        secondaryHandle = decodeSlot->secondaryHandle;
        decodeSlot->decodeRequest[0] = primaryHandle;
        decodeSlot->decodeRequest[1] = secondaryHandle;
        x3_xglJpegDecode(decodeSlot->decodeRequest);
    }
}

typedef struct NarrEvSlotView {
    int primaryHandle;              /* +0 */
    s32 decodeRequest[8];           /* 4..35: decode buffer, words 0 and 1 written after the memset */
    int secondaryHandle;            /* +36 */
    unsigned char unmodeled_28[32]; /* 40..71 */
    int unk_48;                     /* +72 */
    char fileName[68];              /* 76..143 */
} NarrEvSlotView;

typedef struct NarrEvStateView {
    s32 decodeSlotCount;                            /* 0 */
    unsigned char unmodeled_04[12];                 /* 4..15 */
    NarrEvSlotView decodeSlots[NARR_EV_SLOT_COUNT]; /* 16..591 */
} NarrEvStateView;


/* Decodes every slot whose file name passes the test against gNarrEvEmptyString. */
void x3_narrEvDecodeSlots(NarrEvStateView *narrState) {
    unsigned int slotNumber;

    for (slotNumber = 0; slotNumber < narrState->decodeSlotCount; slotNumber++) {
        if (strcmp(narrState->decodeSlots[slotNumber].fileName, x3_gNarrEvEmptyString) != 0) {
            x3_narrEvDecodeSlot(&narrState->decodeSlots[slotNumber]);
        }
    }
}

/* Frees the slot's handles, allocates the picture and decode buffers and reads the slot's file into the picture. */
void x3_narrEvLoadSlotFile(NarrEvSlotView *decodeSlot) {
    s32 fileSize;

    if (decodeSlot->primaryHandle != 0) {
        x3_poolBlockFree(decodeSlot->primaryHandle);
        x3_poolBlockFree(decodeSlot->secondaryHandle);
        decodeSlot->primaryHandle = 0;
        decodeSlot->secondaryHandle = 0;
    }
    fileSize = x3_xglCdGetFileSize(decodeSlot->fileName);
    decodeSlot->primaryHandle = x3_poolBlockAlloc((fileSize + 0x800) & ~0x7FF);
    decodeSlot->secondaryHandle = x3_poolBlockAlloc(0xE0000);
    if (decodeSlot->primaryHandle == 0 || decodeSlot->secondaryHandle == 0) {
        x3_assertFailed("pData->pImage!=NULL && pData->pDecodeBuf!=NULL", "NarrEv.euc.c", 662);
    }
    x3_xglCdReadFile(decodeSlot->fileName, decodeSlot->primaryHandle, 1, 0);
}

/* Loads every slot whose file name passes the test against gNarrEvEmptyString (narrEvLoadSlotFile per slot). */
void x3_narrEvLoadMatchingSlots(NarrEvStateView *narrState) {
    unsigned int slotNumber;

    for (slotNumber = 0; slotNumber < narrState->decodeSlotCount; slotNumber++) {
        if (strcmp(narrState->decodeSlots[slotNumber].fileName, x3_gNarrEvEmptyString) != 0) {
            x3_narrEvLoadSlotFile(&narrState->decodeSlots[slotNumber]);
        }
    }
}

typedef struct NarrEvEntryTableAlt {
    s32 elapsedTicks;             /* 0x00, advanced by narrEvIncrementCounter */
    s32 narrEntryLimit;           /* 0x04 */
    s32 narrEntryCount;           /* 0x08 */
    unsigned char *narrEntryBase; /* 0x0C */
    unsigned char unk_10[0x5C];
    s32 paused; /* 0x6C */
} NarrEvEntryTableAlt;

void x3_narrEvReleaseSlots(NarrEvState *narrState);

/* Moves to the next entry (wrapping at narrEntryLimit), frees its slots and loads its file names. */
void x3_narrEvAdvanceEntry(NarrEvEntryTableAlt *narrTable) {
    unsigned int nextEntryNumber;

    nextEntryNumber = narrTable->narrEntryCount + 1;
    if (nextEntryNumber >= narrTable->narrEntryLimit) {
        nextEntryNumber = 0;
    }
    x3_narrEvReleaseSlots(narrTable->narrEntryBase + nextEntryNumber * NARR_EV_ENTRY_SIZE);
    x3_narrEvLoadMatchingSlots(narrTable->narrEntryBase + nextEntryNumber * NARR_EV_ENTRY_SIZE);
}

extern s32 x3_gNarrEvActionCode[];
extern const char x3_gNarrEvStringPool[];
extern s32 x3_gNarrEvVisibleLines;

/* Table read by narrEvStartNamedEntry and narrEvIncrementCounter: entries of 0x290 bytes start at narrEntryBase; paused
 * is the pause flag of the cut timer. */
typedef struct NarrEvEntryTable {
    s32 elapsedTicks; /* 0x00, advanced by narrEvIncrementCounter */
    unsigned char unk_04[4];
    s32 narrEntryCount;           /* 0x08 */
    unsigned char *narrEntryBase; /* 0x0C */
    unsigned char unk_10[0x5C];
    s32 paused; /* 0x6C */
} NarrEvEntryTable;

/* When the name at +0x250 of the current entry is not the "NULL" sentinel (the first string of gNarrEvStringPool), sets
 * the action code 0x3C and shows the first text line only. */
void x3_narrEvStartNamedEntry(NarrEvEntryTable *narrTable) {
    if (strcmp(narrTable->narrEntryBase + (narrTable->narrEntryCount * NARR_EV_ENTRY_SIZE) + 0x250,
               x3_gNarrEvStringPool) != 0) {
        x3_gNarrEvActionCode[0] = 0x3C;
        x3_gNarrEvVisibleLines = 1;
    }
}

/* Advances elapsedTicks by one unless the table is paused (paused is not 0; nothing in this file sets it). */
void x3_narrEvIncrementCounter(NarrEvEntryTable *narrTable) {
    if (narrTable->paused == 0) {
        narrTable->elapsedTicks += 1;
    }
}

s32 x3_xglCdGetServicePending();
void x3_narrEvStartNamedEntry(NarrEvEntryTable *narrTable);

/* Waits for the CD service, releases the pictures of the current cut and moves to the next one: decodes its pictures,
 * applies narrEvStartNamedEntry and preloads the cut after it. Returns 1 when the table is used up, else 0. */
s32 x3_narrEvAdvanceWhenIdle(NarrEvEntryTableAlt *narrTable) {
    unsigned int nextEntryNumber;

    while (x3_xglCdGetServicePending() != 0) {
    }
    x3_narrEvReleaseSlots(narrTable->narrEntryBase + narrTable->narrEntryCount * NARR_EV_ENTRY_SIZE);
    nextEntryNumber = narrTable->narrEntryCount + 1;
    narrTable->narrEntryCount = nextEntryNumber;
    if (nextEntryNumber >= narrTable->narrEntryLimit) {
        return 1;
    }
    x3_narrEvDecodeSlots(narrTable->narrEntryBase + nextEntryNumber * NARR_EV_ENTRY_SIZE);
    x3_narrEvStartNamedEntry(narrTable);
    x3_narrEvAdvanceEntry(narrTable);
    narrTable->elapsedTicks = 0;
    x3_gNarrEvVisibleLines = 1;
    return 0;
}


/* Returns 0 when text starts with pattern (a line starting with # is skipped), else 1. */
s32 x3_narrEvTextStartsWith(const char *text, const char *pattern) {
    s32 patternLength;
    s32 charIndex;

    patternLength = strlen(pattern);
    for (charIndex = 0; charIndex < patternLength; charIndex++) {
        if (text[charIndex] == ' ' || text[charIndex] == '\t') {
            if (text[0] == '#') {
                return 0;
            }
        }
        if (text[charIndex] != pattern[charIndex]) {
            return 1;
        }
    }
    return 0;
}

/* Finds the next line that starts with pattern within limit bytes and returns it, or 0. */
const char *x3_narrEvFindText(const char *text, s32 limit, const char *pattern) {
    s32 scanCount;

    scanCount = 0;
    do {
        while (*text != *pattern) {
            scanCount++;
            text++;
            if (scanCount >= limit) {
                return 0;
            }
        }
        if (x3_narrEvTextStartsWith(text, pattern) == 0) {
            return text;
        }
        scanCount++;
        text++;
    } while (scanCount < limit);
    return 0;
}

/* Returns the start of the line after the CR LF that ends text. */
const char *x3_narrEvSkipLine(const char *text) {
    while (*text != 13 || text[1] != 10) {
        text++;
    }
    return text + 2;
}

s32 sscanf(const char *text, const char *format, s32 *value);
int x3_xglFontGetStringWidth(const char *text);

const char x3_gNarrEvStringPool[192] = {
    78,  85, 76,  76,  0,   0,  0,   0,   99, 97, 110, 39,  116, 32,  102, 105, 110, 100, 32, 115, 116, 114, 32, 37,
    115, 10, 0,   0,   0,   0,  0,   0,   35, 77, 65,  88,  67,  85,  84,  32,  37,  100, 10, 0,   0,   0,   0,  0,
    35,  77, 69,  83,  70,  73, 76,  69,  32, 37, 115, 10,  0,   0,   0,   0,   35,  77,  69, 83,  83,  65,  71, 69,
    32,  37, 100, 10,  0,   0,  0,   0,   35, 67, 85,  84,  32,  37,  100, 10,  0,   0,   0,  0,   0,   0,   0,  0,
    35,  65, 68,  88,  32,  37, 115, 10,  0,  0,  0,   0,   0,   0,   0,   0,   35,  73,  77, 71,  95,  82,  69, 65,
    68,  32, 37,  100, 32,  37, 115, 10,  0,  0,  0,   0,   0,   0,   0,   0,   35,  73,  77, 71,  95,  70,  82, 65,
    77,  69, 32,  37,  100, 32, 37,  100, 32, 37, 100, 32,  37,  100, 32,  37,  100, 10,  0,  0,   0,   0,   0,  0,
    35,  73, 77,  71,  95,  65, 78,  73,  77, 32, 37,  100, 32,  37,  100, 10,  0,   0,   0,  0,   0,   0,   0,  0};

/* Appends the script text entry at text to dest: each CR LF line becomes a width-centred header block followed by its
 * text; FRAME:n$ commands are printed and skipped. */
void x3_narrEvCopyEntryText(char *entryText, char *text) {
    char *lineBuffer;
    char lineHeader[4];
    s32 frameNumber;
    s32 lineWidth;
    char currentChar;
    char nextChar;

    x3_xglFontGetStringWidth("$bg0;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;$xx6,1;$alpha0,2,0,2,0,0x80;$shadow+1,+1,01000000;");
    *entryText = x3_gNarrEvEmptyString[0];
    lineBuffer = &SEF_SCRATCHPAD(char, 0x0);
    while (*text != 0 && *text != '#') {
        if (*text == 'F' && text[1] == 'R' && text[2] == 'A' && text[3] == 'M' && text[4] == 'E') {
            sscanf(text, "FRAME:%d$", &frameNumber);
            printf("frame %d\n", frameNumber);
            if (*text != '$') {
                do {
                    text++;
                } while (*text != '$');
                text++;
            } else {
                text++;
            }
        } else {
            currentChar = *text;
            if (currentChar == '\r' && text[1] == '\n') {
                nextChar = text[1];
                *lineBuffer = 0;
                lineBuffer = &SEF_SCRATCHPAD(char, 0x0);
                text += 2;
                lineWidth = x3_xglFontGetStringWidth(lineBuffer);
                if (lineWidth >= 501) {
                    lineWidth = 500;
                }
                lineHeader[0] = 1;
                lineHeader[2] = currentChar;
                lineHeader[3] = nextChar;
                lineHeader[1] = ~(lineWidth / 2);
                strcat(entryText, lineHeader);
                strcat(entryText, lineBuffer);
            } else {
                *lineBuffer++ = *text;
                text++;
            }
        }
    }
}

extern char *x3_gNarrEvMessageFormat;

typedef struct NarrEvLoad {
    unsigned char unmodeled_00[16]; /* 0..15 */
    char *fileBuffer;               /* +16 */
    unsigned char unmodeled_14[64]; /* 20..83 */
    s32 loadedEntryCount;           /* +84 */
    char *entryTextBlock;           /* +88 */
} NarrEvLoad;

/* Reads the script file, counts its entries and builds one 0x7EC-byte text block per entry (narrEvCopyEntryText). */
s32 x3_narrEvLoadEntryText(s32 fileHandle, char *fileBuffer, NarrEvLoad *narrLoad) {
    char *cursor;
    s32 fileBytes;
    s32 entriesFound;
    s32 entryNumber;

    fileBytes = x3_xglCdReadFile(fileHandle, (s32)fileBuffer, 0, 0);
    cursor = fileBuffer;
    narrLoad->loadedEntryCount = 0;
    narrLoad->fileBuffer = cursor;
    entriesFound = 0;
    while ((cursor = ((char *(*)(char *text, s32 remaining, s32 limit))x3_narrEvFindText)(
                cursor, fileBytes - (cursor - fileBuffer), x3_gNarrEvMessageFormat)) != 0) {
        cursor = x3_narrEvSkipLine(cursor);
        entriesFound++;
    }
    if (entriesFound == 0) {
        return 0;
    }
    narrLoad->loadedEntryCount = entriesFound;
    {
        s32 *loadedCountPtr = &narrLoad->loadedEntryCount;

        narrLoad->entryTextBlock = (char *)x3_poolBlockAlloc(*loadedCountPtr * 2028);
    }
    if (narrLoad->entryTextBlock == 0) {
        x3_assertFailed("pInfo->pMes", "NarrEv.euc.c", 0x37E);
    }
    cursor = fileBuffer;
    entryNumber = 0;
    while ((cursor = ((char *(*)(char *text, s32 remaining, s32 limit))x3_narrEvFindText)(
                cursor, fileBytes - (cursor - fileBuffer), x3_gNarrEvMessageFormat)) != 0) {
        cursor = x3_narrEvSkipLine(cursor);
        x3_narrEvCopyEntryText(narrLoad->entryTextBlock + entryNumber * 2028, cursor);
        entryNumber++;
    }
    return 1;
}

typedef struct NarrHudState {
    s32 time;                         /* +0 */
    unsigned int scriptEntryCount;    /* +4 */
    s32 unk_08;                       /* +8 */
    char *narrEntryBase;              /* +12 */
    unsigned char unmodeled_10[0x48]; /* 16..87 */
    char *textSource;                 /* +88 */
    char *textDest;                   /* +92 */
    s32 scrollTicks;                  /* +96 */
    unsigned char unmodeled_64[8];    /* 100..107 */
    s32 pausedFlag;                   /* +108 */
    void *pendingCall;                /* +112 */
} NarrHudState;

/* The NarrHudState view of the episode table gNarrEvEntryTable (kept apart from the entry-table views). */
#define gNarrHud (*(NarrHudState *)x3_gNarrEvEntryTable)

extern unsigned char x3_gNarrEvEntryTable[];

typedef struct NarrEvLabel9 {
    unsigned char labelBytes[9];
} NarrEvLabel9;

extern char *x3_gNarrEvMactFormat;
extern char *x3_gNarrEvMesfileFormat;
extern char *x3_gNarrEvCutFormat;
extern char *x3_gNarrEvAdxFormat;
extern char *x3_gNarrEvImgReadFormat;
extern char *x3_gNarrEvImgFrameFormat;
extern char *x3_gNarrEvImgAnimFormat;

const u8 x3_gNarrEvEmptyString[] = "";
char *x3_gNarrEvNotFoundFormat = (char *)x3_gNarrEvStringPool + 8;
char *x3_gNarrEvMactFormat = (char *)x3_gNarrEvStringPool + 32;
char *x3_gNarrEvMesfileFormat = (char *)x3_gNarrEvStringPool + 48;
char *x3_gNarrEvMessageFormat = (char *)x3_gNarrEvStringPool + 64;
char *x3_gNarrEvCutFormat = (char *)x3_gNarrEvStringPool + 80;
char *x3_gNarrEvAdxFormat = (char *)x3_gNarrEvStringPool + 96;
char *x3_gNarrEvImgReadFormat = (char *)x3_gNarrEvStringPool + 112;
char *x3_gNarrEvImgFrameFormat = (char *)x3_gNarrEvStringPool + 136;
char *x3_gNarrEvImgAnimFormat = (char *)x3_gNarrEvStringPool + 168;

/* Parses the episode script of the file: the entry count and the per-entry lines (labels, positions, scales and
 * envelope), reading into gNarrEvEntryTable and the entry blocks. Returns 0 when the file is malformed. */
s32 x3_narrEvParseScript(s32 fileHandle, char *fileBuffer) {
    char textBuf[64];
    s32 entryNumber;
    s32 labelSlot;
    s32 positionSlot;
    s32 positionUnk;
    s32 originX;
    s32 originY;
    s32 scaleSource;
    s32 scaleSlot;
    s32 scaleValue;
    const char *cursor;
    const char *matchPos;
    unsigned char *hudRecord;
    s32 fileSize;
    s32 entriesDone;
    s32 recordOffset;
    float fractionDivisor;

    fileSize = x3_xglCdReadFile(fileHandle, fileBuffer, 0, 0);
    if (fileSize == 0) {
        return 0;
    }
    cursor = x3_narrEvFindText(fileBuffer, fileSize, x3_gNarrEvMactFormat);
    if (cursor == 0) {
        x3_assertFailed("0", "NarrEv.euc.c", 927);
    }
    sscanf(cursor, x3_gNarrEvMactFormat, &gNarrHud.scriptEntryCount);
    cursor = x3_narrEvFindText(fileBuffer, fileSize, x3_gNarrEvMesfileFormat);
    if (cursor == 0) {
        return 0;
    }
    sscanf(cursor, x3_gNarrEvMesfileFormat, x3_gNarrEvEntryTable + 20);
    gNarrHud.narrEntryBase = (char *)x3_poolBlockAlloc(gNarrHud.scriptEntryCount * NARR_EV_ENTRY_SIZE);
    if (gNarrHud.narrEntryBase == 0) {
        x3_assertFailed("g_sEpisode.pCut!=NULL", "NarrEv.euc.c", 944);
    }
    entriesDone = 0;
    if (gNarrHud.scriptEntryCount != 0) {
        recordOffset = 0;
        do {
            entriesDone++;
            x3_narrEvResetEnvelopeTable((unsigned char *)gNarrHud.narrEntryBase + recordOffset);
            recordOffset += 0x290;
        } while (entriesDone < gNarrHud.scriptEntryCount);
    }
    cursor = fileBuffer;
    entriesDone = 0;
    if (gNarrHud.scriptEntryCount != 0) {
        do {
            if (!((cursor - fileBuffer) < fileSize)) {
                return 0;
            }
            matchPos = x3_narrEvFindText(cursor, fileSize - (cursor - fileBuffer), x3_gNarrEvCutFormat);
            if (matchPos == 0) {
                return 0;
            }
            sscanf(matchPos, x3_gNarrEvCutFormat, &entryNumber);
            cursor = x3_narrEvSkipLine(matchPos);
            if (!(entryNumber < gNarrHud.scriptEntryCount)) {
                return 0;
            }
            hudRecord = (unsigned char *)gNarrHud.narrEntryBase + entryNumber * NARR_EV_ENTRY_SIZE;
            matchPos = x3_narrEvFindText(cursor, fileSize - (cursor - fileBuffer), x3_gNarrEvAdxFormat);
            if (matchPos == 0) {
                return 0;
            }
            sscanf(matchPos, x3_gNarrEvAdxFormat, hudRecord + 592);
            fractionDivisor = 100.0f;
            cursor = x3_narrEvSkipLine(matchPos);
            /* kept: the HUD record is addressed as bytes; the label, position and scale slots are 144-byte
             * strides with fields at +64..+92, which the struct view would not reproduce in the same codegen. */
            do {
                if (x3_narrEvTextStartsWith(cursor, x3_gNarrEvImgReadFormat) == 0) {
                    memset(textBuf, 0, 64);
                    ((s32 (*)())sscanf)(cursor, x3_gNarrEvImgReadFormat, &labelSlot, textBuf);
                    if (!(labelSlot < 4)) {
                        return 0;
                    }
                    *(NarrEvLabel9 *)(hudRecord + labelSlot * 144 + 92) = *(NarrEvLabel9 *)"mnu/pse/";
                    ((s32 (*)())strcat)(hudRecord + labelSlot * 144 + 92, textBuf);
                    *(s32 *)hudRecord = *(s32 *)hudRecord + 1;
                    cursor = x3_narrEvSkipLine(cursor);
                } else if (x3_narrEvTextStartsWith(cursor, x3_gNarrEvImgFrameFormat) == 0) {
                    ((s32 (*)())sscanf)(cursor, x3_gNarrEvImgFrameFormat, &positionSlot, &positionUnk, &originX, &originY,
                                        &scaleSource);
                    if (!(positionSlot < 4)) {
                        return 0;
                    }
                    *(s32 *)(hudRecord + positionSlot * 144 + 80) = positionUnk;
                    *(float *)(hudRecord + positionSlot * 144 + 64) = (float)originX;
                    *(float *)(hudRecord + positionSlot * 144 + 68) = (float)originY;
                    *(float *)(hudRecord + positionSlot * 144 + 72) =
                        ((float)scaleSource / fractionDivisor) * 512.0f + (float)originX;
                    *(float *)(hudRecord + positionSlot * 144 + 76) =
                        ((float)scaleSource / fractionDivisor) * 448.0f + (float)originY;
                    cursor = x3_narrEvSkipLine(cursor);
                } else if (x3_narrEvTextStartsWith(cursor, x3_gNarrEvImgAnimFormat) == 0) {
                    ((s32 (*)())sscanf)(cursor, x3_gNarrEvImgAnimFormat, &scaleSlot, &scaleValue);
                    if (!(scaleSlot < 4)) {
                        return 0;
                    }
                    *(float *)(hudRecord + scaleSlot * 144 + 84) = 128.0f / (float)scaleValue;
                    cursor = x3_narrEvSkipLine(cursor);
                } else {
                    if (x3_narrEvTextStartsWith(cursor, x3_gNarrEvCutFormat) == 0) {
                        break;
                    }
                    cursor++;
                }
            } while ((cursor - fileBuffer) < fileSize);
            entriesDone++;
        } while (entriesDone < gNarrHud.scriptEntryCount);
    }
    return 1;
}

typedef struct NarrEvEntryTableLocal {
    s32 elapsedTicks; /* 0x00, advanced by narrEvIncrementCounter */
    unsigned char unk_04[4];
    s32 narrEntryCount;           /* 0x08 */
    unsigned char *narrEntryBase; /* 0x0C */
    unsigned char unk_10[0x48];
    unsigned char *entryTextBlock; /* 0x58, stride 0x7EC per entry */
    char *textBuffer;              /* 0x5C */
    s32 timer;                     /* 0x60 */
    unsigned char unk_64[8];
    s32 paused;           /* 0x6C */
    unsigned char *unk70; /* 0x70: image passed to narrEvUploadPicture */
} NarrEvEntryTableLocal;

typedef long long s64;

/* Views of the NarrEv entry table at gNarrEvEntryTable. They stay apart: the field types decide the alias sets. */
#define gNarrEvEntry (*(NarrEvEntryTableLocal *)&x3_gNarrEvEntryTable)

void x3_xglFontFlush(void);

/* Returns the byte `back` positions before textEnd (back 1 is the byte just before it). */
static inline char NarrEvPrevChar(char *textEnd, s32 back) {
    return textEnd[-back];
}

/* Per-frame NarrEv HUD: advances the envelope table, draws the text lines of the current entry (the centred block when
 * gNarrEvVisibleLines is 2 or more), advances the entry timer and sends the scissor GIF packet. */
void x3_narrEvDrawHud(void) {
    char hudText[0x100];
    s32 lineCount;
    s32 textOffset;
    char *textOut;
    unsigned char *textSrc;
    s32 lineX;
    s32 lineY;
    XglPacket *packet;
    u64 depthWide;
    u64 depthMask;

    x3_narrEvEnvelopeTableUpdate(
        (EnvelopeTable *)(gNarrEvEntry.narrEntryBase + gNarrEvEntry.narrEntryCount * NARR_EV_ENTRY_SIZE),
        gNarrEvEntry.elapsedTicks);
    textOffset = gNarrEvEntry.narrEntryCount * NARR_EV_TEXT_STRIDE;
    textSrc = gNarrEvEntry.entryTextBlock;
    textSrc += textOffset;
    memset(gNarrEvEntry.textBuffer, 0, 0x1000);
    textOut = gNarrEvEntry.textBuffer;
    lineCount = 0;
    while (lineCount < x3_gNarrEvVisibleLines) {
        *textOut++ = *textSrc++;
        if (textOut[-1] == 0) {
            break;
        }
        *textOut++ = *textSrc++;
        if (textOut[-1] == 0) {
            break;
        }
        while (textOut[-2] != 0xD || NarrEvPrevChar(textOut, 1) != 0xA) {
            *textOut++ = *textSrc++;
        }
        lineCount++;
    }
    *textOut = 0;
    if (x3_gNarrEvVisibleLines == 1) {
        sprintf(hudText, "%s%s%d;",
                "$bg0;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;$xx6,1;$alpha0,2,0,2,0,0x80;$shadow+1,+1,01000000;",
                "$rubyy2;$xx0,36;$alpha0,1,0,1,0,", (s32)((f32)gNarrEvEntry.timer * 2.1333334f));
        x3_xglFontPrint(0x14, 0x28, 0xFFFFF0, hudText);
        x3_xglFontPrintDirect(gNarrEvEntry.textBuffer);
    } else if (x3_gNarrEvVisibleLines >= 2) {
        textOut -= 2;
        lineY = (s32)((f32)gNarrEvEntry.timer * 2.1333334f);
        lineX = (s32)(224.0f - ((f32)x3_narrEvCountLineEnds(gNarrEvEntry.entryTextBlock +
                                                         gNarrEvEntry.narrEntryCount * NARR_EV_TEXT_STRIDE) *
                                36.0f * 0.5f));
        for (;;) {
            textOut--;
            if (textOut[0] != 0xD) {
                continue;
            }
            if (textOut[1] != 0xA) {
                continue;
            }
            if (textOut[-4] != textOut[0] || textOut[-3] != textOut[1]) {
                textOut[0] = 0;
                break;
            }
        }
        sprintf(hudText, "%s%s%d;",
                "$bg0;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;$xx6,1;$alpha0,2,0,2,0,0x80;$shadow+1,+1,01000000;",
                "$rubyy2;$xx0,36;$alpha0,1,0,1,0,", 0x80);
        x3_xglFontPrint(0x14, lineX, 0xFFFFFF, hudText);
        x3_xglFontPrintDirect(gNarrEvEntry.textBuffer);
        textOut[0] = 0xD;
        sprintf(hudText, "%s%s%d;",
                "$bg0;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;$xx6,1;$alpha0,2,0,2,0,0x80;$shadow+1,+1,01000000;",
                "$rubyy2;$xx0,36;$alpha0,1,0,1,0,", lineY);
        x3_xglFontPrint(0x14, lineX, 0xFFFFF0, hudText);
        x3_xglFontPrintDirect(gNarrEvEntry.textBuffer);
    }
    if (gNarrEvEntry.paused == 0) {
        if (gNarrEvEntry.timer < 0x3C) {
            gNarrEvEntry.timer = gNarrEvEntry.timer + 1;
        } else if (x3_gNarrEvVisibleLines < x3_narrEvCountLineEnds(gNarrEvEntry.entryTextBlock +
                                                             gNarrEvEntry.narrEntryCount * NARR_EV_TEXT_STRIDE)) {
            gNarrEvEntry.timer = 0;
            x3_gNarrEvVisibleLines = x3_gNarrEvVisibleLines + 1;
        }
    }
    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);
    depthWide = ((u64)-1) << 0x28;
    depthMask = depthWide >> 8;
    sceVif1PkOpenDirectHLCode(packet, 0);
    x3_gifStateReset();
    x3_gifStateAddReg(0x3F, 0);
    x3_gifStateAddReg(0x4E, (u64)0x9880 << 0x11);
    x3_gifStateAddReg(8, 5);
    x3_gifStateAddReg(0x47, 0x30000);
    x3_gifStateAddReg(0x42, ((s64)0x40 << 0x20) | 0x64);
    x3_gifStateAddReg(0x4C, gRenderState.display_buffer_base | ((((u64)0xFF000000 << 0x10) | 8) << 0x10));
    x3_gifStateAddReg(6, (u64)0x24020000 | (gRenderState.work_buffer_base << 5) | ((u64)0xC800 << 0x13));
    x3_gifStateAddReg(1, ((s64)0xFE00) << 0x2E);
    x3_gifStateAddReg(0, 0x46);
    x3_gifStateAddReg(4, ((x3_gNarrEvOriginX * 0x10) - 8) | ((u64)((x3_gNarrEvOriginY * 0x10) - 9) << 0x10) | depthMask);
    x3_gifStateAddReg(4,
                   ((x3_gNarrEvOriginX * 0x10) + 0x1FF8) | ((u64)((x3_gNarrEvOriginY * 0x10) + 0x1BF7) << 0x10) | depthMask);
    x3_gifStateFlush();
    sceVif1PkCloseDirectHLCode(packet);
    x3_xglFontFlush();
    if (gNarrEvEntry.unk70 != 0) {
        x3_narrEvUploadPicture(gNarrEvEntry.unk70);
    }
}

typedef struct NarrEvEntryTableOther {
    s32 elapsedTicks;                 /* 0x00, advanced by narrEvIncrementCounter */
    unsigned int scriptEntryCount;    /* 0x04 */
    s32 narrEntryCount;               /* 0x08 */
    unsigned char *narrEntryBase;     /* 0x0C */
    s32 unk_10;                       /* 0x10 */
    unsigned char unmodeled_14[0x44]; /* 0x14..0x57 */
    unsigned char *pCut;              /* 0x58 */
    s32 pszStrWork;                   /* 0x5C */
    unsigned char unmodeled_60[4];    /* 0x60: gNarrEvActionCode[0] */
    s32 pSoundBuf;                    /* 0x64 */
    s32 waitAfterNarration;           /* 0x68 */
    s32 paused;                       /* 0x6C */
    s32 loadedAddr;                   /* 0x70 */
} NarrEvEntryTableOther;

void x3_narrEvLoadFile(s32 *outLoadedAddr, s32 fileHandle);
void x3_narrEvIncrementCounter(NarrEvEntryTable *narrTable);

#define gNarrEvEntryOther (*(NarrEvEntryTableOther *)&x3_gNarrEvEntryTable)

typedef struct NarrEvFileList {
    const char *names[5];
} NarrEvFileList;

typedef struct NarrEvFrameHook {
    unsigned char unmodeled_00[0x44];
    void (*frameCallback)(void);
} NarrEvFrameHook;

extern const NarrEvFileList x3_gNarrEvScriptList;
extern const NarrEvFileList x3_gNarrEvLogoList;
extern const char x3_gNarrEvStrWorkName[];
extern const char x3_gNarrEvPathFormats[];
extern char *x3_gNarrEvScriptPathFormat;
extern char *x3_gNarrEvLogoPathFormat;
extern signed char x3_gVsyncsPerFrame;
void x3_poolBlockWalkReport(void);
void x3_xglRenderLockClear(void);
s32 x3_xglFontLoad(s32, s32);
s32 x3_soundWorkBufferSize(s32);
void x3_soundWorkSource(s32, s32, s32);
s32 x3_soundSlotStatus(s32);
unsigned short x3_xglGetLanguageCode(char *buffer);

/* Plays one NarrEv episode (episode 0..4): loads its script and logo, runs the scripted text and the NarrEv frame hook
 * until the pad button is pressed or the script ends, then frees the buffers. */
void x3_narrEvPlayEpisode(s32 episode) {
    NarrEvFileList episodeFiles;
    unsigned char scriptPath[0x40];
    NarrEvFileList logoFiles;
    unsigned char logoPath[0x20];
    s32 soundWorkSize;
    s32 scriptBuffer;
    s32 scriptDone = 0;
    s32 lineCount;
    unsigned int entryNumber;

    x3_gNarrEvVisibleLines = 1;
    x3_poolBlockWalkReport();
    x3_xglRenderLockClear();
    while (x3_xglCdGetServicePending() != 0) {
        x3_xglSleep();
    }
    x3_xglFontLoad(0, 0);
    x3_gVsyncsPerFrame = 1;
    soundWorkSize = x3_soundWorkBufferSize(12);
    gNarrEvEntryOther.pSoundBuf = x3_poolBlockAlloc(soundWorkSize);
    if (gNarrEvEntryOther.pSoundBuf == 0) {
        x3_assertFailed("g_sEpisode.pSoundBuf", "NarrEv.euc.c", 1241);
    }
    x3_soundWorkSource(0, gNarrEvEntryOther.pSoundBuf, soundWorkSize);
    gNarrEvEntryOther.pszStrWork = x3_poolBlockAlloc(0x1000);
    if (gNarrEvEntryOther.pszStrWork == 0) {
        x3_assertFailed(x3_gNarrEvStrWorkName, "NarrEv.euc.c", 1246);
    }
    while (x3_xglCdGetServicePending() != 0) {
        x3_xglSleep();
    }
    x3_narrEvResetEntryTable(&x3_gNarrEvEntryTable);
    episodeFiles = x3_gNarrEvScriptList;
    scriptBuffer = x3_poolBlockAlloc(0x19000);
    if (x3_narrEvParseScript(episodeFiles.names[episode], scriptBuffer) == 0) {
        x3_assertFailed(x3_gNarrEvPathFormats, "NarrEv.euc.c", 1267);
    }
    x3_xglGetLanguageCode(x3_gNarrEvScriptPathFormat + 8);
    ((void (*)(void *dst, s32 a, const char *name))sprintf)(scriptPath, x3_gNarrEvScriptPathFormat,
                                                            (const char *)&gNarrEvEntryOther.unmodeled_14);
    x3_narrEvLoadEntryText(scriptPath, scriptBuffer, &x3_gNarrEvEntryTable);
    x3_narrEvLoadMatchingSlots(gNarrEvEntryOther.narrEntryBase + gNarrEvEntryOther.narrEntryCount * NARR_EV_ENTRY_SIZE);
    while (x3_xglCdGetServicePending() != 0) {
        x3_xglSleep();
    }
    x3_narrEvDecodeSlots(gNarrEvEntryOther.narrEntryBase + gNarrEvEntryOther.narrEntryCount * NARR_EV_ENTRY_SIZE);
    logoFiles = x3_gNarrEvLogoList;
    x3_xglGetLanguageCode(x3_gNarrEvLogoPathFormat + 8);
    ((void (*)(void *dst, s32 a, const char *name))sprintf)(logoPath, x3_gNarrEvLogoPathFormat, logoFiles.names[episode]);
    x3_narrEvLoadFile(&gNarrEvEntryOther.loadedAddr, (s32)logoPath);
    x3_narrEvStartNamedEntry(&x3_gNarrEvEntryTable);
    x3_narrEvAdvanceEntry(&x3_gNarrEvEntryTable);
    (*(NarrEvFrameHook *)&x3_gRenderStateBlock).frameCallback = x3_narrEvDrawHud;
    if (((*(PadRecord *)&x3_PadData).pressed & 0x40) == 0) {
        do {
            x3_narrEvIncrementCounter(&x3_gNarrEvEntryTable);
            if (x3_soundSlotStatus(0) == 5) {
                gNarrEvEntryOther.waitAfterNarration += 1;
            }
            if ((*(PadRecord *)&x3_PadData).pressed & 0x20) {
                lineCount = x3_narrEvCountLineEnds(gNarrEvEntryOther.pCut +
                                                gNarrEvEntryOther.narrEntryCount * NARR_EV_TEXT_STRIDE);
                if (x3_gNarrEvVisibleLines < lineCount) {
                    x3_gNarrEvVisibleLines = lineCount;
                } else {
                    gNarrEvEntryOther.waitAfterNarration = 30;
                }
            }
            if (x3_xglCdServiceIfPending() == 0 && gNarrEvEntryOther.waitAfterNarration >= 30 &&
                x3_gNarrEvVisibleLines >= x3_narrEvCountLineEnds(gNarrEvEntryOther.pCut +
                                                           gNarrEvEntryOther.narrEntryCount * NARR_EV_TEXT_STRIDE)) {
                scriptDone = x3_narrEvAdvanceWhenIdle(&x3_gNarrEvEntryTable);
                x3_gNarrEvVisibleLines = 1;
                gNarrEvEntryOther.waitAfterNarration = 0;
            }
            if (scriptDone != 0) {
                break;
            }
            ((void (*)(void))x3_xglSleep)();
        } while (((*(PadRecord *)&x3_PadData).pressed & 0x40) == 0);
    }
    (*(NarrEvFrameHook *)&x3_gRenderStateBlock).frameCallback = 0;
    x3_soundSlotStop(0);
    entryNumber = 0;
    while (entryNumber < gNarrEvEntryOther.scriptEntryCount) {
        x3_narrEvReleaseSlots((NarrEvState *)(gNarrEvEntryOther.narrEntryBase + entryNumber * NARR_EV_ENTRY_SIZE));
        entryNumber++;
    }
    x3_poolBlockFree(gNarrEvEntryOther.unk_10);
    x3_poolBlockFree((s32)gNarrEvEntryOther.pCut);
    x3_poolBlockFree((s32)gNarrEvEntryOther.narrEntryBase);
    x3_poolBlockFree(gNarrEvEntryOther.pszStrWork);
    x3_poolBlockFree(gNarrEvEntryOther.pSoundBuf);
    x3_poolBlockFree(gNarrEvEntryOther.loadedAddr);
    x3_poolBlockWalkReport();
    while (x3_xglCdGetServicePending() != 0) {
        x3_xglSleep();
    }
    x3_xglFontLoad(1, 0);
    x3_gVsyncsPerFrame = 1;
}

/* Sleeps until the CD service is no longer pending. */
void x3_xglCdWaitForService(void) {
    while (x3_xglCdGetServicePending() != 0) {
        x3_xglSleep();
    }
}

s32 x3_gNarrEvOriginX = 1792;
s32 x3_gNarrEvOriginY = 1824;
s8 x3_gNarrEvPictureAlpha = -128;
s32 x3_gNarrEvSpriteOffsetX = 0;
s32 x3_gNarrEvSpriteOffsetY = 0;
s32 x3_gNarrEvPictureWidth = 512;
s32 x3_gNarrEvPictureHeight = 448;
s32 x3_gNarrEvTypeCount = 0;
s32 x3_gNarrEvUseAlternateText = 0;
s32 x3_gNarrEvVisibleLines = 1;
u64 x3_gNarrEvPushGifPacket[12] = {
    0, 0x5100000500000000ULL, 0x1000000000000004ULL, 14, 0, 80, 0, 81, 0x1C000000200ULL, 82, 0, 83};
u64 x3_gNarrEvPushDmaTagHead[4] = {0, 0x5100000100000000ULL, 0x800000000007000ULL, 0};
u64 x3_gNarrEvPushDmaTagTail[6] = {0, 0x5100000200000000ULL, 0x1000000000008001ULL, 14, 0, 63};
u64 x3_gNarrEvUploadBitbltPacket[12] = {
    0, 0x5100000500000000ULL, 0x1000000000000004ULL, 14, 0, 80, 0, 81, 0x5A00000088ULL, 82, 0, 83};
u64 x3_gNarrEvUploadDmaTagHead[4] = {0, 0x5100000100000000ULL, 0x800000000007000ULL, 0};
u64 x3_gNarrEvUploadDmaTagTail[6] = {0, 0x5100000200000000ULL, 0x1000000000008001ULL, 14, 0, 63};
u64 x3_gNarrEvSpriteBitbltPacket[12] = {
    0, 0x5100000500000000ULL, 0x1000000000000004ULL, 14, 0, 80, 0, 81, 0x1C000000200ULL, 82, 0, 83};
u64 x3_gNarrEvSpriteDmaTagHead[4] = {0, 0x5100000100000000ULL, 0x800000000007000ULL, 0};
u64 x3_gNarrEvSpriteDmaTagTail[6] = {0, 0x5100000200000000ULL, 0x1000000000008001ULL, 14, 0, 63};
unsigned char x3_gNarrEvReadJob[56] = {0};
unsigned char x3_gNarrEvEntryTable[96] = {0};
s32 x3_gNarrEvActionCode[6] = {0};
u8 x3_gNarrEvTestTextBuffer[256];

const char x3_gNarrEvStrWorkName[24] = "g_sEpisode.pszStrWork";
const char x3_gNarrEvEpisodeOneScriptPath[24] = "mnu/pse/episode1.txt";
const char x3_gNarrEvEpisodeTwoScriptPath[24] = "mnu/pse/episode2.txt";
const char x3_gNarrEvScriptActionPath[24] = "mnu/pse/ep_action.txt";
const char x3_gNarrEvScriptPpPath[24] = "mnu/pse/ep_pp.txt";
const char x3_gNarrEvScriptTestPath[24] = "mnu/pse/test.txt";
const NarrEvFileList x3_gNarrEvScriptList = {
    {x3_gNarrEvEpisodeOneScriptPath, x3_gNarrEvEpisodeTwoScriptPath, x3_gNarrEvScriptActionPath, x3_gNarrEvScriptPpPath,
     x3_gNarrEvScriptTestPath},
};
const char x3_gNarrEvPathFormats[64] = "psEpReadScript(pszEpisode[nEpisode], pWork)\0\0\0\0\0mnu/pse/xx/%s";
const char x3_gNarrEvLogoEpisodeOneFile[16] = "logo_ep1.tm2";
const char x3_gNarrEvLogoEpisodeTwoFile[16] = "logo_ep2.tm2";
const char x3_gNarrEvLogoActName[16] = "logo_act.tm2";
const char x3_gNarrEvLogoPpName[16] = "logo_pp.tm2";
const char x3_gNarrEvLogoTestName[16] = "logo_test.tm2";
const NarrEvFileList x3_gNarrEvLogoList = {
    {x3_gNarrEvLogoEpisodeOneFile, x3_gNarrEvLogoEpisodeTwoFile, x3_gNarrEvLogoActName, x3_gNarrEvLogoPpName, x3_gNarrEvLogoTestName},
};
char *x3_gNarrEvScriptPathFormat = (char *)x3_gNarrEvPathFormats + 48;
char *x3_gNarrEvLogoPathFormat = (char *)x3_gNarrEvPathFormats + 48;
s32 x3_gNarrEvSpareWordA = 0;
s32 x3_gNarrEvSpareWordB = 0;
s32 x3_gNarrEvSpareWordC = 0;
