/*
 * OV01 logo screen: the device and memory-card checks (with the texts of devchk.txd) and the credit pictures that fade
 * in and out.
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

/* Logo load buffers: the logo text and the credit picture table load at XC_LOAD_BUFFER; the credit JPEG bands decode
   from CREDIT_DECODE_BUFFER, one CREDIT_DECODE_STRIDE apart. */
#define XC_LOAD_BUFFER 0xE00000
#define CREDIT_DECODE_BUFFER 0xF00000
#define CREDIT_DECODE_STRIDE 0x100000

/* Logo pad wait: vsyncs per logo frame. */
#define LOGO_VSYNCS_PER_FRAME 2

/* Memory-card check: a free-space total below LOGO_MC_FREE_KB_WARNING (KB) warns, LOGO_MC_STABLE_POLLS equal polls in a
   row settle the status, and warning_mask has one bit per slot. */
#define LOGO_MC_FREE_KB_WARNING 95
#define LOGO_MC_STABLE_POLLS 9
#define LOGO_WARNING_SLOT0 1
#define LOGO_WARNING_SLOT1 2
/* xglMcRequest kinds: the free space query (result in free_kb) and the directory request (save count, McRequestParam;
   MC_REQ_LIST in src/main/xgl_mc_request.c). */
#define LOGO_MC_REQUEST_FREE_SPACE 1
#define LOGO_MC_REQUEST_LIST 3

/* Escape codes of the devchk.txd texts: \NNN is an octal character code. */
#define OCTAL_BASE 8
#define OCTAL_DIGIT_MASK 7

void x3_xglFontPrintDirect(const char *text);
extern const char x3_gDeviceCheckText[];
const char x3_gDeviceCheckText[8] = "\x19"
                                 "\x01"
                                 "\x0f"
                                 "D\x00"
                                 "\x80"
                                 "";
const char x3_gLogoFontModeText[8] = "\x19"
                                  "";

/* Device check of the logo screen: runs the memory-card query, then prints the device-check text. */
int x3_device_check_sync(void) {
    int memoryCardStatus;

    memoryCardStatus = x3_xglMcMain();
    x3_frameEndHook();
    x3_xglSleep();
    x3_xglFontPrintDirect(x3_gDeviceCheckText);
    return memoryCardStatus;
}

extern unsigned char x3_gVsyncsPerFrame;

/* Waits for the pad setup: runs the device check while PadData[0].setupState is neither 0 nor 0xFF, then returns 1. */
int x3_logoWaitPad(void) {
    /* kept: the one-pass do/while(0) keeps the original's branch layout */
    do {
        x3_gVsyncsPerFrame = LOGO_VSYNCS_PER_FRAME;
        while (x3_PadData[0].setupState != 0xFF && x3_PadData[0].setupState != 0) {
            x3_device_check_sync();
        }
        return 1;
    } while (0);
}

/* Card-check gate of the logo screen: always returns 1 in this build, so the card check always runs. */
int x3_hdd_check(void) {
    return 1;
}

void x3_xglMcReset();

/* Status callback of the directory request: resets the card when the status is non-negative, always returns -1. */
s32 x3_logoMcStatusCheck(s32 memoryCardStatus) {
    if (memoryCardStatus >= 0) {
        x3_xglMcReset();
    }
    return -1;
}

extern const char **x3_gDeviceCheckTexts;
void x3_xglFontPrint(int x, int y, int color, const char *text);

/* Memory-card check of the logo screen: queries both slots for free space and saves, shows the warning for an
 * unformatted or nearly full card, and waits for the pad to dismiss it. */
void x3_mc_check(void) {
    McSlotState screen_state[4];
    int free_kb[2];
    McRequestParam directory_request;
    McRequestParam *directory_request_ptr;
    int save_count[2];
    McSlotState wait_state[4];
    const char *warning;
    const char *capacity_warning;
    int warning_mask;
    int busy;
    int i;

    for (i = 7; i >= 0; i--) {
        screen_state[0].value = x3_device_check_sync();
    }
    free_kb[0] = 0;
    free_kb[1] = 0;
    warning = 0;
    save_count[0] = 0;
    save_count[1] = 0;
    directory_request_ptr = &directory_request;
    /* kept: the do/while(warning) loop keeps the original's branch layout */
    do {
        i = 0;
        x3_xglMcRequest(0, LOGO_MC_REQUEST_FREE_SPACE, 0, &free_kb[0]);
        x3_xglMcRequest(1, LOGO_MC_REQUEST_FREE_SPACE, 0, &free_kb[1]);
        busy = 0;
        directory_request.file = -1;
        directory_request.directoryBuffer = x3_gMcDirectoryBuffer;
        directory_request.unk_08 = 0;
        directory_request.statusCheck = x3_logoMcStatusCheck;
        x3_xglMcRequest(0, LOGO_MC_REQUEST_LIST, directory_request_ptr, &save_count[0]);
        x3_xglMcRequest(1, LOGO_MC_REQUEST_LIST, directory_request_ptr, &save_count[1]);
        /* Nine stable polls in a row. kept: the goto reset and the for(;;) keep the original's block order */
        for (;;) {
            do {
                screen_state[0].value = x3_device_check_sync();
                if (screen_state[0].pair.slot0 == LOGO_MC_STATUS_ERROR ||
                    screen_state[0].pair.slot1 == LOGO_MC_STATUS_ERROR) {
                    busy = 1;
                    i = 0;
                }
                if (screen_state[0].pair.slot0 == LOGO_MC_STATUS_BUSY ||
                    screen_state[0].pair.slot1 == LOGO_MC_STATUS_BUSY) {
                    goto reset;
                }
                i++;
            } while (i < LOGO_MC_STABLE_POLLS);
            break;
        reset:
            i = 0;
        }
        if (busy == 0) {
            capacity_warning = x3_gDeviceCheckTexts[0];
            if (screen_state[0].pair.slot0 != LOGO_MC_STATUS_READY &&
                screen_state[0].pair.slot0 != LOGO_MC_STATUS_UNFORMATTED &&
                screen_state[0].pair.slot1 != LOGO_MC_STATUS_READY &&
                screen_state[0].pair.slot1 != LOGO_MC_STATUS_UNFORMATTED) {
                warning = x3_gDeviceCheckTexts[1];
            } else {
                warning_mask = 0;
                /* kept: the do/while(0) is the break target of the warning-mask checks */
                do {
                    if (screen_state[0].pair.slot0 == LOGO_MC_STATUS_UNFORMATTED ||
                        screen_state[0].pair.slot1 == LOGO_MC_STATUS_UNFORMATTED) {
                        break;
                    }
                    if (screen_state[0].pair.slot0 == LOGO_MC_STATUS_READY) {
                        if (save_count[0] <= 0 && free_kb[0] < LOGO_MC_FREE_KB_WARNING) {
                            warning_mask = LOGO_WARNING_SLOT0;
                        } else {
                            break;
                        }
                    }
                    if (screen_state[0].pair.slot1 == LOGO_MC_STATUS_READY) {
                        if (save_count[1] <= 0 && free_kb[1] < LOGO_MC_FREE_KB_WARNING) {
                            warning_mask = warning_mask | LOGO_WARNING_SLOT1;
                        } else {
                            warning_mask = 0;
                        }
                    }
                } while (0);
                switch (warning_mask) {
                case 0: warning = 0; break;
                case LOGO_WARNING_SLOT0: warning = x3_gDeviceCheckTexts[2]; break;
                case LOGO_WARNING_SLOT1: warning = x3_gDeviceCheckTexts[3]; break;
                case LOGO_WARNING_SLOT0 | LOGO_WARNING_SLOT1: warning = x3_gDeviceCheckTexts[4]; break;
                }
            }
            while (warning != 0) {
                x3_xglFontPrint(16, 64, -1, warning);
                if (capacity_warning != 0) {
                    x3_xglFontPrintDirect(capacity_warning);
                }
                x3_xglFontPrintDirect(x3_gDeviceCheckTexts[5]);
                if (x3_PadData[0].pressed & PAD_CIRCLE) {
                    x3_seVoiceStartDefault(2);
                    warning = 0;
                    break;
                }
                if (x3_PadData[0].pressed & PAD_CROSS) {
                    x3_seVoiceStartDefault(8);
                    do {
                        wait_state[0].value = x3_device_check_sync();
                        x3_xglFontPrint(16, 64, -1, x3_gDeviceCheckTexts[6]);
                        if (x3_PadData[0].pressed & PAD_CROSS) {
                            x3_seVoiceStartDefault(8);
                            break;
                        }
                    } while (screen_state[0].value == wait_state[0].value);
                    break;
                }
                wait_state[0].value = x3_device_check_sync();
                if (screen_state[0].value != wait_state[0].value) {
                    break;
                }
            }
        }
    } while (warning != 0);
    x3_device_check_sync();
}

/* The direct-data packet of one text icon, built in the scratchpad. */
typedef struct ButtonIconPacket {
    u32 giftag[4];   /* 0x00 */
    u64 texflush[2]; /* 0x10: A+D, data unused */
    u64 tex0[2];     /* 0x20: packed TEX0_1 */
    u32 rgbaq[4];    /* 0x30 */
    u32 uv0[4];      /* 0x40 */
    u32 xyz0[4];     /* 0x50 */
    u32 uv1[4];      /* 0x60 */
    u32 xyz1[4];     /* 0x70 */
} ButtonIconPacket;

#define BUTTON_ICON_PACKET ((ButtonIconPacket *)(SCRATCHPAD_BASE + 0x100))
#define BUTTON_ICON_GIFTAG_LO 0x8001       /* NLOOP 1, EOP */
#define BUTTON_ICON_GIFTAG_HI 0x708B4000   /* PRE, PRIM sprite (textured), 7 registers */
#define BUTTON_ICON_GIFTAG_REGS 0x0535316E /* A+D, TEX0_1, RGBAQ, UV, XYZ2, UV, XYZ2 */
#define BUTTON_ICON_TEX0 0x5982E4000ULL
#define BUTTON_ICON_WIDTH 20
#define BUTTON_ICON_HEIGHT 24
/* The upload packet is 7 quadwords; each texture is 0x3C quadwords. */
#define BUTTON_ICON_UPLOAD_QWC 7
#define BUTTON_ICON_TEXTURE_QWC 0x3C

extern u32 x3_gButtonIconTextureA[];
extern u32 x3_gButtonIconTextureB[];
extern u64 x3_gButtonIconUploadPacket[];
void sceVif1PkCnt(void *packet, unsigned int count);
void sceVif1PkRef(void *packet, const void *data, unsigned int qwc, unsigned int a3, unsigned int a4, unsigned int a5);
void sceVif1PkCloseDirectHLCode(XglPacket *packet);
void sceVif1PkOpenDirectHLCode(XglPacket *packet, unsigned int count);
void sceVif1PkAddDirectDataN(XglPacket *packet, const void *data, unsigned int qwc);

/* Font draw callback of the \b escape of the devchk.txd texts: sends one of two 20 x 24 icons (likely button pictures)
 * as a sprite at the font cursor and moves the cursor 20 pixels right. */
void x3_logoButtonIconDraw(FontDrawCursor *cursor, s32 useTextureB) {
    ButtonIconPacket *picture;
    u32 *texture;
    int x0;
    int y0;

    if (cursor->packet->directCode != 0) {
        u32 *state = cursor->packet->directState;
        if (state != 0) {
            sceVif1PkCloseDirectHLCode(cursor->packet);
            if (*state == VIF_CODE_DIRECTHL) {
                cursor->packet->write_cursor -= 4;
            }
        }
    }
    if (useTextureB != 0) {
        texture = x3_gButtonIconTextureB;
    } else {
        texture = x3_gButtonIconTextureA;
    }
    sceVif1PkRef(cursor->packet, x3_gButtonIconUploadPacket, BUTTON_ICON_UPLOAD_QWC, 0, 0, 0);
    sceVif1PkRef(cursor->packet, texture, BUTTON_ICON_TEXTURE_QWC, 0, VIF_CODE_DIRECTHL | BUTTON_ICON_TEXTURE_QWC, 0);
    sceVif1PkCnt(cursor->packet, 0);
    sceVif1PkOpenDirectHLCode(cursor->packet, 0);
    x0 = (((s16)cursor->offset_x + (s16)cursor->x) << 4) - 8;
    y0 = (((s16)cursor->offset_y + (s16)cursor->y) << 4) - 9;
    picture = BUTTON_ICON_PACKET;
    cursor->x += BUTTON_ICON_WIDTH;
    picture->giftag[0] = BUTTON_ICON_GIFTAG_LO;
    picture->giftag[1] = BUTTON_ICON_GIFTAG_HI;
    picture->giftag[2] = BUTTON_ICON_GIFTAG_REGS;
    picture->giftag[3] = 0;
    picture->texflush[1] = GS_TEXFLUSH;
    picture->rgbaq[0] = 0x80;
    picture->rgbaq[1] = 0x80;
    picture->rgbaq[2] = 0x80;
    picture->rgbaq[3] = 0x80;
    picture->tex0[0] = BUTTON_ICON_TEX0;
    picture->uv0[0] = 0;
    picture->uv0[1] = 0;
    picture->xyz0[0] = x0;
    picture->xyz0[1] = y0;
    picture->xyz0[2] = cursor->depth;
    picture->xyz0[3] = 0;
    picture->uv1[0] = BUTTON_ICON_WIDTH << 4;
    picture->uv1[1] = BUTTON_ICON_HEIGHT << 4;
    picture->xyz1[0] = x0 + (BUTTON_ICON_WIDTH << 4);
    picture->xyz1[1] = y0 + (BUTTON_ICON_HEIGHT << 4);
    picture->xyz1[2] = cursor->depth;
    picture->xyz1[3] = 0;
    sceVif1PkAddDirectDataN(cursor->packet, picture, 8);
}

extern s8 x3_gLogoShown;
extern char x3_gDeviceCheckTextPath[];
extern const char x3_gLogoFontModeText[];

void x3_xglRenderClearFrame(void);
void x3_xglRenderClearColor(u32 color);
void x3_xglRenderDispEnvFlagSet(void);
unsigned short x3_xglGetLanguageCode(char *buffer);

/* Logo screen entry: loads the devchk.txd text file, relocates its string table, expands its escape codes, then runs
 * the pad wait, the card check and the credit pictures. */
void x3_LogoFirst(void) {
    u32 *tableEntry;
    u32 *tableEnd;
    u8 *textOut;
    s8 *textIn;
    s16 ch; /* 16-bit character code: the original does its arithmetic in HImode */

    x3_gLogoShown = 1;
    x3_xglRenderClearFrame();
    x3_xglRenderClearColor(0x80000000);
    x3_xglSleep();
    x3_xglRenderDispEnvFlagSet();
    x3_xglGetLanguageCode(x3_gDeviceCheckTextPath + 4);
    x3_gDeviceCheckTexts = (const char **)XC_LOAD_BUFFER;
    x3_xglCdReadFile(x3_gDeviceCheckTextPath, (void *)XC_LOAD_BUFFER, 0, 0);
    tableEnd = (u32 *)x3_gDeviceCheckTexts + 0x400;
    tableEntry = (u32 *)x3_gDeviceCheckTexts;
    while (tableEntry < tableEnd) {
        u32 relocated = *tableEntry + (u32)x3_gDeviceCheckTexts;

        *tableEntry = relocated;
        if (tableEntry == (u32 *)x3_gDeviceCheckTexts) {
            tableEnd = (u32 *)relocated;
        }
        tableEntry++;
    }
    tableEntry = (u32 *)x3_gDeviceCheckTexts;
    while (tableEntry < tableEnd) {
        textIn = (s8 *)*tableEntry;
        textOut = (u8 *)textIn;
        do {
            ch = *textIn++;
            if (ch == '\\') {
                ch = *textIn++;
                if (ch == 'n') {
                    ch = '\n';
                } else if (ch == 'm') {
                    *textOut++ = '9';
                    ch = '5';
                } else if (ch == 'b') {
                    textOut[0] = 0x17;
                    textOut[1] = (u32)x3_logoButtonIconDraw >> 16;
                    textOut[2] = (u32)x3_logoButtonIconDraw >> 8;
                    textOut[3] = (u32)x3_logoButtonIconDraw;
                    textOut[4] = 0;
                    textOut[5] = 0;
                    textOut[6] = 0;
                    textOut += 7;
                    ch = textIn[5] + 0xD0;
                    textIn += 6;
                } else if ((u32)(ch - '0') < OCTAL_BASE) {
                    u32 octal = 0;

                    do {
                        octal = octal * OCTAL_BASE + (ch & OCTAL_DIGIT_MASK);
                        ch = *textIn++;
                    } while ((u32)(ch - '0') < OCTAL_BASE);
                    textIn--;
                    ch = octal + 0x100;
                }
            } else if ((s8)ch < 0) {
                *textOut++ = ch;
                ch = *textIn++;
            }
            *textOut++ = ch;
        } while (ch != 0);
        tableEntry++;
    }
    x3_logoWaitPad();
    if (x3_hdd_check() != 0) {
        x3_mc_check();
    }
    x3_xglFontPrintDirect(x3_gLogoFontModeText);
    x3_logoShowSlides();
}

void *x3_xglPacketGetCurrent(void);
void sceVif1PkAddDataN(void *packet, const void *data, unsigned int qwc);
extern XglRenderStateBlock x3_gRenderStateBlock;

extern u64 x3_gCreditHeaderPacket[];
extern u64 x3_gCreditSpacerPacket[];
extern u64 x3_gCreditFooterPacket[];
extern u8 x3_gCreditFadeColor;

/* Credit pictures: a picture is sent in two halves of CREDIT_HALF_QWC quadwords (CREDIT_HALF_BYTES bytes), so the
   second half is the next element. The fade level goes up to CREDIT_FADE_MAX in steps of CREDIT_FADE_STEP per frame and
   a picture is held for CREDIT_HOLD_FRAMES frames. */
#define CREDIT_FADE_MAX 128
#define CREDIT_HALF_QWC 0x7000
#define CREDIT_HALF_BYTES 0x70000
#define CREDIT_HEADER_BYTES 0x18
#define CREDIT_SPACER_QWC 2
#define CREDIT_FOOTER_QWC 3
#define CREDIT_FADE_STEP 4
#define CREDIT_HOLD_FRAMES 0x3C
/* States of the picture fade in logoShowSlides. */
#define CREDIT_STATE_START 0
#define CREDIT_STATE_FADE_IN 1
#define CREDIT_STATE_HOLD 2
#define CREDIT_STATE_FADE_OUT 3
#define CREDIT_STATE_DONE 4

typedef struct CreditHalf {
    unsigned char quadwords[CREDIT_HALF_BYTES];
} CreditHalf;

/* Credit picture: sends the header and the two halves of the picture, then, when level is below CREDIT_FADE_MAX, a
 * full-screen sprite (colour gCreditFadeColor, alpha 128 - level) that fades it. */
void x3_logoDrawCreditBand(CreditHalf *creditPicture, int level) {
    void *packet;

    packet = x3_xglPacketGetCurrent();
    if (creditPicture != 0) {
        x3_gCreditHeaderPacket[4] = ((u64)x3_gRenderStateBlock.display_buffer_base << 37) | (0x8000ULL << 36);
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, x3_gCreditHeaderPacket, CREDIT_HEADER_BYTES);
        sceVif1PkRef(packet, x3_gCreditSpacerPacket, CREDIT_SPACER_QWC, 0, 0, 0);
        sceVif1PkRef(packet, creditPicture, CREDIT_HALF_QWC, 0, VIF_CODE_DIRECTHL | CREDIT_HALF_QWC, 0);
        sceVif1PkRef(packet, x3_gCreditSpacerPacket, CREDIT_SPACER_QWC, 0, 0, 0);
        sceVif1PkRef(packet, creditPicture + 1, CREDIT_HALF_QWC, 0, VIF_CODE_DIRECTHL | CREDIT_HALF_QWC, 0);
        sceVif1PkRef(packet, x3_gCreditFooterPacket, CREDIT_FOOTER_QWC, 0, 0, 0);
    }
    if (level < CREDIT_FADE_MAX) {
        x3_gTitleVifPiece.fade_words[3] = CREDIT_FADE_MAX - level;
        x3_gTitleVifPiece.fade_words[2] = x3_gCreditFadeColor;
        x3_gTitleVifPiece.fade_words[1] = x3_gCreditFadeColor;
        x3_gTitleVifPiece.fade_words[0] = x3_gCreditFadeColor;
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, &x3_gTitleVifPiece, 28);
    }
}

extern u8 x3_gCharacterFaceTable[];
extern u8 x3_gMenuAtlasBuffer[];
extern u8 x3_gFieldEffectPackage[];
extern u8 x3_gSceneMode0File[];
extern u8 x3_gSystemMessageTable[];
extern u8 x3_gMenuBgFile[];
extern u8 x3_gSkillBgFile[];

void x3_xglRenderClearDepth(void);
void x3_xglCdReadQueueClear(void);
void x3_xcLoadTablesReset(void);


/* File keys of the buffers that logoShowSlides reloads after the credits (the key names the buffer it loads into). */
#define LOGO_LOAD_KEY_FACE_MOTION 0x03100001
#define LOGO_LOAD_KEY_FONT 0x09000001
#define LOGO_LOAD_KEY_SCENE_MODE1 0x04000002
#define LOGO_LOAD_KEY_SCENE_MODE0 0x04000001
#define LOGO_LOAD_KEY_BUFFER_ARENA 0x09000004
#define LOGO_LOAD_KEY_XC_PAYLOAD 0x09010004
#define LOGO_LOAD_KEY_OPTIONAL_BLOCKS 0x09010003

/* Reads mnu\credit.bin, decodes its JPEG pictures and shows each of them with a fade in, a hold and a fade out. */
void x3_logoShowSlides(void) {
    JpegDecodeControl decodeControl;
    XcLoadCommand command;
    u32 *bandTable;
    u32 bandsSize;
    int bandCount;
    u32 imageBase;
    u32 decodeDest;
    int i;
    int creditState;
    int fadeLevel;
    CreditHalf *picture;
    int brightness;
    int alignMask;

    bandTable = (u32 *)XC_LOAD_BUFFER;
    decodeDest = CREDIT_DECODE_BUFFER;
    x3_xglRenderClearDepth();
    x3_xglCdReadFile("mnu\\credit.bin", (void *)XC_LOAD_BUFFER, 0, CD_NOTIFY_DUMMY);

    bandsSize = *bandTable;
    *bandTable = 0;
    bandCount = bandsSize >> 2;
    imageBase = ((bandsSize + 0x43) & ~0x3F) + (u32)bandTable;
    if (bandCount != 0) {
        alignMask = -64;
        i = bandCount;
        do {
            i--;
            memset(&decodeControl, 0, sizeof(decodeControl));
            decodeControl.jpegBytes = (u8 *)(imageBase + ((*bandTable + 0x3F) & alignMask));
            decodeControl.decodedBuffer = (u8 *)decodeDest;
            x3_xglJpegDecode(&decodeControl);
            *bandTable = decodeDest;
            decodeDest += CREDIT_DECODE_STRIDE;
            bandTable++;
        } while (i != 0);
    }

    if (x3_gLogoShown != 0) {
        x3_xglCdReadQueueClear();
        x3_xcLoadTablesReset();
        x3_xcBlockClear(&command);
        command.channel = 2;
        command.key = LOGO_LOAD_KEY_FACE_MOTION;
        command.buffer = x3_gCharacterFaceTable;
        x3_xcLoadFile(&command);
        command.key = LOGO_LOAD_KEY_FONT;
        command.buffer = x3_gMenuAtlasBuffer;
        x3_xcLoadFile(&command);
        command.key = LOGO_LOAD_KEY_SCENE_MODE1;
        command.buffer = x3_gFieldEffectPackage;
        x3_xcLoadFile(&command);
        command.key = LOGO_LOAD_KEY_SCENE_MODE0;
        command.buffer = x3_gSceneMode0File;
        x3_xcLoadFile(&command);
        command.key = LOGO_LOAD_KEY_BUFFER_ARENA;
        command.buffer = x3_gSystemMessageTable;
        x3_xcLoadFile(&command);
        command.key = LOGO_LOAD_KEY_XC_PAYLOAD;
        command.buffer = x3_gMenuBgFile;
        x3_xcLoadFile(&command);
        command.key = LOGO_LOAD_KEY_OPTIONAL_BLOCKS;
        command.buffer = x3_gSkillBgFile;
        x3_xcLoadFile(&command);
    }

    i = 0;
    x3_gCreditFadeColor = 0;
    if (bandCount != 0) {
        do {
            creditState = CREDIT_STATE_START;
            picture = ((CreditHalf **)XC_LOAD_BUFFER)[i];
            fadeLevel = 0;
            do {
                switch (creditState) {
                case CREDIT_STATE_START:
                    fadeLevel = 0;
                    creditState = CREDIT_STATE_FADE_IN;
                    /* fall through */
                case CREDIT_STATE_FADE_IN:
                    brightness = fadeLevel;
                    fadeLevel += CREDIT_FADE_STEP;
                    x3_logoDrawCreditBand(picture, brightness);
                    if (fadeLevel < CREDIT_FADE_MAX)
                        break;
                    fadeLevel = CREDIT_HOLD_FRAMES;
                    creditState = CREDIT_STATE_HOLD;
                    /* fall through */
                case CREDIT_STATE_HOLD:
                    x3_logoDrawCreditBand(picture, CREDIT_FADE_MAX);
                    if (x3_PadData[0].pressed & (PAD_START | PAD_CROSS | PAD_CIRCLE)) {
                        creditState = CREDIT_STATE_DONE;
                        break;
                    }
                    if (i <= 0) {
                        x3_gCreditFadeColor = 0xFF;
                    } else {
                        x3_gCreditFadeColor = 0;
                    }
                    if (fadeLevel > 0) {
                        fadeLevel--;
                        break;
                    }
                    fadeLevel = CREDIT_FADE_MAX;
                    creditState = CREDIT_STATE_FADE_OUT;
                    /* fall through */
                case CREDIT_STATE_FADE_OUT:
                    brightness = fadeLevel;
                    fadeLevel -= CREDIT_FADE_STEP;
                    x3_logoDrawCreditBand(picture, brightness);
                    if (fadeLevel <= 0)
                        creditState = CREDIT_STATE_DONE;
                    break;
                }
                x3_xglSleep();
            } while (creditState != CREDIT_STATE_DONE);
            if (i == 0) {
                i = 1;
            }
            i++;
        } while (i < bandCount);
    }
    x3_gCreditFadeColor = 0;
    x3_logoDrawCreditBand(0, 0);
    x3_xglSleep();
    x3_logoDrawCreditBand(0, 0);
    x3_xglSleep();
    x3_xglCdWaitQueueDrain(3, 1, 0);
}

u32 x3_gLogoSpareWords[2] = {0};
u32 x3_gButtonIconTextureA[240] = {
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x8210421u,  0x8210821u,  0x8210821u,
    0x80000421u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0xC220400u,  0x20E71063u, 0x25292108u,
    0x1CC62108u, 0xC221063u,  0x80000400u, 0x80008000u, 0x80008000u, 0x80008000u, 0x4218000u,  0x21080C42u, 0x3DEF4A52u,
    0x2529318Cu, 0x2D6B2529u, 0x18A52D6Bu, 0x4210C42u,  0x80008000u, 0x80008000u, 0x80008000u, 0xC420400u,  0x4A522D6Bu,
    0x2529318Cu, 0x21082108u, 0x21082108u, 0x25292108u, 0xC4218C6u,  0x80000400u, 0x80008000u, 0x80008000u, 0x21080C22u,
    0x2D6B4A52u, 0x2D56252Cu, 0x357B317Au, 0x2D56317Au, 0x2108252Cu, 0x14841CE7u, 0x80000C22u, 0x80008000u, 0x4218000u,
    0x4A521063u, 0x252C318Cu, 0x31773179u, 0x25092930u, 0x31772930u, 0x252C3179u, 0x1CE72108u, 0x4210C63u,  0x80008000u,
    0x8218000u,  0x3DEF20E7u, 0x2D562529u, 0x21083177u, 0x21082108u, 0x21082108u, 0x2D563177u, 0x21082108u, 0x8211084u,
    0x80008000u, 0x8218000u,  0x318C318Cu, 0x317A2108u, 0x21082930u, 0x21082108u, 0x21082108u, 0x317A2930u, 0x21082108u,
    0x82114A5u,  0x80008000u, 0x8218000u,  0x294A3DEFu, 0x357B2108u, 0x21082509u, 0x21082108u, 0x21082108u, 0x357B2509u,
    0x21082108u, 0x82118C6u,  0x80008000u, 0x8218000u,  0x25292D6Bu, 0x317A2108u, 0x21082930u, 0x21082108u, 0x21082108u,
    0x317A2930u, 0x21082108u, 0x82114A5u,  0x80008000u, 0x8218000u,  0x294A18C6u, 0x2D562108u, 0x21083177u, 0x21082108u,
    0x21082108u, 0x2D563177u, 0x1CE72108u, 0xC221084u,  0x80008000u, 0x8218000u,  0x294A1063u, 0x252C2509u, 0x31773179u,
    0x25092930u, 0x31772930u, 0x252C3179u, 0x18C61CE7u, 0x4210C63u,  0x80008000u, 0x4008000u,  0x14A50821u, 0x21082108u,
    0x2D56252Cu, 0x357B317Au, 0x2D56317Au, 0x1CE7252Cu, 0x10841CE7u, 0x4000821u,  0x80008000u, 0x80008000u, 0xC220400u,
    0x210818A5u, 0x21082108u, 0x21082108u, 0x21082108u, 0x1CE72108u, 0xC221484u,  0x80000400u, 0x80008000u, 0x80008000u,
    0x4218000u,  0x10840C42u, 0x21081CE7u, 0x21082108u, 0x1CE71CE7u, 0x108418C6u, 0x4210C42u,  0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0xC220400u,  0x10840C63u, 0x18C614A5u, 0x108414A5u, 0xC220C63u,  0x80000400u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x8210400u,  0x8210821u,  0x8210821u,  0x80000421u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u};
u32 x3_gButtonIconTextureB[240] = {
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x8210421u,  0x8210821u,  0x8210821u,
    0x80000421u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0xC220400u,  0x20E71063u, 0x25292108u,
    0x1CC62108u, 0xC221063u,  0x80000400u, 0x80008000u, 0x80008000u, 0x80008000u, 0x4218000u,  0x21080C42u, 0x3DEF4A52u,
    0x294A318Cu, 0x2D6B2529u, 0x18A52D6Bu, 0x4210C42u,  0x80008000u, 0x80008000u, 0x80008000u, 0xC420400u,  0x4A522D6Bu,
    0x35693DACu, 0x21082108u, 0x2D492108u, 0x29283149u, 0xC4218A5u,  0x80000400u, 0x80008000u, 0x80008000u, 0x21080C22u,
    0x2D6B4A52u, 0x622A55EAu, 0x21083969u, 0x5E0A2928u, 0x25285E0Au, 0x148420E7u, 0x80000C22u, 0x80008000u, 0x4218000u,
    0x4A521063u, 0x2108318Cu, 0x622A3969u, 0x252859EAu, 0x622A4DC9u, 0x21084189u, 0x1CE72108u, 0x4210C63u,  0x80008000u,
    0x8218000u,  0x3DEF20E7u, 0x21082529u, 0x49A92108u, 0x4DC9622Au, 0x55EA622Au, 0x21082108u, 0x21082108u, 0x8211084u,
    0x80008000u, 0x8218000u,  0x318C318Cu, 0x21082108u, 0x25282108u, 0x5E0A5E0Au, 0x3549622Au, 0x21082108u, 0x21082108u,
    0x82114A5u,  0x80008000u, 0x8218000u,  0x294A3DEFu, 0x21082529u, 0x21082508u, 0x622A55EAu, 0x252859EAu, 0x21082528u,
    0x21082108u, 0x82118C6u,  0x80008000u, 0x8218000u,  0x25292D6Bu, 0x21082529u, 0x39692108u, 0x5E0A622Au, 0x45A9622Au,
    0x25082108u, 0x21082108u, 0x82114A5u,  0x80008000u, 0x8218000u,  0x294A18C6u, 0x21082108u, 0x59EA2528u, 0x3969622Au,
    0x622A5E0Au, 0x21082D49u, 0x1CE72108u, 0xC221084u,  0x80008000u, 0x8218000u,  0x294A1063u, 0x21082108u, 0x622A4189u,
    0x210849A9u, 0x622A3969u, 0x21084DC9u, 0x18C620E7u, 0x4210C63u,  0x80008000u, 0x4008000u,  0x14A50821u, 0x29282108u,
    0x5E0A622Au, 0x21082528u, 0x51CA2108u, 0x3969622Au, 0x108418C6u, 0x4000821u,  0x80008000u, 0x80008000u, 0xC220400u,
    0x250818A5u, 0x2D493149u, 0x21082108u, 0x29282108u, 0x25073148u, 0xC221484u,  0x80000400u, 0x80008000u, 0x80008000u,
    0x4218000u,  0x10840C42u, 0x21081CE7u, 0x21082108u, 0x1CE71CE7u, 0x108418C6u, 0x4210C42u,  0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0xC220400u,  0x10840C63u, 0x18C614A5u, 0x108414A5u, 0xC220C63u,  0x80000400u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x8210400u,  0x8210821u,  0x8210821u,  0x80000421u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u,
    0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u, 0x80008000u};
s8 x3_gLogoShown = 0;
u8 x3_gCreditFadeColor = 0;
u64 x3_gButtonIconUploadPacket[14] = {0,
                                   0x5100000600000000UL,
                                   0x1000000000000004UL,
                                   14,
                                   0x20F000000000000UL,
                                   80,
                                   0,
                                   81,
                                   0x1800000014UL,
                                   82,
                                   0,
                                   83,
                                   0x80000000000003CUL,
                                   0};
char x3_gDeviceCheckTextPath[32] = "mnu\\xx\\devchk.txd";
u64 x3_gCreditHeaderPacket[12] = {0, 0x5100000500000000UL, 0x1000000000000004UL, 14, 0, 80, 0, 81, 0x1C000000200UL, 82, 0,
                               83};
u64 x3_gCreditSpacerPacket[4] = {0, 0x5100000100000000UL, 0x800000000007000UL, 0};
u64 x3_gCreditFooterPacket[6] = {0, 0x5100000200000000UL, 0x1000000000008001UL, 14, 0, 63};

/* .bss: the table of the devchk.txd texts (memory card messages), loaded at run time from the XC buffer. */
const char **x3_gDeviceCheckTexts;
