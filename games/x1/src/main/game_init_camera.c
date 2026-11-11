#include "common.h"
#include "shared.h"
#include "main/xgl_studio.h"
#include "game_init_camera.h"
#include "main/game_init_camera.h"
#include "main/xgl_font.h"
#include "main/xgl_light.h"
#include "camera.h"
#include "main/xgl_pad.h"
#include "x1_debug_text.h"

/* The pad records of main/xgl_pad.c. */
extern XglPadRecord x1_PadData[2];

#define NULL ((void *)0)

typedef struct PADKeyResult {
    u16 held;
    u16 pressed;
    u16 repeat;
    u16 other_buttons;
    u8 flags[8];
} PADKeyResult;




static int dbCX = 0;

static int dbCY = 0;

/* Debug text printer: depth (the 24-bit maximum), default line height, the
 * buffer a formatted line is built in, and the font flags that mean debug
 * text is on. */
#define DB_DEPTH 0x00FFFFFF
#define DB_LINE_HEIGHT 24
#define DB_LINE_BUFFER_SIZE 0x100
#define DB_PATH_PREFIX_SIZE 0x80
#define DB_FONT_FLAGS_ON 3

static int dbCZ = DB_DEPTH;

static int dbCH = DB_LINE_HEIGHT;

static int dbMODE = 0;

/* Resets the tcamera table, sets camera 0's offsets and constraints, and activates only studio camera 0. */
void x1_GAME_initCamera(void) {
    StudioCamera *studio_camera;
    CameraWork *camera;
    float translation_z;
    float translation_y;
    float view_height;

    x1_TCAMERA_init();
    translation_z = 4.0f;
    translation_y = 2.0f;
    view_height = 1.4f;
    camera = &x1_tcamera[0];
    camera->view.constant.offset.y = view_height;
    camera->translate.constant.offset.z = translation_z;
    camera->translate.constant.offset.y = translation_y;
    camera->mode[CAMERA_CHANNEL_TRANSLATE] = CAMERA_MODE_CONSTANT;
    camera->mode[CAMERA_CHANNEL_VIEW] = CAMERA_MODE_CONSTANT;
    /* Both channels follow the position of actor 0. The original stored the
     * actor's address and left the reference mode as it was: mode 0, which
     * reads the second quadword of the actor, its position. Here the
     * reference is the position itself, which reference mode 1 reads. */
    camera->translate.constant.reference_position = &x1_actor[0].position;
    camera->translate.constant.reference_mode = 1;
    camera->view.constant.reference_position = &x1_actor[0].position;
    camera->view.constant.reference_mode = 1;
    camera->view.constant.offset.x = 0.0f;
    camera->view.constant.offset.z = 0.0f;
    camera->translate.constant.offset.x = 0.0f;

    x1_xglStudioGetCamera(&studio_camera, 0);
    studio_camera->active = 1;
    x1_xglStudioGetCamera(&studio_camera, 1);
    studio_camera->active = 0;
    x1_xglStudioGetCamera(&studio_camera, 2);
    studio_camera->active = 0;
    x1_xglStudioGetCamera(&studio_camera, 3);
    studio_camera->active = 0;
}

void x1_GAME_initLight(void) {
    StudioLight *light;

    x1_xglStudioGetLight(&light);
    x1_xglLightSetDefault(light);
}

/* Returns the last occurrence of `character` in the first `length` bytes of `string`, or 0. */
char *x1_STR_indexReverse(char *string, int length, int character) {
    int index = (int)((unsigned int)length - 1U);

    while (index >= 0) {
        char *x1_cursor = &string[index];
        const x1_s64 current_character = *x1_cursor;

        --index;
        if (current_character == character)
            return x1_cursor;
    }
    return 0;
}

/* Copies pad `pad_index`'s button words masked by `button_mask` into `result`, and clears its flags. */
void x1_PAD_getKey(PADKeyResult *result, int pad_index, unsigned int button_mask) {
    XglPadRecord *pad = &x1_PadData[pad_index];

    result->held = pad->buttons & button_mask;
    result->pressed = pad->pressed & button_mask;
    result->repeat = pad->repeated & button_mask;
    result->other_buttons = pad->released & button_mask;
    result->flags[0] = 0;
    result->flags[1] = 0;
    result->flags[4] = 0;
    result->flags[5] = 0;
    result->flags[2] = 0;
    result->flags[3] = 0;
    result->flags[6] = 0;
    result->flags[7] = 0;
}

void x1_DB_cmode(int mode) {
    dbMODE = mode;
}

/* Sets the debug text cursor to (x * 2, y * 2) and restores the default line height. */
void x1_DB_reset(int x, int y) {
    dbCX = x << 1;
    dbCY = y << 1;
    dbCH = DB_LINE_HEIGHT;
}

/* Sets the debug text cursor to (x * 2, y * 2) with a line height of line_height * 2. */
void x1_DB_reset2(int x, int y, int line_height) {
    dbCX = x << 1;
    dbCY = y << 1;
    dbCH = line_height << 1;
}

void x1_DB_incPos(int x, int y) {
    dbCX += x;
    dbCY += y;
}

/* Prints `text` at the debug cursor while debug text is enabled. */
void x1_DB_params(const char *text) {
    if ((x1_xglFontGetFlags() & DB_FONT_FLAGS_ON) == DB_FONT_FLAGS_ON) {
        x1_xglFontPrint(dbCX, dbCY, dbCZ, text);
    }
}

/*
 * Formats a line and prints it at the debug cursor while debug text is enabled, then
 * moves the cursor down one line.  The text is drawn only in mode 0.
 */
void x1_DB_println(const char *format, ...) {
    va_list args;
    char buffer[DB_LINE_BUFFER_SIZE];

    if ((x1_xglFontGetFlags() & DB_FONT_FLAGS_ON) == DB_FONT_FLAGS_ON) {
        va_start(args, format);
        x1_debug_text_vsprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        if (dbMODE == 0) {
            x1_xglFontPrint(dbCX, dbCY, dbCZ, buffer);
        }
        dbCY += dbCH;
    }
}

/* Formats a line, prints it at the debug cursor, moves the cursor down one line, and returns 0. */
int x1_DB_printf(const char *format, ...) {
    va_list args;
    char buffer[DB_LINE_BUFFER_SIZE];

    if ((x1_xglFontGetFlags() & DB_FONT_FLAGS_ON) != DB_FONT_FLAGS_ON) {
        return 0;
    }
    va_start(args, format);
    x1_debug_text_vsprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    x1_xglFontPrint(dbCX, dbCY, dbCZ, buffer);
    dbCY += dbCH;
    return 0;
}

/*
 * Writes `path` to `destination`.  A path longer than `max_width` is shortened to its
 * first directory, "...", and its last component.
 */
void x1_DB_pathGetShortPath(char *destination, const char *path, int max_width) {
    char prefix[DB_PATH_PREFIX_SIZE];
    char *first_slash;
    const char *last_slash;
    int prefix_length;

    if (max_width < (int)strlen(path)) {
        prefix[0] = '\0';
        first_slash = strchr(path, '/');
        if (first_slash != 0) {
            prefix_length = first_slash - path + 1;
            strncpy(prefix, path, prefix_length);
            prefix[prefix_length] = '\0';
        }
        last_slash = strrchr(path, '/');
        sprintf(destination, "%s...%s\n", prefix, last_slash != 0 ? last_slash : path);
    } else {
        sprintf(destination, "%s\n", path);
    }
}

/* Returns the part of `path` after its last slash, or `path` itself when it has no slash. */
char *x1_DB_pathFindName(char *path) {
    char *slash = strrchr(path, '/');

    return (slash != NULL) ? (slash + 1) : path;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
/* JP: 遠藤
 * EN: Endo */
const char x1_GameEndouTestTitleText[8] = "\031\000\261\363\306\243";
