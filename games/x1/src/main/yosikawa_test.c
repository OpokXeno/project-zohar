#include "common.h"
#include "shared.h"
#include "main/xgl_thread.h"
#include "main/xgl_font.h"
#include "main/xgl_render.h"

typedef struct YosikawaPadInputPrefix {
    u8 unmodeled_00[0x28];
    union {
        u64 snapshot;
        struct {
            u16 held;
            u16 pressed;
            u16 shoulder_buttons;
            u16 unmodeled_2e;
        } buttons;
    } input;
} YosikawaPadInputPrefix;

/* Number of test entries (funclist). */
#define YOSIKAWA_TEST_COUNT 3

extern YosikawaPadInputPrefix x1_PadData;
extern const char x1_yosikawaTestCursorControl[];
extern const char x1_CallJavaMethodYosikawaTestText[];
extern const char x1_CallJavaMethodHairTestLabel[];
extern const char x1_CallJavaMethodWindTestLabel[];
extern const char x1_CallJavaMethodColliTestLabel[];

extern void x1_HairTest(void);
extern void x1_WindTest(void);
extern void x1_ColliTest(void);
static int csr;

static void (*funclist[YOSIKAWA_TEST_COUNT])(void);

static int csr = 0;

/* Text: {reset}{glyph 28} */
const char x1_yosikawaTestCursorControl[8] = "\013\033\034";

static void (*funclist[YOSIKAWA_TEST_COUNT])(void) = {x1_HairTest, x1_WindTest, x1_ColliTest};

/*
 * Debug menu loop: draws the test list, moves the cursor with the shoulder buttons, and runs the
 * selected test when Circle is pressed. Returns after that test or when the exit combo is held.
 */
void x1_YosikawaTest(void) {
    int selection;
    int wrapped_selection;
    int loop_cursor;
    u32 shoulder_buttons;

    x1_xglRenderClearFrame();
    x1_xglSleep();

    while ((x1_PadData.input.snapshot & PAD_EXIT_COMBO) != PAD_EXIT_COMBO) {
        shoulder_buttons = x1_PadData.input.buttons.shoulder_buttons;
        if (shoulder_buttons & PAD_DOWN) {
            selection = csr;
            selection++;
            csr = selection;
        } else {
            selection = csr;
        }
        if (shoulder_buttons & PAD_UP) {
            selection--;
            csr = selection;
        }

        /* Wrap a negative cursor into the test range. */
        loop_cursor = selection;
        if (selection < 0) {
            do {
                wrapped_selection = loop_cursor + YOSIKAWA_TEST_COUNT;
                loop_cursor = wrapped_selection;
            } while (wrapped_selection < 0);
            csr = wrapped_selection;
            selection = wrapped_selection;
        }

        /* Wrap a cursor past the last test back to the first. */
        {
            int function_count = YOSIKAWA_TEST_COUNT;

            if (selection >= function_count) {
                do {
                    wrapped_selection = selection - function_count;
                    selection = wrapped_selection;
                } while (wrapped_selection >= function_count);
                csr = wrapped_selection;
            }
        }

        if (x1_PadData.input.buttons.pressed & PAD_CIRCLE) {
            funclist[csr]();
            return;
        }

        x1_xglFontDebugPrintf(0, 0, x1_CallJavaMethodYosikawaTestText);
        x1_xglFontDebugPrintf(16, 16, x1_CallJavaMethodHairTestLabel);
        x1_xglFontDebugPrintf(16, 24, x1_CallJavaMethodWindTestLabel);
        x1_xglFontDebugPrintf(16, 32, x1_CallJavaMethodColliTestLabel);
        x1_xglFontDebugPrintf(8, (csr * 8) + 16, x1_yosikawaTestCursorControl);
        x1_xglSleep();
    }
}
