/* The window texture and the text clip for the window toolkit. See x1_window.h. */
#include "x1_window.h"

#include "x1_boot.h"
#include "x1_picture.h"
#include "zohar/zlog.h"

#define X1_PENDING __attribute__((weak))

/* The buffer of the window textures (main/window_tex_load.c): slot 0 is the field's window
 * texture, data\\endou\\cfwin.xtx, which WindowTexLoad reads to it. */
unsigned char *x1_WindowTexAddrGet(int texture_slot);

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x1.window");
    return channel;
}

ZrImage *x1_window_texture(int *width, int *height) {
    static int noted_no_set, noted_no_image;
    const unsigned char *buffer = x1_WindowTexAddrGet(0);
    X1TextureSet *set = buffer ? x1_picture_set(buffer) : 0;
    ZrImage *image;

    if (!set) {
        if (!noted_no_set) {
            noted_no_set = 1;
            zlog_write(log_channel(), ZLOG_ERROR, "no window texture: windows are drawn without their frames");
        }
        return 0;
    }
    image = x1_texture_set_image(set, X1_WINDOW_TEXTURE_BASE_BLOCK, X1_WINDOW_TEXTURE_BUFFER_WIDTH,
                                 X1_TEXTURE_FORMAT_INDEX_8, width, height);
    if (!image && !noted_no_image) {
        noted_no_image = 1;
        zlog_write(log_channel(), ZLOG_ERROR, "the twin of '%s' has no image of the window that the toolkit samples",
                   x1_picture_set_path(buffer));
    }
    return image;
}

/* The set belongs to the buffer it was read to (x1_picture.h), which closes it. */
void x1_window_texture_close(void) {}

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
