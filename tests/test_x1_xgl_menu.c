/* The system library's debug menus (xgl_menu.c): a list menu tree opened, animated, driven
 * with the pad and closed, with the rows it prints through the debug font recorded. The test
 * replaces the debug font's print with a recorder (linked with multiple definitions allowed,
 * the test object first). The menu needs no game data. */
#include "shared.h"
#include "main/xgl_menu.h"
#include "main/xgl_pad.h"

#include <stdarg.h>

#undef printf

extern XglPadRecord x1_PadData[2];
extern XglMenuEntry x1_menutbl[16];

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                             \
        }                                                                                                              \
    } while (0)

/* ---- The debug font's print, recorded ---- */

typedef struct Printed {
    int x, y;
    const char *format;
    const char *text;
} Printed;

static Printed printed[64];
static int printed_count;

void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    va_list args;
    if (printed_count >= (int)(sizeof(printed) / sizeof(printed[0])))
        return;
    va_start(args, format);
    printed[printed_count].x = x;
    printed[printed_count].y = y;
    printed[printed_count].format = format;
    printed[printed_count].text = va_arg(args, const char *);
    va_end(args);
    printed_count++;
}

/* One frame of the menu with the given pad edges: pressed buttons and repeated buttons. */
static void frame(unsigned short pressed, unsigned short repeated) {
    x1_PadData[0].direction_pressed = pressed;
    x1_PadData[0].direction_repeated = repeated;
    printed_count = 0;
    x1_xglMenuDraw();
}

static const Printed *find(const char *text) {
    for (int i = 0; i < printed_count; i++)
        if (strcmp(printed[i].text, text) == 0)
            return &printed[i];
    return 0;
}

/* ---- The menu tree ---- */

static XglMenuRow child_rows[2] = {
    {"child one", XGL_MENU_RESULT(5)},
    {"child two", XGL_MENU_RESULT(6)},
};
static XglMenuNode child = {2, {1, 0, 4}, 0, {0, 0, 0}, 20, 30, {0}, child_rows};

static XglMenuRow root_rows[3] = {
    {"first", XGL_MENU_RESULT(1)},
    {"disabled", XGL_MENU_DISABLED},
    {"submenu", XGL_MENU_CHILD(&child)},
};
static XglMenuNode root = {3, {-1, XGL_MENU_NODE_WRAP, 8}, 0, {0, 0, 0}, 0, 0, {0}, root_rows};

int main(void) {
    int result = 0;
    XglMenuParams params;

    memset(&params, 0, sizeof(params));
    params.type = XGL_MENU_TYPE_LIST;
    params.x = 40;
    params.y = 32;
    params.default_result = -1;
    params.root = &root;
    params.result_out = &result;

    x1_xglMenuInitial();
    CHECK(x1_xglMenuOpen(-1, &params) == 0);
    CHECK(x1_menutbl[0].active == 1);

    /* Opening: the line height grows by one per frame up to the node's spacing of 8. */
    frame(0, 0);
    CHECK(printed_count == 3);
    CHECK(printed[0].x == 40 && printed[0].y == 32);
    CHECK(printed[1].y == 33 && printed[2].y == 34);
    /* The cursor row is dark red, the disabled row dim, the others plain. */
    CHECK(printed[0].format == x1_darkRedTextFormat && strcmp(printed[0].text, "first") == 0);
    CHECK(printed[1].format == x1_dimTextFormat);
    CHECK(printed[2].format == x1_plainTextFormat);
    for (int i = 0; i < 7; i++)
        frame(0, 0);
    CHECK(printed[1].y == 40 && printed[2].y == 48);
    frame(0, 0);
    CHECK(x1_menutbl[0].active == 2);

    /* Down skips the disabled row, up comes back, up again wraps to the last row. */
    frame(0, PAD_DOWN);
    CHECK(root.selected_item == 2);
    CHECK(find("submenu")->format == x1_darkRedTextFormat);
    frame(0, PAD_UP);
    CHECK(root.selected_item == 0);
    frame(0, PAD_UP);
    CHECK(root.selected_item == 2);

    /* Circle on the row with a child opens it: its enter result is written and its cursor
     * starts on its initial row. */
    frame(PAD_CIRCLE, 0);
    CHECK(x1_menutbl[0].payload.list.current_index == 1);
    CHECK(result == 20);
    CHECK(child.selected_item == 1);
    for (int i = 0; i < 5; i++)
        frame(0, 0);
    CHECK(x1_menutbl[0].active == 2);
    /* The child's rows follow the row that opened it, indented by 8, at its spacing of 4. */
    CHECK(printed_count == 5);
    CHECK(find("child one") && find("child one")->x == 48 && find("child one")->y == 32 + 24);
    CHECK(find("child two")->y == 32 + 28 && find("child two")->format == x1_darkRedTextFormat);
    /* Without the wrap flag the cursor stays at the last row. */
    frame(0, PAD_DOWN);
    CHECK(child.selected_item == 1);

    /* Cross leaves the child: its cancel result, then the level shrinks back to the root. */
    frame(PAD_CROSS, 0);
    CHECK(result == 30);
    CHECK(x1_menutbl[0].active == 3);
    for (int i = 0; i < 5; i++)
        frame(0, 0);
    CHECK(x1_menutbl[0].payload.list.current_index == 0);
    CHECK(x1_menutbl[0].active == 2);
    CHECK(printed_count == 3);

    /* Circle on a result row closes the menu; the result is written once it has shrunk away. */
    frame(0, PAD_UP);
    CHECK(root.selected_item == 0);
    result = 0;
    frame(PAD_CIRCLE, 0);
    CHECK(x1_menutbl[0].active == 4);
    CHECK(result == 0);
    for (int i = 0; i < 8; i++)
        frame(0, 0);
    CHECK(result == 0);
    frame(0, 0);
    CHECK(result == 1);
    CHECK(x1_menutbl[0].active == 0);
    frame(0, 0);
    CHECK(printed_count == 0);

    /* With the write-back flag the result is written at once and the menu stays open. */
    params.select_flags = XGL_MENU_SELECT_WRITE_BACK;
    result = 0;
    CHECK(x1_xglMenuOpen(-1, &params) == 0);
    for (int i = 0; i < 9; i++)
        frame(0, 0);
    frame(PAD_CIRCLE, 0);
    CHECK(result == 1);
    CHECK(x1_menutbl[0].active == 2);

    /* Cross at the top level closes the menu with the default result. */
    frame(PAD_CROSS, 0);
    for (int i = 0; i < 9; i++)
        frame(0, 0);
    CHECK(result == -1);
    CHECK(x1_menutbl[0].active == 0);

    /* The table holds 16 menus. The sprite menu closes at its first frame. */
    params.type = XGL_MENU_TYPE_SPRITE;
    for (int i = 0; i < 16; i++)
        CHECK(x1_xglMenuOpen(-1, &params) == i);
    CHECK(x1_xglMenuOpen(-1, &params) == -1);
    frame(0, 0);
    CHECK(printed_count == 0);
    CHECK(x1_xglMenuOpen(-1, &params) == 0);
    x1_xglMenuInitial();
    for (int i = 0; i < 16; i++)
        CHECK(x1_menutbl[i].active == 0);

    if (failures) {
        fprintf(stderr, "test_x1_xgl_menu: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_x1_xgl_menu: ok\n");
    return 0;
}
