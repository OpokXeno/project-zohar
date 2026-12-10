#include "common.h"
#include "shared.h"
#include "main/pad.h"
#include "main/xgl_mc_request.h"
#include "main/movie_player.h"
#include "main/se_bank_load.h"
#include "main/game_camera.h"
#include "main/xgl_font.h"
#include "main/xgl_timer0.h"
#include "main/game_data.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "main/gr_screen.h"
#include "main/xgl_thread.h"
#include "main/game_movie.h"
#include "main/fade_ctrl.h"
#include "main/game_pause_disp.h"
#include "main/xgl_studio.h"
#include "main/xgl_cd_arena.h"
#include "main/res_get_path.h"
#include "x2_freecam.h"
#include "x2_release.h"
#include "x2_text.h"

char *x2_caption_nextline(char *cursor);
char *x2_caption_getparam(char *cursor, int *time, char *out);

/* A one-frame fade-out (fadeStartOut(1)), used when the movie is skipped (TRIANGLE). */
void x2_GameMovieCaptionFadeOut(void) {
    x2_fadeStartOut(1);
}

char *x2_caption_nextline(char *cursor) {
    char character;

    do {
        if (*cursor != '\r' && *cursor != '\n') {
            if (*cursor != ';') {
                break;
            }
            cursor++;
        }
        for (;;) {
            character = *cursor++;
            if (character == '\r' || character == '\n') {
                if (*cursor != '\r' && *cursor != '\n' && *cursor != ';') {
                    break;
                }
            }
        }
    } while (0);
    return cursor;
}

/* Reads one caption entry: a time stamp (minutes:seconds:frames, or minutes and seconds only; a leading
 * '+' makes it relative to the previous *time) followed by blanks and the text up to a CR, LF or
 * backslash. The text is written to out with a two byte header (a tag byte of 1 and the complement of
 * half the text width); a backslash starts a further line in the same entry, '@' starts a line with a
 * space and "[base/ruby]" expands to the ruby control strings. *time receives the time stamp in frames,
 * or -1 when the line has none. Returns the start of the next entry. */
char *x2_caption_getparam(char *cursor, int *time, char *out) {
    int frames;
    int colons;
    int relative;
    int value;
    int scaled;
    int width;
    char ch;
    char *text;

    if ((*cursor >= '0' && *cursor <= '9') || *cursor == '+') {
        colons = 0;
        relative = 0;
        frames = 0;
        if (*cursor == '+') {
            cursor++;
            relative = 1;
        }
        for (;;) {
            value = 0;
            while (*cursor >= '0' && *cursor <= '9') {
                value = value * 10 + *cursor++ - '0';
            }
            frames += value;
            if (*cursor == ':') {
                colons++;
                scaled = frames * 15;
                frames = scaled * 2;
                if (colons == 1) {
                    frames = scaled * 4;
                }
                cursor++;
            }
            if (*cursor == ' ' || *cursor == '\t' || *cursor == '\r' || *cursor == '\n') {
                break;
            }
        }
        while (*cursor == ' ' || *cursor == '\t') {
            cursor++;
        }
        if (relative) {
            frames += *time;
        }
        for (;;) {
            out += 2;
            text = out;
            if (*cursor == '@') {
                *out++ = ' ';
                cursor++;
            }
            ch = *cursor++;
            while (ch != '\\' && ch != '\r' && ch != '\n') {
                if (ch == '[') {
                    strcpy(out, "$rubyb;");
                    while (*out != 0) {
                        out++;
                    }
                    ch = *cursor++;
                    while (ch != '/') {
                        *out++ = ch;
                        ch = *cursor++;
                    }
                    strcpy(out, "$rubys;");
                    while (*out != 0) {
                        out++;
                    }
                    ch = *cursor++;
                    while (ch != ']') {
                        *out++ = ch;
                        ch = *cursor++;
                    }
                    strcpy(out, "$rubye;");
                    while (*out != 0) {
                        out++;
                    }
                } else {
                    *out++ = ch;
                }
                ch = *cursor++;
            }
            *out = 0;
            width = x2_xglFontGetStringWidth(text);
            text[-2] = 1;
            text[-1] = ~(width / 2);
            if (ch != '\\') {
                break;
            }
            *out++ = '\n';
            cursor++;
        }
    } else {
        frames = -1;
    }

    *time = frames;
    *out = 0;
    return x2_caption_nextline(cursor);
}

/* Small data of the caption player: the file name suffix, the movie directory and the two string pointers
 * GameMpeg2Play builds the paths from. */
char x2_movieFileSuffix[8] = ".sfd";
char *x2_movieFileSuffixPointer = x2_movieFileSuffix;
char x2_movieDirectoryPath[8] = "movie/";
char *x2_movieDirectoryPathPointer = x2_movieDirectoryPath;
const char x2_gameFontStyleControl[8] = "\013\r\003\031\003";

extern const char x2_movieCaptionControl[];

/* Lays the caption script out in place: the first line is kept as the header text when its time is 0
 * (otherwise the header is empty), then one (time, text) record per line until a negative time.
 * Returns the size of the converted script. */
int x2_caption_convert(char *text) {
    char *dst;
    char *src;
    char *next;
    int time;

    dst = text;
    /* The width is not used; the original makes the call all the same. */
    x2_xglFontGetStringWidth(x2_movieCaptionControl);
    src = x2_caption_nextline(text);
    time = 0;
    next = x2_caption_getparam(src, &time, text);
    if (time == 0) {
        while (*dst++ != 0) {
        }
        src = next;
    } else {
        *text = 0;
        dst = text + 1;
    }
    time = 0;
    do {
        src = x2_caption_getparam(src, &time, dst + 2);
        dst[0] = time;
        dst[1] = time >> 8;
        dst += 4;
        while (*dst++ != 0) {
        }
    } while (time >= 0);
    return dst - text;
}

/* Byte 0 of the model library's digit stroke table is the render module's scene-disable flag (xgl_render.c):
 * GameMpeg2Play sets it while the player runs. In the original the same byte is +0x84 of sRender's block. */
#define MOVIE_RENDER_SCENE_DISABLED (x2_pxyDigitStrokeTable[0])

/*
 * The original copied one 512x448 page of its picture memory to another here (a local-to-local transfer), between
 * the page shown and the page drawn, so that both held the same picture: the last movie picture under the pause and
 * seek error screens, and the picture before the movie at its start.
 *
 * The render services have one game target, which is both pages: the picture drawn is the one shown, and a frame that
 * clears only the depth (GameMpeg2Play sets that clear) starts from the picture of the frame before. Both pages so
 * already hold the same picture and nothing is drawn.
 */
static void movie_emit_page_copy(int sourcePage, int destinationPage, int width, int height) {
    (void)sourcePage;
    (void)destinationPage;
    (void)width;
    (void)height;
}

/* GameMovieFrameCopy1To0 and GameMovieFrameCopy0To1 queue the same 512x448 copy between the page shown on screen
 * (sRender.vram.display_page) and the page drawn into (sRender.vram.draw_page). GameMovieFrameCopy1To0 copies the
 * drawn page to the shown one, GameMovieFrameCopy0To1 the shown page to the drawn one. */
void x2_GameMovieFrameCopy1To0(void) {
    movie_emit_page_copy(x2_sRender.vram.draw_page, x2_sRender.vram.display_page, 512, 448);
}

void x2_GameMovieFrameCopy0To1(void) {
    movie_emit_page_copy(x2_sRender.vram.display_page, x2_sRender.vram.draw_page, 512, 448);
}

#define MOVIE_SE_PAUSE 0x2000011

extern char *x2_movieFileSuffixPointer;            /* ".sfd" */
extern char *x2_movieDirectoryPathPointer;         /* "movie/" */
extern const char x2_movieCaptionPositionFormat[]; /* "$ay%d;$xx0,22;" */
                                                   /* the "seek error" message with its replay/skip hints */

/* Plays the movie name (file name.sfd) with its caption script movie/<language>/name.txt: the script is read
 * with xglCdReadFile into the render buffer, laid out by caption_convert and printed with xglFontPrintDirect
 * while the player runs; START pauses, the soft-reset combination (PAD_SOFT_RESET_HELD) sets CONTROL_SOFT_RESET
 * and ends it, a seek error offers replay or skip. Called by the mpeg2 playback. */
void x2_GameMpeg2Play(const char *name) {
    char path[0x40];
    MoviePlayerRecord player;
    char position_control[0x20];
    int replay;
    char *buffer;
    char *text;
    const char *src;
    char *cursor;
    char *dst;
    unsigned char *entry;
    const char *line;
    int status;
    int size;
    int time;
    int lines;
    int y;
    int pass;
    int skip_hidden;

    x2_fadeClear();
    skip_hidden = 0;
    x2_freecam_movie(); /* PORT: no world for the free camera (x2_freecam.h) */
    x2_GameMovieFrameCopy0To1();
    /* PORT: keep active skip confirmation SFX (0x2000011) playing across fast PC ZPK loads into FMVs. */
    x2_soundRestartKeepSkipSe();
    buffer = x2_GameResourceWorkAlloc(x2_movieRenderBufferSize(x2_SaveData.dolby_digital));
    if (x2_gameWork.control & CONTROL_SOFT_RESET) {
        return;
    }
    while (x2_xglCdServiceIfPending() != 0) {
    }
    x2_xglFontLoad(0, CD_NOTIFY_CURRENT);
    src = name;
    cursor = path;
    if (*src == 'E') {
        skip_hidden = src[1] == 'P';
    }
    while ((*cursor = *src) != 0) {
        src++;
        cursor++;
    }
    src = x2_movieFileSuffixPointer;
    while ((*cursor = *src) != 0) {
        src++;
        cursor++;
    }
    x2_xglRenderClearDepth();
    do {
        dst = buffer;
        replay = 0;
        cursor = x2_movieDirectoryPathPointer;
        while (*cursor != 0) {
            *dst++ = *cursor++;
        }
        if (!x2_release_is_japanese()) {
            x2_xglGetLanguageCode(dst);
            dst[2] = '/';
            dst += 3;
        }
        for (cursor = path; *cursor != 0; *dst++ = *cursor++) {
            if (*cursor == '.') {
                dst[0] = '.';
                dst[1] = 't';
                dst[2] = 'x';
                dst[3] = 't';
                dst[4] = 0;
                break;
            }
        }
        size = x2_xglCdReadFile(buffer, buffer, 0, CD_NOTIFY_CURRENT);
        if (size < 0) {
            size = 0;
        } else {
            size = x2_caption_convert(buffer);
        }
        text = 0;
        if (size != 0) {
            text = buffer;
        }
        x2_movieRenderBufferAlloc(&player, (unsigned char *)buffer + ((size + 63) & ~63), x2_SaveData.dolby_digital);
        if (x2_moviePlayerStartFile(&player, path) >= 0) {
            MOVIE_RENDER_SCENE_DISABLED = 1;
            x2_xglRenderVSyncInterval = x2_StudioEntrySkip = 1;
            x2_gameWork.inputDelay = 32;
            for (;;) {
                status = x2_moviePlayerUpdate(&player);
                if (text != 0) {
                    entry = (unsigned char *)text;
                    while (*entry++ != 0) {
                    }
                    time = entry[0] + (entry[1] << 8);
                    if (time >= 0 && player.frame_stamp >= time) {
                        text = (char *)(entry + 2);
                    }
                    x2_xglFontPrint(0, 317, 0xFFFFFF, x2_movieCaptionControl);
                    if (x2_release_is_japanese()) {
                        if (x2_SaveData.caption_all != 0) {
                            x2_xglFontPrintDirect(buffer);
                            x2_xglFontPrintDirect(text);
                        }
                    } else {
                        y = 370;
                        lines = 1;
                        line = text;
                        while (*line != 0) {
                            if (*line == '\n') {
                                lines++;
                            }
                            line = x2_xglFontCopyTextUnit(0, line, 0);
                        }
                        if (lines >= 3) {
                            y -= (lines - 2) * 22;
                        }
                        sprintf(position_control, x2_movieCaptionPositionFormat, y);
                        x2_xglFontPrintDirect(position_control);
                        if (x2_SaveData.caption_all != 0 || text[2] == ' ') {
                            x2_xglFontPrintDirect(text);
                        }
                    }
                }
                if (status < 0) {
                    x2_GameMovieFrameCopy1To0();
                    for (pass = 0; pass < 2; pass++) {
                        x2_xglFontPrint(96, 200, 0xFFFFFF, x2_text(X2_TEXT_MAIN_MOVIE_SEEK_ERROR_TEXT));
                        x2_GamePauseDispBG();
                        x2_xglSleep();
                    }
                    x2_xglClockSampleDayTime();
                    for (;;) {
                        if (x2_PadData[0].pressed & PAD_TRIANGLE) {
                            x2_GameMovieCaptionFadeOut();
                            break;
                        }
                        if (x2_PadData[0].pressed & PAD_CIRCLE) {
                            replay = 1;
                            break;
                        }
                        x2_xglSleep();
                    }
                    x2_seVoiceStartDefault(MOVIE_SE_PAUSE);
                    x2_xglClockAccumulate();
                    break;
                }
                if (status > 0) {
                    break;
                }
                if (player.frame_stamp >= 0) {
                    if (x2_gameWork.inputDelay != 0) {
                        x2_gameWork.inputDelay--;
                    } else if (x2_PadData[0].pressed & PAD_START) {
                        x2_moviePlayerPause(&player, 1);
                        x2_xglClockSampleDayTime();
                        x2_gameWork.inputDelay = 32;
                        if ((x2_PadData[0].held & PAD_SOFT_RESET_HELD) == PAD_SOFT_RESET_HELD) {
                            x2_gameWork.control |= CONTROL_SOFT_RESET;
                            break;
                        }
                        x2_seVoiceStartDefault(MOVIE_SE_PAUSE);
                        x2_xglSleep();
                        x2_GameMovieFrameCopy1To0();
                        x2_GamePauseDispKeep();
                        x2_GamePauseDispEvent(skip_hidden);
                        x2_xglSleep();
                        x2_GamePauseDispEvent(skip_hidden);
                        x2_xglSleep();
                        for (;;) {
                            if (x2_gameWork.inputDelay != 0) {
                                x2_gameWork.inputDelay--;
                            } else if (skip_hidden == 0 && (x2_PadData[0].pressed & PAD_TRIANGLE)) {
                                x2_GameMovieCaptionFadeOut();
                                break;
                            } else if (x2_PadData[0].pressed & PAD_START) {
                                break;
                            }
                            x2_GamePauseDispFollow(skip_hidden);
                            x2_xglSleep();
                        }
                        /* After the pause the original tests the combination with START pressed
                         * (heldAndPressed, 0x0800010F), not the held mask tested above. */
                        if ((x2_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
                            x2_gameWork.control |= CONTROL_SOFT_RESET;
                            break;
                        }
                        x2_seVoiceStartDefault(MOVIE_SE_PAUSE);
                        x2_gameWork.inputDelay = 32;
                        if (skip_hidden == 0 && (x2_PadData[0].pressed & PAD_TRIANGLE)) {
                            x2_gameWork.inputDelay = 64;
                            break;
                        }
                        x2_xglClockAccumulate();
                        x2_moviePlayerPause(&player, 0);
                    }
                }
                x2_xglSleep();
            }
            x2_StudioEntrySkip = 0;
            x2_xglRenderVSyncInterval = 2;
            MOVIE_RENDER_SCENE_DISABLED = 0;
        }
        x2_moviePlayerDestroy(&player);
    } while (replay);
    /* The maps on which the movie skips its closing fadeStartOut and keeps the screen as it is; every
     * other map fades out. */
    if (!(x2_gameWork.mapId == 0x1B6C || x2_gameWork.mapId == 0x1B6D || x2_gameWork.mapId == 0x1B6E ||
          x2_gameWork.mapId == 0x1B6F || x2_gameWork.mapId == 0x1B71 || x2_gameWork.mapId == 0x1B8D ||
          x2_gameWork.mapId == 0x1B8E || x2_gameWork.mapId == 0x1B8F || x2_gameWork.mapId == 0x1B60 ||
          x2_gameWork.mapId == 0x1B70 || x2_gameWork.mapId == 0x1B72 || x2_gameWork.mapId == 0x1B81 ||
          x2_gameWork.mapId == 0x1B89 || x2_gameWork.mapId == 0x1B90 ||
          /* the GameEnd map (game_over_059 MAP_ID_GAME_END, pt_member.c MAP_ID_SPLIT_FLAG_MAP) */
          x2_gameWork.mapId == 0x1B91)) {
        x2_fadeStartOut(1);
    }
    x2_GameMovieFrameCopy1To0();
    x2_xglSleep();
    x2_xglSleep();
    x2_xglFontLoad(1, CD_NOTIFY_CURRENT);
    x2_GameResArenaRelease();
    x2_fadeClear();
}

const char x2_movieCaptionControl[48] = "$bg3;$prop1;$han1;$xx0,24;$xx1,8;$xx2,0;";
const char x2_movieCaptionPositionFormat[16] = "$ay%d;$xx0,22;";
