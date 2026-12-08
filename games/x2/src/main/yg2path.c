#include "common.h"
#include "shared.h"
#include "main/ysegf.h"
#include "main/xgl_thread.h"
#include "main/gifState.h"
#include "main/game_camera.h"
#include "main/xgl_cd_arena.h"
#include "main/bg_layer.h"
#include "main/font_obj.h"
#include "main/menu_draw.h"
#include "main/xenoActor.h"
#include "main/xgl_cd.h"
#include "main/yg2path.h"
#include "main/cfeFileControl.h"
#include "main/yg2_text.h"
#include "main/pad.h"
#include "main/xgl_camera.h"
#include "main/xgl_studio.h"
#include "main/se_bank_load.h"
#include "main/game_data.h"
#include "main/assert_fail.h"
#include "main/xgl_font.h"
#include "main/test_129.h"
#include "main/xgl_packet.h"
#include "main/render_sprite.h"
#include "main/nml_model_set.h"
#include "main/res_get_path.h"
#include "main/gr_screen.h"
#include "main/step_loop.h"

#include "main/xgl_2.h"
#include "x2_frame.h"
#include "x2_text.h"
/* Page shown by yg2PathDraw; yg2PathMode selects it and yg2PathRun dispatches the pad input on it. */
enum YgPathPage { YG2PATH_PAGE_MENU = 0, YG2PATH_PAGE_GRID = 1, YG2PATH_PAGE_MESSAGE = 2, YG2PATH_PAGE_PROFILE = 3 };

/* Quest status: the low nibble of a questFlags byte (YG2PATH_STATUS_MASK); each value selects the message
   text of the matching YgQuestRecord field: message, messageSuccess, messageFailed. */
enum YgPathStatus { YG2PATH_STATUS_IN_PROGRESS = 1, YG2PATH_STATUS_SUCCESS = 2, YG2PATH_STATUS_FAILED = 3 };

/* Sound ids passed to seVoiceStartDefault: cursor moves, confirm opens a page or record, cancel backs out. */
enum YgPathSound { YG2PATH_SE_CURSOR = 0x1000001, YG2PATH_SE_CONFIRM = 0x1000002, YG2PATH_SE_CANCEL = 0x1000008 };

#define YG2PATH_PATH_COUNT 0x24 /* questFlags entries: quest paths */
#define YG2PATH_LAST_PATH 0x23
#define YG2PATH_CITIZEN_COUNT 0x32 /* citizenFlags entries */
#define YG2PATH_COLUMNS 6          /* paths per row of the grid */
#define YG2PATH_CELL_PITCH 44      /* grid cell width and height */
#define YG2PATH_CELL_ROW_SHIFT 22  /* odd grid rows are shifted right by this */
#define YG2PATH_STATUS_MASK 0xF    /* low nibble of a questFlags byte: availability and status */
#define YG2PATH_FLAG_NEW 0x10      /* questFlags bit that is cleared when the path detail opens */
#define YG2PATH_SCROLL_FULL 0x80   /* scroll position at which a page is fully open */
#define YG2PATH_SCROLL_STEP 0xF    /* scroll added per frame while a page opens */
#define YG2PATH_QUEST_BUFFER_SIZE 0x195D8
#define YG2PATH_CITIZEN_BUFFER_SIZE 0x29FE
#define YG2PATH_FILE_TEMP_SIZE 0x30000

/* One quest message record (0xB46 bytes per path): the text fields of QuestMes.txt. */
typedef struct YgQuestRecord {
    char subject[0x1F];
    char location[0x11];
    char client[0x11];
    char message[0x101];
    char messageSuccess[0x101];
    char messageFailed[0x101];
    char reportSuccess[0x401];
    char reportFailed[0x401];
} YgQuestRecord;

/* One citizen record (0xD7 bytes per citizen): the text fields of Citizen.txt. */
typedef struct YgCitizenRecord {
    char name[0x11];
    char sex[0x7];
    char age[0x11];
    char hobby[0x17];
    char profile[0x97];
} YgCitizenRecord;

/* citizenFlags: one byte per citizen (0x32 of them) and questFlags: one byte
   per path (0x24 of them); the low nibble of a path byte is its status
   (YG2PATH_STATUS_*, 0 leaves the path without a message). yg2PathModelHandles.actor is the loaded model. */
extern u8 x2_citizenFlags[];
extern u8 x2_questFlags[];
/* The path scene's model state: the actor of the loaded citizen model and a random delay stored at load time. */
typedef struct YgPathModelState {
    struct XenoActor *actor;
    int unused_04;
    int randomDelay;
    int unmodeled_0C;
} YgPathModelState;

extern YgPathModelState x2_yg2PathModelHandles;
extern void *x2_yg2PathPortraitBuffer;
extern void *x2_yg2PathCitizenAlphaBuffer;

/* Returns the citizen flag at index (0x32 entries), 0 when out of range. */
int x2_yg2PathGetCitizenFlag(u32 index) {
    if (index < 0x32U) {
        return x2_citizenFlags[index];
    }
    return 0;
}

static YgQuestRecord *yg2PathQuestMessages;
static YgCitizenRecord *yg2PathCitizenRecords;
static unsigned char yg2PathMode;
static signed char yg2PathDetailOpen;
static signed char yg2PathDetailIndex;
static signed char yg2PathMenuChoice;
static signed char yg2PathCurrentPath;
static signed char yg2PathCurrentCitizen;
static float yg2PathCursorBox[4];
static MsgRange yg2PathMessageRange;
extern char x2_yg2PathEmptyText[];
extern char x2_yg2PathNumberText[];
extern char x2_yg2PathDigitChars[];

void x2_yg2PathShowPathMessage(void) {
    int pathNumber;

    if (x2_questFlags[yg2PathCurrentPath] == 0) {
        x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathEmptyText);
        return;
    }
    pathNumber = yg2PathCurrentPath + 1;
    x2_yg2PathNumberText[9] = x2_yg2PathDigitChars[(pathNumber / 10) % 10];
    x2_yg2PathNumberText[10] = x2_yg2PathDigitChars[pathNumber % 10];
    x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathNumberText);
}

void x2_yg2PathClearProgress(void) {
    memset(x2_questFlags, 0, YG2PATH_PATH_COUNT);
    memset(x2_citizenFlags, 0, YG2PATH_CITIZEN_COUNT);
}

/* Clears the path and citizen cursor state, then stores the position of the current path on its
   6-column grid (44-unit cells, odd rows shifted by 22) in the two float pairs at yg2PathCursorBox. */
void x2_yg2PathInit(void) {
    const int columns = YG2PATH_COLUMNS;
    float cellX;
    float cellY;

    yg2PathMode = YG2PATH_PAGE_MENU;
    yg2PathMenuChoice = 0;
    yg2PathCurrentPath = 0;
    yg2PathCurrentCitizen = 0;
    yg2PathDetailOpen = 0;
    x2_menuResetState(&yg2PathMessageRange);
    cellX = (float)((yg2PathCurrentPath % columns) * YG2PATH_CELL_PITCH +
                    ((yg2PathCurrentPath / columns) & 1) * YG2PATH_CELL_ROW_SHIFT - 2);
    yg2PathCursorBox[2] = cellX;
    cellY = (float)((yg2PathCurrentPath / columns) * YG2PATH_CELL_PITCH + 54);
    yg2PathCursorBox[3] = cellY;
    yg2PathCursorBox[0] = cellX;
    yg2PathCursorBox[1] = cellY;
    x2_yg2PathModelHandles.actor = 0;
}

/* Sets the mode of the loaded yg2path model (yg2PathModelHandles.actor), when one is loaded. */
void x2_yg2PathSetModelMode(int mode) {
    if (x2_yg2PathModelHandles.actor != 0) {
        x2_XenoActorSetBlendFrames(x2_yg2PathModelHandles.actor, 7.0f);
        x2_XenoActorSetBlendLocal(x2_yg2PathModelHandles.actor);
        x2_XenoActorSetMode(x2_yg2PathModelHandles.actor, mode);
    }
}

/* Reads the quoted field that follows the first line matching `pattern`:
   copies it to `out`, turns \" and \n into their characters, drops CR LF
   pairs and unknown escapes, and returns the text after the closing quote. */
char *x2_yg2PathReadTaggedText(char *text, const char *pattern, char *out) {
    unsigned char ch;
    unsigned char nextCh;
    char *outPos;
    int quoteCh;

    while (*text != (char)*pattern || x2_yg2TextCompareLine(pattern, text) != 0) {
        text++;
    }
    while (*text != '"') {
        text++;
    }
    text++;
    ch = *text;
    quoteCh = '"';
    nextCh = ch;
    if ((signed char)nextCh != quoteCh) {
        outPos = out;
        do {
            if (nextCh == '\r' && (unsigned char)text[1] == '\n') {
                text += 2;
            } else if ((signed char)ch < 0) {
                char *trailOut = outPos + 1;
                *outPos = ch;
                *trailOut = text[1];
                x2_sjisToEuc(outPos, trailOut);
                outPos += 2;
                text += 2;
            } else if ((signed char)ch == '\\') {
                switch (text[1]) {
                case 'n': *outPos++ = '\n'; break;
                case '"': *outPos++ = '"';
                }
                text += 2;
            } else {
                *outPos++ = ch;
                text++;
            }
            nextCh = *text;
            ch = nextCh;
        } while ((signed char)nextCh != '"');
    }
    return text + 1;
}

void x2_yg2PathWaitForLoad(void) {
    while (x2_xglCdServiceIfPending() != 0) {
        x2_XenoActorSetFlagAll(2);
        x2_bgLayerClearAllFlags();
        x2_XenoActorDoit();
        x2_XenoActorDisp();
        x2_xglSleep();
    }
}

extern const char x2_yg2PathSubjectTagFormat[];
extern const char x2_yg2PathLocationTagFormat[];
extern const char x2_yg2PathClientTagFormat[];
extern const char x2_yg2PathMesIpgTagFormat[];
extern const char x2_yg2PathMesScdTagFormat[];
extern const char x2_yg2PathMesFldTagFormat[];
extern const char x2_yg2PathUkunScdTagFormat[];
extern const char x2_yg2PathUkunFldTagFormat[];
extern const char x2_yg2PathQuestMessagePath[];
extern const char x2_yg2PathSourceName[];
extern char x2_yg2PathMessageBufferAssertText[];

/* Reads QuestMes.txt into yg2PathQuestMessages: one record per path, its text fields in the order of the tags
   read below. */
void x2_yg2PathLoadQuestMessages(void) {
    void *text = 0;
    int i;
    int reserveSize = YG2PATH_QUEST_BUFFER_SIZE;
    const char *tagSubject = x2_yg2PathSubjectTagFormat;
    const char *tagLocation = x2_yg2PathLocationTagFormat;
    const char *tagClient = x2_yg2PathClientTagFormat;
    const char *tagMessage = x2_yg2PathMesIpgTagFormat;
    const char *tagMessageSuccess = x2_yg2PathMesScdTagFormat;
    const char *tagMessageFailed = x2_yg2PathMesFldTagFormat;
    const char *tagReportSuccess = x2_yg2PathUkunScdTagFormat;
    const char *tagReportFailed = x2_yg2PathUkunFldTagFormat;

    yg2PathQuestMessages = (YgQuestRecord *)x2_xglCdBufferReserve(reserveSize);
    memset(yg2PathQuestMessages, 0, reserveSize);
    x2_ysegfReadFile(&text, x2_yg2PathQuestMessagePath, 1, 1);
    if (text == 0) {
        x2_assertFailed(x2_yg2PathMessageBufferAssertText, x2_yg2PathSourceName, 0x2DB);
    }
    x2_yg2PathWaitForLoad();
    for (i = 0; i < YG2PATH_PATH_COUNT; i++) {
        text = x2_yg2PathReadTaggedText(text, tagSubject, yg2PathQuestMessages[i].subject);
        text = x2_yg2PathReadTaggedText(text, tagLocation, yg2PathQuestMessages[i].location);
        text = x2_yg2PathReadTaggedText(text, tagClient, yg2PathQuestMessages[i].client);
        text = x2_yg2PathReadTaggedText(text, tagMessage, yg2PathQuestMessages[i].message);
        text = x2_yg2PathReadTaggedText(text, tagMessageSuccess, yg2PathQuestMessages[i].messageSuccess);
        text = x2_yg2PathReadTaggedText(text, tagMessageFailed, yg2PathQuestMessages[i].messageFailed);
        text = x2_yg2PathReadTaggedText(text, tagReportSuccess, yg2PathQuestMessages[i].reportSuccess);
        text = x2_yg2PathReadTaggedText(text, tagReportFailed, yg2PathQuestMessages[i].reportFailed);
    }
}

extern const char x2_yg2PathNameTagFormat[];
extern const char x2_yg2PathHobbyTagFormat[];
extern const char x2_yg2PathProfileTagFormat[];
extern const char x2_yg2PathCitizenFilePath[];
extern char x2_yg2PathSexTagFormat[];
extern char x2_yg2PathAgeTagFormat[];

/* Reads Citizen.txt into yg2PathCitizenRecords: one record per citizen. */
void x2_yg2PathLoadCitizens(void) {
    void *text = 0;
    int i;
    const char *tagName = x2_yg2PathNameTagFormat;
    const char *tagSex = x2_yg2PathSexTagFormat;
    const char *tagAge = x2_yg2PathAgeTagFormat;
    const char *tagHobby = x2_yg2PathHobbyTagFormat;
    const char *tagProfile = x2_yg2PathProfileTagFormat;

    yg2PathCitizenRecords = (YgCitizenRecord *)x2_xglCdBufferReserve(YG2PATH_CITIZEN_BUFFER_SIZE);
    memset(yg2PathCitizenRecords, 0, YG2PATH_CITIZEN_BUFFER_SIZE);
    x2_ysegfReadFile(&text, x2_yg2PathCitizenFilePath, 1, 0);
    if (text == 0) {
        x2_assertFailed(x2_yg2PathMessageBufferAssertText, x2_yg2PathSourceName, 0x30E);
    }
    x2_yg2PathWaitForLoad();
    for (i = 0; i < YG2PATH_CITIZEN_COUNT; i++) {
        text = x2_yg2PathReadTaggedText(text, tagName, yg2PathCitizenRecords[i].name);
        text = x2_yg2PathReadTaggedText(text, tagSex, yg2PathCitizenRecords[i].sex);
        text = x2_yg2PathReadTaggedText(text, tagAge, yg2PathCitizenRecords[i].age);
        text = x2_yg2PathReadTaggedText(text, tagHobby, yg2PathCitizenRecords[i].hobby);
        text = x2_yg2PathReadTaggedText(text, tagProfile, yg2PathCitizenRecords[i].profile);
    }
}

extern float x2_yg2PathModelStartX[];

extern const char x2_yg2PathCitizenPxyName[];
extern const char x2_yg2PathCitizenTxyName[];
extern const char x2_yg2PathCitizenXhrName[];
extern const char x2_yg2PathCitizenMotionName[];
extern char x2_yg2PathAchievementHelpText[];
extern const char x2_yg2PathCitizenImageName[];
extern const char x2_yg2PathCitizenImageAssertText[];
extern const char x2_yg2PathCitizenAlphaImageName[];
extern const char x2_yg2PathCitizenAlphaAssertText[];
extern char x2_yg2PathPxyAssertText[];
extern char x2_yg2PathTxyAssertText[];
extern char x2_yg2PathXhrAssertText[];
extern char x2_yg2PathXapAssertText[];
extern XglCamera *x2_yg2PathCamera;
extern unsigned char x2_yg2PathImageFade;

extern int x2_yg2PathScroll;

void x2_yg2PathLoadScene(void) {
    void *modelFiles[4];
    struct XenoActor *actor;
    XglCamera *camera;

    yg2PathDetailOpen = 0;
    modelFiles[0] = 0;
    modelFiles[1] = 0;
    modelFiles[2] = 0;
    modelFiles[3] = 0;
    x2_yg2PathScroll = 0;
    x2_yg2PathWaitForLoad();
    x2_menuResetState(&yg2PathMessageRange);
    x2_cfeFileTempInit((void *)x2_xglCdBufferReserve(YG2PATH_FILE_TEMP_SIZE), YG2PATH_FILE_TEMP_SIZE);
    x2_yg2PathLoadQuestMessages();
    x2_yg2PathLoadCitizens();
    x2_yg2PathModelHandles.actor = 0;
    x2_ysegfReadFile(&modelFiles[0], x2_yg2PathCitizenPxyName, 1, 1);
    x2_ysegfReadFile(&modelFiles[1], x2_yg2PathCitizenTxyName, 1, 1);
    x2_ysegfReadFile(&modelFiles[2], x2_yg2PathCitizenXhrName, 1, 1);
    x2_ysegfReadFile(&modelFiles[3], x2_yg2PathCitizenMotionName, 1, 1);
    x2_yg2PathWaitForLoad();
    if (modelFiles[0] == 0) {
        x2_assertFailed(x2_yg2PathPxyAssertText, x2_yg2PathSourceName, 842);
    }
    if (modelFiles[1] == 0) {
        x2_assertFailed(x2_yg2PathTxyAssertText, x2_yg2PathSourceName, 843);
    }
    if (modelFiles[2] == 0) {
        x2_assertFailed(x2_yg2PathXhrAssertText, x2_yg2PathSourceName, 844);
    }
    if (modelFiles[3] == 0) {
        x2_assertFailed(x2_yg2PathXapAssertText, x2_yg2PathSourceName, 845);
    }
    actor = x2_XenoActorAlloc();
    actor->rsrc[XAct_Rsrc_MDL] = modelFiles[0];
    actor->shadowType = 0;
    x2_yg2PathModelHandles.actor = actor;
    actor->rsrc[XAct_Rsrc_TEX] = modelFiles[1];
    actor->rsrc[XAct_Rsrc_XHR] = modelFiles[2];
    actor->rsrc[XAct_Rsrc_XAP] = modelFiles[3];
    x2_XenoActorAllocMatrices(actor);
    x2_XenoActorSetBlendFrames(x2_yg2PathModelHandles.actor, 0.0f);
    x2_XenoActorSetBlendLocal(x2_yg2PathModelHandles.actor);
    x2_XenoActorSetMode(x2_yg2PathModelHandles.actor, 0);
    x2_yg2PathModelHandles.actor->position.x = x2_yg2PathModelStartX[0];
    x2_yg2PathModelHandles.actor->position.y = 29.4f;
    x2_yg2PathModelHandles.actor->position.z = 10.0f;
    x2_yg2PathModelHandles.actor->rotation.x = 0.0f;
    x2_yg2PathModelHandles.actor->rotation.y = 0.0f;
    x2_yg2PathModelHandles.actor->rotation.z = 0.0f;
    x2_yg2PathModelHandles.unused_04 = 0;
    x2_yg2PathModelHandles.randomDelay = x2_xglSRand() % 200U + 100;
    x2_yg2PathModelHandles.actor->visibility[0] |= 4;
    x2_xglCameraSetWindow(x2_xglStudioSelectGetActiveCamera(0), 0, 0, 512, 448);
    camera = x2_xglStudioSelectGetActiveCamera(1);
    x2_yg2PathCamera = camera;
    camera->travel.position.y = 30.0f;
    camera->travel.position.z = 14.0f;
    camera->travel.position.x = 0.0f;
    camera->travel.rotation.x = 0.0f;
    camera->travel.rotation.y = 0.0f;
    camera->travel.rotation.z = 0.0f;
    camera->travel.fov = 0.69813174f;
    yg2PathMode = YG2PATH_PAGE_MENU;
    yg2PathMenuChoice = 0;
    x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathAchievementHelpText);
    x2_yg2PathPortraitBuffer = x2_ysegfAllocFileBuffer(x2_yg2PathCitizenImageName);
    if (x2_yg2PathPortraitBuffer == 0) {
        x2_assertFailed(x2_yg2PathCitizenImageAssertText, x2_yg2PathSourceName, 898);
    }
    x2_yg2PathImageFade = 0;
    x2_ysegfReadFile(&x2_yg2PathCitizenAlphaBuffer, x2_yg2PathCitizenAlphaImageName, 1, 1);
    if (x2_yg2PathCitizenAlphaBuffer == 0) {
        x2_assertFailed(x2_yg2PathCitizenAlphaAssertText, x2_yg2PathSourceName, 901);
    }
    x2_yg2PathWaitForLoad();
}

void x2_yg2PathUnload(void) {
    if (x2_yg2PathModelHandles.actor != 0) {
        x2_XenoActorRelease(x2_yg2PathModelHandles.actor);
        x2_yg2PathModelHandles.actor = 0;
    }
    x2_yg2PathPortraitBuffer = 0;
    x2_yg2PathCitizenAlphaBuffer = 0;
    x2_xglCdBufferRewind();
    x2_pxySetCameraEnable(1, 0);
    /* The original's slot holds the address of the callback runner, which takes no argument. */
    x2_sRender.menu_callback = (XglRenderPacketCallback)x2_xglCallbackQueueRun;
    x2_sRender.gif_mode_callback = 0;
}

extern int x2_yg2PathFrameDepth;

void x2_yg2PathDrawFramedImage(int x, int y, int width, int height) {
    x2_fontObjSetOpacity(0x80);
    x2_fontObjSetDepth(x2_yg2PathFrameDepth);
    x2_menuDrawCellSized(0x1EB, x, y, width, height, 0x20010);
    x2_fontObjSetDepth(0);
    x2_panelDrawNineSlice(x2_yg2PathFrameImage, x, y, width, height);
    x2_panelDrawNineSlice(x2_yg2PathFrameBorderImage, x - 5, y - 5, width + 10, height + 10);
}

/* Submits the request set for the given mode: the low two bits pick the
   variant, and the third argument is not read. */
void x2_yg2PathDrawCellFrame(int x, int y, int unused, int mode) {
    int variant = mode & 3;

    if (variant != 0) {
        x2_menuDrawCell(0x1FD, x, y, 0);
        x2_menuDrawCell(0x1FF, x, y, 1);
        if (variant == 3) {
            x2_menuDrawCell(0x200, x + 0xC, y + 0x1C, 0);
            x2_menuDrawCell(0x201, x + 0x5, y + 0x14, 1);
        } else if (variant == 2) {
            x2_menuDrawCell(0x1FB, x + 0xC, y + 0x1C, 0);
            x2_menuDrawCell(0x1FC, x + 0x5, y + 0x14, 1);
        }
    } else {
        x2_menuDrawCell(0x1FE, x, y, 1);
    }
}

void x2_yg2PathDrawPageChrome(void) {
    x2_fontObjSetOpacity(0x80);
    if (yg2PathMode < YG2PATH_PAGE_MESSAGE) {
        if (yg2PathMode == YG2PATH_PAGE_MENU) {
            x2_fontObjSetDepth(0x1FFFF);
            x2_menuDrawCellSized(0x206, 0, 0x92, 0x200, 0x8C, 0x20001);
            x2_menuDrawCell(0x18E, 0, 0x30, 0x20001);
            x2_menuDrawCell(0x1FA, 0x164, 0x6F, 0x20001);
            x2_fontObjSetDepth(0);
        }
        x2_menuDrawCell(0x190, 0, 0x14, 1);
        x2_menuDrawCell(0x18D, 0, 0, 1);
        x2_menuDrawCell(0x208, 0x10, 0x12, 1);
    }
    if (yg2PathDetailOpen == 0) {
        x2_menuDrawCell(0x207, 0, 0x170, 1);
        x2_menuDrawCell(0x18F, 0, 0x170, 1);
    }
    x2_fontObjResetOpacity();
}

void x2_yg2PathDrawMainMenu(int opacity) {
    x2_fontObjSetOpacity(opacity);
    if (yg2PathMenuChoice == 0) {
        x2_fontObjResetColor();
    } else {
        x2_fontObjSetColor(0x3F80000040808080ULL);
    }
    x2_menuDrawCell(504, 311, 174, 5);
    x2_menuDrawCell(505, 275, 149, 5);
    x2_menuDrawCell(501, 326, 190, 4);
    x2_menuDrawCell(502, 326, 190, 5);
    x2_menuDrawCell(500, 290, 165, 4);
    x2_menuDrawCell(503, 290, 165, 5);
    if (yg2PathMenuChoice == 0) {
        x2_fontObjSetColor(0x3F80000080000000ULL);
        x2_menuDrawCell(496, 347, 197, 4);
        x2_fontObjSetColor(0x3F80000080505080ULL);
        x2_menuDrawCell(496, 346, 194, 4);
        x2_fontObjSetColor(0x3F80000040808080ULL);
    } else {
        x2_fontObjSetColor(0x3F80000040000000ULL);
        x2_menuDrawCell(497, 347, 197, 4);
        x2_fontObjSetColor(0x3F80000040808080ULL);
        x2_menuDrawCell(497, 346, 194, 4);
        x2_fontObjResetColor();
    }
    x2_menuDrawCell(504, 299, 222, 5);
    x2_menuDrawCell(505, 263, 197, 5);
    x2_menuDrawCell(501, 314, 238, 4);
    x2_menuDrawCell(502, 314, 238, 5);
    x2_menuDrawCell(500, 278, 213, 4);
    x2_menuDrawCell(503, 278, 213, 5);
    if (yg2PathMenuChoice == 0) {
        x2_fontObjSetColor(0x3F80000040000000ULL);
        x2_menuDrawCell(499, 327, 245, 4);
        x2_fontObjSetColor(0x3F80000040808080ULL);
        x2_menuDrawCell(499, 326, 242, 4);
        x2_menuDrawCell(492, 276, 149, 1);
        x2_menuDrawCell(493, 276, 149, 1);
    } else {
        x2_fontObjSetColor(0x3F80000080000000ULL);
        x2_menuDrawCell(498, 327, 245, 4);
        x2_fontObjSetColor(0x3F80000080505080ULL);
        x2_menuDrawCell(498, 326, 242, 4);
        x2_menuDrawCell(492, 264, 197, 1);
        x2_menuDrawCell(493, 264, 197, 1);
    }
    if (x2_yg2PathScroll >= YG2PATH_SCROLL_FULL) {
        x2_yg2PathDrawFramedImage(40, 80, 216, 254);
    } else {
        float fraction = (float)x2_yg2PathScroll * 0.0078125f;

        x2_yg2PathDrawFramedImage(40, (int)(207.0f - fraction * 127.0f), 216, (int)(fraction * 254.0f));
    }
    x2_fontObjResetColor();
    x2_fontObjResetOpacity();
}

void x2_yg2PathDrawPathGrid(int opacity) {
    int i;
    int columns;
    int x;
    int y;
    int status;
    signed char currentPath;
    float fraction;

    columns = YG2PATH_COLUMNS;
    x2_fontObjSetOpacity(opacity);
    for (i = 0; i < YG2PATH_PATH_COUNT; i++) {
        x = 18 + (i % columns) * YG2PATH_CELL_PITCH + ((i / columns) & 1) * YG2PATH_CELL_ROW_SHIFT;
        y = 74 + (i / columns) * YG2PATH_CELL_PITCH;
        x2_yg2PathDrawCellFrame(x, y, i, x2_questFlags[i]);
    }
    i = 0;
    {
        int cols = YG2PATH_COLUMNS;

        while (i < YG2PATH_PATH_COUNT) {
            x = 28 + (i % cols) * YG2PATH_CELL_PITCH + ((i / cols) & 1) * YG2PATH_CELL_ROW_SHIFT;
            y = 86 + (i / cols) * YG2PATH_CELL_PITCH;
            status = x2_questFlags[i] & 3;
            if (status != 0) {
                i++;
                x2_textDrawDigitsZero(x, y, i, 2);
            } else {
                i++;
            }
        }
    }
    currentPath = yg2PathCurrentPath;
    yg2PathCursorBox[2] = (float)(YG2PATH_CELL_PITCH * (currentPath % YG2PATH_COLUMNS) - 2 +
                                  YG2PATH_CELL_ROW_SHIFT * ((currentPath / YG2PATH_COLUMNS) & 1));
    yg2PathCursorBox[3] = (float)(54 + YG2PATH_CELL_PITCH * (currentPath / YG2PATH_COLUMNS));
    x2_menuDrawCell(0x1EE, (int)yg2PathCursorBox[0], (int)yg2PathCursorBox[1], 1);
    x2_menuDrawCell(0x1EF, (int)yg2PathCursorBox[0], (int)yg2PathCursorBox[1], 1);
    if (x2_yg2PathScroll >= YG2PATH_SCROLL_FULL) {
        x2_yg2PathDrawFramedImage(0x13D, 0x61, 0xB2, 0xDD);
    } else {
        fraction = (float)x2_yg2PathScroll * 0.0078125f;
        x2_yg2PathDrawFramedImage(0x13D, (int)(207.0f - fraction * 110.0f), 0xB2, (int)(fraction * 221.0f));
    }
    x2_fontObjResetOpacity();
}

/* Draws the details prompt of a path; the new badge is drawn only when newFlag is set. */
void x2_yg2PathDrawDetailPrompt(int x, int y, int newFlag) {
    x2_fontObjSetColor(0x80000000ULL);
    if (newFlag != 0) {
        x2_menuDrawCell(0x2D8, x, y, 0x10004);
    }
    x2_menuDrawCell(0x2D7, x + 12, y - 28, 0x10004);
    x2_fontObjResetColor();
    x2_fontObjSetColor(0x80808080ULL);
    x2_menuDrawCell(0x2D6, x + 12, y - 28, 0x10001);
    x2_menuDrawCell(0x2DA, x + 85, y - 17, 0x10001);
    if (newFlag != 0) {
        x2_menuDrawCell(0x2D9, x + 35, y - 1, 0x10001);
    }
    x2_menuDrawKindIcon(x + 68, y - 29, 3);
}

/* 24-byte file-name record: a u64 pair, an int and a flag byte (the scaffold items at 0x68B090 and 0x68B0A8). */
typedef struct YgCitizenFileName {
    unsigned long long first;
    unsigned long long second;
    int third;
    unsigned char fourth;
} YgCitizenFileName;

/* Portrait file path buffer: the 20/21-byte directory prefix is copied in as 64-bit words, then sprintf writes the
   prefix followed by the number. */
typedef union YgCitizenFileRequest {
    YgCitizenFileName prefix;
    char path[0x40];
} YgCitizenFileRequest;

extern int x2_yg2PathPanelImage[];
extern char x2_yg2PathNoDataText[16];
extern const char x2_yg2PathTextHeader[];
extern const YgCitizenFileName x2_yg2PathPortraitPathPrefix;
extern const YgCitizenFileName x2_yg2PathPortraitPathPrefixPadded[];
extern const char x2_yg2PathPortraitFormat[];
extern char x2_yg2PathDataTitleText[];
extern char x2_yg2PathProfileTitleText[];
extern char x2_yg2PathNameLabelText[];
extern char x2_yg2PathSexLabelText[];
extern char x2_yg2PathAgeLabelText[];
extern char x2_yg2PathHobbyLabelText[];
extern signed char x2_yg2PathPortraitIndexTable[];
extern int x2_yg2PathMessagePanelImage[];
extern char x2_yg2PathSubjectTitleText[];
extern char x2_yg2PathMessageTitleText[];
extern char x2_yg2PathClientTitleText[];

/* PORT: portrait fade values kept across draw runs so portrait fades interpolate smoothly without
 * advancing fade state or restarting CD reads on draw runs. */
static unsigned char yg2PathImagePrevSprite;
static unsigned char yg2PathImagePrevFrame;
static unsigned char yg2PathImageSpriteFrom;
static unsigned char yg2PathImageSpriteTo;
static unsigned char yg2PathImageFrameFrom;
static unsigned char yg2PathImageFrameTo;
static unsigned char yg2PathImageDrawn;

/* Message page: the current path's quest message record and its
   questFlags byte (low nibble: availability, bit 0x10: flag). */
void x2_yg2PathDrawMessagePage(int scroll) {
    YgCitizenFileRequest fileRequest;
    char filePrefix[sizeof(fileRequest.path)];
    unsigned int fadeNext;
    int questState;

    x2_fontObjSetOpacity(scroll);
    x2_panelDrawNineSlice(x2_yg2PathMessagePanelImage, 12, 15, 415, 89);
    x2_menuDrawCell(454, 32, 15, 1);
    x2_textDrawDigitsWideAlt(74, 15, yg2PathCurrentPath + 1, 2);
    x2_menuDrawOutlineWindow(24, 40, 391, 50);
    x2_menuDrawTitledFrameBlue(29, 47, 235, 37, x2_yg2PathSubjectTitleText);
    x2_menuDrawTitledFrameBlue(267, 47, 144, 37, x2_text(X2_TEXT_MAIN_YG2_PATH_LOCATION_TITLE_TEXT));
    x2_panelDrawNineSlice(x2_yg2PathPanelImage, 26, 109, 460, 250);
    x2_menuDrawCell(490, 53, 114, 1);
    x2_menuDrawCell(418, 34, 140, 1);
    x2_menuDrawCell(428, 462, 140, 0);
    x2_menuDrawCell(420, 462, 140, 1);
    x2_menuDrawCellSized(419, 50, 140, 412, 16, 1);
    x2_menuDrawCellSized(417, 34, 156, 16, 172, 1);
    x2_menuDrawCellSized(427, 462, 156, 16, 155, 0);
    x2_menuDrawCell(424, 34, 328, 0);
    x2_menuDrawCell(416, 34, 328, 1);
    x2_menuDrawCell(426, 462, 311, 0);
    x2_menuDrawCell(436, 320, 324, 0);
    x2_menuDrawCellSized(425, 50, 328, 270, 16, 0);
    x2_menuDrawCellSized(425, 352, 311, 110, 16, 0);
    x2_menuDrawOutlineWindow(54, 148, 130, 148);
    x2_menuDrawOutlineWindow(200, 148, 265, 137);
    x2_menuDrawTitledFrameRed(206, 155, 255, 123, x2_yg2PathMessageTitleText);
    x2_menuDrawTitledFrameRed(44, 300, 150, 37, x2_yg2PathClientTitleText);
    x2_menuDrawCellSized(517, 208, 187, 249, 5, 1);
    x2_menuDrawCellSized(517, 208, 207, 249, 5, 1);
    x2_menuDrawCellSized(517, 208, 227, 249, 5, 1);
    x2_menuDrawCellSized(517, 208, 247, 249, 5, 1);
    x2_menuDrawCellSized(517, 208, 267, 249, 5, 1);
    x2_menuDrawOutlineWindow(215, 290, 240, 30);
    x2_menuDrawCell(531, 225, 298, 1);
    x2_fontObjSetColor(0x80000000ULL);
    x2_menuDrawCell(532, 225, 298, 4);
    x2_fontObjResetColor();
    x2_menuDrawCell(525, 258, 294, 1);
    x2_menuDrawCellSized(526, 266, 294, 168, 22, 1);
    x2_menuDrawCell(527, 434, 294, 1);
    x2_menuDrawCell(528, 258, 294, 0);
    x2_menuDrawCellSized(529, 266, 294, 168, 22, 0);
    x2_menuDrawCell(530, 434, 294, 0);

    questState = x2_questFlags[yg2PathCurrentPath] & YG2PATH_STATUS_MASK;
    switch (questState) {
    case YG2PATH_STATUS_FAILED:
        x2_menuDrawCell(512, 229, 303, 0);
        x2_menuDrawCell(513, 222, 295, 1);
        break;
    case YG2PATH_STATUS_SUCCESS:
        x2_menuDrawCell(507, 229, 303, 0);
        x2_menuDrawCell(508, 222, 295, 1);
        break;
    }
    x2_menuDrawCell(457, 1, 220, 1);
    x2_menuDrawCell(457, 488, 220, 1);
    x2_menuDrawCell(455, 1, 220, 1);
    x2_menuDrawCell(456, 488, 220, 1);
    x2_menuDrawCell(28, 372, 333, 64);
    x2_textDrawDigitsPair(416, 333, yg2PathCurrentPath + 1, 36, 2);
    x2_textDrawSegment(0, 0, x2_yg2PathTextHeader, 0);
    x2_textDrawSegment(38, 59, yg2PathQuestMessages[yg2PathCurrentPath].subject, 0);
    x2_textDrawSegment(276, 59, yg2PathQuestMessages[yg2PathCurrentPath].location, 0);
    x2_textDrawSegment(59, 311, yg2PathQuestMessages[yg2PathCurrentPath].client, 0);
    x2_menuDrawCellSized(757, 258, 294, 184, 22, 0x10000);
    x2_fontObjSetColor(0x80000000ULL);
    x2_menuDrawCell(721, 258, 294, 0x10004);
    x2_fontObjResetColor();

    questState = x2_questFlags[yg2PathCurrentPath] & YG2PATH_STATUS_MASK;
    switch (questState) {
    case YG2PATH_STATUS_IN_PROGRESS:
        x2_menuDrawCell(723, 290, 294, 0x10001);
        x2_textDrawSegment(221, 169, yg2PathQuestMessages[yg2PathCurrentPath].message, 0);
        break;
    case YG2PATH_STATUS_FAILED:
        x2_menuDrawCell(722, 293, 294, 0x10001);
        x2_textDrawSegment(221, 169, yg2PathQuestMessages[yg2PathCurrentPath].messageFailed, 0);
        x2_yg2PathDrawDetailPrompt(340, 114, x2_questFlags[yg2PathCurrentPath] & YG2PATH_FLAG_NEW);
        break;
    case YG2PATH_STATUS_SUCCESS:
        x2_menuDrawCell(725, 292, 294, 0x10001);
        x2_textDrawSegment(221, 169, yg2PathQuestMessages[yg2PathCurrentPath].messageSuccess, 0);
        x2_yg2PathDrawDetailPrompt(340, 114, x2_questFlags[yg2PathCurrentPath] & YG2PATH_FLAG_NEW);
        break;
    }

    if (!x2_StepDrawRun) {
        yg2PathImageDrawn = 0;
        if (x2_yg2PathImageFade != 0 && x2_xglCdServiceIfPending() == 0) {
            yg2PathImageSpriteFrom = yg2PathImagePrevSprite;
            yg2PathImageSpriteTo = x2_yg2PathImageFade;
            fadeNext = x2_yg2PathImageFade + 0x10;
            if ((fadeNext & 0xFF) >= 0x81) {
                x2_yg2PathImageFade = -0x80;
            } else {
                x2_yg2PathImageFade = fadeNext;
            }
            yg2PathImageFrameFrom = yg2PathImagePrevFrame;
            yg2PathImageFrameTo = x2_yg2PathImageFade;
            yg2PathImagePrevSprite = yg2PathImageSpriteTo;
            yg2PathImagePrevFrame = yg2PathImageFrameTo;
            yg2PathImageDrawn = 1;
        } else if (x2_xglCdServiceIfPending() == 0) {
            if (x2_yg2PathPortraitIndexTable[yg2PathCurrentPath] + 1 >= 10) {
                fileRequest.prefix.first = x2_yg2PathPortraitPathPrefix.first;
                fileRequest.prefix.second = x2_yg2PathPortraitPathPrefix.second;
                fileRequest.prefix.third = x2_yg2PathPortraitPathPrefix.third;
            } else {
                fileRequest.prefix.first = x2_yg2PathPortraitPathPrefixPadded[0].first;
                fileRequest.prefix.second = x2_yg2PathPortraitPathPrefixPadded[0].second;
                fileRequest.prefix.third = x2_yg2PathPortraitPathPrefixPadded[0].third;
                fileRequest.prefix.fourth = x2_yg2PathPortraitPathPrefixPadded[0].fourth;
            }
            /* The original passes the buffer as both the destination and the %s argument; the host's sprintf does not
             * allow the two to overlap, so the prefix is copied out first (same result). */
            strcpy(filePrefix, fileRequest.path);
            sprintf(fileRequest.path, x2_yg2PathPortraitFormat, filePrefix,
                    x2_yg2PathPortraitIndexTable[yg2PathCurrentPath] + 1);
            x2_ysegfReadFile(&x2_yg2PathPortraitBuffer, fileRequest.path, 0, 1);
            x2_yg2PathImageFade = 0x10;
            yg2PathImagePrevSprite = 0;
            yg2PathImagePrevFrame = 0;
        }
    }
    if (yg2PathImageDrawn != 0) {
        const int spriteAlpha = x2_StepShownBetween(yg2PathImageSpriteFrom, yg2PathImageSpriteTo, x2_StepShown);

        x2_xglPacketTextureTrans(x2_yg2PathCitizenAlphaBuffer);
        x2_renderSpriteClutAlpha(63, 159, 112, 127, 32, spriteAlpha);
        x2_xglPacketTextureTrans(x2_yg2PathPortraitBuffer);
        x2_renderSpriteClut(63, 159, 112, 127, 32);
        x2_fontObjBuildBaseVifPacket();
        x2_panelDrawNineSlice(x2_yg2PathFrameImage, 63, 159, 112, 127);
    }
    x2_fontObjResetOpacity();
}

/* Citizen profile page. The record is copied field by field from one of two
   template blocks: the 21-byte one carries the fourth byte, the 20-byte one does not. */
void x2_yg2PathDrawCitizenProfile(int scroll) {
    YgCitizenFileRequest fileRequest;
    char filePrefix[sizeof(fileRequest.path)];
    unsigned int fadeNext;

    x2_fontObjSetOpacity(scroll);
    x2_panelDrawNineSlice(x2_yg2PathPanelImage, 0x2F, 0x1B, 0x1A1, 0x148);
    x2_menuDrawCell(0x203, 0x4D, 0x1F, 1);
    x2_menuDrawCell(0x1C6, 0xD0, 0x20, 1);
    x2_textDrawDigitsWideAlt(0xFA, 0x20, yg2PathCurrentCitizen + 1, 2);
    x2_menuDrawCell(0x1A2, 0x37, 0x3A, 1);
    x2_menuDrawCell(0x1AC, 0x1B8, 0x3A, 0);
    x2_menuDrawCell(0x1A4, 0x1B8, 0x3A, 1);
    x2_menuDrawCellSized(0x1A3, 0x47, 0x3A, 0x171, 0x10, 1);
    x2_menuDrawCellSized(0x1A1, 0x37, 0x4A, 0x10, 0x8B, 1);
    x2_menuDrawCellSized(0x1AB, 0x1B8, 0x4A, 0x10, 0x7A, 0);
    x2_menuDrawCell(0x1A8, 0x37, 0xD5, 0);
    x2_menuDrawCell(0x1A0, 0x37, 0xD5, 1);
    x2_menuDrawCell(0x1AA, 0x1B8, 0xC4, 0);
    x2_menuDrawCell(0x1B4, 0x118, 0xD1, 0);
    x2_menuDrawCellSized(0x1A9, 0x47, 0xD5, 0xD1, 0x10, 0);
    x2_menuDrawCellSized(0x1A9, 0x138, 0xC4, 0x80, 0x10, 0);
    x2_menuDrawOutlineWindow(0x42, 0x45, 0x82, 0x94);
    x2_menuDrawOutlineWindow(0xCD, 0x45, 0xF1, 0x81);
    x2_menuDrawTitledFrameRed(0xD2, 0x4C, 0xE7, 0x73, x2_yg2PathDataTitleText);
    x2_menuDrawCellSized(0x205, 0xE6, 0x6D, 0xC6, 5, 1);
    x2_menuDrawCellSized(0x205, 0xE6, 0x85, 0xC6, 5, 1);
    x2_menuDrawCellSized(0x205, 0xE6, 0x9D, 0xC6, 5, 1);
    x2_menuDrawCellSized(0x205, 0xE6, 0xB5, 0xC6, 5, 1);
    x2_menuDrawShortOutlineFrame(0x37, 0xEA, 0x191, 0x6B);
    x2_menuDrawTitledFrameRed(0x42, 0xF7, 0x17B, 0x53, x2_yg2PathProfileTitleText);
    x2_menuDrawCellSized(0x205, 0x44, 0x117, 0x177, 5, 1);
    x2_menuDrawCellSized(0x205, 0x44, 0x12B, 0x177, 5, 1);
    x2_menuDrawCellSized(0x205, 0x44, 0x13F, 0x177, 5, 1);
    x2_menuDrawCell(0x1C9, 0xE, 0xB2, 1);
    x2_menuDrawCell(0x1C9, 0x1DA, 0xB2, 1);
    x2_menuDrawCell(0x1C7, 0xE, 0xB2, 1);
    x2_menuDrawCell(0x1C8, 0x1DA, 0xB2, 1);
    x2_menuDrawCell(0x1C, 0x150, 0xD9, 0x40);
    x2_textDrawDigitsPair(0x17C, 0xD9, yg2PathCurrentCitizen + 1, 0x32, 2);
    x2_textDrawSegment(0, 0, x2_yg2PathTextHeader, 0);
    x2_textDrawSegment(0xD9, 0x5A, x2_yg2PathNameLabelText, 0);
    x2_textDrawSegment(0xD9, 0x72, x2_yg2PathSexLabelText, 0);
    x2_textDrawSegment(0xD9, 0x8A, x2_yg2PathAgeLabelText, 0);
    x2_textDrawSegment(0xD9, 0xA2, x2_yg2PathHobbyLabelText, 0);
    if (x2_citizenFlags[yg2PathCurrentCitizen] != 0) {
        x2_textDrawSegment(0x112, 0x5A, yg2PathCitizenRecords[yg2PathCurrentCitizen].name, 0);
        x2_textDrawSegment(0x112, 0x72, yg2PathCitizenRecords[yg2PathCurrentCitizen].sex, 0);
        x2_textDrawSegment(0x112, 0x8A, yg2PathCitizenRecords[yg2PathCurrentCitizen].age, 0);
        x2_textDrawSegment(0x112, 0xA2, yg2PathCitizenRecords[yg2PathCurrentCitizen].hobby, 0);
        x2_textDrawSegment(0x52, 0x105, yg2PathCitizenRecords[yg2PathCurrentCitizen].profile, 0);
        if (!x2_StepDrawRun) {
            yg2PathImageDrawn = 0;
            if (x2_yg2PathImageFade != 0 && x2_xglCdServiceIfPending() == 0) {
                yg2PathImageSpriteFrom = yg2PathImagePrevSprite;
                yg2PathImageSpriteTo = x2_yg2PathImageFade;
                fadeNext = x2_yg2PathImageFade + 0x10;
                if ((fadeNext & 0xFF) >= 0x81) {
                    x2_yg2PathImageFade = -0x80;
                } else {
                    x2_yg2PathImageFade = fadeNext;
                }
                yg2PathImageFrameFrom = yg2PathImagePrevFrame;
                yg2PathImageFrameTo = x2_yg2PathImageFade;
                yg2PathImagePrevSprite = yg2PathImageSpriteTo;
                yg2PathImagePrevFrame = yg2PathImageFrameTo;
                yg2PathImageDrawn = 1;
            } else if (x2_xglCdServiceIfPending() == 0) {
                if (yg2PathCurrentCitizen + 1 >= 10) {
                    fileRequest.prefix.first = x2_yg2PathPortraitPathPrefix.first;
                    fileRequest.prefix.second = x2_yg2PathPortraitPathPrefix.second;
                    fileRequest.prefix.third = x2_yg2PathPortraitPathPrefix.third;
                } else {
                    fileRequest.prefix.first = x2_yg2PathPortraitPathPrefixPadded[0].first;
                    fileRequest.prefix.second = x2_yg2PathPortraitPathPrefixPadded[0].second;
                    fileRequest.prefix.third = x2_yg2PathPortraitPathPrefixPadded[0].third;
                    fileRequest.prefix.fourth = x2_yg2PathPortraitPathPrefixPadded[0].fourth;
                }
                /* As in yg2PathDrawMessagePage: the prefix is copied out of the buffer before the sprintf. */
                strcpy(filePrefix, fileRequest.path);
                sprintf(fileRequest.path, x2_yg2PathPortraitFormat, filePrefix, yg2PathCurrentCitizen + 1);
                x2_ysegfReadFile(&x2_yg2PathPortraitBuffer, fileRequest.path, 0, 1);
                x2_yg2PathImageFade = 0x10;
                yg2PathImagePrevSprite = 0;
                yg2PathImagePrevFrame = 0;
            }
        }
        if (yg2PathImageDrawn != 0) {
            const int spriteAlpha = x2_StepShownBetween(yg2PathImageSpriteFrom, yg2PathImageSpriteTo, x2_StepShown);
            const int frameAlpha = x2_StepShownBetween(yg2PathImageFrameFrom, yg2PathImageFrameTo, x2_StepShown);

            x2_xglPacketTextureTrans(x2_yg2PathCitizenAlphaBuffer);
            x2_renderSpriteClutAlpha(0x4B, 0x50, 0x70, 0x7F, 0x20, spriteAlpha);
            x2_xglPacketTextureTrans(x2_yg2PathPortraitBuffer);
            x2_renderSpriteClut(0x4B, 0x50, 0x70, 0x7F, 0x20);
            x2_fontObjBuildBaseVifPacket();
            x2_fontObjSetOpacity(frameAlpha);
            x2_panelDrawNineSlice(x2_yg2PathFrameImage, 0x4B, 0x50, 0x70, 0x7F);
            x2_fontObjSetOpacity(scroll);
        }
    } else {
        x2_textDrawSegment(0x12C, 0x5A, x2_yg2PathNoDataText, 0);
        x2_textDrawSegment(0x12C, 0x72, x2_yg2PathNoDataText, 0);
        x2_textDrawSegment(0x12C, 0x8A, x2_yg2PathNoDataText, 0);
        x2_textDrawSegment(0x12C, 0xA2, x2_yg2PathNoDataText, 0);
        x2_menuDrawCell(0x1EB, 0x4B, 0x50, 0);
        x2_panelDrawNineSlice(x2_yg2PathFrameImage, 0x4B, 0x50, 0x70, 0x7F);
    }
    x2_fontObjResetOpacity();
}

extern const char x2_yg2PathDetailTextHeader[];

void x2_yg2PathDrawPathDetail(void) {
    float fraction;
    unsigned char questStatus;
    x2_panelDrawNineSlice(x2_yg2PathPanelImage, 0xD, 0x14, 0xF7, 0x194);
    x2_menuDrawCell(0x202, 0x19, 0x19, 1);
    x2_menuDrawShortOutlineFrame(0x15, 0x33, 0xE7, 0x167);
    x2_menuDrawCell(0x20A, 0x176, 0x185, 1);
    x2_menuDrawCell(0x209, 0x18B, 0x189, 1);
    x2_textDrawSegment(0, 0, x2_yg2PathDetailTextHeader, 0);
    questStatus = x2_questFlags[yg2PathDetailIndex];
    if (questStatus == YG2PATH_STATUS_FAILED) {
        x2_textDrawSegment(0x1E, 0x3C, yg2PathQuestMessages[yg2PathDetailIndex].reportFailed, 0);
    } else if (questStatus == YG2PATH_STATUS_SUCCESS) {
        x2_textDrawSegment(0x1E, 0x3C, yg2PathQuestMessages[yg2PathDetailIndex].reportSuccess, 0);
    }
    x2_menuDrawKindIcon(0x1BC, 0x189, 0);
    if (x2_yg2PathScroll >= YG2PATH_SCROLL_FULL) {
        x2_yg2PathDrawFramedImage(0x115, 0x57, 0xD8, 0xFE);
        return;
    }
    fraction = (float)x2_yg2PathScroll * 0.0078125f;
    x2_yg2PathDrawFramedImage(0x115, (int)(214.0f - fraction * 127.0f), 0xD8, (int)(fraction * 254.0f));
}

void x2_yg2PathDrawPageChrome(void);
void x2_yg2PathDrawMainMenu(int opacity);
void x2_yg2PathDrawPathGrid(int opacity);
void x2_yg2PathDrawMessagePage(int scroll);
void x2_yg2PathDrawCitizenProfile(int scroll);
void x2_yg2PathDrawPathDetail(void);

void x2_yg2PathDraw(void) {
    x2_fontObjResetAndBuild();
    x2_yg2PathDrawPageChrome();
    if (yg2PathDetailOpen != 0) {
        x2_yg2PathDrawPathDetail();
    } else {
        switch (yg2PathMode) {
        case YG2PATH_PAGE_MENU: x2_yg2PathDrawMainMenu(x2_yg2PathScroll); break;

        case YG2PATH_PAGE_GRID: x2_yg2PathDrawPathGrid(x2_yg2PathScroll); break;

        case YG2PATH_PAGE_MESSAGE: x2_yg2PathDrawMessagePage(x2_yg2PathScroll); break;

        case YG2PATH_PAGE_PROFILE: x2_yg2PathDrawCitizenProfile(x2_yg2PathScroll); break;
        }
    }
    if (yg2PathDetailOpen == 0) {
        x2_msgRangeDrawRevealed(&yg2PathMessageRange, 0x18, 0x175);
    }
    x2_xglFontFlush();
}

void x2_yg2PathDrawFrame(void) {
    x2_yg2PathDraw();
    x2_gifStateSuppressDrawHook();
}

extern char x2_yg2PathProfileHelpText[];
extern char x2_yg2PathPageSwitchHelpText[];

int x2_yg2PathHandleMenuInput(void) {
    if ((x2_PadData[0].pressed & PAD_CROSS) != 0) {
        x2_seVoiceStartDefault(YG2PATH_SE_CANCEL);
        return 1;
    }
    if ((x2_PadData[0].directionRepeated & (PAD_UP | PAD_DOWN)) != 0) {
        yg2PathMenuChoice = yg2PathMenuChoice ^ 1;
        x2_yg2PathSetModelMode(yg2PathMenuChoice);
        if (yg2PathMenuChoice != 0) {
            x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathProfileHelpText);
        } else {
            x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathAchievementHelpText);
        }
        x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
    }
    if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0) {
        if (yg2PathMenuChoice != 0) {
            x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathPageSwitchHelpText);
            yg2PathMode = YG2PATH_PAGE_PROFILE;
        } else {
            x2_yg2PathShowPathMessage();
            yg2PathCursorBox[0] = yg2PathCursorBox[2];
            yg2PathCursorBox[1] = yg2PathCursorBox[3];
            yg2PathMode = YG2PATH_PAGE_GRID;
            x2_yg2PathSetModelMode(2);
        }
        x2_seVoiceStartDefault(YG2PATH_SE_CONFIRM);
        x2_yg2PathScroll = 0;
    }
    return 0;
}

int x2_yg2PathHandleGridInput(void) {

    if ((x2_PadData[0].pressed & PAD_CROSS) != 0) {
        x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathAchievementHelpText);
        x2_yg2PathSetModelMode(0);
        x2_seVoiceStartDefault(YG2PATH_SE_CANCEL);
        x2_yg2PathScroll = 0;
        return YG2PATH_PAGE_MENU;
    }
    if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0 && (x2_questFlags[yg2PathCurrentPath] & YG2PATH_STATUS_MASK) != 0) {
        x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathPageSwitchHelpText);
        x2_seVoiceStartDefault(YG2PATH_SE_CONFIRM);
        x2_yg2PathScroll = 0;
        return YG2PATH_PAGE_MESSAGE;
    }
    if ((x2_PadData[0].directionRepeated & PAD_UP) != 0) {
        yg2PathCurrentPath -= YG2PATH_COLUMNS;
        while (yg2PathCurrentPath < 0) {
            yg2PathCurrentPath += YG2PATH_PATH_COUNT;
        }
        x2_yg2PathShowPathMessage();
        x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
    }
    if ((x2_PadData[0].directionRepeated & PAD_DOWN) != 0) {
        yg2PathCurrentPath += YG2PATH_COLUMNS;
        while (yg2PathCurrentPath >= YG2PATH_PATH_COUNT) {
            yg2PathCurrentPath -= YG2PATH_PATH_COUNT;
        }
        x2_yg2PathShowPathMessage();
        x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
    }
    if ((x2_PadData[0].directionRepeated & PAD_LEFT) != 0) {
        yg2PathCurrentPath -= 1;
        while (yg2PathCurrentPath < 0) {
            yg2PathCurrentPath += YG2PATH_PATH_COUNT;
        }
        x2_yg2PathShowPathMessage();
        x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
    }
    if ((x2_PadData[0].directionRepeated & PAD_RIGHT) != 0) {
        yg2PathCurrentPath += 1;
        while (yg2PathCurrentPath >= YG2PATH_PATH_COUNT) {
            yg2PathCurrentPath -= YG2PATH_PATH_COUNT;
        }
        x2_yg2PathShowPathMessage();
        x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
    }
    do {
        yg2PathCursorBox[2] = (float)(YG2PATH_CELL_PITCH * (yg2PathCurrentPath % YG2PATH_COLUMNS) +
                                      YG2PATH_CELL_ROW_SHIFT * ((yg2PathCurrentPath / YG2PATH_COLUMNS) & 1) - 2);
        yg2PathCursorBox[3] = (float)(YG2PATH_CELL_PITCH * (yg2PathCurrentPath / YG2PATH_COLUMNS) + 54);
        return yg2PathMode;
    } while (0);
}

/* Next available path after `path`, wrapping around to the paths up to `path` itself. The two gotos enter the
   shared scan: with the structured loops (tried as for/while/do-while/infinite-for) gcc duplicates the loop-exit
   test in front of the loop instead of jumping into it, so the first scan entry has to stay a jump. */
int x2_yg2PathFindNextPath(int path) {
    int current;
    int start;

    current = (signed char)path;
    start = current;
    current = (signed char)(start + 1);
    if (current >= YG2PATH_PATH_COUNT) {
        current = 0;
        goto wrapped;
    }
    do {
        path = current;
    check:
        if (x2_questFlags[current] & YG2PATH_STATUS_MASK) {
            return current;
        }
        current = (signed char)(current + 1);
        if (current >= YG2PATH_PATH_COUNT) {
            break;
        }
        goto check;
    } while (0);
    current = 0;
    for (;;) {
    wrapped:
        if (start == current) {
            return current;
        }
        if (x2_questFlags[current] & YG2PATH_STATUS_MASK) {
            return current;
        }
        current = (signed char)(current + 1);
    }
}

/* Previous available path before `path`, wrapping around to the paths down to `path` (same scan shape as
   yg2PathFindNextPath, with the same goto entries). */
int x2_yg2PathFindPrevPath(int path) {
    int current;
    int start;

    current = (signed char)path;
    start = current;
    current = (signed char)(start - 1);
    if (current < 0) {
        current = YG2PATH_LAST_PATH;
        goto wrapped;
    }
    do {
        path = current;
    check:
        if (x2_questFlags[current] & YG2PATH_STATUS_MASK) {
            return current;
        }
        current = (signed char)(current - 1);
        if (current < 0) {
            break;
        }
        goto check;
    } while (0);
    current = YG2PATH_LAST_PATH;
    for (;;) {
    wrapped:
        if (start == current) {
            return current;
        }
        if (x2_questFlags[current] & YG2PATH_STATUS_MASK) {
            return current;
        }
        current = (signed char)(current - 1);
    }
}

int x2_yg2PathHandlePathInput(void) {
    int current;

    if ((x2_PadData[0].pressed & PAD_CIRCLE) != 0) {
        int mode;
        int flags;

        flags = x2_questFlags[yg2PathCurrentPath];
        mode = flags & YG2PATH_STATUS_MASK;
        if (mode == YG2PATH_STATUS_SUCCESS || mode == YG2PATH_STATUS_FAILED) {
            x2_questFlags[yg2PathCurrentPath] = flags & ~YG2PATH_FLAG_NEW;
            yg2PathDetailOpen = 1;
            yg2PathDetailIndex = (unsigned char)yg2PathCurrentPath;
            x2_seVoiceStartDefault(YG2PATH_SE_CONFIRM);
            x2_yg2PathScroll = 0;
            if (mode == YG2PATH_STATUS_FAILED) {
                x2_yg2PathSetModelMode(0);
            } else {
                x2_yg2PathSetModelMode(3);
            }
        }
    } else if ((x2_PadData[0].pressed & PAD_CROSS) != 0) {
        x2_yg2PathShowPathMessage();
        yg2PathCursorBox[0] = yg2PathCursorBox[2];
        yg2PathCursorBox[1] = yg2PathCursorBox[3];
        x2_seVoiceStartDefault(YG2PATH_SE_CANCEL);
        x2_yg2PathImageFade = 0;
        x2_yg2PathScroll = 0;
        x2_yg2PathSetModelMode(2);
        return 1;
    } else {
        if ((x2_PadData[0].directionRepeated & (PAD_LEFT | PAD_L1)) != 0) {
            int next;
            current = yg2PathCurrentPath;
            next = x2_yg2PathFindPrevPath(current);
            yg2PathCurrentPath = next;
            if (current != (signed char)next) {
                x2_yg2PathImageFade = 0;
                x2_yg2PathScroll = 0;
            }
            x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
        }
        if ((x2_PadData[0].directionRepeated & (PAD_RIGHT | PAD_R1)) != 0) {
            int next;
            current = yg2PathCurrentPath;
            next = x2_yg2PathFindNextPath(current);
            yg2PathCurrentPath = next;
            if (current != (signed char)next) {
                x2_yg2PathImageFade = 0;
                x2_yg2PathScroll = 0;
            }
            x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
        }
        yg2PathCursorBox[2] = (float)(YG2PATH_CELL_PITCH * (yg2PathCurrentPath % YG2PATH_COLUMNS) +
                                      YG2PATH_CELL_ROW_SHIFT * ((yg2PathCurrentPath / YG2PATH_COLUMNS) & 1) - 2);
        yg2PathCursorBox[3] = (float)(YG2PATH_CELL_PITCH * (yg2PathCurrentPath / YG2PATH_COLUMNS) + 54);
    }
    return yg2PathMode;
}

/* Pad input on the citizen page: the cross button returns to the path page; the repeat buttons move the
   current citizen one step back or forward through the 50 citizens, wrapping at both ends. */
void x2_yg2PathHandleCitizenInput(void) {
    if ((x2_PadData[0].pressed & PAD_CROSS) != 0) {
        x2_msgRangeSetText(&yg2PathMessageRange, x2_yg2PathProfileHelpText);
        x2_yg2PathSetModelMode(1);
        yg2PathMode = YG2PATH_PAGE_MENU;
        x2_seVoiceStartDefault(YG2PATH_SE_CANCEL);
        x2_yg2PathImageFade = 0;
        x2_yg2PathScroll = 0;
    } else {
        if ((x2_PadData[0].directionRepeated & (PAD_LEFT | PAD_L1)) != 0) {
            yg2PathCurrentCitizen--;
            while (yg2PathCurrentCitizen < 0) {
                yg2PathCurrentCitizen += YG2PATH_CITIZEN_COUNT;
            }
            x2_yg2PathImageFade = 0;
            x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
            x2_yg2PathScroll = 0;
        }
        if ((x2_PadData[0].directionRepeated & (PAD_RIGHT | PAD_R1)) != 0) {
            yg2PathCurrentCitizen++;
            while (yg2PathCurrentCitizen >= YG2PATH_CITIZEN_COUNT) {
                yg2PathCurrentCitizen -= YG2PATH_CITIZEN_COUNT;
            }
            x2_yg2PathImageFade = 0;
            x2_seVoiceStartDefault(YG2PATH_SE_CURSOR);
            x2_yg2PathScroll = 0;
        }
    }
}

extern float x2_yg2PathPi;

/* Sets the camera window to the rectangle (x, y, width, height). On the path detail page with quest state 3
   the model faces pi, otherwise it faces 0. */
void x2_yg2PathUpdateCamera(int x, int y, int width, int height) {
    if (yg2PathDetailOpen != 0 && (x2_questFlags[yg2PathCurrentPath] & YG2PATH_STATUS_MASK) == YG2PATH_STATUS_FAILED) {
        x2_yg2PathModelHandles.actor->rotation.y = x2_yg2PathPi;
    } else {
        x2_yg2PathModelHandles.actor->rotation.y = 0.0f;
    }
    /* PORT: the window of the model is given on the original picture, which a wider picture keeps
     * in its middle with the page around it. */
    x += x2_frame_picture_extend();
    x2_xglCameraSetWindow(x2_xglStudioSelectGetActiveCamera(1), x, y, x + width, y + height);
    x2_pxySetCameraEnable(0, 1);
    x2_pxySetCameraEnable(1, 1);
    x2_pxySetCameraEnable(2, 0);
    x2_pxySetCameraEnable(3, 0);
}

/* Read-only text and struct-held file names of the TU, in address order (0x68AE10..0x68B1C0). */
const char x2_yg2PathSubjectTagFormat[16] = "Subject:%s\n";
const char x2_yg2PathLocationTagFormat[16] = "Locate:%s\n";
const char x2_yg2PathClientTagFormat[16] = "Client:%s\n";
const char x2_yg2PathMesIpgTagFormat[16] = "MesIPG:%s\n";
const char x2_yg2PathMesScdTagFormat[16] = "MesSCD:%s\n";
const char x2_yg2PathMesFldTagFormat[16] = "MesFLD:%s\n";
const char x2_yg2PathUkunScdTagFormat[16] = "UkunSCD:%s\n";
const char x2_yg2PathUkunFldTagFormat[16] = "UkunFLD:%s\n";
const char x2_yg2PathQuestMessagePath[24] = "iwase\\QuestMes.txt";
const char x2_yg2PathSourceName[24] = "../yg2path.euc.c";
const char x2_yg2PathNameTagFormat[16] = "Name:%s\n";
const char x2_yg2PathHobbyTagFormat[16] = "Hobby:%s\n";
const char x2_yg2PathProfileTagFormat[16] = "Profile:%s\n";
const char x2_yg2PathCitizenFilePath[24] = "iwase\\Citizen.txt";
const char x2_yg2PathCitizenPxyName[32] = "model\\char\\citizen\\ukun00.pxy";
const char x2_yg2PathCitizenTxyName[32] = "model\\char\\citizen\\ukun00.txy";
const char x2_yg2PathCitizenXhrName[32] = "model\\char\\citizen\\ukun00.xhr";
const char x2_yg2PathCitizenMotionName[24] = "motion\\ukun00.xap";
/* JP: Look at your achievements. ♪\nPress &03 to view achievements.\nPress &04 to go back.
 * EN: Look at your achievements. (note)\nPress &03 to view achievements.\nPress &04 to go back. */
char x2_yg2PathAchievementHelpText[88] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_ACHIEVEMENT_HELP_TEXT);
const char x2_yg2PathCitizenImageName[32] = "iwase\\img\\citizen\\c01.xtx";
const char x2_yg2PathCitizenImageAssertText[16] = "imgCitizen";
const char x2_yg2PathCitizenAlphaImageName[32] = "iwase\\img\\citizen\\ctz_alpha.xtx";
const char x2_yg2PathCitizenAlphaAssertText[16] = "imgCtzAlpha";
const char x2_yg2PathTextHeader[72] = "$init;$bg2;$shadow+1,+3,000000;$colc0c0c0;$zoom14;$han1;$prop1;$xx0,20;";
const YgCitizenFileName x2_yg2PathPortraitPathPrefix = {
    .first = 0x6d695c6573617769ULL, .second = 0x657a697469635c67ULL, .third = 6511726, .fourth = 0};
const YgCitizenFileName x2_yg2PathPortraitPathPrefixPadded[1] = {
    {.first = 0x6d695c6573617769ULL, .second = 0x657a697469635c67ULL, .third = 811818094, .fourth = 0}};
const char x2_yg2PathPortraitFormat[16] = "%s%d.xtx";
const char x2_yg2PathDetailTextHeader[72] = "$init;$bg2;$shadow+1,+3,000000;$colc0c0c0;$zoom16;$han1;$prop1;$xx0,20;";
/* JP: Find out who you've met. ♪\nPress &03 to view profiles.\nPress &04 to go back.
 * EN: Find out who you've met. (note)\nPress &03 to view profiles.\nPress &04 to go back. */
char x2_yg2PathProfileHelpText[80] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_PROFILE_HELP_TEXT);
char x2_yg2PathPageSwitchHelpText[72] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_PAGE_SWITCH_HELP_TEXT);

void x2_yg2PathEaseCursor(void) {
    double zero = 0.0;
    float cursorX = yg2PathCursorBox[0];
    float targetX = yg2PathCursorBox[2];
    double deltaX;
    double deltaY;

    cursorX = cursorX + (targetX - cursorX) * 0.5f;
    yg2PathCursorBox[0] = cursorX;
    yg2PathCursorBox[1] = yg2PathCursorBox[1] + (yg2PathCursorBox[3] - yg2PathCursorBox[1]) * 0.5f;

    deltaX = cursorX - targetX;
    if (deltaX < zero) {
        deltaX = ZGS_DOUBLE(zero - deltaX);
    }
    if (deltaX < 1.1f) {
        yg2PathCursorBox[0] = targetX;
    }

    deltaY = yg2PathCursorBox[1] - yg2PathCursorBox[3];
    if (deltaY < zero) {
        deltaY = ZGS_DOUBLE(zero - deltaY);
    }
    if (deltaY < 1.1f) {
        yg2PathCursorBox[1] = yg2PathCursorBox[3];
    }
}

const char x2_yg2PathBgmName[24] = "201_menu";

#define CONTROL_SOFT_RESET 0x10000000

void x2_yg2PathLoadScene(void);

/* PORT: camera window parameters from the logic frame so intermediate frames resize the model
 * viewport in lockstep with the interpolated x2_yg2PathScroll. */
static struct {
    int active;
    int x;
    int yFull;
    int w;
    int hFull;
    float yBase;
    float ySpan;
    float hSpan;
} yg2PathCamWindow;

static void yg2PathApplyCameraWindow(void) {
    if (!yg2PathCamWindow.active) {
        return;
    }
    if (x2_yg2PathScroll >= YG2PATH_SCROLL_FULL) {
        x2_yg2PathUpdateCamera(yg2PathCamWindow.x, yg2PathCamWindow.yFull, yg2PathCamWindow.w, yg2PathCamWindow.hFull);
    } else {
        const float fraction = (float)x2_yg2PathScroll * 0.0078125f;

        x2_yg2PathUpdateCamera(yg2PathCamWindow.x, (int)(yg2PathCamWindow.yBase - fraction * yg2PathCamWindow.ySpan),
                               yg2PathCamWindow.w, (int)(fraction * yg2PathCamWindow.hSpan));
    }
}

static void yg2PathSetCameraWindow(int x, int yFull, int w, int hFull, float yBase, float ySpan, float hSpan) {
    yg2PathCamWindow.active = 1;
    yg2PathCamWindow.x = x;
    yg2PathCamWindow.yFull = yFull;
    yg2PathCamWindow.w = w;
    yg2PathCamWindow.hFull = hFull;
    yg2PathCamWindow.yBase = yBase;
    yg2PathCamWindow.ySpan = ySpan;
    yg2PathCamWindow.hSpan = hSpan;
    yg2PathApplyCameraWindow();
}

void x2_yg2PathRun(void) {
    int exitRequest;
    int frames;

    x2_soundRestart();
    x2_seBgmPlay(1, x2_yg2PathBgmName, 0x19000);
    x2_sRender.menu_callback = 0;
    x2_yg2PathLoadScene();
    yg2PathImagePrevSprite = 0;
    yg2PathImagePrevFrame = 0;
    yg2PathImageDrawn = 0;
    yg2PathCamWindow.active = 0;
    x2_sRender.menu_callback = (XglRenderPacketCallback)x2_yg2PathDrawFrame;
    exitRequest = 0;
    while (1) {
        int scrollBefore;
        float cursorBeforeX;
        float cursorBeforeY;
        float cursorEasedX;
        float cursorEasedY;

        if (!x2_StepLoopFrameBegin()) {
            x2_StepLoopDrawRunBegin();
            yg2PathApplyCameraWindow();
            x2_XenoActorDrawAgainBegin();
            x2_XenoActorDisp();
            x2_StepLoopDrawRunEnd();
            continue;
        }
        if ((x2_PadData[0].pressed & PAD_START) != 0) {
            if ((x2_PadData[0].held & PAD_SOFT_RESET_HELD) == PAD_SOFT_RESET_HELD) {
                x2_gameWork.control |= CONTROL_SOFT_RESET;
                exitRequest = 1;
            }
        }
        if ((x2_PadData[0].pressed & PAD_TRIANGLE) != 0) {
            x2_seVoiceStartDefault(YG2PATH_SE_CANCEL);
            exitRequest = 1;
        }
        if (exitRequest != 0) {
            break;
        }
        scrollBefore = x2_yg2PathScroll;
        x2_yg2PathScroll += YG2PATH_SCROLL_STEP;
        if (x2_yg2PathScroll > YG2PATH_SCROLL_FULL) {
            x2_yg2PathScroll = YG2PATH_SCROLL_FULL;
        }
        x2_XenoActorSetFlagAll(2);
        if (x2_yg2PathModelHandles.actor != 0) {
            x2_yg2PathModelHandles.actor->drawFlags &= ~0x2;
        }
        cursorBeforeX = yg2PathCursorBox[0];
        cursorBeforeY = yg2PathCursorBox[1];
        x2_yg2PathEaseCursor();
        cursorEasedX = yg2PathCursorBox[0];
        cursorEasedY = yg2PathCursorBox[1];
        yg2PathCamWindow.active = 0;
        x2_pxySetCameraEnable(1, 0);
        if (yg2PathDetailOpen != 0) {
            yg2PathSetCameraWindow(0x115, 0x57, 0xD8, 0xFE, 214.0f, 127.0f, 254.0f);
            if ((x2_PadData[0].pressed & PAD_CROSS) != 0) {
                yg2PathDetailOpen = 0;
                x2_seVoiceStartDefault(YG2PATH_SE_CANCEL);
                x2_yg2PathScroll = 0;
            }
        } else {
            switch (yg2PathMode) {
            case YG2PATH_PAGE_MENU:
                exitRequest = x2_yg2PathHandleMenuInput();
                yg2PathSetCameraWindow(0x28, 0x50, 0xD8, 0xFE, 207.0f, 127.0f, 254.0f);
                break;
            case YG2PATH_PAGE_GRID:
                yg2PathMode = x2_yg2PathHandleGridInput();
                yg2PathSetCameraWindow(0x13D, 0x61, 0xB2, 0xDD, 207.0f, 110.0f, 221.0f);
                break;
            case YG2PATH_PAGE_MESSAGE: yg2PathMode = x2_yg2PathHandlePathInput(); break;
            case YG2PATH_PAGE_PROFILE: x2_yg2PathHandleCitizenInput(); break;
            }
        }
        if (x2_yg2PathScroll > scrollBefore) {
            x2_StepShownMoved(&x2_yg2PathScroll, X2_STEP_SHOWN_INT, &scrollBefore);
        }
        if (yg2PathCursorBox[0] == cursorEasedX && yg2PathCursorBox[1] == cursorEasedY) {
            x2_StepShownMoved(&yg2PathCursorBox[0], X2_STEP_SHOWN_FLOAT, &cursorBeforeX);
            x2_StepShownMoved(&yg2PathCursorBox[1], X2_STEP_SHOWN_FLOAT, &cursorBeforeY);
        }
        x2_pxyRequestOverlayPass();
        x2_bgLayerClearAllFlags();
        x2_XenoActorDoit();
        x2_StepLoopShownForPicture();
        if (x2_StepShown < 1.0f && yg2PathCamWindow.active) {
            yg2PathApplyCameraWindow();
        }
        x2_XenoActorDisp();
        x2_StepLoopFrameEnd();
    }
    x2_StepLoopLeave();
    x2_yg2PathUnload();
    if ((x2_gameWork.control & CONTROL_SOFT_RESET) != 0) {
        return;
    }
    frames = 9;
    do {
        while (!x2_StepLoopFrameBegin()) {
            x2_StepLoopDrawRun(0);
        }
        x2_pxyRequestOverlayPass();
        x2_XenoActorSetFlagAll(2);
        x2_bgLayerClearAllFlags();
        x2_XenoActorDoit();
        x2_XenoActorDisp();
        x2_StepLoopFrameEnd();
    } while (--frames >= 0);
    x2_StepLoopLeave();
    x2_seStateRestoreDefault();
}

int x2_yg2PathScroll = 0;

XglCamera *x2_yg2PathCamera = 0;

void *x2_yg2PathPortraitBuffer = 0;

void *x2_yg2PathCitizenAlphaBuffer = 0;

float x2_yg2PathPi = 3.14159203f;

/* .data of this file (0x3EC930-0x3ECAB0), address order; pt_member.c and quest_flag_set.c also read
 * questFlags and citizenFlags. */
int x2_yg2PathMessagePanelImage[10] = {0x1B7, 0x1B8, 0x1B9, 0x193, 0x194, 0x195, 0x1BA, 0x1BB, 0x1BC, 0x0};

int x2_yg2PathPanelImage[10] = {0x199, 0x19A, 0x19B, 0x193, 0x194, 0x195, 0x196, 0x197, 0x198, 0x0};

signed char x2_yg2PathPortraitIndexTable[40] = {1,  0,  2,  26, 10, 43, 4,  5,  7,  42, 8,  45, 30, 46,
                                                49, 25, 12, 28, 9,  14, 32, 19, 47, 36, 11, 20, 17, 34,
                                                44, 18, 27, 37, 48, 40, 23, 39, 0,  0,  0,  0};

/* JP: Path No. 01 achievement level. ♪\nGray = In Progress   Blue = Success   Red = Failed\nPress &03 for details.
 * Press &04 to go back. EN: Path No. 01 achievement level. (note)\nGray = In Progress   Blue = Success   Red =
 * Failed\nPress &03 for details. Press &04 to go back. */
char x2_yg2PathNumberText[136] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_NUMBER_TEXT);

char x2_yg2PathDigitChars[16] = "0123456789";

unsigned char x2_questFlags[40] = {0};

unsigned char x2_citizenFlags[56] = {0};

YgPathModelState x2_yg2PathModelHandles = {0};

/* .sdata of this file after its own globals (0x69D7E0-0x69D888): globals read by render_sprite.c (renderOriginX/Y) and
 * its names. */
unsigned char x2_yg2PathImageFade = 0;

int x2_renderOriginX = 1792;

int x2_renderOriginY = 0x720;

char x2_yg2PathEmptyText[8] = {0};

char x2_yg2PathMessageBufferAssertText[8] = "pBuf";

char x2_yg2PathSexTagFormat[8] = "Sex:%s\n";

char x2_yg2PathAgeTagFormat[8] = "Age:%s\n";

char x2_yg2PathPxyAssertText[8] = "pPxy";

char x2_yg2PathTxyAssertText[8] = "pTxy";

char x2_yg2PathXhrAssertText[8] = "pXhr";

char x2_yg2PathXapAssertText[8] = "pXap";

float x2_yg2PathModelStartX[1] = {-0.0f};

int x2_yg2PathFrameDepth = 131071;

char x2_yg2PathSubjectTitleText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_SUBJECT_TITLE_TEXT);

char x2_yg2PathMessageTitleText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_MESSAGE_TITLE_TEXT);

char x2_yg2PathClientTitleText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_CLIENT_TITLE_TEXT);

char x2_yg2PathDataTitleText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_DATA_TITLE_TEXT);

char x2_yg2PathProfileTitleText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_PROFILE_TITLE_TEXT);

char x2_yg2PathNameLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_NAME_LABEL_TEXT);

char x2_yg2PathSexLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_SEX_LABEL_TEXT);

char x2_yg2PathAgeLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_AGE_LABEL_TEXT);

char x2_yg2PathHobbyLabelText[8] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_HOBBY_LABEL_TEXT);

char x2_yg2PathNoDataText[16] = X2_TEXT_ARRAY(X2_TEXT_MAIN_YG2_PATH_NO_DATA_TEXT);

/* TEXT: cells of the tables of this file that x2_text_mount fills. */
static const X2TextCell x2_text_cells[] = {
    X2_TEXT_ARRAY_CELL(x2_yg2PathAchievementHelpText, X2_TEXT_MAIN_YG2_PATH_ACHIEVEMENT_HELP_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathProfileHelpText, X2_TEXT_MAIN_YG2_PATH_PROFILE_HELP_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathPageSwitchHelpText, X2_TEXT_MAIN_YG2_PATH_PAGE_SWITCH_HELP_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathNumberText, X2_TEXT_MAIN_YG2_PATH_NUMBER_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathSubjectTitleText, X2_TEXT_MAIN_YG2_PATH_SUBJECT_TITLE_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathMessageTitleText, X2_TEXT_MAIN_YG2_PATH_MESSAGE_TITLE_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathClientTitleText, X2_TEXT_MAIN_YG2_PATH_CLIENT_TITLE_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathDataTitleText, X2_TEXT_MAIN_YG2_PATH_DATA_TITLE_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathProfileTitleText, X2_TEXT_MAIN_YG2_PATH_PROFILE_TITLE_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathNameLabelText, X2_TEXT_MAIN_YG2_PATH_NAME_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathSexLabelText, X2_TEXT_MAIN_YG2_PATH_SEX_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathAgeLabelText, X2_TEXT_MAIN_YG2_PATH_AGE_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathHobbyLabelText, X2_TEXT_MAIN_YG2_PATH_HOBBY_LABEL_TEXT),
    X2_TEXT_ARRAY_CELL(x2_yg2PathNoDataText, X2_TEXT_MAIN_YG2_PATH_NO_DATA_TEXT),
};
X2_TEXT_CELLS(x2_text_cells)
