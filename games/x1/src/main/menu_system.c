#include "common.h"
#include "shared.h"
#include "main/e_battle_win_open.h"
#include "main/party.h"
#include "main/xgl_hdd.h"
#include "main/window_tex_load.h"
#include "main/menu_top_command_check.h"
#include "main/xgl_thread.h"
#include "main/menu_system.h"
#include "main/end_print.h"
#include "main/menu_model.h"
#include "main/open_close_main.h"
#include "main/ssd_set.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"

/* Rows of the system-options list; also the index into MenuWork.options. */
enum {
    MENU_SYSTEM_OPTION_SOUND_OUTPUT,
    MENU_SYSTEM_OPTION_CURSOR_MEMORY,
    MENU_SYSTEM_OPTION_VIBRATION,
    MENU_SYSTEM_OPTION_RADAR,
    MENU_SYSTEM_OPTION_MONITOR,
    MENU_SYSTEM_OPTION_HDD,
    MENU_SYSTEM_OPTION_DEFAULT,
    MENU_SYSTEM_OPTION_COUNT
};

/* MenuWork.state of the system-options screen: the list and one sub-state per
 * option (optionStateTable maps a row to its sub-state). */
enum {
    MENU_SYSTEM_STATE_LIST = 0x10,
    MENU_SYSTEM_STATE_SOUND_OUTPUT = 0x20,
    MENU_SYSTEM_STATE_RADAR = 0x30,
    MENU_SYSTEM_STATE_VIBRATION = 0x40,
    MENU_SYSTEM_STATE_CURSOR_MEMORY = 0x50,
    MENU_SYSTEM_STATE_DEFAULT = 0x60,
    MENU_SYSTEM_STATE_HDD = 0x70,
    MENU_SYSTEM_STATE_CLOSE = 0xf0,
    MENU_SYSTEM_STATE_DONE = 0xff
};

/* MenuWork.menuState steps of MenuSystem. */
enum { MENU_SYSTEM_TASK_INIT = 0, MENU_SYSTEM_TASK_RUN = 2, MENU_SYSTEM_TASK_EXIT = 4 };

/* MenuWork.inputDelay frames. */
enum { MENU_SYSTEM_DELAY_CHOICE = 8, MENU_SYSTEM_DELAY_OPEN = 12, MENU_SYSTEM_DELAY_CLOSE = 16 };

/* State of the panel, info and menu blocks drawn by the options screen. */
enum { MENU_SYSTEM_BLOCK_INIT = 0, MENU_SYSTEM_BLOCK_RUN = 2 };

#define MENU_SYSTEM_WINDOW_STYLE 0xfffff0
#define MENU_SYSTEM_CHOICE_COUNT 2 /* entries of every choice window */
#define MENU_SYSTEM_CHOICE_ROWS 3  /* text rows of the choice window */
#define MENU_SYSTEM_ROW_HEIGHT 24
#define MENU_SYSTEM_DISABLED_GRAY 64 /* dimmed HDD row without a mounted HDD */
#define MENU_SYSTEM_VIBRATION_TEST_STRENGTH 128
#define MENU_SYSTEM_VIBRATION_TEST_DURATION 32

/* These names are entries of the contiguous options array. */
#define soundOutput options[MENU_SYSTEM_OPTION_SOUND_OUTPUT]

#define padMode options[MENU_SYSTEM_OPTION_CURSOR_MEMORY]
#define radarMode options[MENU_SYSTEM_OPTION_VIBRATION]
#define displayMode options[MENU_SYSTEM_OPTION_RADAR]
#define hddActive options[MENU_SYSTEM_OPTION_HDD]

/* Shared state of the system-options screen; options[] holds one value per row. */
typedef struct MenuSystemWork {
    unsigned char unmodeled_00[3];
    unsigned char menuState;
    unsigned char unmodeled_04[0x10 - 4];
    unsigned char flags;
    unsigned char state;
    unsigned char nextState;
    unsigned char inputDelay;
    unsigned char unmodeled_14[0x20 - 0x14];
    signed char messageIndex;
    signed char choiceIndex;
    signed long long hddMounted : 8;
    unsigned char unmodeled_23[0x0d];
    unsigned char options[MENU_SYSTEM_OPTION_COUNT];
} MenuSystemWork;

typedef struct MenuSystemPad {
    unsigned char unmodeled_00[0x2a];
    unsigned short pressed;
    unsigned char unmodeled_2c[0x56 - 0x2c];
    unsigned char vibrationReset;
    unsigned char unmodeled_57[0xbe - 0x57];
    unsigned char vibrationStatus;
} MenuSystemPad;

typedef struct MenuSystemInfoBlock {
    unsigned char state;
    unsigned char active;
    unsigned char unmodeled_02[2];
    int color;
    WindowDX window;
    unsigned char unmodeled_19c[0x1a0 - 0x19c];
    short cursorX;
    short cursorY;
    unsigned char unmodeled_1a4[4];
    int visible;
    char *message;
    unsigned char unmodeled_1b0[0x350 - 0x1b0];
    char text[128];
} MenuSystemInfoBlock;

typedef struct MenuSystemMessageTable {
    char *messages[MENU_SYSTEM_OPTION_COUNT];
} MenuSystemMessageTable;

typedef union MenuSystemMessageStorage {
    MenuSystemMessageTable table;
    unsigned int words[8];
} MenuSystemMessageStorage;

typedef struct MenuSystemPanelBox {
    short x;
    short y;
    int color;
    short width;
    short height;
} MenuSystemPanelBox;

typedef struct MenuSystemPasBlock {
    unsigned char state;
    unsigned char unmodeled_01[3];
    int color;
    WindowDX window;
    EMessageParam message[1];
    unsigned char unmodeled_1e0[0x334 - 0x1e0];
    MenuSystemPanelBox box;
} MenuSystemPasBlock;

typedef struct MenuSystemWindow {
    short x;
    short y;
    int previousColor;
    short width;
    short height;
    const char *title;
    unsigned char transition;
    unsigned char unmodeled_11[3];
    void (*window)(struct MenuSystemWindow *window, void *work);
    void *subwindow;
    unsigned char unmodeled_1c[0x194 - 0x1c];
} MenuSystemWindow;

typedef struct MenuSystemChoice {
    unsigned char unmodeled_00[2];
    short enabled;
    int x1_cursor;
    const char *choices;
    const char *question;
} MenuSystemChoice;

typedef struct MenuSystemMenuBlock {
    unsigned char state;
    unsigned char unmodeled_01[3];
    int color;
    WindowDX titleWindow;
    EMessageParam label[8];
    EMessageParam value[8];
    ECursolMainData labelCursor;
    WindowDX choiceWindow;
    EMessageParam choiceLabel[MENU_SYSTEM_CHOICE_ROWS];
    ECursolMainData choiceCursor;
    WindowDX confirmWindow;
    MenuSystemChoice confirm;
} MenuSystemMenuBlock;

typedef const char *MenuSystemOptionNames[2];

extern unsigned char *x1_MainMenuWorkEnd;

/* Holds the HDD mount result. */
extern int x1_MenuHddCheck;

extern MenuSystemWork x1_MenuWork;
extern MenuSystemPad x1_PadData;
extern MenuSystemInfoBlock *x1_MenuSystemInfo;
extern MenuSystemPasBlock *x1_MenuSystemPas;
extern const char x1_MenuSystemOptionHelpText[];
extern MenuSystemMenuBlock *x1_MenuSystemMenu;
extern const char x1_configurationText[];
extern const char x1_selectionText[];
static const char *msg01_2_0036DD20[];
static const char *msg02_3_0036DD28[];
static const char *msg03_4_0036DD30[];
extern MenuSystemOptionNames *const x1_settingLabelNames[];
extern unsigned char *x1_MenuModelWorkTop;
extern unsigned char x1_optionStateTable[];
extern int x1_outputModeTable[];
extern int x1_displayModeTable[];
extern int x1_vibrationModeTable[];
extern int x1_padModeTable[];
extern int x1_hddModeTable[];
extern char x1_systemText[];
extern char x1_messageDelayFormat[];
extern const char x1_MenuSystemDefaultText[8];
extern const char x1_MenuSystemHddText[8];
extern const char x1_MenuSystemStereoText[8];
extern const char x1_MenuSystemMonoText[8];
extern const char x1_MenuSystemOffText[8];
extern const char x1_MenuSystemOnText[8];
extern const char x1_MenuSystemYesNoText[8];
extern void x1_subMenuSystemInit(int workEnd);
extern void x1_subMenuSystemMain(void);
void x1_tyaDisplaySetting(int mode);
extern void *memset(void *destination, int value, unsigned int count);
extern void x1_MenuBibrationSet(unsigned char pad, unsigned char mode, unsigned char strength, unsigned char duration);

extern void x1_MenuSystemMenuMain(void);
const MenuSystemMessageStorage x1_messageTexts = {
    .words = {0x004C9338, 0x004C9380, 0x004C93A8, 0x004C93D0, 0x004C93F8, 0x004C9428, 0x004C9460, 0}};

const char x1_monitorSettingsText[24] = "Monitor Settings";

const char x1_radarDisplayText[16] = "Radar Display";

const char x1_vibrationText[16] = "Vibration";

const char x1_cursorLocationMemoryText[24] = "Cursor Location Memory";

const char x1_soundOutputText[16] = "Sound Output";

const char x1_proceedQuestionText[16] = " Proceed\?";

const char x1_configurationText[16] = "Configuration";

const char x1_selectionText[16] = "Selection";

static const char *msg00_0_0036DCF8[] = {x1_MenuSystemOptionHelpText};

static const char *msg00_1_0036DD00[MENU_SYSTEM_OPTION_COUNT];

static const char *msg00_1_0036DD00[MENU_SYSTEM_OPTION_COUNT] = {
    x1_soundOutputText,     x1_cursorLocationMemoryText, x1_vibrationText,        x1_radarDisplayText,
    x1_monitorSettingsText, x1_MenuSystemHddText,        x1_MenuSystemDefaultText};

static const char *msg01_2_0036DD20[] = {x1_MenuSystemStereoText, x1_MenuSystemMonoText};

static const char *msg02_3_0036DD28[] = {x1_MenuSystemOnText, x1_MenuSystemOffText};

static const char *msg03_4_0036DD30[] = {x1_proceedQuestionText, x1_MenuSystemYesNoText};

/*
 * Draws the help-text panel of the system-options screen for one frame. The
 * panel slides in while MenuWork.state shows a list or option row, and out
 * otherwise.
 */
void x1_MenuSystemPasMain(void) {
    MenuSystemPasBlock *panel = x1_MenuSystemPas;
    short messageTarget[8];
    short windowTarget[8];
    int row;

    if (panel->state != MENU_SYSTEM_BLOCK_INIT) {
        if (panel->state != MENU_SYSTEM_BLOCK_RUN)
            return;
    } else {
        panel->color = MENU_SYSTEM_WINDOW_STYLE;
        x1_WindowDXSet(&panel->window);
        panel->window.x = -288;
        panel->window.style = panel->color;
        panel->window.y = 8;
        panel->window.width = 272;
        panel->window.height = 30;
        panel->window.state = WINDOWDX_STATE_OPEN;
        x1_WindowDXMain(&panel->window);
        panel->window.state = WINDOWDX_STATE_READY;
        for (row = 0; row < 1; row++) {
            x1_eMessageSet(&panel->message[row], msg00_0_0036DCF8[row]);
            panel->message[row].mode = E_MODE_SHOW_START;
            panel->message[row].x = 288;
            panel->message[row].y = 11;
            panel->message[row].draw_parameter = panel->color + 2;
        }
        panel->state = MENU_SYSTEM_BLOCK_RUN;
    }
    windowTarget[0] = -16;
    messageTarget[0] = 288;
    switch (x1_MenuWork.state) {
    case MENU_SYSTEM_STATE_LIST:
    case MENU_SYSTEM_STATE_SOUND_OUTPUT:
    case MENU_SYSTEM_STATE_RADAR:
    case MENU_SYSTEM_STATE_VIBRATION:
    case MENU_SYSTEM_STATE_CURSOR_MEMORY:
    case MENU_SYSTEM_STATE_DEFAULT:
    case MENU_SYSTEM_STATE_HDD: messageTarget[0] = 16; break;
    default: windowTarget[0] = -288; break;
    }
    x1_MoveSlide(&panel->window.x, windowTarget, 3.0f);
    x1_WindowDXMain(&panel->window);
    if (panel->window.state == WINDOWDX_STATE_READY) {
        panel->box.x = panel->window.x + 3;
        panel->box.y = panel->window.y + 3;
        panel->box.width = panel->window.width - 6;
        panel->box.height = panel->window.height - 6;
        panel->box.color = panel->color;
        x1_endPrintExtFunc(panel->color, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_SCISSOR_SET, &panel->box);
        x1_MoveSlide(&panel->message[0].x, messageTarget, 5.0f);
        if (panel->message[0].x < 256)
            x1_eMessageMain(&panel->message[0]);
        x1_endPrintExtFunc(panel->color, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_SCISSOR_RESET, 0);
    }
}

/*
 * Draws the message bar: it slides up in the list and option states, copying
 * the selected row's message into it, and slides away otherwise.
 */
void x1_MenuSystemInfoMain(void) {
    MenuSystemInfoBlock *info = x1_MenuSystemInfo;
    MenuSystemMessageTable messageTable = x1_messageTexts.table;
    short targetY;

    if (info->state != MENU_SYSTEM_BLOCK_INIT) {
        if (info->state != MENU_SYSTEM_BLOCK_RUN)
            return;
    } else {
        info->color = MENU_SYSTEM_WINDOW_STYLE;
        x1_WindowDXSet(&info->window);
        info->window.x = -16;
        info->window.y = 480;
        info->window.width = 544;
        info->window.height = 78;
        info->window.style = info->color;
        info->window.close_callback_arg = &info->cursorX;
        info->cursorX = 0;
        info->window.close_callback = x1_MenuInfoWindow;
        info->window.state = WINDOWDX_STATE_OPEN;
        info->cursorY = 0;
        info->message = 0;
        x1_WindowDXMain(&info->window);
        info->window.state = WINDOWDX_STATE_READY;
        info->visible = 1;
        info->active = (info->window.state == WINDOWDX_STATE_READY);
        memset(info->text, 0, sizeof(info->text));
        info->state = MENU_SYSTEM_BLOCK_RUN;
    }

    targetY = 362;
    switch (x1_MenuWork.state) {
    case MENU_SYSTEM_STATE_LIST:
    case MENU_SYSTEM_STATE_SOUND_OUTPUT:
    case MENU_SYSTEM_STATE_RADAR:
    case MENU_SYSTEM_STATE_VIBRATION:
    case MENU_SYSTEM_STATE_CURSOR_MEMORY:
    case MENU_SYSTEM_STATE_DEFAULT:
    case MENU_SYSTEM_STATE_HDD: x1_eMessageCpy(info->text, messageTable.messages[x1_MenuWork.messageIndex]); break;
    default: targetY = 512; break;
    }
    x1_MoveSlide(&info->window.y, &targetY, 3.0f);
    info->message = info->text;
    x1_WindowDXMain(&info->window);
}

/*
 * Draws the options screen: the title window with the option labels and
 * values, plus the choice and confirm windows that slide in for the current
 * MenuWork.state.
 */
void x1_MenuSystemMenuMain(void) {
    MenuSystemMenuBlock *menu = x1_MenuSystemMenu;
    short titleTarget;
    short choiceTarget;
    short confirmTarget;
    int row;
    ECursolMainData *labelCursor;
    WindowDX *confirmWindow;
    WindowDX *choiceWindow;
    ECursolMainData *choiceCursor;

    /* INIT builds the windows once; RUN only reuses the blocks. */
    switch (menu->state) {
    case MENU_SYSTEM_BLOCK_INIT:
        menu->color = MENU_SYSTEM_WINDOW_STYLE;
        x1_WindowDXSet(&menu->titleWindow);
        menu->titleWindow.x = 528;
        menu->titleWindow.y = 116;
        menu->titleWindow.style = menu->color;
        menu->titleWindow.width = 397;
        menu->titleWindow.height = 174;
        menu->titleWindow.tag_id = x1_configurationText;
        menu->titleWindow.state = WINDOWDX_STATE_OPEN;
        x1_WindowDXMain(&menu->titleWindow);
        menu->titleWindow.state = WINDOWDX_STATE_READY;
        for (row = 0; row < MENU_SYSTEM_OPTION_COUNT; row++) {
            x1_eMessageSet(&menu->label[row], 0);
            menu->label[row].mode = E_MODE_SHOW_START;
            menu->label[row].draw_parameter = menu->color + 2;
            x1_eMessageSet(&menu->value[row], 0);
            menu->value[row].mode = E_MODE_SHOW_START;
            menu->value[row].draw_parameter = menu->color + 2;
        }
        if (x1_MenuWork.hddMounted == 0) {
            menu->label[MENU_SYSTEM_OPTION_HDD].color_b = MENU_SYSTEM_DISABLED_GRAY;
            menu->label[MENU_SYSTEM_OPTION_HDD].color_g = MENU_SYSTEM_DISABLED_GRAY;
            menu->label[MENU_SYSTEM_OPTION_HDD].color_r = MENU_SYSTEM_DISABLED_GRAY;
            menu->value[MENU_SYSTEM_OPTION_HDD].color_b = MENU_SYSTEM_DISABLED_GRAY;
            menu->value[MENU_SYSTEM_OPTION_HDD].color_g = MENU_SYSTEM_DISABLED_GRAY;
            menu->value[MENU_SYSTEM_OPTION_HDD].color_r = MENU_SYSTEM_DISABLED_GRAY;
        }
        labelCursor = &menu->labelCursor;
        choiceWindow = &menu->choiceWindow;
        x1_eCursolSet(labelCursor, 0);
        menu->labelCursor.work = menu->color + 2;
        labelCursor->state = E_MODE_SHOW_START;
        x1_WindowDXSet(choiceWindow);
        choiceWindow->x = 528;
        menu->choiceWindow.y = 116;
        menu->choiceWindow.style = menu->color;
        menu->choiceWindow.width = 113;
        menu->choiceWindow.height = 70;
        menu->choiceWindow.tag_id = x1_selectionText;
        menu->choiceWindow.state = WINDOWDX_STATE_OPEN;
        x1_WindowDXMain(choiceWindow);
        menu->choiceWindow.state = WINDOWDX_STATE_READY;
        for (row = 0; row < MENU_SYSTEM_CHOICE_ROWS; row++) {
            x1_eMessageSet(&menu->choiceLabel[row], msg01_2_0036DD20[0]);
            menu->choiceLabel[row].mode = E_MODE_SHOW_START;
            menu->choiceLabel[row].draw_parameter = menu->color + 2;
        }
        choiceCursor = &menu->choiceCursor;
        confirmWindow = &menu->confirmWindow;
        x1_eCursolSet(choiceCursor, 0);
        menu->choiceCursor.work = menu->color + 2;
        choiceCursor->state = E_MODE_SHOW_START;
        x1_WindowDXSet(confirmWindow);
        confirmWindow->x = 544;
        menu->confirmWindow.y = 116;
        menu->confirmWindow.style = menu->color;
        menu->confirmWindow.width = 169;
        menu->confirmWindow.height = 102;
        menu->confirmWindow.tag_id = x1_selectionText;
        menu->confirm.choices = msg03_4_0036DD30[1];
        menu->confirmWindow.close_callback = x1_MenuSelectWindow;
        menu->confirmWindow.close_callback_arg = &menu->confirm;
        menu->confirm.question = msg03_4_0036DD30[0];
        menu->confirm.x1_cursor = 0;
        menu->confirmWindow.state = menu->confirm.enabled = 1;
        x1_WindowDXMain(confirmWindow);
        menu->confirmWindow.state = WINDOWDX_STATE_READY;
        menu->state = MENU_SYSTEM_BLOCK_RUN;
        break;
    case MENU_SYSTEM_BLOCK_RUN:
        labelCursor = &menu->labelCursor;
        choiceWindow = &menu->choiceWindow;
        choiceCursor = &menu->choiceCursor;
        confirmWindow = &menu->confirmWindow;
        break;
    default: return;
    }

    /* Target x of each window for the current MenuWork.state. */
    titleTarget = 528;
    choiceTarget = 528;
    confirmTarget = 528;
    switch (x1_MenuWork.state) {
    case MENU_SYSTEM_STATE_LIST: titleTarget = 48; break;
    case MENU_SYSTEM_STATE_SOUND_OUTPUT:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER)) {
            menu->choiceWindow.height = 54;
            menu->choiceLabel[0].text = msg01_2_0036DD20[0];
            menu->choiceLabel[1].text = msg01_2_0036DD20[1];
            menu->choiceLabel[2].text = 0;
        }
        titleTarget = 0;
        choiceTarget = 400;
        break;
    case MENU_SYSTEM_STATE_RADAR:
    case MENU_SYSTEM_STATE_VIBRATION:
    case MENU_SYSTEM_STATE_CURSOR_MEMORY:
    case MENU_SYSTEM_STATE_HDD:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER)) {
            menu->choiceWindow.height = 54;
            menu->choiceLabel[0].text = msg02_3_0036DD28[0];
            menu->choiceLabel[1].text = msg02_3_0036DD28[1];
            menu->choiceLabel[2].text = 0;
        }
        titleTarget = 0;
        choiceTarget = 400;
        break;
    case MENU_SYSTEM_STATE_DEFAULT:
        titleTarget = -56;
        confirmTarget = 344;
        break;
    }
    for (row = 0; row < 1; row++) {
        WindowDX *titleWindow = &menu->titleWindow + row;
        x1_MoveSlide(&titleWindow->x, &titleTarget, 3.0f);
        x1_WindowDXMain(titleWindow);
    }
    {
        MenuSystemOptionNames *settingLabels[MENU_SYSTEM_OPTION_COUNT];
        __builtin_memcpy(settingLabels, x1_settingLabelNames, sizeof(settingLabels));
        for (row = 0; row < MENU_SYSTEM_OPTION_COUNT; row++) {
            if (row == MENU_SYSTEM_OPTION_HDD)
                continue;
            menu->label[row].x = menu->titleWindow.x + 19;
            menu->label[row].text = msg00_1_0036DD00[row];
            menu->label[row].y = menu->titleWindow.y + row * MENU_SYSTEM_ROW_HEIGHT + 3;
            x1_eMessageMain(&menu->label[row]);
            if (row != MENU_SYSTEM_OPTION_MONITOR && row != MENU_SYSTEM_OPTION_DEFAULT) {
                if (row == MENU_SYSTEM_OPTION_HDD && x1_MenuWork.hddMounted == 0)
                    menu->value[MENU_SYSTEM_OPTION_HDD].text = msg02_3_0036DD28[1];
                else
                    menu->value[row].text = (*settingLabels[row])[x1_MenuWork.options[row]];
                menu->value[row].x = menu->titleWindow.x + 303;
                menu->value[row].y = menu->titleWindow.y + row * MENU_SYSTEM_ROW_HEIGHT + 3;
                x1_eMessageMain(&menu->value[row]);
            }
        }
    }
    menu->labelCursor.x = menu->titleWindow.x + 3;
    menu->labelCursor.y = menu->titleWindow.y + x1_MenuWork.messageIndex * MENU_SYSTEM_ROW_HEIGHT + 7;
    x1_eCursolMain(labelCursor);
    x1_MoveSlide(&choiceWindow->x, &choiceTarget, 3.0f);
    x1_WindowDXMain(choiceWindow);
    for (row = 0; row < MENU_SYSTEM_CHOICE_ROWS; row++) {
        menu->choiceLabel[row].x = menu->choiceWindow.x + 19;
        menu->choiceLabel[row].y = menu->choiceWindow.y + row * MENU_SYSTEM_ROW_HEIGHT + 3;
        x1_eMessageMain(&menu->choiceLabel[row]);
    }
    menu->choiceCursor.x = menu->choiceWindow.x + 3;
    menu->choiceCursor.y = menu->choiceWindow.y + x1_MenuWork.choiceIndex * MENU_SYSTEM_ROW_HEIGHT + 7;
    x1_eCursolMain(choiceCursor);
    x1_MoveSlide(&confirmWindow->x, &confirmTarget, 3.0f);
    menu->confirm.x1_cursor = x1_MenuWork.choiceIndex;
    x1_WindowDXMain(confirmWindow);
}

/* Resets the system options to their defaults and applies them to the sound,
 * radar, vibration and HDD settings. */
void x1_MenuSystemInitSet(void) {
    PartyDataPrefix *party;

    x1_SsdSetOutputMode(1);
    x1_SaveData[SAVE_DATA_SOUND_OUTPUT] = 1;
    x1_MenuWork.soundOutput = 0;
    x1_SaveData[SAVE_DATA_CURSOR_MEMORY] = 0;
    x1_MenuWork.padMode = 0;
    x1_SaveData[SAVE_DATA_VIBRATION] = 0;
    x1_PadData.vibrationReset = 0;
    x1_PadData.vibrationStatus = 0;
    x1_MenuWork.radarMode = 0;
    x1_PartyRadarDispSet(1);
    party = x1_PartyDataGet();
    x1_MenuWork.displayMode = party->radar_disp ^ 1;
    x1_tyaDisplaySetting(1);
    if (x1_MenuWork.hddMounted != 0) {
        x1_SaveData[SAVE_DATA_HDD] = 0;
        x1_xglHddActivate(1);
        x1_MenuWork.hddActive = x1_SaveData[SAVE_DATA_HDD];
    }
}

/*
 * Advances the options screen by one frame: applies the pending state change,
 * handles the pad input of the current state, then draws the panel, info and
 * menu blocks.
 */
void x1_subMenuSystemMain(void) {
    unsigned char optionStates[7];
    int outputModes[2];
    int displayModes[2];
    int vibrationModes[2];
    int padModes[2];
    int hddModes[2];

    if (x1_MenuWork.state != x1_MenuWork.nextState) {
        x1_MenuWork.state = x1_MenuWork.nextState;
        x1_MenuWork.flags |= MENU_FLAG_ENTER;
    } else {
        x1_MenuWork.flags &= ~MENU_FLAG_ENTER;
    }
    if (x1_MenuWork.inputDelay != 0)
        x1_MenuWork.inputDelay--;

    /* Pad input of the current state; each choice sets nextState. */
    switch (x1_MenuWork.state) {
    case MENU_SYSTEM_STATE_LIST:
        if (x1_MenuWork.inputDelay == 0) {
            signed char previousSelection = x1_MenuWork.messageIndex;
            int selection = x1_MenuSelectMove(previousSelection, MENU_SYSTEM_OPTION_COUNT, 0);
            x1_MenuWork.messageIndex = selection;
            if (x1_MenuWork.messageIndex == MENU_SYSTEM_OPTION_HDD)
                x1_MenuWork.messageIndex = selection + (selection - previousSelection);
            if (x1_PadData.pressed & PAD_CIRCLE) {
                __builtin_memcpy(optionStates, x1_optionStateTable, sizeof(optionStates));
                if (x1_MenuWork.messageIndex == MENU_SYSTEM_OPTION_MONITOR) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    x1_MenuModelMemorySet(0);
                    x1_xglSleep();
                    x1_tyaDisplaySetting((int)x1_MenuModelWorkTop);
                } else if (x1_MenuWork.messageIndex == MENU_SYSTEM_OPTION_HDD && x1_MenuWork.hddMounted == 0) {
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                } else if (optionStates[x1_MenuWork.messageIndex] != 0) {
                    x1_MenuWork.nextState = optionStates[x1_MenuWork.messageIndex];
                    x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            }
            if (x1_PadData.pressed & PAD_CROSS) {
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_CLOSE;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
        }
        break;
    case MENU_SYSTEM_STATE_SOUND_OUTPUT:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER))
            x1_MenuWork.choiceIndex = 0;
        if (x1_MenuWork.inputDelay != 0)
            break;
        {
            x1_MenuWork.choiceIndex = x1_MenuSelectMove(x1_MenuWork.choiceIndex, MENU_SYSTEM_CHOICE_COUNT, 0);
            if (x1_PadData.pressed & PAD_CIRCLE) {
                __builtin_memcpy(outputModes, x1_outputModeTable, sizeof(outputModes));
                x1_SsdSetOutputMode(outputModes[x1_MenuWork.choiceIndex]);
                x1_SaveData[SAVE_DATA_SOUND_OUTPUT] = outputModes[x1_MenuWork.choiceIndex];
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_MenuWork.soundOutput = x1_SaveData[SAVE_DATA_SOUND_OUTPUT] ^ 1;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            }
            if (x1_PadData.pressed & PAD_CROSS) {
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
        }
        break;
    case MENU_SYSTEM_STATE_RADAR:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER))
            x1_MenuWork.choiceIndex = 0;
        if (x1_MenuWork.inputDelay != 0)
            break;
        {
            x1_MenuWork.choiceIndex = x1_MenuSelectMove(x1_MenuWork.choiceIndex, MENU_SYSTEM_CHOICE_COUNT, 0);
            if (x1_PadData.pressed & PAD_CIRCLE) {
                PartyDataPrefix *party;
                __builtin_memcpy(displayModes, x1_displayModeTable, sizeof(displayModes));
                x1_PartyRadarDispSet(displayModes[x1_MenuWork.choiceIndex]);
                party = x1_PartyDataGet();
                x1_MenuWork.displayMode = party->radar_disp ^ 1;
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            }
            if (x1_PadData.pressed & PAD_CROSS) {
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
        }
        break;
    case MENU_SYSTEM_STATE_VIBRATION:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER))
            x1_MenuWork.choiceIndex = 0;
        if (x1_MenuWork.inputDelay != 0)
            break;
        {
            x1_MenuWork.choiceIndex = x1_MenuSelectMove(x1_MenuWork.choiceIndex, MENU_SYSTEM_CHOICE_COUNT, 0);
            if (x1_PadData.pressed & PAD_CIRCLE) {
                __builtin_memcpy(vibrationModes, x1_vibrationModeTable, sizeof(vibrationModes));
                x1_PadData.vibrationReset = vibrationModes[x1_MenuWork.choiceIndex];
                x1_SaveData[SAVE_DATA_VIBRATION] = vibrationModes[x1_MenuWork.choiceIndex];
                x1_PadData.vibrationStatus = vibrationModes[x1_MenuWork.choiceIndex];
                x1_MenuWork.radarMode = vibrationModes[x1_MenuWork.choiceIndex];
                if (vibrationModes[x1_MenuWork.choiceIndex] == 0)
                    x1_MenuBibrationSet(0, 1, MENU_SYSTEM_VIBRATION_TEST_STRENGTH, MENU_SYSTEM_VIBRATION_TEST_DURATION);
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            }
            if (x1_PadData.pressed & PAD_CROSS) {
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
        }
        break;
    case MENU_SYSTEM_STATE_CURSOR_MEMORY:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER))
            x1_MenuWork.choiceIndex = 0;
        if (x1_MenuWork.inputDelay != 0)
            break;
        {
            x1_MenuWork.choiceIndex = x1_MenuSelectMove(x1_MenuWork.choiceIndex, MENU_SYSTEM_CHOICE_COUNT, 0);
            if (x1_PadData.pressed & PAD_CIRCLE) {
                __builtin_memcpy(padModes, x1_padModeTable, sizeof(padModes));
                x1_SaveData[SAVE_DATA_CURSOR_MEMORY] = padModes[x1_MenuWork.choiceIndex];
                x1_MenuWork.padMode = padModes[x1_MenuWork.choiceIndex];
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            }
            if (x1_PadData.pressed & PAD_CROSS) {
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
        }
        break;
    case MENU_SYSTEM_STATE_DEFAULT:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER))
            x1_MenuWork.choiceIndex = 0;
        if (x1_MenuWork.inputDelay != 0)
            break;
        {
            x1_MenuWork.choiceIndex = x1_MenuSelectMove(x1_MenuWork.choiceIndex, MENU_SYSTEM_CHOICE_COUNT, 0);
            if (x1_PadData.pressed & PAD_CIRCLE) {
                if (x1_MenuWork.choiceIndex == 0) {
                    x1_MenuSystemInitSet();
                    x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                    x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                } else {
                    x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                    x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                    x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                }
            }
            if (x1_PadData.pressed & PAD_CROSS) {
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
        }
        break;
    case MENU_SYSTEM_STATE_HDD:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER))
            x1_MenuWork.choiceIndex = 0;
        if (x1_MenuWork.inputDelay != 0)
            break;
        {
            x1_MenuWork.choiceIndex = x1_MenuSelectMove(x1_MenuWork.choiceIndex, MENU_SYSTEM_CHOICE_COUNT, 0);
            if (x1_PadData.pressed & PAD_CIRCLE) {
                __builtin_memcpy(hddModes, x1_hddModeTable, sizeof(hddModes));
                x1_SaveData[SAVE_DATA_HDD] = hddModes[x1_MenuWork.choiceIndex] ^ 1;
                x1_xglHddActivate(hddModes[x1_MenuWork.choiceIndex]);
                x1_MenuWork.hddActive = x1_SaveData[SAVE_DATA_HDD];
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            }
            if (x1_PadData.pressed & PAD_CROSS) {
                x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
                x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CHOICE;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
        }
        break;
    /* Waits for the close delay, then moves to the done state. */
    case MENU_SYSTEM_STATE_CLOSE:
        if ((unsigned char)(x1_MenuWork.flags & MENU_FLAG_ENTER))
            x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_CLOSE;
        if (x1_MenuWork.inputDelay == 0)
            x1_MenuWork.nextState = MENU_SYSTEM_STATE_DONE;
        break;
    }
    x1_MenuSystemPasMain();
    x1_MenuSystemInfoMain();
    x1_MenuSystemMenuMain();
    x1_xglFontDebugPrintf(0, 64, x1_systemText);
    x1_xglFontDebugPrintf(0, 80, x1_messageDelayFormat, x1_MenuWork.messageIndex);
}

/* Places the option blocks after workEnd, loads the saved option values and
 * checks for a mounted HDD. */
void x1_subMenuSystemInit(int workEnd) {
    PartyDataPrefix *party;
    void *x1_cursor = (void *)((workEnd + 127) & -128);

    x1_MenuSystemPas = x1_cursor;
    x1_cursor += sizeof(*x1_MenuSystemPas);
    x1_MenuSystemPas->state = MENU_SYSTEM_BLOCK_INIT;
    x1_MenuSystemInfo = x1_cursor;
    x1_cursor += sizeof(*x1_MenuSystemInfo);
    x1_MenuSystemInfo->state = MENU_SYSTEM_BLOCK_INIT;
    x1_MenuSystemMenu = x1_cursor;
    x1_cursor += sizeof(*x1_MenuSystemMenu);
    x1_MenuSystemMenu->state = MENU_SYSTEM_BLOCK_INIT;
    x1_MenuWork.nextState = MENU_SYSTEM_STATE_LIST;
    x1_MenuWork.flags = 0;
    x1_MenuWork.soundOutput = x1_SaveData[SAVE_DATA_SOUND_OUTPUT] ^ 1;
    x1_MenuWork.inputDelay = MENU_SYSTEM_DELAY_OPEN;
    x1_MenuWork.padMode = x1_SaveData[SAVE_DATA_CURSOR_MEMORY];
    x1_MenuWork.radarMode = x1_SaveData[SAVE_DATA_VIBRATION];
    party = x1_PartyDataGet();
    x1_MenuWork.displayMode = party->radar_disp ^ 1;
    x1_MenuHddCheck = x1_xglHddMount();
    if (x1_MenuHddCheck == 1 && x1_xglHddActivate(-1) != 0) {
        x1_MenuWork.hddMounted = 1;
        x1_MenuWork.hddActive = x1_SaveData[SAVE_DATA_HDD];
    } else {
        x1_MenuWork.hddActive = 1;
        x1_MenuWork.hddMounted = 0;
    }
}

/* Runs the options menu task: init, one main step per frame, then leaves to
 * the top level. */
void x1_MenuSystem(void) {
    switch (x1_MenuWork.menuState) {
        /* Both completion paths share this do { } while (0) scope. */
        do {
        case MENU_SYSTEM_TASK_INIT:
            x1_subMenuSystemInit((int)x1_MainMenuWorkEnd);
            x1_MenuWork.menuState = MENU_SYSTEM_TASK_RUN;
            /* fall through */
        case MENU_SYSTEM_TASK_RUN:
            x1_subMenuSystemMain();
            if (x1_MenuWork.state != MENU_SYSTEM_STATE_DONE)
                break;
            x1_MenuWork.menuState = MENU_SYSTEM_TASK_EXIT;
            /* fall through */
        case MENU_SYSTEM_TASK_EXIT: x1_ChangeTopLevel(0); break;
        } while (0);
    }
}

void x1_MenuSystem2Init(void) {
    x1_endPrintInit();
    x1_subMenuSystemInit((int)x1_MainMenuWorkEnd);
}

/* Runs one frame of the options screen for a caller that polls it; returns
 * nonzero while the screen is open. */
int x1_MenuSystem2(void) {
    x1_subMenuSystemMain();
    x1_endPrintExtFunc(0, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH, 0);
    return x1_MenuWork.state != MENU_SYSTEM_STATE_DONE;
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
MenuSystemOptionNames *const x1_settingLabelNames[MENU_SYSTEM_OPTION_COUNT] = {
    &msg01_2_0036DD20, &msg02_3_0036DD28, &msg02_3_0036DD28, &msg02_3_0036DD28,
    &msg02_3_0036DD28, &msg02_3_0036DD28, &msg02_3_0036DD28};

unsigned char x1_optionStateTable[8] = {0x20, 0x50, 0x40, 0x30, 0x00, 0x70, 0x60, 0x00};

int x1_outputModeTable[2] = {1, 0};

int x1_displayModeTable[2] = {1, 0};

int x1_vibrationModeTable[2] = {0, 1};

int x1_padModeTable[2] = {0, 1};

int x1_hddModeTable[2] = {1, 0};

/* Text: {reset}system */
char x1_systemText[8] = "\013system";

/* Text: {reset}ms %2d */
char x1_messageDelayFormat[8] = "\013ms %2d";

MenuSystemPasBlock *x1_MenuSystemPas = 0;

MenuSystemInfoBlock *x1_MenuSystemInfo = 0;

MenuSystemMenuBlock *x1_MenuSystemMenu = 0;

XglClock x1__CountTime = {0};

const char x1_MenuSkillSetSuffixText[8] = "/Set";

const char x1_MenuSkillTitleText[8] = "Skills";
