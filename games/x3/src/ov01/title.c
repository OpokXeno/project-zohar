/*
 * OV01 title screen: loads the title assets, runs the menu with the background movie and returns the overlay and entry
 * to run next.
 */
#include "common.h"
#include "ov01/frame_end_hook.h"
#include "ov01/logo.h"
#include "main/xgl_jpeg.h"
#include "main/pad_data.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "gs.h"
#include "main/xgl_font.h"
#include "main/Packet.h"
#include "main/xgl_render.h"
#include "main/xenoActor.h"
#include "main/moviePlayer.h"
#include "main/xc_decode.h"
#include "main/control_entry.h"
#include "main/sound_driver.h"

/* Title screen constants (proven by the code that uses them). */
/* Full alpha of the menu and of the GS background strip: menuAlpha and the fade level go up to it. */
#define TITLE_ALPHA_MAX 0x80
/* Frames the input stays locked after a cursor move. */
#define TITLE_INPUT_LOCKOUT_FRAMES 4
/* Number of menu rows (gTitleState.rowEntry, gTitleRowY). */
#define TITLE_MENU_ROWS 4
/* Texture coordinate stride of one menu name; the disc row uses the same stride. */
#define TITLE_SLOT_TEXTURE_STRIDE 0x120
/* Size argument of the sceVif1PkAddDataN calls that send gTitleSlotPacket. */
#define TITLE_SLOT_PACKET_SIZE 0x34
/* Quadword count of one background strip upload. */
#define TITLE_STRIP_QWC 0x3800
/* Alignment of the title's file data in memory (rounded up). */
#define TITLE_DATA_ALIGN 64
/* Size of one image region (textures, background, model) and the offset of the PNG work area in it. */
#define TITLE_IMAGE_REGION_SIZE 0xE0000
#define TITLE_PNG_WORK_OFFSET 0x1E0000
/* Light counts: gTitleLightAngles holds the directions and gTitleLightColors the colours (lights[i + directions]). */
#define TITLE_LIGHT_DIRECTION_COUNT 7
#define TITLE_LIGHT_COLOR_COUNT 8
/* Movie index played when the title restarts. */
#define TITLE_MOVIE_RESTART_INDEX 0x31
/* Frames of the title before its sound starts; the frame counter is then saturated at TITLE_FRAMES_DONE. */
#define TITLE_SOUND_START_FRAMES 150
#define TITLE_FRAMES_DONE 0x1000
/* System sound numbers (seVoiceStartDefault): the cursor move and the accept of an entry. */
#define TITLE_SOUND_CURSOR_MOVE 1
#define TITLE_SOUND_ACCEPT 2

void x3_xglFontPrintDirect(const char *text);

void sceVif1PkCnt(void *packet, unsigned int count);
void sceVif1PkRef(void *packet, const void *data, unsigned int qwc, unsigned int a3, unsigned int a4, unsigned int a5);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);

unsigned short x3_xglGetLanguageCode(char *buffer);

void *x3_xglPacketGetCurrent(void);
void sceVif1PkAddDataN(void *packet, const void *data, unsigned int qwc);
extern XglRenderStateBlock x3_gRenderStateBlock;

typedef struct TitleWidthTagPacket {
    unsigned char unmodeled_00[0x30];
    u64 gs_tag; /* +0x30 */
    unsigned char unmodeled_38[0x8];
} TitleWidthTagPacket;
typedef struct TitleFrameTags {
    unsigned char unmodeled_00[0x30];
    u64 gs_tag; /* +0x30 */
    unsigned char unmodeled_38[0x18];
} TitleFrameTags;
extern TitleVifBuffer x3_gTitleSpritePacket;
extern TitleWidthTagPacket x3_gTitleWidthTagPacket;
extern TitleFrameTags x3_gTitleFrameTags;

/* The state of the title screen. */
typedef struct TitleState {
    s32 titlePicture;      /* +0x00: address of the decoded title1.png */
    s32 backgroundPicture; /* +0x04: address of the decoded titlebg.png, passed to titleSendBackground by titleDrawMenu
                            */
    void *textures;        /* +0x08 */
    struct XenoActor *actor; /* +0x0C */
    u8 *model;               /* +0x10 */
    u8 *modelB;              /* +0x14 */
    u8 *modelC;              /* +0x18 */
    u8 *motion;              /* +0x1C */
    s32 cursorRow;           /* +0x20: menu row under the cursor */
    s32 unk_24;              /* +0x24 */
    short fade_level;        /* +0x28 */
    short unk_2A;            /* +0x2A */
    short menuAlpha;         /* +0x2C */
    unsigned char unk_2E;    /* +0x2E */
    unsigned char disc;      /* +0x2F: the disc number */
    unsigned char unmodeled_30[8];
    signed char rowEntry[4]; /* +0x38: entry shown in each menu row, -1 for none */
    unsigned char unmodeled_3C[4];
    float lights[24][4]; /* +0x40 */
} TitleState;

static TitleState gTitleState;
extern u64 x3_gTitleFadeBuffer[];
/* The same fade buffer read as 32-bit words: the fade level in words 16..18. */
#define titleFadeWords ((s32 *)x3_gTitleFadeBuffer)

void x3_xglRenderClearDepth(void);


/* Result of the title's cursor row -2 case: always 0. */
int x3_titleZeroResult(void) {
    return 0;
}

/* Sends the title frame's GS tag buffers: the frame tag, the two sprite tags and the width tag. */
void x3_titleSendFrameTags(void) {
    void *packet;
    TitleFrameTags *frameTagBuffer;
    unsigned int tagBit;

    tagBit = 0x80000;

    packet = x3_xglPacketGetCurrent();
    frameTagBuffer = &x3_gTitleFrameTags;
    frameTagBuffer->gs_tag = 0x24020000 | (x3_gRenderStateBlock.prev_dispfb_base << 5) | (0xE400ULL << 20);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, frameTagBuffer, 20);
    x3_gTitleSpritePacket.gs_tag = x3_gRenderStateBlock.work_buffer_base | tagBit;
    x3_gTitleSpritePacket.ofs_70 = 0x8FF8;
    x3_gTitleSpritePacket.ofs_74 = 0x8DF7;
    sceVif1PkAddDataN(packet, &x3_gTitleSpritePacket, 32);
    x3_gTitleSpritePacket.gs_tag = 0x400C0;
    x3_gTitleSpritePacket.ofs_70 = 32760;
    x3_gTitleSpritePacket.ofs_74 = 32759;
    sceVif1PkAddDataN(packet, &x3_gTitleSpritePacket, 32);
    x3_gTitleWidthTagPacket.gs_tag = x3_gRenderStateBlock.prev_dispfb_base | tagBit;
    sceVif1PkAddDataN(packet, &x3_gTitleWidthTagPacket, 16);
}

/* Per-frame hook of the title loop; empty in this build. */
void x3_titleFrameHookNoOp(void) {}

extern s32 x3_gTitleDirectBlock[];

/* Sends the 0x20-byte direct block gTitleDirectBlock. */
void x3_titleSendDirectBlock(void) {
    void *packet;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0U);
    sceVif1PkAddDataN(packet, &x3_gTitleDirectBlock, 0x20U);
}

extern int x3_gTitleBackgroundPacket[];
extern unsigned char x3_gTitleBackgroundUploadPacket[];

/* Sends the background strips of the title: four 0x3800-quadword uploads from pictureBase, each with its own sprite
 * tag; depth is the z value written in the two corner vertices of every strip sprite. */
void x3_titleSendBackground(XglPacket *packet, s32 pictureBase, s32 depth) {
    int uploadOffset = 0;
    int stripRow;

    x3_gTitleBackgroundPacket[27] = gTitleState.menuAlpha;
    x3_gTitleBackgroundPacket[34] = depth;
    x3_gTitleBackgroundPacket[42] = depth;
    for (stripRow = -0xE0; stripRow < 0xE0; stripRow += 0x70) {
        if (stripRow == 0x70) {
            x3_gTitleBackgroundPacket[27] = TITLE_ALPHA_MAX;
        }
        sceVif1PkRef(packet, x3_gTitleBackgroundUploadPacket, 7, 0, 0, 0);
        sceVif1PkRef(packet, (void *)(pictureBase + uploadOffset), TITLE_STRIP_QWC, 0,
                     VIF_CODE_DIRECTHL | TITLE_STRIP_QWC, 0);
        uploadOffset += 0x38000;
        x3_gTitleBackgroundPacket[33] = stripRow * 16 + 0x7FF7;
        x3_gTitleBackgroundPacket[41] = stripRow * 16 + 0x86F7;
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, x3_gTitleBackgroundPacket, 0x2C);
    }
}

/* Packet name callback of xglFontPrintExtFunc: closes the open direct block, sends the background, then reopens it. */
void x3_titleVifPacketReopen(XglPacket **packetSlot) {
    u32 *openTagWord;
    XglPacket *slotPacket;
    XglPacket *reopenedPacket;

    slotPacket = *packetSlot;
    if (slotPacket->directCode != 0) {
        openTagWord = slotPacket->directState;
        if (openTagWord != 0) {
            sceVif1PkCloseDirectHLCode(slotPacket);
            reopenedPacket = *packetSlot;
            if (*openTagWord == VIF_CODE_DIRECTHL) {
                reopenedPacket->write_cursor -= 4;
            }
        }
    }
    x3_titleSendBackground(*packetSlot, gTitleState.titlePicture, -1);
    sceVif1PkOpenDirectHLCode(*packetSlot, 0);
}

extern u32 x3_gTitleMenuPacket[];
/* The sprite packet of the title's menu entries (0xD0 bytes). */
typedef struct TitleSlotPacket {
    u32 unmodeled_00[24];
    u64 tex0; /* +0x60 */
    u32 unmodeled_68[9];
    s32 alpha; /* +0x8C */
    u32 unmodeled_90;
    s32 v0; /* +0x94 */
    u32 unmodeled_98[2];
    s32 x0; /* +0xA0 */
    s32 y0; /* +0xA4 */
    u32 unmodeled_A8[2];
    s32 u1; /* +0xB0 */
    s32 v1; /* +0xB4 */
    u32 unmodeled_B8[2];
    s32 x1; /* +0xC0 */
    s32 y1; /* +0xC4 */
    u32 unmodeled_C8[2];
} TitleSlotPacket;
extern TitleSlotPacket x3_gTitleSlotPacket;
extern u64 x3_gTitleFadePacket[];
extern u16 x3_gTitleRowY[];
void x3_xglPacketTextureTrans(void *textures);
void x3_xglFontPrintExtFunc(int priority, void (*function)(XglPacket **packetSlot), int argument);

/* Draws the title menu: the menu packet, one entry sprite per menu row, the disc sprite, the background and the fade
 * packet when fading. */
void x3_titleDrawMenu(void) {
    XglPacket *packet;
    int rowIndex;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, x3_gTitleMenuPacket, 0xB4);
    x3_xglPacketTextureTrans(gTitleState.textures);
    x3_gTitleSlotPacket.u1 = 0x8C0;
    x3_gTitleSlotPacket.alpha = gTitleState.menuAlpha;
    for (rowIndex = 0; rowIndex < TITLE_MENU_ROWS; rowIndex++) {
        int posX;
        int posY;
        int width;
        int height;
        int u;
        int y;

        y = x3_gTitleRowY[rowIndex];
        x3_gTitleSlotPacket.tex0 = 0x2007618669343800;
        height = 0x11;
        u = 0x700;
        posX = 0xB7;
        posY = y + 1;
        width = 0x8D;
        if (gTitleState.cursorRow != rowIndex) {
            x3_gTitleSlotPacket.tex0 = 0x2007630669343800;
            posY = y + 4;
            u = 0x810;
            posX = 0xCF;
            width = 0x5D;
            height = 0xB;
        }
        if (gTitleState.rowEntry[rowIndex] != -1) {
            int xPos = posX * 16 + 0x6FF8;
            int yPos = posY * 16 + 0x71F7;

            x3_gTitleSlotPacket.v1 = u + 0x110;
            x3_gTitleSlotPacket.x1 = xPos + width * 16;
            x3_gTitleSlotPacket.y1 = yPos + height * 16;
            x3_gTitleSlotPacket.v0 = u;
            x3_gTitleSlotPacket.x0 = xPos;
            x3_gTitleSlotPacket.y0 = yPos;
            sceVif1PkCnt(packet, 0);
            sceVif1PkAddDataN(packet, &x3_gTitleSlotPacket, TITLE_SLOT_PACKET_SIZE);
        }
    }
    x3_gTitleSlotPacket.u1 = 0x780;
    x3_gTitleSlotPacket.tex0 = 0x2007610669343800;
    for (rowIndex = 0; rowIndex < 5; rowIndex++) {
        int posX;
        int posY;
        int width;
        int height;
        int slotIndex;

        posX = 0xC3;
        posY = x3_gTitleRowY[rowIndex];
        width = 0x78;
        height = 0x12;
        if (gTitleState.cursorRow != rowIndex) {
            posX = 0xD7;
            width = 0x50;
            posY += 3;
            height = 0xC;
        }
        if (rowIndex == 4) {
            break;
        }
        slotIndex = gTitleState.rowEntry[rowIndex];
        if (slotIndex != -1) {
            int slotOffset = slotIndex * TITLE_SLOT_TEXTURE_STRIDE;
            int xPos = posX * 16 + 0x6FF8;
            int yPos = posY * 16 + 0x71F7;

            x3_gTitleSlotPacket.x1 = xPos + width * 16;
            x3_gTitleSlotPacket.v1 = slotOffset + TITLE_SLOT_TEXTURE_STRIDE;
            x3_gTitleSlotPacket.y1 = yPos + height * 16;
            x3_gTitleSlotPacket.v0 = slotOffset;
            x3_gTitleSlotPacket.x0 = xPos;
            x3_gTitleSlotPacket.y0 = yPos;
            sceVif1PkCnt(packet, 0);
            sceVif1PkAddDataN(packet, &x3_gTitleSlotPacket, TITLE_SLOT_PACKET_SIZE);
        }
    }
    x3_gTitleSlotPacket.x0 = 0x7C28;
    x3_gTitleSlotPacket.y0 = 0x8577;
    x3_gTitleSlotPacket.x1 = 0x83A8;
    x3_gTitleSlotPacket.y1 = 0x8697;
    x3_gTitleSlotPacket.v0 = gTitleState.disc * TITLE_SLOT_TEXTURE_STRIDE + 0x360;
    x3_gTitleSlotPacket.v1 = gTitleState.disc * TITLE_SLOT_TEXTURE_STRIDE + 0x480;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x3_gTitleSlotPacket, TITLE_SLOT_PACKET_SIZE);
    x3_titleSendBackground(packet, gTitleState.backgroundPicture, 0);
    x3_xglFontPrintExtFunc(0, x3_titleVifPacketReopen, 0);
    if (gTitleState.menuAlpha < TITLE_ALPHA_MAX) {
        gTitleState.actor->drawFlags |= ACTOR_STATE_FADING;
        gTitleState.actor->alpha = gTitleState.menuAlpha * 0.0078125f;
    } else {
        gTitleState.actor->drawFlags &= ~ACTOR_STATE_FADING;
        gTitleState.actor->alpha = 1.0f;
    }
    if (gTitleState.fade_level > 0) {
        x3_gTitleFadePacket[6] = 0xE64011800ULL;
        x3_gTitleFadePacket[8] = ((u64)gTitleState.fade_level << 32) | 0x64;
        sceVif1PkAddDataN(packet, x3_gTitleFadePacket, 0x28);
    }
}

#define TITLE_FADE_MAX 0x80

/* Title fade: steps the fade level down to zero, sends the fade packet on each pass, then draws the frame. */
void x3_titleFadeTransition(int fadeMode) {
    void *packet;
    int fullLevel;

    gTitleState.fade_level = TITLE_FADE_MAX;
    if (fadeMode < 0) {
        gTitleState.fade_level = 1;
    }
    if (gTitleState.fade_level > 0) {
        do {
            fullLevel = TITLE_FADE_MAX;
            packet = x3_xglPacketGetCurrent();
            if (fadeMode == 0) {
                gTitleState.fade_level -= 16;
            } else {
                gTitleState.fade_level -= 4;
            }
            if (gTitleState.fade_level < 0) {
                gTitleState.fade_level = 0;
            }
            x3_gTitleFadeBuffer[6] = 0x24120000 | (x3_gRenderStateBlock.work_buffer_base << 5) | (0xC800ULL << 19);
            if (fadeMode == 0) {
                titleFadeWords[18] = gTitleState.fade_level;
                titleFadeWords[17] = gTitleState.fade_level;
                titleFadeWords[16] = gTitleState.fade_level;
            } else {
                int progress = fullLevel - gTitleState.fade_level;
                int scaledProgress = progress * 3;

                titleFadeWords[18] = gTitleState.fade_level;
                titleFadeWords[16] = fullLevel - progress * 2;
                if (titleFadeWords[16] < 0) {
                    titleFadeWords[16] = 0;
                }
                titleFadeWords[17] = fullLevel - scaledProgress / 2;
                if (titleFadeWords[17] < 0) {
                    titleFadeWords[17] = 0;
                }
            }
            sceVif1PkCnt(packet, 0);
            sceVif1PkAddDataN(packet, x3_gTitleFadeBuffer, 0x24);
            x3_xglSleep();
            if (gTitleState.fade_level == 0) {
                sceVif1PkCnt(packet, 0);
                sceVif1PkAddDataN(packet, x3_gTitleFadeBuffer, 0x24);
                x3_xglSleep();
            }
        } while (gTitleState.fade_level > 0);
    }
    x3_titleSendFrameTags();
    x3_xglSleep();
}

extern unsigned char gMovieSuccessorTable[];
/* The file name of the title movie ("titlebg1.sfd"): gTitleMovieName holds a pointer to it, and the digit of the clip
 * number is the byte at +0x07. */
typedef struct TitleMovieName {
    unsigned char unmodeled_00[0x07];
    s8 clipDigit; /* +0x07 */
} TitleMovieName;
/* gTitleMovieName: the pointer to the movie file name, the string of successor clips ("231312") and one more word. */
typedef struct TitleMovie {
    TitleMovieName *name;
    s32 unk04;
    char unk08[8];
} TitleMovie;
extern TitleMovie x3_gTitleMovieName;

void x3_moviePlayerStartFile(s32 movie, TitleMovieName *name);

/* Starts the title movie: clip digit '1' (0x31) when restarting, otherwise the successor digit from
 * gMovieSuccessorTable, picked by xglSRand() & 1. */
void x3_titleAdvanceMovie(s32 movie, s32 restartClip) {
    if (restartClip != 0) {
        x3_gTitleMovieName.name->clipDigit = TITLE_MOVIE_RESTART_INDEX;
    } else {
        x3_gTitleMovieName.name->clipDigit =
            gMovieSuccessorTable[(x3_gTitleMovieName.name->clipDigit * 2) + (x3_xglSRand() & 1)];
    }
    x3_moviePlayerStartFile(movie, x3_gTitleMovieName.name);
}

/* The two vectors Title clears, as unions: an alias-0 store keeps the resource stores behind them, and a pointer to a
 * member of XenoActor would be computed first. */
typedef struct TitleActorAxes {
    unsigned char unmodeled_000[0x20];
    DoublewordVector4 position; /* +0x20: XenoActor.position */
    unsigned char unmodeled_030[0x20];
    DoublewordVector4 rotation; /* +0x50: XenoActor.rotation */
} TitleActorAxes;

typedef struct PngContext {
    u8 *fileData;
    void *pixels;
    u8 unmodeled_08[0x58];
} PngContext;

void pngContextInit(PngContext *context, void *workBuffer);
void pngContextReadInfo(PngContext *context);
void pngContextReadImage(PngContext *context, void *pixels);
extern unsigned char x3_gGameLoopRuntimeStorage[];
extern const char x3_gTitleFontModeText[];
extern char *x3_gTitleTexturePath;
extern char *x3_gTitleMenuTexturePath;
extern char *x3_gTitleBackgroundPath;
extern char *x3_gTitleModelPath;
extern char *x3_gTitleMotionPath;
extern float x3_gTitleLightAngles[TITLE_LIGHT_DIRECTION_COUNT][2];
extern Vector4 x3_gTitleLightColors[TITLE_LIGHT_COLOR_COUNT];
extern Vector4 x3_gTitleLightDirection;
extern short x3_gGameBootMode;
void x3_xglPadSetDefaults(void);
void x3_xglRenderGlobalFadeReset(void);
void x3_slotReleaseFixedSlots(void);
s32 x3_soundEffectReturnSet(s32 volume);
int x3_xglCdDiskCheck(void);
int x3_xglCdServiceIfPending(void);
int x3_xglCdGetFileSize(const char *path);
void x3_soundWorkSource(s32 soundSlot, s32 packetData, s32 packetSize);
unsigned char *x3_XenoActorPoolInitDefault(void);
struct XenoActor *x3_XenoActorAlloc(void);
int x3_XenoActorRebuildBuffers(struct XenoActor *actor);
void x3_XenoActorSetMode(struct XenoActor *actor, int mode);
void x3_xglMatrixStackUnit(void);
void x3_xglMatrixStackRotX(float angle);
void x3_xglMatrixStackRotY(float angle);
void x3_xglMatrixStackSave(float matrix[4][4]);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, Vector4 *source);
void x3_pxySetFieldMode(int enabled);
void x3_moviePlayerSetDimensions(int width, int height);
s32 x3_moviePlayerSetupObject(MoviePlayerRecord *player, s32 movieWorkAreaBase, int unused);
s32 x3_moviePlayerReleaseHandle(MoviePlayerRecord *player);
void x3_soundSlotStop(int soundSlotNumber);
void x3_soundSlotStartNumbered(int soundSlotNumber, const char *fileNumber);
int x3_soundSlotSetVolume(int soundSlotNumber, int level, int rampStep);
void x3_pxyModelRenderStateLoadLight(void *light);
void x3_pxyEnableFlag800000(void);
void x3_nmlModelSetFlagBit80000(void);
void x3_pxyEnableFlag8(void);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
int x3_saveScreenRun(int mode);

/* The result of Title: the overlay in the top byte, the entry address in the low 24 bits (control_entry.c). */
#define TITLE_ENTRY(overlay, entry) ((unsigned int)(entry) + ((overlay) << 24))

void x3_Game(void);
void x3_dataModeRun(void);

/* .data: the initialized data of this file, in address order (all of it before Title, whose literals follow the
   resource paths). */
TitleVifPiece x3_gTitleVifPiece = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51,
     0x01, 0x80, 0x00, 0x00, 0x00, 0x40, 0x23, 0x50, 0xEE, 0x51, 0x05, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x47, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    {0, 0, 0, 128},
    {0xF8, 0x6F, 0x00, 0x00, 0xF7, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0xF8, 0x8F, 0x00, 0x00, 0xF7, 0x8D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0xC8, 0x09, 0x21, 0x63, 0x70, 0xBA, 0x25, 0x02, 0x00, 0x0C, 0xAA, 0x04, 0xE0, 0x19, 0x24, 0x02,
     0x58, 0xE9, 0x20, 0x02, 0x50, 0xBA, 0x25, 0x02, 0x90, 0x8B, 0x25, 0x02, 0xB0, 0x51, 0x27, 0x02,
     0x98, 0x70, 0x28, 0x02, 0xD8, 0xB2, 0x2A, 0x02, 0x50, 0xB9, 0x2A, 0x02, 0x08, 0xA6, 0x28, 0x02,
     0xF0, 0x10, 0x1D, 0x02, 0x10, 0x0D, 0xA8, 0x63, 0x00, 0x10, 0xA8, 0x63, 0xE8, 0xD0, 0xA8, 0x63}};

TitleFrameTags x3_gTitleFrameTags = {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                   0x04, 0x00, 0x00, 0x50, 0x03, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
                                   0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x10, 0x03, 0x00,
                                   0x00, 0x00, 0x00, 0x00, 0x47, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
                                  0x0ULL,
                                  {0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00,
                                   0x00, 0x00, 0x00, 0x00, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};

TitleVifBuffer x3_gTitleSpritePacket = {
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x00, 0x00, 0x50,
     0x01, 0x80, 0x00, 0x00, 0x00, 0x40, 0x8B, 0x60, 0xEE, 0x53, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    0x0ULL,
    {0x4C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x00, 0x00, 0xF8, 0x6F, 0x00, 0x00, 0xF7, 0x71, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
     0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00, 0x1C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
    0x8FF8,
    0x8DF7};

TitleWidthTagPacket x3_gTitleWidthTagPacket = {{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                             0x03, 0x00, 0x00, 0x50, 0x02, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10,
                                             0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                             0x00, 0x00, 0x00, 0x00, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},
                                            0x0ULL,
                                            {0x4C, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}};

s32 x3_gTitleDirectBlock[32] = {0, 0, 0,     1358954503, 32769, 1610825728, 5592350, 0,     196608, 0,     71,
                             0, 0, 0,     0,          0,     28664,      29175,   0,     0,      36856, 29495,
                             0, 0, 28664, 34615,      0,     0,          36856,   36343, 0,      0};

int x3_gTitleBackgroundPacket[44] = {
    0, 0,          0,     1358954506, 32769, -1867825152, 892462830, 5,    0, 0,   63,    0,     196621, 0, 71,
    0, 1677868032, 6,     6,          0,     68,          128,       66,   0, 128, 128,   128,   128,    0, 0,
    0, 0,          28664, 29175,      0,     0,           8192,      1792, 0, 0,   36856, 36343, 0,      0};

unsigned char x3_gTitleBackgroundUploadPacket[112] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x06, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x10, 0x0E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x3C,
    0x08, 0x00, 0x50, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x51,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x70, 0x00, 0x00, 0x00, 0x52, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x53, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x38, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

u32 x3_gTitleMenuPacket[180] = {
    0,     0,          0,  0x5100002C, 2,   0x10000000, 14,  0,   0x30000, 0,     71, 0,     68,  0,   66,  0,
    32788, 0x20264000, 81, 0,          255, 255,        255, 128, 28664,   29175, 0,  0,     255, 255, 255, 128,
    36856, 29175,      0,  0,          255, 255,        255, 128, 28664,   29495, 0,  0,     255, 255, 255, 128,
    36856, 29495,      0,  0,          192, 192,        192, 0,   28664,   30567, 0,  0,     192, 192, 192, 0,
    36856, 30567,      0,  0,          255, 255,        255, 128, 28664,   29495, 0,  32768, 255, 255, 255, 128,
    36856, 29495,      0,  32768,      192, 192,        192, 77,  28664,   31095, 0,  0,     192, 192, 192, 77,
    36856, 31095,      0,  0,          192, 192,        192, 77,  28664,   33015, 0,  0,     192, 192, 192, 77,
    36856, 33015,      0,  0,          255, 255,        255, 128, 28664,   34615, 0,  0,     255, 255, 255, 128,
    36856, 34615,      0,  0,          192, 192,        192, 0,   28664,   33543, 0,  32768, 192, 192, 192, 0,
    36856, 33543,      0,  32768,      255, 255,        255, 128, 28664,   34615, 0,  0,     255, 255, 255, 128,
    36856, 34615,      0,  0,          255, 255,        255, 128, 28664,   36343, 0,  0,     255, 255, 255, 128,
    36856, 36343,      0,  0};

TitleSlotPacket x3_gTitleSlotPacket = {{0, 0, 0, 0x5100000C, 32769, 0xB0AB4000, 0x31EEEEEE, 1333, 0,       0, 63, 0,
                                     5, 0, 8, 0,          96,    0,          20,         0,    0x30000, 0, 71, 0},
                                    0x0ULL,
                                    {6, 0, 68, 128, 66, 0, 128, 128, 128},
                                    128,
                                    0,
                                    0,
                                    {0, 0},
                                    28664,
                                    33271,
                                    {0, 0},
                                    2240,
                                    1152,
                                    {0, 0},
                                    30584,
                                    30327,
                                    {0, 0}};

u16 x3_gTitleRowY[8] = {340, 357, 374, 391, 391, 0, 0, 0};

u64 x3_gTitleFadePacket[20] = {0x0ULL,
                            0x5100000800000000ULL,
                            0x70AB400000008001ULL,
                            0x5353E6EULL,
                            0x31001ULL,
                            0x47ULL,
                            0x0ULL,
                            0x6ULL,
                            0x0ULL,
                            0x42ULL,
                            0x0ULL,
                            0x0ULL,
                            0x71F700006FF8ULL,
                            0x0ULL,
                            0xE0000001000ULL,
                            0x0ULL,
                            0x8DF700008FF8ULL,
                            0x0ULL,
                            0x0ULL,
                            0x0ULL};

u64 x3_gTitleFadeBuffer[18] = {0x0ULL,
                            0x5000000800000000ULL,
                            0x708B400000008001ULL,
                            0x535316EULL,
                            0x30000ULL,
                            0x47ULL,
                            0x0ULL,
                            0x6ULL,
                            0x8000000080ULL,
                            0x8000000080ULL,
                            0x0ULL,
                            0x0ULL,
                            0x71F700006FF8ULL,
                            0x0ULL,
                            0x1C0000002000ULL,
                            0x0ULL,
                            0x8DF700008FF8ULL,
                            0x0ULL};

TitleMovie x3_gTitleMovieName = {(TitleMovieName *)"titlebg1.sfd", 0, "231312"};

/* The text Title prints first to reset the font mode. */
const char x3_gTitleFontModeText[] = "$init;";

/* The title resources; the "xx" of the texture paths is replaced by the language code. */
char *x3_gTitleTexturePath = "mnu\\xx\\title1.png";
char *x3_gTitleMenuTexturePath = "mnu\\xx\\titleobj.xtx";
char *x3_gTitleBackgroundPath = "mnu\\titlebg.png";
char *x3_gTitleModelPath = "mdl\\obj\\E3obj288.chr";
char *x3_gTitleMotionPath = "mnu\\obj288.xap";

float x3_gTitleLightAngles[7][2] = {{5.82561588f, 5.38277721f},
                                 {2.35619402f, 1.36335599f},
                                 {0.359865993f, 3.87982798f},
                                 {0.0f, 0.0f},
                                 {0.0f, 0.0f},
                                 {0.0f, 0.0f},
                                 {1.57079601f, 0.0f}};

Vector4 x3_gTitleLightColors[8] = {{0.800000012f, 0.800000012f, 0.800000012f, 0.0f},
                                {0.5f, 0.5f, 0.5f, 0.0f},
                                {0.5f, 0.5f, 0.5f, 0.0f},
                                {0.0f, 0.0f, 0.0f, 0.0f},
                                {0.0f, 0.0f, 0.0f, 0.0f},
                                {0.0f, 0.0f, 0.0f, 0.0f},
                                {0.25f, 0.25f, 0.25f, 0.0f},
                                {0.25f, 0.25f, 0.25f, 0.0f}};

Vector4 x3_gTitleLightDirection = {0.0f, 0.0f, 1.0f, 1.0f};

/* The title screen: loads the title data, runs the menu loop until an entry is accepted, then returns the next overlay
 * entry: overlay in the top byte, function address in the low 24 bits; 0 restarts the title and an overlay of 1 is
 * skipped by the dispatcher. */
unsigned int x3_Title(void) {
    MoviePlayerRecord movie;
    int save_found[3];
    McSlotState mcStatus[4];
    McRequestParam directoryRequest;
    McRequestParam *directoryRequestPtr;
    CameraTravel *travel;
    struct XenoActor *actor;
    TitleActorAxes *axes;
    int fileSize;
    int inputLockout;
    int moveDir;
    int padRepeat;
    int nextRow;
    int frames;
    int i;
    int disc;

    frames = 0;
    memset(x3_gGameLoopRuntimeStorage, 0, 0x200);
    x3_xglPadSetDefaults();
    x3_xglRenderGlobalFadeReset();
    x3_slotReleaseFixedSlots();
    x3_xglRenderClearDepth();
    x3_soundEffectReturnSet(0x3265);
    x3_xglFontPrintDirect(x3_gTitleFontModeText);
    x3_titleSendFrameTags();
    do {
        mcStatus[0].value = x3_xglMcMain();
    } while (mcStatus[0].pair.slot0 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot0 == LOGO_MC_STATUS_ERROR ||
             mcStatus[0].pair.slot1 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot1 == LOGO_MC_STATUS_ERROR);
    directoryRequestPtr = &directoryRequest;
    directoryRequest.file = -1;
    directoryRequest.directoryBuffer = x3_gMcDirectoryBuffer;
    x3_xglMcRequest(0, 2, directoryRequestPtr, &save_found[0]);
    x3_xglMcRequest(1, 2, directoryRequestPtr, &save_found[1]);
    save_found[2] = -1;
    x3_xglFontLoad(1, 0);
    for (;;) {
        disc = x3_xglCdDiskCheck();
        if (disc == 1 || disc == 2) {
            gTitleState.disc = disc;
            break;
        }
    }
    while (x3_xglCdServiceIfPending() != 0) {
    }
    x3_xglGetLanguageCode(x3_gTitleTexturePath + 4);
    x3_xglGetLanguageCode(x3_gTitleMenuTexturePath + 4);
    gTitleState.textures = (void *)0xE00000;
    fileSize = x3_xglCdGetFileSize(x3_gTitleMenuTexturePath);
    x3_xglCdReadFile(x3_gTitleMenuTexturePath, gTitleState.textures, 0, 0);
    gTitleState.titlePicture = (s32)gTitleState.textures + ((fileSize + (TITLE_DATA_ALIGN - 1)) & -TITLE_DATA_ALIGN);
    if (x3_xglCdGetFileSize(x3_gTitleTexturePath) > 0) {
        PngContext pngContext;
        s32 texBase = gTitleState.titlePicture;
        s32 pngWork = texBase + TITLE_PNG_WORK_OFFSET;

        pngContext.fileData = (u8 *)(texBase + TITLE_IMAGE_REGION_SIZE);
        pngContext.pixels = (void *)texBase;
        x3_xglCdReadFile(x3_gTitleTexturePath, pngContext.fileData, 0, 0);
        pngContextInit(&pngContext, (void *)pngWork);
        pngContextReadInfo(&pngContext);
        pngContextReadImage(&pngContext, (void *)gTitleState.titlePicture);
    }
    gTitleState.backgroundPicture = gTitleState.titlePicture + TITLE_IMAGE_REGION_SIZE;
    if (x3_xglCdGetFileSize(x3_gTitleBackgroundPath) > 0) {
        PngContext pngContext;
        s32 backgroundBase = gTitleState.backgroundPicture;
        s32 pngWork = backgroundBase + TITLE_PNG_WORK_OFFSET;

        pngContext.fileData = (u8 *)(backgroundBase + TITLE_IMAGE_REGION_SIZE);
        pngContext.pixels = (void *)backgroundBase;
        x3_xglCdReadFile(x3_gTitleBackgroundPath, pngContext.fileData, 0, 0);
        pngContextInit(&pngContext, (void *)pngWork);
        pngContextReadInfo(&pngContext);
        pngContextReadImage(&pngContext, (void *)gTitleState.backgroundPicture);
    }
    gTitleState.model = (u8 *)(gTitleState.backgroundPicture + TITLE_IMAGE_REGION_SIZE);
    fileSize = x3_xglCdGetFileSize(x3_gTitleModelPath);
    gTitleState.motion = gTitleState.model + ((fileSize + (TITLE_DATA_ALIGN - 1)) & -TITLE_DATA_ALIGN);
    fileSize = x3_xglCdGetFileSize(x3_gTitleMotionPath);
    x3_soundWorkSource(0, (int)gTitleState.motion + ((fileSize + (TITLE_DATA_ALIGN - 1)) & -TITLE_DATA_ALIGN), 0x80000);
    {
        u8 *modelBase = gTitleState.model;

        x3_xglCdReadFile(x3_gTitleModelPath, modelBase, 0, 0);
        modelBase += 0x40;
        gTitleState.model = modelBase + ((s32 *)modelBase)[0];
        gTitleState.modelB = modelBase + ((s32 *)modelBase)[2];
        gTitleState.modelC = modelBase + ((s32 *)modelBase)[4];
    }
    x3_xglCdReadFile(x3_gTitleMotionPath, gTitleState.motion, 0, 0);
    x3_XenoActorPoolInitDefault();
    actor = x3_XenoActorAlloc();
    gTitleState.actor = actor;
    axes = (TitleActorAxes *)actor;
    axes->position.vector.x = axes->position.vector.y = axes->position.vector.z = 0.0f;
    axes->rotation.vector.x = axes->rotation.vector.y = axes->rotation.vector.z = 0.0f;
    actor->rsrc[0] = gTitleState.model;
    actor->rsrc[1] = gTitleState.modelB;
    actor->rsrc[2] = gTitleState.modelC;
    actor->rsrc[4] = gTitleState.motion;
    x3_XenoActorRebuildBuffers(actor);
    x3_XenoActorSetMode(actor, 0);
    travel = &x3_xglStudioGetCamera2(0)->travel;
    travel->fov = 0.69813174f;
    travel->position.x = -0.13f;
    travel->position.y = -1.3f;
    travel->position.z = 10.0f;
    travel->fov_velocity = 0.0f;
    travel->scale = 0.0f;
    travel->rotation.x = 0.0f;
    travel->rotation.y = 0.0f;
    travel->rotation.z = 0.0f;
    for (i = 0; i < TITLE_LIGHT_DIRECTION_COUNT; i++) {
        Vector4 direction;
        Matrix4 matrix;

        x3_xglMatrixStackUnit();
        x3_xglMatrixStackRotX(x3_gTitleLightAngles[i][0]);
        x3_xglMatrixStackRotY(x3_gTitleLightAngles[i][1]);
        x3_xglMatrixStackSave(matrix);
        x3_xglVectorMulMat(&direction, matrix, &x3_gTitleLightDirection);
        gTitleState.lights[i][0] = direction.x;
        gTitleState.lights[i][1] = direction.y;
        gTitleState.lights[i][2] = direction.z;
    }
    for (i = 0; i < TITLE_LIGHT_COLOR_COUNT; i++) {
        gTitleState.lights[i + TITLE_LIGHT_DIRECTION_COUNT][0] = x3_gTitleLightColors[i].x;
        gTitleState.lights[i + TITLE_LIGHT_DIRECTION_COUNT][1] = x3_gTitleLightColors[i].y;
        gTitleState.lights[i + TITLE_LIGHT_DIRECTION_COUNT][2] = x3_gTitleLightColors[i].z;
    }
    x3_pxySetFieldMode(1);
    do {
        x3_xglSleep();
        mcStatus[0].value = x3_xglMcMain();
    } while (mcStatus[0].pair.slot0 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot0 == LOGO_MC_STATUS_ERROR ||
             mcStatus[0].pair.slot1 == LOGO_MC_STATUS_BUSY || mcStatus[0].pair.slot1 == LOGO_MC_STATUS_ERROR);
    if (save_found[0] > 0 || save_found[1] > 0 || save_found[2] > 0) {
        gTitleState.cursorRow = 1;
    } else {
        gTitleState.cursorRow = 0;
    }
    gTitleState.unk_24 = -1;
    gTitleState.rowEntry[0] = 0;
    gTitleState.rowEntry[1] = 1;
    gTitleState.rowEntry[2] = 2;
    gTitleState.rowEntry[3] = -1;
    inputLockout = TITLE_INPUT_LOCKOUT_FRAMES;
    x3_titleSendFrameTags();
    gTitleState.fade_level = TITLE_FADE_MAX;
    gTitleState.unk_2A = 96;
    gTitleState.menuAlpha = TITLE_ALPHA_MAX;
    gTitleState.unk_2E = 0;
    x3_moviePlayerSetDimensions(512, 448);
    x3_moviePlayerSetupObject(&movie, 0x1400000, 0);
    movie.origin_y = 20;
    movie.volume = 0;
    x3_titleAdvanceMovie((s32)&movie, 1);
    for (;;) {
        if (x3_PadData[0].held & PAD_SQUARE) {
            gTitleState.menuAlpha -= 16;
            if (gTitleState.menuAlpha < 0) {
                gTitleState.menuAlpha = 0;
            }
        } else {
            gTitleState.menuAlpha += 16;
            if (gTitleState.menuAlpha > TITLE_ALPHA_MAX) {
                gTitleState.menuAlpha = TITLE_ALPHA_MAX;
            }
        }
        if (gTitleState.menuAlpha == TITLE_ALPHA_MAX) {
            if (inputLockout > 0) {
                inputLockout--;
            } else if (gTitleState.fade_level == 0 && (x3_PadData[0].pressed & (PAD_START | PAD_CIRCLE)) != 0 &&
                       (x3_PadData[0].held & PAD_SOFT_RESET_HELD) == 0) {
                goto accepted; /* kept: a break here changes the code */
            }
            moveDir = 0;
            padRepeat = x3_PadData[0].directionRepeated;
            if ((padRepeat & PAD_UP) != 0) {
                moveDir = -1;
            }
            if ((padRepeat & PAD_DOWN) != 0) {
                moveDir = 1;
            }
            if (moveDir != 0) {
                nextRow = gTitleState.cursorRow;
                for (;;) {
                    nextRow += moveDir;
                    if (nextRow < 0) {
                        nextRow = 0;
                        break;
                    }
                    if (nextRow >= TITLE_MENU_ROWS) {
                        nextRow = gTitleState.cursorRow;
                        break;
                    }
                    if (gTitleState.rowEntry[nextRow] != -1) {
                        break;
                    }
                }
                if (nextRow != gTitleState.cursorRow) {
                    gTitleState.cursorRow = nextRow;
                    x3_seVoiceStartDefault(TITLE_SOUND_CURSOR_MOVE);
                    if (inputLockout < TITLE_INPUT_LOCKOUT_FRAMES) {
                        inputLockout = TITLE_INPUT_LOCKOUT_FRAMES;
                    }
                }
            }
        }
        if (gTitleState.fade_level > 0) {
            gTitleState.fade_level -= 4;
            if (gTitleState.fade_level < 0) {
                gTitleState.fade_level = 0;
            }
        }
        x3_titleFrameHookNoOp();
        if (frames < TITLE_FRAMES_DONE) {
            frames++;
            if (frames > TITLE_SOUND_START_FRAMES) {
                frames = TITLE_FRAMES_DONE;
                x3_soundSlotStop(0);
                x3_soundSlotStartNumbered(0, "M78");
                x3_soundSlotSetVolume(0, 0, 0);
                x3_soundSlotSetVolume(0, 96, 1);
            }
        }
        if (x3_moviePlayerUpdate(&movie) != 0) {
            x3_titleAdvanceMovie((s32)&movie, 0);
        }
        x3_pxyModelRenderStateLoadLight(gTitleState.lights);
        x3_pxyEnableFlag800000();
        x3_nmlModelSetFlagBit80000();
        x3_pxyEnableFlag8();
        x3_XenoActorDoit();
        x3_XenoActorDisp();
        x3_titleDrawMenu();
        x3_frameEndHook();
        x3_xglSleep();
    }
accepted:
    x3_seVoiceStartDefault(TITLE_SOUND_ACCEPT);
    x3_moviePlayerReleaseHandle(&movie);
    x3_soundWorkSource(0, 0, 0);
    x3_XenoActorPoolInitDefault();
    x3_titleSendFrameTags();
    x3_xglSleep();
    /* Cursor rows -2, -1 and 4 and the entry value 4 cannot be produced by the menu logic; they stay as shipped. */
    switch (gTitleState.cursorRow) {
    case -2: x3_gGameBootMode = -2; return x3_titleZeroResult();
    case -1: return TITLE_ENTRY(1, x3_logoShowSlides);
    case 0:
    case 1:
    case 2:
    case 3:
        switch (i = gTitleState.rowEntry[gTitleState.cursorRow]) {
        case 0:
            x3_titleFadeTransition(0);
            x3_gGameBootMode = 0;
            if (x3_saveScreenRun(2) == 0) {
                return 0;
            }
            x3_titleSendFrameTags();
            x3_titleFadeTransition(0);
            return TITLE_ENTRY(2, x3_Game);
        case 1:
            x3_titleFadeTransition(0);
            x3_gGameBootMode = 1;
            if (x3_saveScreenRun(1) == 0) {
                return 0;
            }
            return TITLE_ENTRY(2, x3_Game);
        case 2:
            x3_titleFadeTransition(0);
            x3_gGameBootMode = 2;
            return TITLE_ENTRY(2, x3_dataModeRun);
        case 4: x3_titleFadeTransition(1); return -1;
        default: return 0;
        }
    case 4:
        x3_titleFadeTransition(-1);
        x3_gGameBootMode = -1;
        return TITLE_ENTRY(2, x3_Game);
    default: return 0;
    }
}

unsigned char x3_gMcDirectoryBuffer[0x2000] = {0};
