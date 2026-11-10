#include "common.h"
#include "game_movie.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_font.h"
#include "main/xgl_cd.h"
#include "main/party.h"
#include "main/game_movie.h"
#include "main/game_pause_disp.h"
#include "main/nml_model_set.h"
#include "main/res_get_path.h"
#include "main/xgl_dma.h"
#include "main/xgl_sound.h"

#define MOVIE_FLAG_SKIP_ALL 0x10000000
#define PAD_BUTTON_SKIP PAD_TRIANGLE
#define PAD_BUTTON_REPLAY PAD_CIRCLE
#define PAD_BUTTON_START PAD_START
/* SELECT + L1 + R1 held while pressing START aborts all further movies. */
#define PAD_COMBO_ABORT (PAD_SELECT | PAD_L1 | PAD_R1)

/* GameLoopState.input_delay frames before a pad press is honoured again. */
#define MOVIE_INPUT_DELAY 32
#define MOVIE_INPUT_DELAY_AFTER_SKIP 64

/* xglSoundEffectNormalDirect id played when the movie pause opens/closes. */
#define MOVIE_SE_PAUSE 4

/* Caption and seek-error text: white, at fixed screen positions. */
#define MOVIE_TEXT_WHITE 0xFFFFFF
#define MOVIE_CAPTION_X 64
#define MOVIE_CAPTION_Y 317
#define MOVIE_SEEK_ERROR_X 96
#define MOVIE_SEEK_ERROR_Y 200

/* CD stream ring size handed to xglMpeg2InfoInit2, and the display buffer that
 * follows the source data in GameMovieInit's allocation. */
#define MOVIE_MPEG_CD_RING_SIZE 0x40000
#define MOVIE_DISPLAY_BUFFER_SIZE 0x8000

/* Byte-sized settings the Java class xeno.Movie writes through its
 * "transparent" and "alpha" fields. */
typedef enum MovieTransparency {
    MOVIE_TRANSPARENCY_OFF = 0,
    MOVIE_TRANSPARENCY_ON = 1
} __attribute__((packed)) MovieTransparency;

typedef enum MovieAlpha { MOVIE_ALPHA_OPAQUE = 0x80 } __attribute__((packed)) MovieAlpha;

extern MovieGameLoopState x1_GameLoopState;
extern MovieRenderState x1_sRender;
extern MovieTransparency x1_GameMovieTransparent;
extern MovieAlpha x1_GameMovieAlpha;
extern short x1_GameMovieFrame;

/* Defined in src/main/xgl_1.c. */
extern int x1_xglMovieClose(void *movie);

extern void x1_xglMovieInfoInit(MovieInfo *movie);
/* Defined in src/main/xgl_1.c. */
extern int x1_xglMovieOpen(void *movie, char *name);

extern int x1_SCRIPT_getEventActiveFlag(void);
extern int x1_SCRIPT_getFadeTime(void);
extern void x1_SCRIPT_sendMovieSkipSignal(void);
extern void x1_nmlModelSetActiveFadeInCancel(int fadeTime);
extern int x1_xglMoviePlay(void *movie);
extern char *x1_GameResourceGetFreeAddr(void);
extern void x1_nmlModelSendSignalMovieStart(void);
extern void x1_nmlModelSendSignalMovieFinish(int mode);
extern void x1_xglRenderClearDepth(void);
extern void *x1_xglMpeg2InfoInit2(void *info, void *arena, int ring_size);
extern int x1_xglMpeg2Open(void *info, const char *name);
extern int x1_xglMpeg2Play(void *info);
extern int x1_xglMpeg2Close(void *info);
extern void x1_xglRenderCopyDisp2Draw(void);
extern void x1_PartyTimePauseStart(void);
static char *caption_nextline(char *x1_cursor);
static char *caption_getparam(char *x1_cursor, int *time, char *out);
static void caption_convert(char *text);

const char x1_movieCaptionControl[] =
    /* Text: {effect 3}{style 3}{line height 13}{char width 8}{spacing 0,0} */
    "\015\003\031\003\025\002\001\015\025\002\002\010\025\003\003\000\000";

const char x1_movieSeekErrorText[] =
    /* JP: ○ Button: Replay △ Button: Skip
     * EN: Circle Button: Replay Triangle Button: Skip */
    "\013\015\003A seek error has occured.\n\n\n"
    "\014\200  \241\373\014\200\200\200Button: Replay\n\n"
    "\014 \200 \242\244\014\200\200\200Button: Skip";

static MovieOverlayPacket TestEnv_0_00367980 = {{0, 0x5100000C00000000ULL},
                                                {0xB0AB400000008001ULL, 0x0000053531EEEEEEULL},
                                                {{0, 0x3f}, {0x60, 0x14}, {0, 6}, {0, 8}, {0x7000d, 0x47}, {0, 0x42}},
                                                {0x80, 0x80, 0x80, 0x80},
                                                {0, 0, 0, 0},
                                                {0x6ff8, 0x71f7, 0x00f00000, 0},
                                                {0x2000, 0x1c00, 0, 0},
                                                {0x8ff8, 0x8df7, 0x00f00000, 0}};

static MovieInfo mi;

static inline char caption_peek(char *x1_cursor) {
    return *x1_cursor;
}

/* Per-frame update while a movie is active: plays the next frame unless flags bit 0 is set, then sends the overlay
 * packet. */
void x1_GameMovieMain(void) {
    if (mi.state != 0) {
        if (!(x1_GameLoopState.flags & 1)) {
            mi.transparent = x1_GameMovieTransparent;
            x1_xglMoviePlay(&mi);
        }

        x1_GameMovieFrame = mi.frame;
        TestEnv_0_00367980.registers[5].value = ((unsigned long long)x1_GameMovieAlpha << 32) | 100;
        TestEnv_0_00367980.registers[2].value = 0x24020000 | (x1_sRender.flip_base << 5) | 0x2000000640000000ULL;
        x1_nmlModelDirectSend(5, &TestEnv_0_00367980, 13);
    }
}

void x1_GameMovieStop(void) {
    x1_xglMovieClose(&mi);
    mi.state = 0;
}

/* Closes the movie that is playing, if any, then opens name. Returns the xglMovieOpen result. */
int x1_GameMoviePlay(char *name) {
    if (mi.state != 0) {
        x1_xglMovieClose(&mi);
    }

    return x1_xglMovieOpen(&mi, name);
}

/* While a script event is active, marks the movie as skipped (mode 2 unless it is already 1), signals the script and
 * cancels the fade-in. */
static void movie_skip(int *mode) {
    if (x1_SCRIPT_getEventActiveFlag() != 0) {
        if (*mode != 1) {
            *mode = 2;
        }

        x1_SCRIPT_sendMovieSkipSignal();
        x1_nmlModelSetActiveFadeInCancel(x1_SCRIPT_getFadeTime());
    }
}

/* Skips line breaks and ';' markers after a caption entry and returns the start of the next line. */
static char *caption_nextline(char *x1_cursor) {
    char character;

    do {
        if (*x1_cursor != '\r' && *x1_cursor != '\n') {
            if (*x1_cursor != ';') {
                break;
            }
            x1_cursor++;
        }
        for (;;) {
            character = *x1_cursor++;
            if (character == '\r' || character == '\n') {
                if (*x1_cursor != '\r' && *x1_cursor != '\n' && *x1_cursor != ';') {
                    break;
                }
            }
        }
    } while (0);
    return x1_cursor;
}

/*
 * Reads one caption entry: an optional time stamp (minutes:seconds:frames, or minutes and
 * seconds), then the text up to CR, LF or a backslash, which starts a further line.
 * The text goes to out after a two-byte header; *time gets the stamp in frames, or -1.
 * Returns the start of the next entry.
 */
static char *caption_getparam(char *x1_cursor, int *time, char *out) {
    int frames;
    int colons;
    int value;
    int scaled;
    int width;
    char ch;
    char *text;

    if ((unsigned)((unsigned char)caption_peek(x1_cursor) - '0') < 10) {
        colons = 0;
        frames = 0;
        for (;;) {
            value = 0;
            while ((unsigned)((unsigned char)caption_peek(x1_cursor) - '0') < 10) {
                value = value * 10 + *x1_cursor++ - '0';
            }
            frames += value;
            if (*x1_cursor == ':') {
                colons++;
                scaled = frames * 15;
                frames = scaled * 2;
                if (colons == 1) {
                    frames = scaled * 4;
                }
                x1_cursor++;
            }
            if (*x1_cursor == ' ' || *x1_cursor == '\t') {
                break;
            }
        }
        while (*x1_cursor == ' ' || *x1_cursor == '\t') {
            x1_cursor++;
        }
        for (;;) {
            out += 2;
            text = out;
            ch = *x1_cursor++;
            while (ch != '\\' && ch != '\r' && ch != '\n') {
                *out++ = ch;
                ch = *x1_cursor++;
            }
            *out = 0;
            width = x1_xglFontGetStringWidth(text);
            text[-2] = 1;
            text[-1] = ~(width / 2);
            if (ch != '\\') {
                break;
            }
            x1_cursor++;
            *out++ = '\n';
        }
    } else {
        frames = -1;
    }

    *time = frames;
    *out = 0;
    return caption_nextline(x1_cursor);
}

/* Converts a caption file in place: each entry gets its time stamp before its text, and the list ends at the first
 * entry without one. */
static void caption_convert(char *text) {
    char *src;
    int time;

    src = text;
    x1_xglFontGetStringWidth(x1_movieCaptionControl);
    if (*text == ';') {
        src = caption_nextline(text);
    }
    *text++ = 0;
    do {
        src = caption_getparam(src, &time, text + 2);
        text[0] = time;
        text[1] = time >> 8;
        text += 2;
        while (*text++ != 0) {
        }
    } while (time >= 0);
}

/* Plays the movie name with its caption track. Handles pause (START), skip and replay, and the skip-all combo. */
void x1_GameMpeg2Play(char *name, int mode) {
    MovieMpegContext mpeg;
    char *text;
    unsigned char *x1_cursor;
    char *src;
    char *dst;
    int size;
    int status;
    int replay;
    int time;
    unsigned int pad;
    int separator;
    char next;
    int pass;

    if (!(x1_GameLoopState.flags & MOVIE_FLAG_SKIP_ALL)) {
        x1_xglRenderClearDepth();
        x1_xglSoundStreamStop(0);
        x1_nmlModelSendSignalMovieStart();
        /* Each pass plays the file once; a REPLAY press on the seek-error screen repeats it. */
        do {
            replay = 0;
            text = x1_GameResourceGetFreeAddr();
            separator = '.';
            src = name;
            dst = text;
            if (*src != 0) {
                if (*src == separator) {
                    dst[0] = '.';
                    dst[1] = 'c';
                    dst[2] = 'a';
                    dst[3] = 'p';
                    dst[4] = 0;
                } else {
                    do {
                        *dst = *src;
                        src++;
                        dst++;
                        next = *src;
                    } while (next != 0 && next != separator);
                    if (next != 0) {
                        *dst = next;
                        dst[1] = 'c';
                        dst[2] = 'a';
                        dst[3] = 'p';
                        dst[4] = 0;
                    }
                }
            }
            /* Read the caption file into text and convert it in place; a failed read leaves size 0. */
            size = x1_xglCdReadFile(text, text, 0, 0);
            if (size < 0) {
                size = 0;
            } else {
                caption_convert(text);
            }
            x1_xglMpeg2InfoInit2(&mpeg, text + ((size + 63) & ~63), MOVIE_MPEG_CD_RING_SIZE);
            if (size == 0) {
                text = 0;
            }
            if (x1_xglMpeg2Open(&mpeg, name) >= 0) {
                x1_GameLoopState.input_delay = MOVIE_INPUT_DELAY;
                /* Play frames and print the caption due at the current frame. A negative status is a seek error; a
                 * positive one ends the movie. */
                for (;;) {
                    status = x1_xglMpeg2Play(&mpeg);
                    if (text != 0) {
                        x1_cursor = (unsigned char *)text;
                        while (*x1_cursor++ != 0) {
                        }
                        time = x1_cursor[0] + (x1_cursor[1] << 8);
                        if (time >= 0 && mpeg.frame >= time) {
                            text = (char *)(x1_cursor + 2);
                        }
                        x1_xglFontPrint(MOVIE_CAPTION_X, MOVIE_CAPTION_Y, MOVIE_TEXT_WHITE, x1_movieCaptionControl);
                        x1_xglFontPrintDirect(text);
                    }
                    if (status < 0) {
                        x1_xglRenderCopyDisp2Draw();
                        for (pass = 0; pass < 2; pass++) {
                            x1_xglFontPrint(MOVIE_SEEK_ERROR_X, MOVIE_SEEK_ERROR_Y, MOVIE_TEXT_WHITE, x1_movieSeekErrorText);
                            x1_GamePauseDispBG();
                            x1_xglSleep();
                        }
                        x1_PartyTimePauseStart();
                        for (;;) {
                            if (x1_PadData.half_2a & PAD_BUTTON_SKIP) {
                                movie_skip(&mode);
                                break;
                            }
                            if (x1_PadData.half_2a & PAD_BUTTON_REPLAY) {
                                replay = 1;
                                break;
                            }
                            x1_xglSleep();
                        }
                        x1_PartyTimePauseEnd();
                        break;
                    }
                    if (status > 0) {
                        break;
                    }
                    /* Pad input is ignored while input_delay counts down; START opens the pause screen. */
                    if (x1_GameLoopState.input_delay != 0) {
                        x1_GameLoopState.input_delay--;
                    } else if (x1_PadData.half_2a & PAD_BUTTON_START) {
                        x1_GameLoopState.input_delay = MOVIE_INPUT_DELAY;
                        if ((x1_PadData.half_28 & PAD_COMBO_ABORT) == PAD_COMBO_ABORT) {
                            x1_GameLoopState.flags |= MOVIE_FLAG_SKIP_ALL;
                            break;
                        }
                        /* Pause screen: SKIP skips the movie, START resumes it. */
                        x1_xglSoundEffectNormalDirect(MOVIE_SE_PAUSE);
                        x1_sRender.scene_disabled = 1;
                        x1_xglRenderCopyDisp2Draw();
                        x1_GamePauseDispEvent();
                        x1_xglSleep();
                        x1_GamePauseDispEvent();
                        x1_xglSleep();
                        x1_PartyTimePauseStart();
                        for (;;) {
                            pad = x1_PadData.half_2a;
                            if (pad & PAD_BUTTON_SKIP) {
                                movie_skip(&mode);
                                break;
                            }
                            if (x1_GameLoopState.input_delay != 0) {
                                x1_GameLoopState.input_delay--;
                            } else if (pad & PAD_BUTTON_START) {
                                /* START resumes without skipping the movie. */
                                goto finish_movie_pause;
                            }
                            x1_xglSleep();
                        }
                    finish_movie_pause:
                        x1_PartyTimePauseEnd();
                        x1_xglSoundEffectNormalDirect(MOVIE_SE_PAUSE);
                        x1_sRender.scene_disabled = 0;
                        x1_GameLoopState.input_delay = MOVIE_INPUT_DELAY;
                        /* Leaving the pause with SKIP ends the movie, with a longer input delay. */
                        if (x1_PadData.half_2a & PAD_BUTTON_SKIP) {
                            x1_GameLoopState.input_delay = MOVIE_INPUT_DELAY_AFTER_SKIP;
                            break;
                        }
                        x1_xglSoundStreamMute();
                    }
                    x1_xglSleep();
                }
                x1_xglMpeg2Close(&mpeg);
            }
        } while (replay != 0);
        x1_xglRenderCopyDisp2Draw();
        x1_nmlModelSendSignalMovieFinish(mode);
        x1_xglSleep();
    }
}

/* Allocates the movie buffers for size bytes of source data and resets the movie state. */
void x1_GameMovieInit(int size) {
    unsigned int span;
    unsigned char *buffer;
    MovieAlpha *alpha = &x1_GameMovieAlpha;
    MovieTransparency *transparent = &x1_GameMovieTransparent;

    span = size * 2;
    buffer = x1_GameResourceAlloc(span + 0x10000);
    x1_xglMovieInfoInit(&mi);
    mi.source_data = buffer;
    buffer += span;
    mi.display_base = buffer;
    buffer += MOVIE_DISPLAY_BUFFER_SIZE;
    mi.opened = 1;
    mi.source_size = size;
    mi.display_end = buffer;
    mi.copy_mode = 0;
    mi.threshold1 = 0;
    mi.transparent = 0;
    *alpha = MOVIE_ALPHA_OPAQUE;
    *transparent = MOVIE_TRANSPARENCY_OFF;
}
