/* The window texture and the text clip for the window toolkit. See x1_window.h. */
#include "x1_window.h"

#include "x1_boot.h"
#include "zohar/zlog.h"

#define X1_PENDING __attribute__((weak))

static const char window_set_path[] = "data\\endou\\cfwin.xtx";

static X1TextureSet *window_set;
static int window_set_missing;

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x1.window");
    return channel;
}

ZrImage *x1_window_texture(int *width, int *height) {
    ZrImage *image;

    if (!window_set && !window_set_missing) {
        window_set = x1_texture_set_open(window_set_path);
        if (!window_set) {
            window_set_missing = 1;
            zlog_write(log_channel(), ZLOG_ERROR, "no window texture: windows are drawn without their frames");
        }
    }
    if (!window_set)
        return 0;
    image = x1_texture_set_image(window_set, X1_WINDOW_TEXTURE_BASE_BLOCK, X1_WINDOW_TEXTURE_BUFFER_WIDTH,
                                 X1_TEXTURE_FORMAT_INDEX_8, width, height);
    if (!image && !window_set_missing) {
        window_set_missing = 1;
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' has no image of the window that the toolkit samples",
                   window_set_path);
    }
    return image;
}

void x1_window_texture_close(void) {
    x1_texture_set_close(window_set);
    window_set = 0;
    window_set_missing = 0;
}

/* The clip of the text belongs to the font module (main/xgl_font.c). */
X1_PENDING void x1_font_clip(struct FontDrawCursor *x1_cursor, int x, int y, int width, int height) {
    static int noted;
    (void)x1_cursor;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    if (!noted) {
        noted = 1;
        zlog_write(log_channel(), ZLOG_INFO, "not ported yet: the clip rectangle of window text");
    }
}
