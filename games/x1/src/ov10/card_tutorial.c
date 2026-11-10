/*
 * OV10 original TU 7: 0x00a21348..0x00a21768 (3 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov10/cgp.h"
#include "ov10/card_play_sound1.h"
#include "ov10/card_disp.h"
#include "main/xgl_cd.h"
#include "main/xgl_sound.h"

/* Tutorial viewer memory: layout files and textures are loaded back to back from here. */
#define CARD_TUTORIAL_BUFFER ((char *)0x01a00000)
#define CARD_TUTORIAL_ALIGN 16 /* every file starts on a 16-byte boundary */
#define CARD_TUTORIAL_PATH_SIZE 0x80
#define CARD_TUTORIAL_SET_COUNT 2   /* layout/texture pairs loaded after the first file */
#define CARD_TUTORIAL_TABLE_SIZE 64 /* tutoxtx_tbl entries; 47 are filled */

/* Tutorial page count and the pad actions CardTutorialProc handles: pages run 0..46.
 * Next advances a page and ends the viewer past the last one, Prev goes back, and
 * Close ends the viewer. */
#define CARD_TUTORIAL_PAGE_COUNT 47
#define CARD_TUTORIAL_PAD_NEXT 0x0008
#define CARD_TUTORIAL_PAD_PREV 0x0004
#define CARD_TUTORIAL_PAD_CLOSE 0x0800

/* Two-entry, NULL-terminated list of tutorial base names; cardTutorialNameListInit holds {"Tutorial", NULL}. */
typedef struct {
    const char *name[CARD_TUTORIAL_SET_COUNT];
} TutorialNameList;

/* Translation vector {1.2f, -1.82f, 0.0f, 1.0f}, read by xglMatrixTrans as four floats. The original copies the 16
 * bytes from cardTutorialTranslationInit with two doubleword moves. A plain float[4] or struct of floats has only
 * 4-byte alignment and compiles to unaligned ldl/ldr/sdl/sdr pairs; the u64 member gives the aggregate the 8-byte
 * alignment that yields the doubleword copy. */
typedef union CardTutorialTranslation {
    float v[4];
    u64 words[2];
} CardTutorialTranslation;

static int tutopage;
static u32 tulex_tbl[CARD_TUTORIAL_SET_COUNT];
static void *tuxtx_tbl[CARD_TUTORIAL_SET_COUNT];
static u32 lex;

/* Declared void here, though main/nml_model_set.h returns int: with the int return the call
 * sites change, and CardTutorialProc keeps a different register for the lex table address. */
extern void x1_nmlModelSetRenderLevel(int level);
/* Declared here, defined at the end of the file. */
extern const TutorialNameList x1_cardTutorialNameListInit;
extern const char x1_cardTutorialFirstLexName[];
extern const char x1_cardTutorialLexExtension[];
extern const CardTutorialTranslation x1_cardTutorialTranslationInit;
extern const char x1_cardTutorialEndLog[];

/* "data\carddata\tuto\" */
char x1_datapath[0x14] = "data\\carddata\\tuto\\";
/* Declared here: the page names Tu_000..Tu_046, defined at the end of the file, which tutoxtx_tbl lists. */
extern const char x1_cardTutorialNameTu046[];
extern const char x1_cardTutorialNameTu045[];
extern const char x1_cardTutorialNameTu044[];
extern const char x1_cardTutorialNameTu043[];
extern const char x1_cardTutorialNameTu042[];
extern const char x1_cardTutorialNameTu041[];
extern const char x1_cardTutorialNameTu040[];
extern const char x1_cardTutorialNameTu039[];
extern const char x1_cardTutorialNameTu038[];
extern const char x1_cardTutorialNameTu037[];
extern const char x1_cardTutorialNameTu036[];
extern const char x1_cardTutorialNameTu035[];
extern const char x1_cardTutorialNameTu034[];
extern const char x1_cardTutorialNameTu033[];
extern const char x1_cardTutorialNameTu032[];
extern const char x1_cardTutorialNameTu031[];
extern const char x1_cardTutorialNameTu030[];
extern const char x1_cardTutorialNameTu029[];
extern const char x1_cardTutorialNameTu028[];
extern const char x1_cardTutorialNameTu027[];
extern const char x1_cardTutorialNameTu026[];
extern const char x1_cardTutorialNameTu025[];
extern const char x1_cardTutorialNameTu024[];
extern const char x1_cardTutorialNameTu023[];
extern const char x1_cardTutorialNameTu022[];
extern const char x1_cardTutorialNameTu021[];
extern const char x1_cardTutorialNameTu020[];
extern const char x1_cardTutorialNameTu019[];
extern const char x1_cardTutorialNameTu018[];
extern const char x1_cardTutorialNameTu017[];
extern const char x1_cardTutorialNameTu016[];
extern const char x1_cardTutorialNameTu015[];
extern const char x1_cardTutorialNameTu014[];
extern const char x1_cardTutorialNameTu013[];
extern const char x1_cardTutorialNameTu012[];
extern const char x1_cardTutorialNameTu011[];
extern const char x1_cardTutorialNameTu010[];
extern const char x1_cardTutorialNameTu009[];
extern const char x1_cardTutorialNameTu008[];
extern const char x1_cardTutorialNameTu007[];
extern const char x1_cardTutorialNameTu006[];
extern const char x1_cardTutorialNameTu005[];
extern const char x1_cardTutorialNameTu004[];
extern const char x1_cardTutorialNameTu003[];
extern const char x1_cardTutorialNameTu002[];
extern const char x1_cardTutorialNameTu001[];
extern const char x1_cardTutorialNameTu000[];
static const char *tutoxtx_tbl[CARD_TUTORIAL_TABLE_SIZE] = {
    x1_cardTutorialNameTu000, x1_cardTutorialNameTu001, x1_cardTutorialNameTu002, x1_cardTutorialNameTu003, x1_cardTutorialNameTu004,
    x1_cardTutorialNameTu005, x1_cardTutorialNameTu006, x1_cardTutorialNameTu007, x1_cardTutorialNameTu008, x1_cardTutorialNameTu009,
    x1_cardTutorialNameTu010, x1_cardTutorialNameTu011, x1_cardTutorialNameTu012, x1_cardTutorialNameTu013, x1_cardTutorialNameTu014,
    x1_cardTutorialNameTu015, x1_cardTutorialNameTu016, x1_cardTutorialNameTu017, x1_cardTutorialNameTu018, x1_cardTutorialNameTu019,
    x1_cardTutorialNameTu020, x1_cardTutorialNameTu021, x1_cardTutorialNameTu022, x1_cardTutorialNameTu023, x1_cardTutorialNameTu024,
    x1_cardTutorialNameTu025, x1_cardTutorialNameTu026, x1_cardTutorialNameTu027, x1_cardTutorialNameTu028, x1_cardTutorialNameTu029,
    x1_cardTutorialNameTu030, x1_cardTutorialNameTu031, x1_cardTutorialNameTu032, x1_cardTutorialNameTu033, x1_cardTutorialNameTu034,
    x1_cardTutorialNameTu035, x1_cardTutorialNameTu036, x1_cardTutorialNameTu037, x1_cardTutorialNameTu038, x1_cardTutorialNameTu039,
    x1_cardTutorialNameTu040, x1_cardTutorialNameTu041, x1_cardTutorialNameTu042, x1_cardTutorialNameTu043, x1_cardTutorialNameTu044,
    x1_cardTutorialNameTu045, x1_cardTutorialNameTu046,
};
const char x1_cardTutorialXtxExtension[8] = ".xtx";
static void *tuxtx;

/* Reads the texture file of the tutorial page at tutorialIndex into tuxtx. Returns the xglCdReadFile result. */
int x1_CardTutorialFileLoad(int tutorialIndex) {
    char path[CARD_TUTORIAL_PATH_SIZE];

    memset(path, 0, sizeof(path));
    strcpy(path, x1_datapath);
    strcat(path, tutoxtx_tbl[tutorialIndex]);
    strcat(path, x1_cardTutorialXtxExtension);
    return x1_xglCdReadFile(path, tuxtx, 0, 1);
}

/*
 * Loads the first layout file, then a layout and a texture file for each set name, each
 * file starting on a 16-byte boundary in the tutorial buffer. Ends by loading page 0.
 */
void x1_CardTutorialInit(void) {
    char path[CARD_TUTORIAL_PATH_SIZE];
    char *buffer;
    int count;
    int i;
    TutorialNameList names;

    buffer = CARD_TUTORIAL_BUFFER;
    tutopage = 0;
    lex = (u32)buffer;
    names = x1_cardTutorialNameListInit;

    memset(path, 0, sizeof(path));
    strcpy(path, x1_datapath);
    strcat(path, x1_cardTutorialFirstLexName);
    count = x1_xglCdReadFile(path, CARD_TUTORIAL_BUFFER, 0, 1);
    if (count > 0) {
        buffer += count;
        buffer = (char *)(((uintptr_t)buffer + CARD_TUTORIAL_ALIGN - 1) & ~(uintptr_t)(CARD_TUTORIAL_ALIGN - 1u));
    }

    for (i = 0; i < CARD_TUTORIAL_SET_COUNT && names.name[i] != 0; i++) {
        memset(path, 0, sizeof(path));
        strcpy(path, x1_datapath);
        strcat(path, names.name[i]);
        strcat(path, x1_cardTutorialLexExtension);
        tulex_tbl[i] = (u32)buffer;
        count = x1_xglCdReadFile(path, buffer, 0, 1);
        if (count > 0) {
            buffer += count;
            buffer = (char *)(((uintptr_t)buffer + CARD_TUTORIAL_ALIGN - 1) & ~(uintptr_t)(CARD_TUTORIAL_ALIGN - 1u));
        }

        memset(path, 0, sizeof(path));
        strcpy(path, x1_datapath);
        strcat(path, names.name[i]);
        strcat(path, x1_cardTutorialXtxExtension);
        tuxtx_tbl[i] = buffer;
        count = x1_xglCdReadFile(path, buffer, 0, 1);
        if (count > 0) {
            buffer += count;
            buffer = (char *)(((uintptr_t)buffer + CARD_TUTORIAL_ALIGN - 1) & ~(uintptr_t)(CARD_TUTORIAL_ALIGN - 1u));
        }
    }

    tuxtx = buffer;
    x1_CardTutorialFileLoad(0);
}

/*
 * Per-frame tutorial viewer: Next and Prev change the page, Close ends the viewer, and the
 * page model is drawn while it stays open. Returns 0 when the viewer ends, 1 otherwise.
 */
int x1_CardTutorialProc(CardGameWork *work) {
    Matrix4 source;
    Matrix4 placed;
    CardTutorialTranslation translation = x1_cardTutorialTranslationInit;
    unsigned short pressed;

    x1_xglMatrixUnit(source);
    pressed = work->command.input[0].pressed;
    if (pressed & CARD_TUTORIAL_PAD_NEXT) {
        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
        tutopage++;
        if (tutopage >= CARD_TUTORIAL_PAGE_COUNT) {
            printf(x1_cardTutorialEndLog);
            return 0;
        }
        if (tutoxtx_tbl[tutopage] == 0) {
            return 0;
        }
        if (x1_CardTutorialFileLoad(tutopage) < 0) {
            return 0;
        }
        pressed = work->command.input[0].pressed;
    }
    if (pressed & CARD_TUTORIAL_PAD_PREV) {
        tutopage--;
        if (tutopage < 0) {
            tutopage = 0;
        } else {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            x1_CardTutorialFileLoad(tutopage);
            pressed = work->command.input[0].pressed;
        }
    }
    if (pressed & CARD_TUTORIAL_PAD_CLOSE) {
        return 0;
    }
    x1_xglMatrixTrans(placed, source, translation.v);
    x1_nmlModelSetTexture(tuxtx_tbl[0]);
    x1_nmlModelSetPlace(&placed);
    x1_nmlModelSetRenderLevel(CARD_MODEL_RENDER_LEVEL);
    x1_nmlModelEntry(tulex_tbl[0]);
    x1_xglMatrixUnit(source);
    source[3][2] = -1.0f;
    x1_nmlModelSetPlace(&source);
    x1_nmlModelSetTexture(tuxtx);
    x1_nmlModelEntry(lex);
    return 1;
}

const char x1_cardTutorialNameTu046[8] = "Tu_046";

const char x1_cardTutorialNameTu045[8] = "Tu_045";

const char x1_cardTutorialNameTu044[8] = "Tu_044";

const char x1_cardTutorialNameTu043[8] = "Tu_043";

const char x1_cardTutorialNameTu042[8] = "Tu_042";

const char x1_cardTutorialNameTu041[8] = "Tu_041";

const char x1_cardTutorialNameTu040[8] = "Tu_040";

const char x1_cardTutorialNameTu039[8] = "Tu_039";

const char x1_cardTutorialNameTu038[8] = "Tu_038";

const char x1_cardTutorialNameTu037[8] = "Tu_037";

const char x1_cardTutorialNameTu036[8] = "Tu_036";

const char x1_cardTutorialNameTu035[8] = "Tu_035";

const char x1_cardTutorialNameTu034[8] = "Tu_034";

const char x1_cardTutorialNameTu033[8] = "Tu_033";

const char x1_cardTutorialNameTu032[8] = "Tu_032";

const char x1_cardTutorialNameTu031[8] = "Tu_031";

const char x1_cardTutorialNameTu030[8] = "Tu_030";

const char x1_cardTutorialNameTu029[8] = "Tu_029";

const char x1_cardTutorialNameTu028[8] = "Tu_028";

const char x1_cardTutorialNameTu027[8] = "Tu_027";

const char x1_cardTutorialNameTu026[8] = "Tu_026";

const char x1_cardTutorialNameTu025[8] = "Tu_025";

const char x1_cardTutorialNameTu024[8] = "Tu_024";

const char x1_cardTutorialNameTu023[8] = "Tu_023";

const char x1_cardTutorialNameTu022[8] = "Tu_022";

const char x1_cardTutorialNameTu021[8] = "Tu_021";

const char x1_cardTutorialNameTu020[8] = "Tu_020";

const char x1_cardTutorialNameTu019[8] = "Tu_019";

const char x1_cardTutorialNameTu018[8] = "Tu_018";

const char x1_cardTutorialNameTu017[8] = "Tu_017";

const char x1_cardTutorialNameTu016[8] = "Tu_016";

const char x1_cardTutorialNameTu015[8] = "Tu_015";

const char x1_cardTutorialNameTu014[8] = "Tu_014";

const char x1_cardTutorialNameTu013[8] = "Tu_013";

const char x1_cardTutorialNameTu012[8] = "Tu_012";

const char x1_cardTutorialNameTu011[8] = "Tu_011";

const char x1_cardTutorialNameTu010[8] = "Tu_010";

const char x1_cardTutorialNameTu009[8] = "Tu_009";

const char x1_cardTutorialNameTu008[8] = "Tu_008";

const char x1_cardTutorialNameTu007[8] = "Tu_007";

const char x1_cardTutorialNameTu006[8] = "Tu_006";

const char x1_cardTutorialNameTu005[8] = "Tu_005";

const char x1_cardTutorialNameTu004[8] = "Tu_004";

const char x1_cardTutorialNameTu003[8] = "Tu_003";

const char x1_cardTutorialNameTu002[8] = "Tu_002";

const char x1_cardTutorialNameTu001[8] = "Tu_001";

const char x1_cardTutorialNameTu000[8] = "Tu_000";

extern const char x1_cardTutorialDirectoryName[];

static int tutopage = 0;

const char x1_cardTutorialDirectoryName[16] = "Tutorial";

const TutorialNameList x1_cardTutorialNameListInit = {.name = {x1_cardTutorialDirectoryName, 0}};

const char x1_cardTutorialFirstLexName[16] = "Tu_000.lex";

const char x1_cardTutorialLexExtension[8] = ".lex";

const CardTutorialTranslation x1_cardTutorialTranslationInit = {
    .v = {1.2000000476837158f, -1.8200000524520874f, 0.0f, 1.0f}};

const char x1_cardTutorialEndLog[16] = "tutoend\n";

static u32 lex;

static u32 tulex_tbl[2];

static void *tuxtx_tbl[2];
