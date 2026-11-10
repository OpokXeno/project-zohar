/* The window toolkit of the field and of events against the converted data: a conversation
 * window and a scene window are opened through the toolkit's own entry points, a text that
 * needs more than one box is printed into each, and the frames are stepped with the game's
 * update and draw calls and the render thread's step.
 *
 * Checked are the state machine (the frames of the opening and of the closing, the wait at a
 * full box, the advance on the Circle button, the result of a wait for the button), the
 * layout of the records for the host, the message converter and its queue, the menu and the
 * slider, and the picture: the frame pieces from the window texture, the text and the
 * cursor. Pictures are written to PICTURE_FOLDER for looking at. Exit code 77 means that the
 * packs or a graphics device are not there and the test was skipped: the game's render
 * step, which the frames are stepped with, needs a device. With a render pack that has no
 * picture of the window texture the state checks still run, the picture checks are left out
 * and the exit code is 77 when the state checks pass. */
#include "shared.h"
#include "main/e_message.h"
#include "main/msg_init.h"
#include "main/tslider_create.h"
#include "main/twsys_init.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_files.h"
#include "x1_font.h"
#include "x1_frame.h"
#include "x1_script_mem.h"
#include "x1_window.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
/* The render pack can be given on the compiler's command line, to try one that was written
 * somewhere else. */
#ifndef RENDER_PACK
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#endif
#define PICTURE_FOLDER "/tmp/claude-1000/window-check"

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_TMENU_updateDefault(TComponent *component);

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)
#define CHECK_INT(value, expected)                                                                                     \
    do {                                                                                                               \
        long long value_ = (value), expected_ = (expected);                                                            \
        if (value_ != expected_) {                                                                                     \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #value, value_, expected_);      \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
/* The clear color: red 16, green 48, blue 32. */
static const int background[3] = {16, 48, 32};

/* ---- Stand-ins for the parts of the game that are not ported or not linked ---- */
extern signed char x1_FLAG_FRAME_60;
XglPadRecord x1_PadData[2];
void x1_sefDrawEffect3D(void) {}
void x1_nmlModelFlush(void) {}
void x1_nmlModelFlushClear(void) {}
void x1_nmlModelConstruct(void) {}
int x1_nmlModelIsBackBufferRequest(void) {
    return 0;
}
int x1_nmlModelSendPacketChangeSignal(void) {
    return 0;
}
void x1_xglPacketInterpolate(void) {}
XglPacket *x1_xglPacketGetCurrent(void) {
    return 0;
}
void x1_xglSendSePacket(void) {}
void x1_xglPadRead(void) {}
void x1_xglPadInitial(void) {}
/* The message converter splits its tags with the tokenizer of main/js_init.c, which also
 * holds a script class table that asks the resource heap for memory. Nothing here makes one. */
__attribute__((weak)) void *x1_RSRC_alloc(int heap, int size, int tag) {
    (void)heap;
    (void)size;
    (void)tag;
    return 0;
}
/* The logo screen that the boot glue names as a destination of the title. */
__attribute__((weak)) void x1_Logo(void) {}
__attribute__((weak)) int x1_WindowTexLoad(unsigned char *buffer, unsigned int request) {
    (void)buffer;
    (void)request;
    return 0;
}
/* The speaker that a menu places itself next to: none. */
__attribute__((weak)) void *x1_XTK_getWindowOwner(void) {
    return 0;
}
static int sound_effects;
/* Replaces the game's function, which the linked files bring in, to count the calls. */
void x1_xglSoundEffectNormalID(int sound_id, int variant) {
    (void)sound_id;
    (void)variant;
    sound_effects++;
}
/* The e-widget cursor of the message icons: these replace the real ones of
 * main/open_close_main.c, which the window textures bring in, to count the times it is shown. */
static int cursol_shown;
void x1_eCursolSet(ECursolMainData *cursol, int width) {
    (void)width;
    memset(cursol, 0, sizeof(*cursol));
}
void x1_eCursolModeChange(ECursolMainData *cursol, unsigned int mode) {
    (void)cursol;
    cursol_shown += mode == E_MODE_SHOW_START;
}
void x1_eCursolMain(ECursolMainData *cursol) {
    (void)cursol;
}
/* The sprites of the message icons belong to a file that is not in this program. */
__attribute__((weak)) void x1_endSpriteSet(void *sprite, int attributes) {
    (void)sprite;
    (void)attributes;
}
__attribute__((weak)) void x1_endPrintExtFunc(int order, int command, void *param) {
    (void)order;
    (void)command;
    (void)param;
}

/* ---- Looking at the frame ---- */
static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s", name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("picture: %s\n", path);
}

static int is_background(int x, int y) {
    const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
    return abs(p[0] - background[0]) <= 3 && abs(p[1] - background[1]) <= 3 && abs(p[2] - background[2]) <= 3;
}

/* Pixels of a rectangle that are not background, and those among them that are bright. */
static int drawn(int x0, int y0, int x1, int y1, int *bright) {
    int x, y, count = 0, light = 0;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            if (is_background(x, y))
                continue;
            count++;
            light += p[0] > 150 && p[1] > 150 && p[2] > 150;
        }
    }
    if (bright)
        *bright = light;
    return count;
}

/* Pixels of a rectangle with the orange of the cursor sprites. */
static int orange(int x0, int y0, int x1, int y1) {
    int x, y, count = 0;
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            count += p[0] > 180 && p[0] > p[2] + 60;
        }
    }
    return count;
}

/* The render pack has the picture of the window texture. */
static int window_texture_ready;

/* Reads the last finished frame. False without the window texture: the picture checks
 * expect the frames and cursors that are drawn from it. */
static int read_frame(void) {
    if (!window_texture_ready)
        return 0;
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    return 1;
}

/* ---- Stepping ---- */
static int frames;

/* One frame of the game: the pad state of the frame, the toolkit's update and draw, and one
 * turn of the render thread, which flushes the text queue into the frame. */
static void step(int circle) {
    x1_PadData[0].pressed = circle ? PAD_CIRCLE : 0;
    x1_TWSYS_update();
    x1_TWSYS_draw();
    x1_xglSleep();
    frames++;
}

/* Steps until the window reaches a state, without the button. Returns the frames it took,
 * or -1 after `limit` frames. */
static int step_until(const TComponent *window, int state, int limit) {
    int count = 0;
    while (window->state != state || !(window->flags & TCOMP_FLAG_WAIT)) {
        if (count++ >= limit)
            return -1;
        step(0);
    }
    return count;
}

/* ---- The records on the host ---- */
static void check_records(void) {
    TComponent *slots[TWSYS_SLOT_COUNT + 1];
    MsgBuffer *buffer;
    int i;

    /* The class word of a script object is the first word, 32 bits wide. */
    CHECK_INT(offsetof(TComponent, class_ref), 0);
    CHECK_INT(sizeof(((TComponent *)0)->class_ref), 4);
    CHECK_INT(offsetof(TMenu, class_ref), 0);
    /* The inline storage of a window takes the largest layout: four line pointers, four
     * lines and the caption. That of a menu keeps the original's room for text. */
    CHECK(sizeof(((TComponent *)0)->lineData) >=
          TWIN_LINE_COUNT_MAX * (sizeof(char *) + TWIN_LINE_BUFFER_SIZE) + TWIN_CAPTION_BUFFER_SIZE);
    CHECK(sizeof(((TMenu *)0)->queryText) >= 0x40C);

    x1_TWSYS_init();
    for (i = 0; i < TWSYS_SLOT_COUNT + 1; i++) {
        slots[i] = x1_TWSYS_createComponent(-1, TCOMP_KIND_SLIDER);
        if (slots[i])
            slots[i]->flags = TCOMP_FLAG_ACTIVE;
    }
    /* Four slots, in the game's range so that a script can hold them, and no fifth. */
    for (i = 0; i < TWSYS_SLOT_COUNT; i++) {
        CHECK(slots[i] != 0);
        CHECK(slots[i] && x1_script_ptr_ok(slots[i], sizeof(TComponent)));
        CHECK(slots[i] && slots[i]->kindAndGroup == ((i << 8) | TCOMP_KIND_SLIDER));
        CHECK(i == 0 || (slots[i] && slots[i] != slots[i - 1]));
    }
    CHECK(slots[TWSYS_SLOT_COUNT] == 0);
    CHECK(x1_TWSYS_createComponent(TWSYS_SLOT_COUNT, 0) == 0);
    CHECK(x1_WIN_checkActiveWindow() == 1);
    x1_TWSYS_setGRPStatus(0, TWSYS_GROUP_UPDATE_OFF);
    CHECK(x1_WIN_checkActiveWindow() == 0);
    CHECK(x1_TWSYS_getGRPStatus(0) == TWSYS_GROUP_UPDATE_OFF);
    x1_TWSYS_setGRPStatus(3, 3);
    x1_TWSYS_init();
    CHECK(x1_TWSYS_getGRPStatus(0) == 0 && x1_TWSYS_getGRPStatus(3) == 0);
    CHECK(x1_WIN_checkActiveWindow() == 0);

    /* A message buffer with a table of entries: the table lies at the start of the
     * workspace and its entries follow it. */
    buffer = x1_MBUF_create(0x80, 3);
    CHECK(buffer != 0);
    if (buffer) {
        CHECK((unsigned char *)buffer->entry_table == buffer->workspace);
        CHECK(buffer->entry_table[0] == buffer->workspace + 3 * sizeof(char *));
        CHECK(buffer->entry_table[2] == buffer->entry_table[0] + 0x100);
        CHECK(buffer->x1_cursor == buffer->entry_table[2] + 0x80);
        x1_MBUF_dispose(buffer);
        CHECK(buffer->active == 0);
    }
}

/* ---- Text helpers and the message converter ---- */
static void check_text(void) {
    unsigned char number[16];
    unsigned char converted[256];
    char wide[32];
    char line[64];
    char *line_end;
    const char *source;
    unsigned char *end;
    MsgQueue queue;
    MsgQueueInfo info;
    unsigned char storage[256];
    unsigned char popped[64];
    int count;

    CHECK_INT(x1_PARSE_int("1234", -1, 10), 1234);
    CHECK_INT(x1_PARSE_int("-56", -1, 10), -56);
    CHECK_INT(x1_PARSE_int("ff", -1, 16), 255);
    CHECK_INT(x1_PARSE_int("99999999999", -1, 10), 0);
    end = x1_STRING_int(number, 0);
    CHECK(end - number == 1 && number[0] == '0');
    end = x1_STRING_int(number, 907);
    CHECK(end - number == 3 && memcmp(number, "907", 3) == 0);
    end = x1_STRING_int(number, -1234);
    CHECK(end - number == 5 && memcmp(number, "-1234", 5) == 0);
    end = x1_STRING_int(number, -2147483647 - 1);
    CHECK(end - number == 11 && memcmp(number, "-2147483648", 11) == 0);
    /* Small letters and digits become their full-width forms. A capital gets 0x60 added
     * and not 0x80, as in the original, which is not its full-width form. */
    x1_STRING_h2zEUC(wide, "a1Z");
    CHECK(memcmp(wide, "\xa3\xe1\xa3\xb1\xa3\xba", 7) == 0);

    /* Tags become compact codes, text stays. */
    x1_MSG_init();
    x1_MSG_convert(converted, sizeof(converted), "ab/[waitkey(7);close()]", -1);
    CHECK(memcmp(converted, "ab/[\x80\x07]/[\x84]", 12) == 0);
    x1_MSG_convert(converted, sizeof(converted), "/[wait(30)]/[clear()]/[color(0xff8040)]x", -1);
    CHECK(memcmp(converted, "/[\x83\x1e]/[\x81]\x0c\xff\x80\x40x", 15) == 0);
    x1_MSG_convert(converted, sizeof(converted), "/[label(Shion)]", -1);
    CHECK(memcmp(converted, "/[\x85Shion\0]", 10) == 0);
    /* The ruby tag writes the callback code with the index of a registered callback, not
     * an address: base text, the reading between two more callbacks, 7 bytes behind each
     * code. */
    x1_MSG_convert(converted, sizeof(converted), "/[ruby(AB/cd)]", -1);
    CHECK(converted[0] == 0x17 && converted[1] == 0 && converted[2] == 0 && converted[3] >= 1);
    CHECK(converted[3] <= FONT_EXT_CODE_FUNCTIONS && memcmp(&converted[4], "\0\0\0\0AB/[\x17", 9) == 0);
    CHECK(converted[13] == 0 && converted[14] == 0 && converted[15] == converted[3]);
    CHECK(converted[16] == 0x10 && converted[19] == 2 && converted[20] == 0x18 && converted[21] == 1);
    CHECK_INT(x1_MSG_getSize(converted), 35);
    /* The size of a text ends at its terminator, whatever the argument of a tag is. */
    memset(converted, ']', sizeof(converted));
    x1_MSG_convert(converted, sizeof(converted), "ab/[wait(5)]", -1);
    CHECK_INT(x1_MSG_getSize(converted), 7);
    x1_MSG_convert(converted, sizeof(converted), "/[waitkey(0)]/[label(A/B)]c", -1);
    CHECK_INT(x1_MSG_getSize(converted), 14);

    /* The queue hands out characters up to a limit, a newline or a tag. */
    memset(&queue, 0, sizeof(queue));
    queue.buffer = storage;
    queue.size = sizeof(storage);
    queue.limit = 400;
    x1_MSG_convert(converted, sizeof(converted), "Hi\nyou/[wait(5)]", -1);
    CHECK_INT(x1_MSG_queuePush(&queue, converted, sizeof(converted), -1), 11);
    x1_MSG_queueGetInfo(&queue, &info, 0);
    CHECK(info.lines == 2 && info.count == 3);
    count = x1_MSG_queuePop(&queue, popped, 2);
    CHECK(count == 4 && queue.count == 2 && queue.last == 0 && queue.width > 0 && queue.width < 40);
    CHECK(memcmp(popped, "\xa3\xc8\xa3\xe9", 5) == 0); /* the full-width letters of "Hi" */
    count = x1_MSG_queuePop(&queue, popped, 2);
    CHECK(count == 1 && queue.last == '\n');
    x1_MSG_queueReset(&queue, 10);
    CHECK(queue.count == 0 && queue.width == 0 && queue.head == 3);
    count = x1_MSG_queuePop(&queue, popped, 24);
    CHECK(count == 6 && queue.last == 0x83 && queue.label.value == 5);
    CHECK(queue.head == queue.tail);

    /* A line copy stops at the newline and reports the rest. */
    line_end = line;
    source = "ab\ncd";
    CHECK(x1_MSG_copyln(&line_end, &source, 0) > 0);
    CHECK(line_end - line == 4 && source != 0 && strcmp(source, "cd") == 0);
    line_end = line;
    x1_MSG_copyln(&line_end, &source, 0);
    CHECK(source == 0);
}

/* ---- The conversation window ---- */
/* Five lines for a box of three, each ended by a newline, so that the box fills once and
 * the text goes on behind the wait. */
static const char cf_text[] = "First line of the window.\nSecond line, a bit longer than it.\nThird line fills the "
                              "box.\nFourth line comes after Circle.\nFifth.";

static void check_cf_window(void) {
    TComponent *window;
    EwMaskWidget *mask;
    EwWidget *frame_widget, *cursor;
    char third_line[TWIN_LINE_BUFFER_SIZE];
    int count, bright, i;
    uint32_t flips;

    x1_MSG_init();
    x1_TWSYS_init();
    window = x1_TWIN_create2(-1);
    CHECK(window != 0);
    if (!window)
        return;
    x1_TWIN_initCF(window);
    /* As the talk code does: the window stays at its place at the bottom. */
    window->flags &= ~TCOMP_FLAG_FOLLOW_OWNER;
    CHECK_INT(window->kindAndGroup & TCOMP_KIND_MASK, TCOMP_KIND_TEXT_FIELD);
    CHECK_INT(window->state, TCOMP_STATE_OPENING);
    CHECK_INT(window->pixelWidth, TWIN_CF_WIDTH);
    CHECK_INT(window->pixelHeight, TWIN_CF_HEIGHT);
    CHECK_INT(window->line_count, TWIN_LINE_COUNT);
    CHECK(window->x == 16.0f && window->y == 305.0f);
    CHECK(window->lineBufferPointers == window->lineData);
    CHECK(window->lineBufferPointers[0] == (char *)(window->lineData + 3));
    CHECK(window->lineBufferPointers[2] == window->lineBufferPointers[0] + 2 * TWIN_LINE_BUFFER_SIZE);
    CHECK(window->textOutput == window->lineBufferPointers[2] + TWIN_LINE_BUFFER_SIZE);
    CHECK(window->textScratchBuffer == window->textOutput + TWIN_CAPTION_BUFFER_SIZE);
    CHECK(window->textScratchBuffer < (char *)(window->lineData + sizeof(window->lineData) / sizeof(char *)));
    CHECK(window->rootWidget != 0 && window->rootWidget->type == EW_TYPE_CONTAINER);
    CHECK(window->rootWidget->x1_container.children == window->widgets);
    for (i = TWIN_WIDGET_CLIP; i <= TWIN_WIDGET_CURSOR; i++)
        CHECK(window->widgets[i] != 0 && (window->widgets[i]->flags & EW_FLAG_CHILD));
    mask = (EwMaskWidget *)window->widgets[TWIN_WIDGET_MASK];
    frame_widget = window->widgets[TWIN_WIDGET_FRAME];
    cursor = window->widgets[TWIN_WIDGET_CURSOR];
    CHECK_INT(mask->mask.fix, EW_MASK_FIX_FULL);

    x1_MSG_print2(window, cf_text, -1);
    x1_MSG_print2(window, "/[waitkey(7);close()]", -1);
    CHECK(window->queue.tail > 100 && window->queue.head == 0);

    /* Opening: one frame arms the state, then the timer counts to TCOMP_OPEN_FRAMES. No
     * text is taken and nothing of the window is drawn meanwhile. */
    count = 0;
    while (!(window->flags & TCOMP_FLAG_OPEN) && count < 100) {
        CHECK_INT(window->state, TCOMP_STATE_OPENING);
        CHECK(window->queue.head == 0);
        CHECK(!(frame_widget->flags & EW_FLAG_VISIBLE));
        step(0);
        count++;
        if (count == 1)
            CHECK((window->flags & TCOMP_FLAG_WAIT) && window->waitFrames == 0);
        if (count == TCOMP_OPEN_FRAMES && read_frame())
            CHECK_INT(drawn(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 0), 0);
    }
    /* The frame that ends the opening already draws the box, still without text. */
    CHECK_INT(count, 1 + TCOMP_OPEN_FRAMES);
    CHECK_INT(window->state, TCOMP_STATE_IDLE);
    CHECK(frame_widget->flags & EW_FLAG_VISIBLE);
    CHECK_INT(window->queue.count, 0);
    if (read_frame()) {
        CHECK_INT(drawn(32, 353, 32 + 460, 353 + 80, &bright), 460 * 80);
        CHECK_INT(bright, 0);
    }

    /* Open: two characters a frame, and the mask's intensities fall by 4 a frame from 0x80
     * to 1, which lets the text appear. */
    step(0);
    CHECK_INT(window->queue.count, 2);
    CHECK_INT(mask->mask.fix, 0x7c7c00);
    CHECK(frame_widget->flags & EW_FLAG_VISIBLE);
    CHECK(frame_widget->x == 32 && frame_widget->y == 305 + 48 && frame_widget->width == TWIN_CF_WIDTH);
    CHECK(frame_widget->drawValue == EW_ORDER_FRAME && mask->z == EW_ORDER_MASK);
    step(0);
    CHECK_INT(window->queue.count, 4);
    CHECK(strlen(window->lineBufferPointers[0]) == 8); /* four full-width characters */
    /* The text is blended by the alpha that the mask left in the frame: with the mask
     * nearly full the four characters are there but faint. */
    if (read_frame()) {
        CHECK_INT(drawn(44, 357, 480, 379, &bright), 436 * 22);
        CHECK_INT(bright, 0);
    }
    for (i = 2; i < 32; i++)
        step(0);
    CHECK_INT(mask->mask.fix, EW_MASK_FIX_NONE);
    if (read_frame()) {
        drawn(44, 357, 480, 379, &bright);
        CHECK(bright > 150);
    }

    /* The box fills: three lines, then the wait for the button with the cursor shown. */
    count = step_until(window, TCOMP_STATE_WAIT_SCROLL, 400);
    CHECK(count > 0);
    CHECK_INT(window->currentLineIndex, 2);
    CHECK_INT(window->currentPage, 2);
    CHECK(strlen(window->lineBufferPointers[0]) > 20 && strlen(window->lineBufferPointers[2]) > 20);
    CHECK(window->lineWidths[0] > 100 && window->lineWidths[0] < TWIN_CF_WIDTH - 24);
    strcpy(third_line, window->lineBufferPointers[2]);
    flips = x1_frame_flips();
    for (i = 0; i < 20; i++)
        step(0);
    CHECK_INT(window->state, TCOMP_STATE_WAIT_SCROLL);
    CHECK_INT(window->waitFrames, 20);
    CHECK(x1_frame_flips() == flips + 20);
    CHECK(cursor->flags & EW_FLAG_VISIBLE);
    CHECK(cursor->y == 2 * TWIN_CF_LINE_PITCH + 305 + 60);
    if (read_frame()) {
        write_picture("test_x1_window_cf.png");
        /* The middle of the frame is drawn over the whole box, and its border around it. */
        CHECK_INT(drawn(32, 353, 32 + 460, 353 + 80, 0), 460 * 80);
        /* The border is a line of two pixels inside pieces of 16, on all four sides and
         * around the corners. */
        CHECK_INT(drawn(32, 353 - 16, 32 + 460, 353, 0), 460 * 2);
        CHECK_INT(drawn(32 - 16, 353, 32, 353 + 80, 0), 80 * 2);
        CHECK_INT(drawn(32 + 460, 353, 32 + 460 + 16, 353 + 80, 0), 80 * 2);
        CHECK_INT(drawn(32, 353 + 80, 32 + 460, ZR_GAME_HEIGHT, 0), 460 * 2);
        CHECK(drawn(16, 337, 32, 353, 0) > 0 && drawn(492, 433, 508, 448, 0) > 0);
        /* The cursor behind the third line: a cell of 16 pixels with the orange arrow. */
        CHECK(cursor->x > 44 + 100 && cursor->x < 480);
        CHECK(orange(cursor->x, cursor->y, cursor->x + 16, cursor->y + 16) > 30);
        CHECK_INT(orange(cursor->x + 16, 353, 492, 433), 0);
        /* Nothing far from the window. */
        CHECK_INT(drawn(0, 0, ZR_GAME_WIDTH, 320, 0), 0);
        /* Three lines of bright text inside the box. */
        for (i = 0; i < 3; i++) {
            drawn(44, 357 + i * 24, 480, 357 + i * 24 + 22, &bright);
            CHECK(bright > 150);
        }
    }

    /* Circle: the lines scroll up by one over five frames, the oldest line's buffer becomes
     * the new last line, and the text goes on. */
    step(1);
    CHECK_INT(window->state, TCOMP_STATE_SCROLL_LINE);
    CHECK(!(cursor->flags & EW_FLAG_VISIBLE));
    for (i = 0; i < 4; i++) {
        step(0);
        CHECK_INT(window->state, TCOMP_STATE_SCROLL_LINE);
        CHECK_INT((short)window->textVerticalOffset, -6 * i);
        /* 18 pixels up the first line reaches over the top of the box, and the clip of the
         * text (the frame widget's rectangle) cuts it there: no text above the box. */
        if (i == 3 && read_frame()) {
            write_picture("test_x1_window_scroll_clip.png");
            drawn(44, 357 - 18, 480, 357, &bright);
            CHECK(bright > 20);
            drawn(44, 320, 480, 351, &bright);
            CHECK_INT(bright, 0);
        }
    }
    step(0);
    CHECK_INT(window->state, TCOMP_STATE_IDLE);
    CHECK_INT(window->textVerticalOffset, 0);
    CHECK_INT(window->currentPage, 0);
    CHECK(strcmp(window->lineBufferPointers[1], third_line) == 0);
    CHECK(window->lineBufferPointers[2][0] == 0);

    /* The rest: the fourth line, a scroll without a wait, the fifth, then the wait for the
     * button that the waitkey tag asks for. */
    count = step_until(window, TCOMP_STATE_WAIT_RESULT, 400);
    CHECK(count > 20);
    CHECK_INT(window->pendingMessage, 7);
    CHECK_INT(window->closeState, 0);
    if (read_frame())
        write_picture("test_x1_window_cf_end.png");
    step(1);
    CHECK_INT(window->closeState, 7);
    CHECK_INT(window->state, TCOMP_STATE_IDLE);

    /* The close tag is taken in the next frame, which also arms the closing with
     * TCOMP_CLOSE_FRAMES. The timer then runs below zero and the window is released with
     * 255 as its result. Until then its widgets stay as they were last placed, so the box
     * stays in the picture. */
    step(0);
    CHECK_INT(window->state, TCOMP_STATE_CLOSING);
    CHECK(window->flags & TCOMP_FLAG_WAIT);
    CHECK_INT(window->waitFrames, TCOMP_CLOSE_FRAMES);
    count = 0;
    while ((window->flags & TCOMP_FLAG_ACTIVE) && count < 100) {
        CHECK(frame_widget->flags & EW_FLAG_VISIBLE);
        step(0);
        count++;
        if (count == TCOMP_CLOSE_FRAMES && read_frame())
            CHECK_INT(drawn(32, 353, 32 + 460, 353 + 80, 0), 460 * 80);
    }
    CHECK_INT(count, TCOMP_CLOSE_FRAMES + 1);
    CHECK_INT(window->closeState, 255);
    CHECK(!(window->flags & TCOMP_FLAG_OPEN));
    CHECK(window->messageBuffer[0]->active == 0);
    CHECK(frame_widget->flags == 0 && mask->flags == 0 && window->rootWidget->flags == 0);
    CHECK(x1_WIN_checkActiveWindow() == 0);
    step(0);
    if (read_frame())
        CHECK_INT(drawn(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 0), 0);
}

/* ---- The scene window ---- */
static void check_scene_window(void) {
    TComponent *window;
    EwWidget *cursor;
    EwLabelWidget *label;
    int count, bright, i;

    x1_MSG_init();
    x1_TWSYS_init();
    window = x1_TWIN_create2(-1);
    CHECK(window != 0);
    if (!window)
        return;
    x1_TWIN_initScene(window);
    CHECK_INT(window->kindAndGroup, TCOMP_KIND_TEXT_SCENE);
    CHECK_INT(window->pixelWidth, TWIN_SCENE_WIDTH);
    CHECK_INT(window->line_pitch, TWIN_SCENE_LINE_PITCH);
    CHECK(window->x == 0.0f && window->y == TWIN_SCENE_Y);
    cursor = window->widgets[TWIN_WIDGET_CURSOR];
    label = (EwLabelWidget *)window->widgets[TWIN_WIDGET_LABEL];

    /* Two pages of three lines. */
    x1_MSG_print2(window, "Page one, line one.\nPage one, line two.\nPage one, line three.\n", -1);
    x1_MSG_print2(window, "Page two, line one.\nPage two, the end./[waitkey(3);close()]", -1);

    for (count = 0; !(window->flags & TCOMP_FLAG_OPEN) && count < 100; count++)
        step(0);
    CHECK_INT(count, 1 + TCOMP_OPEN_FRAMES);

    /* A scene window takes its text a box at a time: the first frame after the opening
     * fills the three lines and asks for the button. */
    step(0);
    CHECK_INT(window->state, TCOMP_STATE_WAIT_SCENE);
    CHECK_INT(window->currentLineIndex, 2);
    CHECK(strlen(window->lineBufferPointers[0]) > 20 && strlen(window->lineBufferPointers[2]) > 20);
    CHECK(window->queue.head > 0 && window->queue.head < window->queue.tail);
    for (i = 0; i < 10; i++)
        step(0);
    CHECK_INT(window->state, TCOMP_STATE_WAIT_SCENE);
    CHECK(cursor->flags & EW_FLAG_VISIBLE);
    CHECK(label->lineWidths == window->lineWidths && label->linePitch == 26);
    if (read_frame()) {
        write_picture("test_x1_window_scene.png");
        /* No frame: three centered lines of text and the cursor below the picture's middle. */
        for (i = 0; i < 3; i++) {
            CHECK(drawn(120, 344 + i * 26, 400, 344 + i * 26 + 24, &bright) > 300);
            CHECK(bright > 150);
        }
        CHECK_INT(drawn(0, 0, ZR_GAME_WIDTH, 330, 0), 0);
        CHECK_INT(drawn(0, 344, 60, 420, 0), 0);
    }

    /* Circle empties the box, and the second page follows. */
    step(1);
    CHECK_INT(window->state, TCOMP_STATE_IDLE);
    CHECK(window->lineBufferPointers[0][0] == 0 && window->lineBufferPointers[2][0] == 0);
    CHECK_INT(window->currentLineIndex, 0);
    step(0);
    CHECK_INT(window->state, TCOMP_STATE_WAIT_RESULT);
    CHECK_INT(window->currentLineIndex, 1);
    CHECK(strlen(window->lineBufferPointers[1]) > 20 && window->lineBufferPointers[2][0] == 0);
    step(0);
    step(1);
    CHECK_INT(window->closeState, 3);
    step(0);
    CHECK_INT(window->state, TCOMP_STATE_CLOSING);
    for (count = 0; (window->flags & TCOMP_FLAG_ACTIVE) && count < 100; count++)
        step(0);
    CHECK_INT(count, TCOMP_CLOSE_FRAMES + 1);
    CHECK_INT(window->closeState, 255);
}

/* ---- The menu and the slider ---- */
static void check_menu_and_slider(void) {
    TComponent *component, *slider;
    TMenu *menu;
    char *queries[2];
    char query_one[] = "Which way?";
    char query_two[] = "Choose.";
    int count, i;

    x1_MSG_init();
    x1_TWSYS_init();
    component = x1_TMENU_create(-1);
    CHECK(component != 0);
    if (!component)
        return;
    menu = (TMenu *)component;
    CHECK_INT(component->kindAndGroup & TCOMP_KIND_MASK, TCOMP_KIND_MENU);
    CHECK(menu->x == 48.0f && menu->y == 64.0f);
    CHECK(menu->nextQueryId == menu->queryText && menu->itemTexts == menu->itemStorage);
    CHECK(menu->queryLines == menu->queryLineStorage && menu->queryLines[0] != 0);
    x1_TMENU_addItem(menu, "North\nSouth\nStay here");
    CHECK_INT(menu->itemCount, 3);
    CHECK(menu->itemTexts[0] == menu->queryText && menu->itemTexts[2] > menu->itemTexts[1]);
    CHECK(menu->width > 56 && menu->height == 4 * TMENU_LINE_HEIGHT + 4);
    x1_TMENU_setItem(menu, -1, "\xa3\xc1");
    CHECK_INT(menu->itemCount, 4);
    /* A query of one word: nothing sets the wrap limit of a menu's queue, so a space ends
     * the line. */
    x1_TMENU_addQuery(menu, "Direction?");
    CHECK(menu->activeQueryId != 0 && menu->queryQueue.tail == 10);

    /* The opening is the one of the windows. The menu then shows its query and takes input. */
    for (count = 0; menu->state == TCOMP_STATE_OPENING && count < 100; count++)
        step(0);
    CHECK_INT(count, 1 + TCOMP_OPEN_FRAMES);
    CHECK_INT(menu->state, TCOMP_STATE_REVEAL);
    CHECK_INT(menu->queryLineCount, 1);
    for (count = 0; (menu->state != TCOMP_STATE_INPUT || !(menu->flags & TCOMP_FLAG_WAIT)) && count < 100; count++)
        step(0);
    CHECK(count < 100);
    CHECK_INT(strlen(menu->queryLines[0]), 20);
    CHECK(menu->widgets[TMENU_WIDGET_FRAME]->flags & EW_FLAG_VISIBLE);
    CHECK(menu->widgets[TMENU_WIDGET_CURSOR]->flags & EW_FLAG_VISIBLE);
    if (read_frame()) {
        write_picture("test_x1_window_menu.png");
        CHECK(drawn(64, 80, 64 + menu->width, 80 + menu->height, 0) == menu->width * menu->height);
        /* The selection cursor in front of the first item, below the query. */
        CHECK(orange(64, 80 + 36, 64 + 24, 80 + 36 + 24) > 30);
    }
    /* Down twice, then Circle: the third item, a sound for each key, and the menu closes. */
    for (i = 0; i < 2; i++) {
        x1_PadData[0].direction_repeated = PAD_DOWN;
        step(0);
        x1_PadData[0].direction_repeated = 0;
    }
    CHECK_INT(menu->selectedItem, 2);
    x1_PadData[0].direction_pressed = PAD_CIRCLE;
    step(0);
    x1_PadData[0].direction_pressed = 0;
    CHECK_INT(menu->state, TCOMP_STATE_DONE);
    CHECK_INT(sound_effects, 3);
    for (count = 0; (menu->flags & TCOMP_FLAG_ACTIVE) && count < 100; count++)
        step(0);
    CHECK_INT(count, 2 + 1 + TCOMP_CLOSE_FRAMES + 1);
    CHECK_INT(menu->selectedItem, 2);
    CHECK_INT(menu->selectionResult, 0);

    /* The query of several texts: its rows lie in the menu's workspace behind a table of
     * row pointers, which is aligned for pointers. */
    component = x1_TMENU_create(0);
    menu = (TMenu *)component;
    queries[0] = query_one;
    queries[1] = query_two;
    x1_TMENU_addQuery2(menu, queries, 2);
    CHECK_INT(menu->queryLineCount, 2);
    CHECK_INT(menu->rowWidth, 10);
    CHECK(memcmp(menu->queryText, "Which way?\nChoose.\0", 20) == 0);
    CHECK((char *)menu->queryLines > menu->queryText && (char *)menu->queryLines < menu->queryText + 32);
    CHECK(((char *)menu->queryLines - menu->queryText) % sizeof(char *) == 0);
    CHECK(menu->queryLines[0] == (char *)(menu->queryLines + 2));
    CHECK(menu->queryLines[1] == menu->queryLines[0] + 10 + 32);
    CHECK(menu->nextQueryId == menu->queryLines[1] + 10 + 32);
    x1_TMENU_dispose(menu);

    /* The slider: opening, steps of 1 and 10 within its limits, Circle, closing. */
    x1_TWSYS_init();
    slider = x1_TSLIDER_create(-1);
    CHECK(slider != 0);
    if (!slider)
        return;
    CHECK_INT(slider->valueOffset, offsetof(TComponent, value));
    slider->value = 500;
    x1_TSLIDER_init(slider);
    CHECK_INT(slider->value, 100);
    CHECK_INT(slider->pixelWidth, 4 * 10 + 16);
    for (count = 0; slider->state == TCOMP_STATE_OPENING && count < 100; count++)
        step(0);
    CHECK_INT(count, 1 + TCOMP_OPEN_FRAMES);
    CHECK_INT(slider->state, TCOMP_STATE_INPUT);
    step(0);
    x1_PadData[0].repeated = PAD_LEFT;
    step(0);
    CHECK_INT(slider->value, 90);
    x1_PadData[0].repeated = PAD_UP;
    step(0);
    step(0);
    CHECK_INT(slider->value, 92);
    x1_PadData[0].repeated = 0;
    if (read_frame()) {
        int bright;
        write_picture("test_x1_window_slider.png");
        /* The value in full-width digits, right aligned in a field of four. */
        drawn(48 + 10 + 40, 64 + 8, 48 + 10 + 80, 64 + 8 + 24, &bright);
        CHECK(bright > 60);
        CHECK_INT(drawn(48, 64, 48 + 10 + 38, 64 + 32, 0), 0);
    }
    step(1);
    CHECK_INT(slider->state, TCOMP_STATE_DONE);
    for (count = 0; (slider->flags & TCOMP_FLAG_ACTIVE) && count < 100; count++)
        step(0);
    CHECK_INT(count, 2 + 1 + TCOMP_CLOSE_FRAMES + 1);
    CHECK_INT(slider->value, 92);
}

/* ---- The paged message of the menu screens ---- */
static void check_e_message(void) {
    static const char text[] = "One\x1fTwo two\x1fThree";
    EMessageParam message;
    int frames_of_page;

    memset(&message, 0, sizeof(message));
    x1_eMessageSet(&message, 0);
    CHECK(message.flags == EMESSAGE_FLAG_HEADER && message.wrap_width_half == 240 && message.mode == E_MODE_INIT);
    message.page_available = 1;
    x1_eMessageTextChange(&message, text);
    CHECK_INT(message.page_count, 2);
    CHECK_INT(x1_eMessageNextGyouMaxGet("a\nb\nc\x1f"
                                        "d"),
              3);

    /* A page opens a glyph a frame and is done when all of it was printed. */
    x1_eMessageModeChange(&message, E_MODE_OPEN_START);
    for (frames_of_page = 0; message.mode != E_MODE_RUN_STEP && frames_of_page < 50; frames_of_page++)
        x1_eMessageMain(&message);
    CHECK_INT(frames_of_page, 3 + 2);
    CHECK(message.flags & EMESSAGE_FLAG_PAGE_DONE);
    CHECK(cursol_shown > 0);
    /* The next page, then the last, then no more. */
    CHECK_INT(x1_eMessageNextPage(&message, 0), 1);
    CHECK(message.page_index == 1 && message.mode == E_MODE_OPEN_START);
    x1_eMessageMain(&message);
    /* While a page is still appearing the button shows all of it at once. */
    CHECK(!(message.flags & EMESSAGE_FLAG_PAGE_DONE));
    CHECK_INT(x1_eMessageNextPage(&message, 0), 1);
    CHECK(message.page_index == 1 && message.mode == E_MODE_SHOW_START);
    x1_eMessageMain(&message);
    CHECK(message.flags & EMESSAGE_FLAG_PAGE_DONE);
    CHECK_INT(x1_eMessageNextPage(&message, 0), 1);
    CHECK_INT(message.page_index, 2);
    x1_eMessageMain(&message);
    x1_eMessageModeChange(&message, E_MODE_SHOW_START);
    x1_eMessageMain(&message);
    CHECK_INT(x1_eMessageNextPage(&message, 0), 0);
    CHECK_INT(message.page_index, 2);
    x1_eMessageNextPage(&message, 1);
    CHECK_INT(message.page_index, 0);
    /* The text queue takes what the message printed with the next flush. */
    x1_xglSleep();
}

/* The control thread. Each x1_xglSleep is one turn of the render thread, so one frame. */
void x1_ControlEntry(void *argument) {
    int texture_width = 0, texture_height = 0;
    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep(); /* the render thread initialises on its first turn */

    x1_xglFontInitial();
    CHECK(x1_font_twin_ready());
    {
        window_texture_ready = x1_window_texture(&texture_width, &texture_height) != 0;
        if (window_texture_ready) {
            printf("window texture: %d by %d\n", texture_width, texture_height);
            /* The frame pieces and the cursor cells lie inside it. */
            CHECK(texture_width >= 160 && texture_height >= 208);
        } else {
            printf("the render pack has no picture of the window texture (data\\endou\\cfwin.xtx read as 8-bit "
                   "indices): write the pack again with 'zconv twins'. The picture checks are left out\n");
        }
    }
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80203010u);
    x1_xglSleep();

    check_records();
    check_text();
    check_cf_window();
    check_scene_window();
    check_menu_and_slider();
    check_e_message();
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);
    x1_window_texture_close();

    zrt_coop_request_exit(0);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d frames, %d failures\n", frames, failures);
    if (failures)
        return 1;
    /* Only the state checks ran: not a pass of the whole test. */
    return window_texture_ready ? 0 : 77;
}
