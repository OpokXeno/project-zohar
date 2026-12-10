/*
 * OV01 logo screen: the device and memory card checks (with the texts of devchk.txd) and the credit pictures that
 * fade in and out.
 *
 * PORT: what changed for the port.
 * - The texts of devchk.txd are read to the place the original used (upper memory, X3_UPPER_TITLE_ASSETS) and stay
 *   as the file has them: the table of offsets is not turned into addresses in place. A table of pointers beside the
 *   file (logoTexts) takes the place of the relocated table, and the escapes are still expanded in place.
 * - The escape \b put the address of the button picture function into the text (control code 23). The text holds
 *   the number the font gave the function when it was registered (x3_xglFontRegisterExtFunc) instead.
 * - The button pictures were 16-bit textures sent to texture memory with a packet built in the scratchpad. They
 *   are images of the render services, made once from the same texels, and drawn as a sprite into the frame.
 * - The credit pictures were sent straight into the picture buffer, and their fade was a sprite packet. They are
 *   images of the render services drawn into the frame, and the fade is a sprite of the 2D interface that covers
 *   the whole picture, a wide one too.
 * - The card requests take the request record of the card module (McFileRequest).
 */
#include "common.h"
#include "shared.h"
#include "ov01/frame_end_hook.h"
#include "ov01/logo.h"
#include "main/control_entry.h"
#include "main/pad_data.h"
#include "main/playerSpawner.h"
#include "main/sound_driver.h"
#include "main/xc_decode.h"
#include "main/xglCdReadQueue.h"
#include "main/xglDebugFile.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_jpeg.h"
#include "main/xgl_mc_request.h"
#include "main/xgl_render.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"
#include "x3_draw.h"
#include "x3_frame.h"
#include "x3_memory.h"
#include "x3_picture.h"
#include "x3_text.h"
#include "x3_step_audit.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"

/* Logo load buffers: the logo text and the credit picture file load at XC_LOAD_BUFFER; the credit JPEG pictures
   decode to CREDIT_DECODE_BUFFER, one CREDIT_DECODE_STRIDE apart. The original addresses, in upper memory. */
#define XC_LOAD_BUFFER X3_UPPER_TITLE_ASSETS
#define CREDIT_DECODE_BUFFER 0xF00000u
#define CREDIT_DECODE_STRIDE 0x100000u

/* Logo pad wait: vsyncs per logo frame. */
#define LOGO_VSYNCS_PER_FRAME 2

/* Memory-card check: a free-space total below LOGO_MC_FREE_KB_WARNING (KB) warns, LOGO_MC_STABLE_POLLS equal polls in a
   row settle the status, and warning_mask has one bit per slot. */
#define LOGO_MC_FREE_KB_WARNING 95
#define LOGO_MC_STABLE_POLLS 9
#define LOGO_MC_SETTLE_FRAMES 8
#define LOGO_WARNING_SLOT0 1
#define LOGO_WARNING_SLOT1 2
/* xglMcRequest kinds: the free space query (result in free_kb) and the list request (save count, MC_REQ_LIST in
   src/main/xgl_mc_request.c). */
#define LOGO_MC_REQUEST_FREE_SPACE 1
#define LOGO_MC_REQUEST_LIST 3
/* Where the card messages are printed. */
#define LOGO_MESSAGE_X 16
#define LOGO_MESSAGE_Y 64
/* System sounds of the card check: Circle accepts, Cross cancels. */
#define LOGO_SOUND_ACCEPT 2
#define LOGO_SOUND_CANCEL 8
/* The clear colour of the logo screens: black. */
#define LOGO_CLEAR_COLOR_BLACK 0x80000000u

/* The texts of devchk.txd that mc_check prints (documentation/game/title-and-boot.md, "The card check"). */
enum {
    LOGO_TEXT_SPACE_NEEDED = 0,   /* the free space the game needs to save */
    LOGO_TEXT_NO_CARD = 1,        /* no memory card in either slot */
    LOGO_TEXT_FULL_SLOT1 = 2,     /* insufficient space in slot 1 */
    LOGO_TEXT_FULL_SLOT2 = 3,     /* insufficient space in slot 2 */
    LOGO_TEXT_FULL_BOTH = 4,      /* insufficient space in both slots */
    LOGO_TEXT_START_ANYWAY = 5,   /* whether to start anyway, with the Circle and Cross buttons */
    LOGO_TEXT_INSERT_CARD = 6     /* insert a card with 95KB free, Cross to cancel */
};

/* Escape codes of the devchk.txd texts: \NNN is an octal character code. */
#define OCTAL_BASE 8
#define OCTAL_DIGIT_MASK 7
/* The table of devchk.txd has at most this many words: the original stopped its first pass there. */
#define LOGO_TEXT_TABLE_WORDS 0x400
/* The control code of a callback in a text: the code, three bytes that name the function and four of argument. */
#define LOGO_TEXT_CALLBACK_CODE 0x17

void x3_xglFontPrintDirect(const char *text);
void x3_xglFontPrint(int x, int y, unsigned int depth, const char *text);

extern const char x3_gDeviceCheckText[];
const char x3_gDeviceCheckText[8] = "\x19"
                                    "\x01"
                                    "\x0f"
                                    "D\x00"
                                    "\x80"
                                    "";
const char x3_gLogoFontModeText[8] = "\x19"
                                     "";

/* PORT: the texts of devchk.txd, one pointer each into the file as it was read, in place of the table the original
 * relocated in place. */
static const char *logoTexts[LOGO_TEXT_TABLE_WORDS];
static int logoTextCount;

/* A text of devchk.txd. The file of every disc has the seven that mc_check prints. */
static const char *logoText(int index) {
    if (index < 0 || index >= logoTextCount || logoTexts[index] == 0) {
        zlog_write(zlog_channel("x3.logo"), ZLOG_ERROR, "devchk.txd has no text %d", index);
        return "";
    }
    return logoTexts[index];
}

/* Device check of the logo screen: runs the memory-card query, then prints the device-check text. */
int x3_device_check_sync(void) {
    int memoryCardStatus;

    memoryCardStatus = x3_xglMcMain();
    x3_frameEndHook();
    x3_xglSleep();
    x3_xglFontPrintDirect(x3_gDeviceCheckText);
    return memoryCardStatus;
}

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

/* Status callback of the list request: resets the card when the status is non-negative, always returns -1. */
s32 x3_logoMcStatusCheck(s32 memoryCardStatus) {
    if (memoryCardStatus >= 0) {
        x3_xglMcReset();
    }
    return -1;
}

/* Memory-card check of the logo screen: queries both slots for free space and saves, shows the warning for an
 * unformatted or nearly full card, and waits for the pad to dismiss it. */
void x3_mc_check(void) {
    McSlotState screen_state[4];
    int free_kb[2];
    McFileRequest directory_request;
    McFileRequest *directory_request_ptr;
    int save_count[2];
    McSlotState wait_state[4];
    const char *warning;
    const char *capacity_warning;
    int warning_mask;
    int busy;
    int i;

    for (i = LOGO_MC_SETTLE_FRAMES - 1; i >= 0; i--) {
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
        directory_request.saveNumber = -1;
        directory_request.bufferAddress = x3_gMcDirectoryBuffer;
        directory_request.contentsSize = 0;
        directory_request.callback = x3_logoMcStatusCheck;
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
            capacity_warning = logoText(LOGO_TEXT_SPACE_NEEDED);
            if (screen_state[0].pair.slot0 != LOGO_MC_STATUS_READY &&
                screen_state[0].pair.slot0 != LOGO_MC_STATUS_UNFORMATTED &&
                screen_state[0].pair.slot1 != LOGO_MC_STATUS_READY &&
                screen_state[0].pair.slot1 != LOGO_MC_STATUS_UNFORMATTED) {
                warning = logoText(LOGO_TEXT_NO_CARD);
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
                case LOGO_WARNING_SLOT0: warning = logoText(LOGO_TEXT_FULL_SLOT1); break;
                case LOGO_WARNING_SLOT1: warning = logoText(LOGO_TEXT_FULL_SLOT2); break;
                case LOGO_WARNING_SLOT0 | LOGO_WARNING_SLOT1: warning = logoText(LOGO_TEXT_FULL_BOTH); break;
                }
            }
            while (warning != 0) {
                x3_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, (unsigned int)-1, warning);
                if (capacity_warning != 0) {
                    x3_xglFontPrintDirect(capacity_warning);
                }
                x3_xglFontPrintDirect(logoText(LOGO_TEXT_START_ANYWAY));
                if (x3_PadData[0].pressed & PAD_CIRCLE) {
                    x3_seVoiceStartDefault(LOGO_SOUND_ACCEPT);
                    warning = 0;
                    break;
                }
                if (x3_PadData[0].pressed & PAD_CROSS) {
                    x3_seVoiceStartDefault(LOGO_SOUND_CANCEL);
                    do {
                        wait_state[0].value = x3_device_check_sync();
                        x3_xglFontPrint(LOGO_MESSAGE_X, LOGO_MESSAGE_Y, (unsigned int)-1,
                                        logoText(LOGO_TEXT_INSERT_CARD));
                        if (x3_PadData[0].pressed & PAD_CROSS) {
                            x3_seVoiceStartDefault(LOGO_SOUND_CANCEL);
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

/* The two button pictures of the texts: 20 by 24 texels of 16 bits (5 bits a colour, red lowest, and the top bit),
 * two texels a word, the first in the low half. */
#define BUTTON_ICON_WIDTH 20
#define BUTTON_ICON_HEIGHT 24
#define BUTTON_ICON_WORDS (BUTTON_ICON_WIDTH * BUTTON_ICON_HEIGHT / 2)
/* The alpha the texels take: the render step sets both alpha values of 16-bit textures to 0x80. */
#define BUTTON_ICON_ALPHA 0x80
/* The colour the sprite multiplies the texels by: 0x80 leaves them as they are. */
#define BUTTON_ICON_COLOR 0x80808080u
/* The sprite starts half a pixel left of and 9/16 of a pixel above the font cursor, as the glyphs do. */
#define BUTTON_ICON_X_BIAS 8
#define BUTTON_ICON_Y_BIAS 9

extern u32 x3_gButtonIconTextureA[BUTTON_ICON_WORDS];
extern u32 x3_gButtonIconTextureB[BUTTON_ICON_WORDS];

/* The image of a button picture, made from its texels when it is first drawn. */
static ZrImage *logoButtonIconImage(const u32 *texture) {
    static ZrImage *logo_image[2];
    static unsigned char pixels[BUTTON_ICON_WIDTH * BUTTON_ICON_HEIGHT * 4];
    ZrImage *image = x3_picture_image(texture, BUTTON_ICON_WIDTH, BUTTON_ICON_HEIGHT);
    int which = texture == x3_gButtonIconTextureB;
    int i;

    if (image == 0 || logo_image[which] == image) {
        return image;
    }
    for (i = 0; i < BUTTON_ICON_WIDTH * BUTTON_ICON_HEIGHT; i++) {
        unsigned int texel = (texture[i / 2] >> ((i & 1) * 16)) & 0xFFFF;

        /* The chip widens each 5-bit colour by three zero bits. */
        pixels[i * 4 + 0] = (unsigned char)((texel & 0x1F) << 3);
        pixels[i * 4 + 1] = (unsigned char)(((texel >> 5) & 0x1F) << 3);
        pixels[i * 4 + 2] = (unsigned char)(((texel >> 10) & 0x1F) << 3);
        pixels[i * 4 + 3] = BUTTON_ICON_ALPHA;
    }
    zr_image_update(image, pixels);
    logo_image[which] = image;
    return image;
}

/* Font draw callback of the \b escape of the devchk.txd texts: draws one of the two 20 x 24 button pictures (texture A
 * Circle, texture B Cross) as a sprite at the font cursor and moves the cursor 20 pixels right.
 *
 * The original closed the font's open direct block, sent the texels to texture memory and added a textured sprite
 * without blending, at the cursor's depth, the texture region one texel a pixel. */
void x3_logoButtonIconDraw(FontDrawCursor *cursor, unsigned int useTextureB) {
    const u32 *texture;
    ZrImage *image;
    ZrState state;
    X2DrawVertex corners[2];
    int x0;
    int y0;

    if (useTextureB != 0) {
        texture = x3_gButtonIconTextureB;
    } else {
        texture = x3_gButtonIconTextureA;
    }
    x0 = (((s16)cursor->offset_x + (s16)cursor->x) << 4) - BUTTON_ICON_X_BIAS;
    y0 = (((s16)cursor->offset_y + (s16)cursor->y) << 4) - BUTTON_ICON_Y_BIAS;
    cursor->x += BUTTON_ICON_WIDTH;
    image = logoButtonIconImage(texture);
    if (image == 0) {
        return;
    }
    x3_draw_state(&state);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    memset(corners, 0, sizeof(corners));
    corners[0].x = X3_DRAW_X(x0);
    corners[0].y = X3_DRAW_Y(y0);
    corners[0].z = (u32)cursor->depth;
    corners[0].rgba = BUTTON_ICON_COLOR;
    corners[1].x = X3_DRAW_X(x0 + (BUTTON_ICON_WIDTH << 4));
    corners[1].y = X3_DRAW_Y(y0 + (BUTTON_ICON_HEIGHT << 4));
    corners[1].z = (u32)cursor->depth;
    corners[1].rgba = BUTTON_ICON_COLOR;
    corners[1].u = BUTTON_ICON_WIDTH << 4;
    corners[1].v = BUTTON_ICON_HEIGHT << 4;
    x3_draw_primitives(&state, X3_DRAW_SPRITES, corners, 2, BUTTON_ICON_WIDTH, BUTTON_ICON_HEIGHT);
}

extern s8 x3_gLogoShown;
extern char x3_gDeviceCheckTextPath[];
extern const char x3_gLogoFontModeText[];

/* Logo screen entry: loads the devchk.txd text file, finds its texts, expands their escape codes, then runs the pad
 * wait, the card check and the credit pictures. */
void x3_LogoFirst(void) {
    u8 *file;
    u32 tableWord;
    u32 tableBytes;
    int fileSize;
    int callback;
    int entry;
    u8 *textOut;
    s8 *textIn;
    s16 ch; /* 16-bit character code: the original does its arithmetic in HImode */

    x3_gLogoShown = 1;
    x3_xglRenderClearFrame();
    x3_xglRenderClearColor(LOGO_CLEAR_COLOR_BLACK);
    x3_xglSleep();
    x3_xglRenderDispEnvFlagSet();
    x3_xglGetLanguageCode(x3_gDeviceCheckTextPath + 4);
    file = x3_memUpperAt(XC_LOAD_BUFFER);
    fileSize = x3_xglCdGetFileSize(x3_gDeviceCheckTextPath);
    logoTextCount = 0;
    if (file != 0 && fileSize > 0 && (size_t)fileSize < x3_memRoomFrom(file)) {
        x3_xglCdReadFile(x3_gDeviceCheckTextPath, file, 0, 0);
        /* The end of the texts is a terminator for the last one, whatever the file holds after it. */
        file[fileSize] = 0;
        /*
         * The table: a word of offset for each text from the start of the file. The first offset is also the size
         * of the table. The original added the address of the file to each word in place.
         */
        memcpy(&tableBytes, file, sizeof(tableBytes));
        logoTextCount = (int)(tableBytes / sizeof(u32));
        if (logoTextCount > LOGO_TEXT_TABLE_WORDS) {
            logoTextCount = LOGO_TEXT_TABLE_WORDS;
        }
        for (entry = 0; entry < logoTextCount; entry++) {
            memcpy(&tableWord, file + entry * sizeof(u32), sizeof(tableWord));
            logoTexts[entry] = tableWord < (u32)fileSize ? (const char *)file + tableWord : 0;
        }
    }
    /* PORT: replace console memory-card / controller-port start-up messages with PC save-folder /
     * controller wording before the escape-expansion loop expands \31\3, \n and \button1 in place. */
    {
        static char logoPcTexts[6][192];
        static const struct {
            int index;
            X3TextId text;
        } overrides[6] = {
            {LOGO_TEXT_NO_CARD, X3_TEXT_MAIN_LOGO_PC_FOLDER_UNUSABLE},
            {LOGO_TEXT_FULL_SLOT1, X3_TEXT_MAIN_LOGO_PC_NO_SPACE},
            {LOGO_TEXT_FULL_SLOT2, X3_TEXT_MAIN_LOGO_PC_NO_SPACE},
            {LOGO_TEXT_FULL_BOTH, X3_TEXT_MAIN_LOGO_PC_NO_SPACE},
            {LOGO_TEXT_INSERT_CARD, X3_TEXT_MAIN_LOGO_PC_CHECK_FOLDER},
            {15, X3_TEXT_MAIN_LOGO_PC_NO_CONTROLLER},
        };
        int k;

        for (k = 0; k < 6; k++) {
            if (overrides[k].index < logoTextCount) {
                const char *src = x3_text(overrides[k].text);
                size_t len = strlen(src);
                if (len >= sizeof(logoPcTexts[k])) {
                    len = sizeof(logoPcTexts[k]) - 1;
                }
                memcpy(logoPcTexts[k], src, len);
                logoPcTexts[k][len] = 0;
                logoTexts[overrides[k].index] = logoPcTexts[k];
            }
        }
    }
    callback = x3_xglFontRegisterExtFunc(x3_logoButtonIconDraw);
    for (entry = 0; entry < logoTextCount; entry++) {
        if (logoTexts[entry] == 0) {
            continue;
        }
        textIn = (s8 *)logoTexts[entry];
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
                    /* PORT: the number of the registered function in place of its address. */
                    textOut[0] = LOGO_TEXT_CALLBACK_CODE;
                    textOut[1] = (u32)callback >> 16;
                    textOut[2] = (u32)callback >> 8;
                    textOut[3] = (u32)callback;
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
    }
    x3_logoWaitPad();
    if (x3_hdd_check() != 0) {
        x3_mc_check();
    }
    x3_xglFontPrintDirect(x3_gLogoFontModeText);
    x3_logoShowSlides();
}

extern u8 x3_gCreditFadeColor;

/* Credit pictures: whole frames of 512 by 448. The fade level goes up to CREDIT_FADE_MAX in steps of CREDIT_FADE_STEP
   per frame and a picture is held for CREDIT_HOLD_FRAMES frames. */
#define CREDIT_WIDTH 512
#define CREDIT_HEIGHT 448
#define CREDIT_FADE_MAX 128
#define CREDIT_FADE_STEP 4
#define CREDIT_HOLD_FRAMES 0x3C
/* The colours of the fade: black, and white during the hold of the first picture. */
#define CREDIT_FADE_BLACK 0
#define CREDIT_FADE_WHITE 0xFF
/* States of the picture fade in logoShowSlides. */
#define CREDIT_STATE_START 0
#define CREDIT_STATE_FADE_IN 1
#define CREDIT_STATE_HOLD 2
#define CREDIT_STATE_FADE_OUT 3
#define CREDIT_STATE_DONE 4

/* One decoded credit picture: its pixels in upper memory and the image the render services draw. */
typedef struct CreditPicture {
    u8 *pixels;
    ZrImage *image;
    int width;
    int height;
} CreditPicture;

/* Credit picture: draws the picture over the whole frame, then, when level is below CREDIT_FADE_MAX, a sprite over the
 * whole picture (colour gCreditFadeColor, alpha 128 - level, the usual blend) that fades it.
 *
 * The original sent the pixels into the picture buffer in two halves and added the fade as a sprite from (-0.5,
 * -0.5625) to (511.5, 447.4375), with the depth test always passing and the depth written. A call with no picture
 * draws only the sprite. */
void x3_logoDrawCreditBand(const CreditPicture *creditPicture, int level) {
    ZrState state;
    X2DrawVertex corners[2];
    u32 color;

    if (creditPicture != 0 && creditPicture->image != 0) {
        /* The original sent the picture into the picture buffer: it replaces the whole frame, a wide one too. */
        x3_picture_black_sides();
        x3_picture_draw(creditPicture->image, 0, 0, creditPicture->width, creditPicture->height, 0, 0);
    }
    if (level < CREDIT_FADE_MAX) {
        color = (u32)x3_gCreditFadeColor * 0x010101u | ((u32)(CREDIT_FADE_MAX - level) << 24);
        x3_draw_state(&state);
        x3_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 1);
        x3_draw_blend(&state, 0, 1, 0, 1, 0);
        state.anchor = ZR_ANCHOR_FILL;
        state.area_scaled = 1;
        memset(corners, 0, sizeof(corners));
        corners[0].x = X3_DRAW_X(0x6FF8);
        corners[0].y = X3_DRAW_Y(0x71F7);
        corners[0].rgba = color;
        corners[1].x = X3_DRAW_X(0x8FF8);
        corners[1].y = X3_DRAW_Y(0x8DF7);
        corners[1].rgba = color;
        x3_draw_primitives(&state, X3_DRAW_SPRITES, corners, 2, 0, 0);
    }
}

void x3_xglRenderClearDepth(void);

/* File keys of the buffers that logoShowSlides reloads after the credits (the key names the buffer it loads into). */
#define LOGO_LOAD_KEY_FACE_MOTION 0x03100001
#define LOGO_LOAD_KEY_FONT 0x09000001
#define LOGO_LOAD_KEY_SCENE_MODE1 0x04000002
#define LOGO_LOAD_KEY_SCENE_MODE0 0x04000001
#define LOGO_LOAD_KEY_BUFFER_ARENA 0x09000004
#define LOGO_LOAD_KEY_XC_PAYLOAD 0x09010004
#define LOGO_LOAD_KEY_OPTIONAL_BLOCKS 0x09010003
/* The read channel of the preload, and the channel and mode of the wait for it at the end. */
#define LOGO_LOAD_CHANNEL 2
#define LOGO_DRAIN_CHANNEL 3
#define LOGO_DRAIN_DEBUG 1

extern u8 x3_gMenuAtlasBuffer[];
extern u8 x3_gFieldEffectPackage[];
extern u8 x3_gSceneMode0File[];
extern u8 x3_gSystemMessageTable[];
extern u8 x3_gMenuBgFile[];
extern u8 x3_gSkillBgFile[];

/* The most credit pictures that upper memory holds behind CREDIT_DECODE_BUFFER, one CREDIT_DECODE_STRIDE each. */
#define CREDIT_PICTURES_MAX ((X3_MEM_UPPER_END - CREDIT_DECODE_BUFFER) / CREDIT_DECODE_STRIDE)

/* Requests the files that stay in memory for the whole run: the face motion table, the menu atlas, the two effect
 * packages of the field, the system messages and the backgrounds of the main menu and the skill screen. The original
 * did this inside logoShowSlides, so that the reads went on behind the credit pictures. The port also calls it from a
 * session that starts without the logos (x3_boot.h), which waits for the reads itself. */
void x3_logoRequestResidentFiles(void) {
    XcLoadCommand command;

    x3_xglCdReadQueueClear();
    x3_xcLoadTablesReset();
    x3_xcBlockClear(&command);
    command.channel = LOGO_LOAD_CHANNEL;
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

/*
 * PORT: the slides run as a loop of pieces: each picture draws the slide with its brightness on its way from the
 * logic frame before's to the logic frame's (a new slide starts from its own).
 */
static const CreditPicture *logoShownPicture;
static int logoShownFrom;
static int logoShownTo;

static void logoDrawShown(void) {
    x3_logoDrawCreditBand(logoShownPicture, x3_StepShownBetween(logoShownFrom, logoShownTo, x3_StepShown));
}

/* The brightness of the slide in this logic frame, drawn at the part of it that the picture shows. */
static void logoDrawStep(const CreditPicture *picture, int brightness) {
    logoShownFrom = picture == logoShownPicture ? logoShownTo : brightness;
    logoShownTo = brightness;
    logoShownPicture = picture;
    logoDrawShown();
}

/* The pictures before the next logic frame's start, then the frame that holds it. */
static void logoFrameBegin(void) {
    while (!x3_StepLoopFrameBegin()) {
        x3_StepLoopDrawRunBegin();
        logoDrawShown();
        x3_StepLoopDrawRunEnd();
    }
}

/* Reads mnu\credit.bin, decodes its JPEG pictures and shows each of them with a fade in, a hold and a fade out.
 *
 * The file starts with a table of 32-bit words, one per picture. The first word is the size of the table in bytes and
 * stands for offset 0. Every other word is the offset of its picture. The pictures follow the table, each at its
 * offset rounded up to 64 bytes, counted from the end of the table (plus 4) rounded up to 64 bytes. The original
 * turned each word into the address of the decoded picture; the port keeps a table of the pictures beside the file. */
void x3_logoShowSlides(void) {
    static CreditPicture pictures[CREDIT_PICTURES_MAX];
    JpegDecodeControl decodeControl;
    u8 *file;
    u32 bandsSize;
    u32 bandWord;
    int fileSize;
    int bandCount;
    u32 imageBase;
    u32 decodeDest;
    int i;
    int creditState;
    int fadeLevel;
    const CreditPicture *picture;
    int brightness;
    int alignMask;

    file = x3_memUpperAt(XC_LOAD_BUFFER);
    decodeDest = CREDIT_DECODE_BUFFER;
    x3_xglRenderClearDepth();
    fileSize = x3_xglCdGetFileSize("mnu\\credit.bin");
    bandCount = 0;
    if (file != 0 && fileSize > 0 && (u32)fileSize <= CREDIT_DECODE_BUFFER - XC_LOAD_BUFFER) {
        x3_xglCdReadFile("mnu\\credit.bin", file, 0, CD_NOTIFY_DUMMY);
        memcpy(&bandsSize, file, sizeof(bandsSize));
        bandCount = bandsSize >> 2;
        imageBase = (bandsSize + 0x43) & ~0x3F;
        if (bandCount > (int)CREDIT_PICTURES_MAX) {
            bandCount = CREDIT_PICTURES_MAX;
        }
    }
    if (bandCount != 0) {
        alignMask = -64;
        for (i = 0; i < bandCount; i++) {
            CreditPicture *band = &pictures[i];

            /* The first word is the size of the table and stands for the offset 0. */
            bandWord = 0;
            if (i != 0) {
                memcpy(&bandWord, file + i * sizeof(u32), sizeof(bandWord));
            }
            memset(band, 0, sizeof(*band));
            band->pixels = x3_memUpperAt(decodeDest);
            decodeDest += CREDIT_DECODE_STRIDE;
            if (band->pixels == 0 || imageBase + ((bandWord + 0x3F) & alignMask) >= (u32)fileSize) {
                band->pixels = 0;
                continue;
            }
            memset(&decodeControl, 0, sizeof(decodeControl));
            decodeControl.jpegBytes = file + imageBase + ((bandWord + 0x3F) & alignMask);
            decodeControl.decodedBuffer = band->pixels;
            x3_xglJpegDecode(&decodeControl);
            band->width = decodeControl.imageLimits.width;
            band->height = decodeControl.imageLimits.height;
            /* The decoded picture must fit the megabyte the original gave it (rows rounded up to 16). */
            if (band->width <= 0 || band->height <= 0 ||
                (u32)band->width * (u32)((band->height + 15) & ~15) * 4 > CREDIT_DECODE_STRIDE) {
                band->width = band->height = 0;
                continue;
            }
            band->image = x3_picture_image(band->pixels, band->width, band->height);
            if (band->image != 0) {
                zr_image_update(band->image, band->pixels);
            }
        }
    }

    if (x3_gLogoShown != 0) {
        x3_logoRequestResidentFiles();
    }

    i = 0;
    logoShownPicture = 0;
    x3_gCreditFadeColor = CREDIT_FADE_BLACK;
    if (bandCount != 0) {
        do {
            creditState = CREDIT_STATE_START;
            picture = &pictures[i];
            fadeLevel = 0;
            do {
                logoFrameBegin();
                switch (creditState) {
                case CREDIT_STATE_START:
                    fadeLevel = 0;
                    creditState = CREDIT_STATE_FADE_IN;
                    /* fall through */
                case CREDIT_STATE_FADE_IN:
                    brightness = fadeLevel;
                    fadeLevel += CREDIT_FADE_STEP;
                    logoDrawStep(picture, brightness);
                    if (fadeLevel < CREDIT_FADE_MAX)
                        break;
                    fadeLevel = CREDIT_HOLD_FRAMES;
                    creditState = CREDIT_STATE_HOLD;
                    /* fall through */
                case CREDIT_STATE_HOLD:
                    logoDrawStep(picture, CREDIT_FADE_MAX);
                    if (x3_PadData[0].pressed & (PAD_START | PAD_CROSS | PAD_CIRCLE)) {
                        creditState = CREDIT_STATE_DONE;
                        break;
                    }
                    if (i <= 0) {
                        x3_gCreditFadeColor = CREDIT_FADE_WHITE;
                    } else {
                        x3_gCreditFadeColor = CREDIT_FADE_BLACK;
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
                    logoDrawStep(picture, brightness);
                    if (fadeLevel <= 0)
                        creditState = CREDIT_STATE_DONE;
                    break;
                }
                x3_StepLoopFrameEnd();
            } while (creditState != CREDIT_STATE_DONE);
            /* The original's index goes from 0 to 2: the second picture of the file is never shown. */
            if (i == 0) {
                i = 1;
            }
            i++;
        } while (i < bandCount);
    }
    if (zstep_active() && x3_step_freeze()) {
        /* PORT: under X3_STEP_FREEZE=1, x3_StepReached is already 1.0f so x3_StepLoopFinish returns
         * immediately without draining the remaining display frames of the last fade-out logic frame. */
        while (!x3_xglStepRoundTick()) {
            if (x3_StepLoopFrameBegin()) {
                break;
            }
            x3_StepLoopDrawRunBegin();
            logoDrawShown();
            x3_StepLoopDrawRunEnd();
        }
        x3_StepLoopLeave();
    } else {
        x3_StepLoopFinish(logoDrawShown);
    }
    logoShownPicture = 0;
    x3_gCreditFadeColor = CREDIT_FADE_BLACK;
    x3_logoDrawCreditBand(0, 0);
    x3_xglSleep();
    x3_logoDrawCreditBand(0, 0);
    x3_xglSleep();
    x3_xglCdWaitQueueDrain(LOGO_DRAIN_CHANNEL, LOGO_DRAIN_DEBUG, 0);
    for (i = 0; i < bandCount; i++) {
        if (pictures[i].pixels != 0) {
            x3_picture_release(pictures[i].pixels);
        }
        memset(&pictures[i], 0, sizeof(pictures[i]));
    }
}

u32 x3_gLogoSpareWords[2] = {0};
u32 x3_gButtonIconTextureA[BUTTON_ICON_WORDS] = {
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
u32 x3_gButtonIconTextureB[BUTTON_ICON_WORDS] = {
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
char x3_gDeviceCheckTextPath[32] = "mnu\\xx\\devchk.txd";
