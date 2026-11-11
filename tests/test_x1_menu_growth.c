/* The growth pages of the main menu on a graphics device: the ether page and its ether tree
 * (main/menu_ether.c, main/ether_tree.c), the technique page (main/menu_tec.c) and the skill
 * page (main/menu_skill.c), with a new game's party on the user's data.
 *
 * The party is the one of New Game (PartyDataInit, the battle data's start records of
 * dataPlUnitInit) with Shion, chaos and KOS-MOS in the attack line (PartyDataInit2). Checked:
 *   - the ether tree of every character is built from etree.bin and walked: each node's
 *     children are the child ids of its etree.bin record, read here from the pack, the roots
 *     are the ones of the original's table, every ether of the tree has the evolution cost of
 *     its batdat.bin record, read here from the pack, and the transferred ethers sit in the grid
 *     below the tree
 *   - an ether evolution on the page, with E.Pts granted here: the chosen child becomes learned
 *     and the cost is taken from E.Pts
 *   - a TECH, a SPEED and a WAIT upgrade on the technique page, with T.Pts granted here: level,
 *     speed, wait, the adjustments of the player record and the T.Pts against the formulas of
 *     the original with the costs of tecdata.bin, read here from the pack
 *   - a skill extraction on the skill page, with S.Pts and an accessory granted here: the skill
 *     becomes learned, the cost is taken from S.Pts and from the points to the next skill level
 *   - the three pages draw: pictures of them are written to PICTURE_FOLDER for a look
 * The pages are driven with the pad through their states as a player would.
 *
 * The menu's list and text layer (main/menu_1.c) is not in the build yet. This test has its
 * own definitions of the parts the three pages use, written after the original: the sort
 * buffers for ethers, skills and accessories, the display lists and the names.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/chara_record.h"
#include "main/data.h"
#include "main/end_print.h"
#include "main/menu_1.h"
#include "main/party.h"
#include "main/sdv.h"
#include "main/window_tex_load.h"
#include "main/xgl_cd.h"
#include "main/xgl_font.h"
#include "main/xgl_pad.h"
#include "main/xgl_thread.h"
#include "ov01/data_eth_name_get.h"
#include "ov01/data_unit_org_get.h"
#include "ether_tree.h"

typedef struct EtherTreeObjectData EtherTreeObjectData;
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_text.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/menub-check"
#define MAX_FRAMES 900

#define CHR_CHAOS 1
#define CHR_KOSMOS 2
#define CHR_SHION 3
#define ETHER_COUNT 80

#define LEVEL_ETHER 2
#define LEVEL_TEC 9
#define LEVEL_SKILL 10

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);
int x1_WindowTexLoad(unsigned char *buffer, unsigned int request);
void x1_PartyDataInit2(void);

void x1_MenuEther(void);
void x1_MenuTec(void);
void x1_MenuSkill(void);
unsigned char *x1_MenuEtherDataGet(int etherId);
int x1_MenuEtherWhoCheck(int etherId);
TecInitEntry *x1_MenuTecSaveDataGet(int chrNo);
int x1_BitToTecNo(int bit);
int x1_SkillGetPtGet(int skillId);
unsigned int x1_SkillSetLvGet(int skillId);
unsigned int x1_SkillCharSkillLvGet(int characterId);
unsigned short x1_SkillNextLvGet(int level);

/* The tree's tables (ether_tree.c). */
extern EtherTreeObjectData *x1_EtherTreeObject;
typedef struct TreeSystemHead {
    unsigned char flags;
    unsigned char panelFlags;
    unsigned short firstDataIndex;
} TreeSystemHead;
extern TreeSystemHead *x1_EtherTreeSystem;

/* The definitions' own types: the test converts the results to its record views. */
struct PlCharacter *x1_dataPlChaGet(int cid);
void *x1_dataUnitOrgGet(int id);
int x1_dataEtherLearnGet(int cid, int etherId);
void x1_dataEtherLearnSet(int cid, int etherId, int selector);
int x1_dataSkillLearnGet(int cid, int skillId);
short x1_dataSpecLearnGet(int cid, int specialId);
struct AccRecord *x1_dataAccGet(int id);
EthRecord *x1_dataEthGet(int id);

extern XglPadRecord x1_PadData[2];
extern MenuWorkState x1_MenuWork;
extern unsigned char *x1_MainMenuWorkEnd;

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for files the linked libraries name and this test never reaches ---- */
#define STAND_IN __attribute__((weak))
STAND_IN unsigned char x1_EvtItemTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_ItemBoxTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_PauseMenuFieldObjectLabel[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_collflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_dispflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_lineflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_printflg[0x10000] __attribute__((aligned(16)));
#define NOT_REACHED(name)                                                                                              \
    STAND_IN void name(void) {                                                                                         \
        printf("FAILED: the stand-in of %s was called\n", #name);                                                      \
        failures++;                                                                                                    \
    }
NOT_REACHED(x1_BootDisplay)
NOT_REACHED(x1_drawBox2)
NOT_REACHED(x1_drawRect2)
NOT_REACHED(x1_HexToStr)
NOT_REACHED(x1_initCursor)
NOT_REACHED(x1_initLight2)
NOT_REACHED(x1_initLight3)
NOT_REACHED(x1_Logo)
NOT_REACHED(x1_LogoFirst)
NOT_REACHED(x1_Title)
NOT_REACHED(x1_updateLight)
NOT_REACHED(x1_updateWind)

/* ---- The menu's sort buffers, lists and names, after main/menu_1.c ---- */
#define LIST_COUNT 2
#define LIST_CAPACITY 0x100
static int sort_buffer[LIST_COUNT][LIST_CAPACITY];
static MenuListEntry list_buffer[LIST_COUNT][LIST_CAPACITY];
static char no_data_text[9] = "No data.";

int x1_MenuIdChange(short id, int highPart) {
    return id + (highPart << MENU_ENTRY_CATEGORY_SHIFT);
}

/* MenuSortSet for the categories of the growth pages: accessories by tab, skills and ethers
 * of a character (filter >> 16 set: the ethers set in the unit record). */
void x1_MenuSortSet(int bufferIndex, int categoryMask, int filter) {
    int *entry = sort_buffer[bufferIndex];
    int id;

    memset(entry, 0, sizeof(sort_buffer[bufferIndex]));
    if (categoryMask & 0x10) {
        int category = filter;
        int requiresSkill = 0;

        if (filter > 0) {
            category = filter & 0xff;
            requiresSkill = filter >> 8;
        }
        for (id = 1; id < 129; id++) {
            BattleAccessoryPriceRecord *accessory;

            if (x1_dataAccBoxChk(id) <= 0)
                continue;
            accessory = ((BattleAccessoryPriceRecord *)X1_OVERLAY_CALL(1, x1_dataAccGet)(id));
            if (requiresSkill != 0 && accessory->associatedId == 0)
                continue;
            if ((category == 0 && accessory->category == 1) || (category == 1 && accessory->category == 0) ||
                (category == 2 && accessory->category == 2))
                *entry++ = x1_MenuIdChange((short)id, MENU_CATEGORY_ACCESSORY);
        }
    }
    if (categoryMask & 0x40) {
        for (id = 1; id < 91; id++) {
            if (X1_OVERLAY_CALL(1, x1_dataSkillLearnGet)((short)filter, id) != 0)
                *entry++ = (id & MENU_ENTRY_ID_MASK) + MENU_ENTRY_SKILL_BASE;
        }
    }
    if (categoryMask & 0x80) {
        if (((unsigned int)filter >> 16) == 0) {
            for (id = 1; id < ETHER_COUNT; id++) {
                if (X1_OVERLAY_CALL(1, x1_dataEtherLearnGet)((short)filter, id) != 0)
                    *entry++ = (id & MENU_ENTRY_ID_MASK) + MENU_ENTRY_ETHER_BASE;
            }
        } else {
            UnitOrgRecord *unit = ((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)((short)filter));

            for (id = 0; id < UNIT_ORG_ETHER_SLOTS && unit->etherId[id] != 0; id++)
                *entry++ = (unit->etherId[id] & MENU_ENTRY_ID_MASK) + MENU_ENTRY_ETHER_BASE;
        }
    }
    *entry = 0;
}

int *x1_MenuSortAddrGet(int listIndex) {
    return sort_buffer[listIndex];
}

/* A negative entry reads in front of the list as menu_1.c does: the end of the list before it,
 * or below list 0 the tail of the file name buffer, which is zero here. */
int x1_MenuSortGet(int listIndex, int entryIndex) {
    if (entryIndex < 0) {
        int flat = listIndex * LIST_CAPACITY + entryIndex;
        return flat >= 0 ? sort_buffer[flat / LIST_CAPACITY][flat % LIST_CAPACITY] : 0;
    }
    return sort_buffer[listIndex][entryIndex];
}

int x1_MenuSortCheck(int listIndex) {
    int *row = sort_buffer[listIndex];
    int count = 0;

    if (*row != 0) {
        int value;

        do {
            value = row[++count];
        } while (value != 0);
    }
    return count;
}

static MenuTextEntry text_entry;
static MenuTextEntry empty_entry = {"", "", (const unsigned char *)""};

/* The name and help text of an encoded id. */
MenuTextEntry *x1_MenuTextGet(int index) {
    unsigned int id = (unsigned int)index & MENU_ENTRY_ID_MASK;
    const char **names = 0;

    if (id == 0)
        return &empty_entry;
    switch ((unsigned int)index >> MENU_ENTRY_CATEGORY_SHIFT) {
    case MENU_CATEGORY_ACCESSORY: names = X1_OVERLAY_CALL(1, x1_dataAccNameGet)(id); break;
    case MENU_CATEGORY_SKILL: names = X1_OVERLAY_CALL(1, x1_dataSklNameGet)(id); break;
    case MENU_CATEGORY_ETHER: names = X1_OVERLAY_CALL(1, x1_dataEthNameGet)(id); break;
    case MENU_CATEGORY_ABILITY: names = X1_OVERLAY_CALL(1, x1_dataSpcNameGet)(id); break;
    case MENU_CATEGORY_CHARACTER: names = X1_OVERLAY_CALL(1, x1_dataPlayerNameGet)(id); break;
    default: return &empty_entry;
    }
    if (names == 0)
        return &empty_entry;
    text_entry.name = names[0];
    text_entry.auxiliary = names[1];
    text_entry.sortName = (const unsigned char *)names[0];
    return &text_entry;
}

const char *x1_MenuCharNameGet(unsigned int charId) {
    const char **names = X1_OVERLAY_CALL(1, x1_dataPlayerNameGet)(charId);

    return names ? names[0] : "";
}

int x1_MenuBoxChk(int index) {
    if (((unsigned int)index >> MENU_ENTRY_CATEGORY_SHIFT) == MENU_CATEGORY_ACCESSORY)
        return x1_dataAccBoxChk(index & MENU_ENTRY_ID_MASK);
    return 0;
}

MenuListEntry *x1_MenuListMake(int listIndex, int mode) {
    MenuListEntry *entry = list_buffer[listIndex];
    int *row = sort_buffer[listIndex];

    (void)mode;
    while (*row != 0) {
        entry->name = x1_MenuTextGet(*row)->name;
        entry->amount = x1_MenuBoxChk(*row);
        entry->flag = 0;
        entry++;
        row++;
    }
    entry->amount = -1;
    entry->name = no_data_text;
    entry->flag = 0;
    entry[1].name = 0;
    return list_buffer[listIndex];
}

MenuListEntry *x1_MenuListGet(int listIndex) {
    return list_buffer[listIndex];
}

/* ---- The device and the pictures ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void read_frame(void) {
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
}

static int lit_pixels(void) {
    int lit = 0;
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        if (pixels[i * 4] > 0x30 || pixels[i * 4 + 1] > 0x30 || pixels[i * 4 + 2] > 0x30)
            lit++;
    return lit;
}

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        rgb[i * 3 + 0] = pixels[i * 4 + 0];
        rgb[i * 3 + 1] = pixels[i * 4 + 1];
        rgb[i * 3 + 2] = pixels[i * 4 + 2];
    }
    mkdir("/tmp/claude-1000", 0755);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), "%s/%s", PICTURE_FOLDER, name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("  wrote %s (%d lit pixels)\n", path, lit_pixels());
}

/* ---- The menu around the pages ---- */
static unsigned char menu_work[0x200000] __attribute__((aligned(0x800)));

/* What MainMenu prepares for its levels: the work area, the menu font and both window
 * textures, the cleared MenuWork. */
static void menu_open(int level) {
    memset(&x1_MenuWork, 0, sizeof(x1_MenuWork));
    memset(menu_work, 0, sizeof(menu_work));
    x1_MainMenuWorkEnd = menu_work;
    x1_ChangeTopLevel(level);
}

static unsigned short held_pressed;
static unsigned short held_direction;

/* One frame of a page: the pad as the player holds it, the page's step and its draw. */
static void page_frame(void (*page)(void)) {
    /* A new press of a button or a direction key: the pad read puts both into the pressed and
     * repeated halfwords of the buttons and of the directions. */
    x1_PadData[0].pressed = held_pressed | held_direction;
    x1_PadData[0].repeated = held_pressed | held_direction;
    x1_PadData[0].direction_pressed = held_pressed | held_direction;
    x1_PadData[0].direction_repeated = held_pressed | held_direction;
    page();
    x1_endPrintExtFunc(0, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH, 0);
    x1_xglSleep();
    read_frame();
    held_pressed = 0;
    held_direction = 0;
}

static int page_state(void) {
    return x1_MenuWork.menu_state[3];
}

/* The page accepts input when its wait counter is over. */
static int page_ready(void) {
    return x1_MenuWork.inputDelay == 0;
}

/* Moves a cursor toward target with the direction pad, or presses Circle once it is there.
 * Presses are given every other frame so that each one is a new press. */
static void steer(int frame, int cursor, int target) {
    if (frame & 1)
        return;
    if (cursor < target)
        held_direction = PAD_DOWN;
    else if (cursor > target)
        held_direction = PAD_UP;
    else
        held_pressed = PAD_CIRCLE;
}

/* ---- The pack's own bytes ---- */
static unsigned char etree_file[0x800];
static unsigned char batdat_file[0x10000];
static unsigned char tecdata_file[0x800];

static int file_short(const unsigned char *bytes, int offset) {
    return (short)(bytes[offset] | bytes[offset + 1] << 8);
}

static int file_word(const unsigned char *bytes, int offset) {
    return bytes[offset] | bytes[offset + 1] << 8 | bytes[offset + 2] << 16 | bytes[offset + 3] << 24;
}

/* The batdat.bin record of ether id: section 6 of the header's offsets. */
static const unsigned char *batdat_ether(int id) {
    return batdat_file + file_word(batdat_file, 8 + 6 * 4) + (id - 1) * 0x0C;
}

static void load_pack_files(void) {
    int sizes[3];

    sizes[0] = x1_xglCdReadFile("data\\endou\\ether\\etree.bin", etree_file, 0, 1);
    sizes[1] = x1_xglCdReadFile("data\\yamamoto\\batdat.bin", batdat_file, 0, 1);
    sizes[2] = x1_xglCdReadFile("data\\endou\\tec\\tecdata.bin", tecdata_file, 0, 1);
    printf("read etree.bin %d, batdat.bin %d, tecdata.bin %d bytes; etree 27: %d %d %d\n", sizes[0], sizes[1],
           sizes[2], etree_file[26 * 4], etree_file[26 * 4 + 1], etree_file[26 * 4 + 2]);
    CHECK(sizes[0] > 0 && sizes[1] > 0 && sizes[2] > 0);
    CHECK(file_word(batdat_file, 0) == 18);
    CHECK(file_word(batdat_file, 4) == 0xE0D0);
}

/* ---- The ether tree ---- */
static const unsigned char tree_roots[7][3] = {{27}, {17}, {1}, {59}, {72}, {37, 43, 46}, {49, 57}};

/* Checks a node's children against etree.bin and returns the number of nodes below it. */
static int walk_node(const EtherTreeObjectData *node, int chr, int depth) {
    const unsigned char *record = &etree_file[(node->id - 1) * 4];
    const unsigned char *menuRecord = x1_MenuEtherDataGet(node->id);
    int expected = 0;
    int count = 0;
    int i;

    CHECK(menuRecord != 0 && memcmp(record, menuRecord, 4) == 0);
    if (menuRecord != 0 && memcmp(record, menuRecord, 4) != 0)
        printf("    etree.bin %d: file %d %d %d, menu %d %d %d\n", node->id, record[0], record[1], record[2],
               menuRecord[0], menuRecord[1], menuRecord[2]);
    CHECK(node->flags & 0x04);
    CHECK(x1_MenuEtherWhoCheck(node->id) == chr);
    CHECK(X1_OVERLAY_CALL(1, x1_dataEthGet)(node->id)->pointCost == file_short(batdat_ether(node->id), 8));
    CHECK(X1_OVERLAY_CALL(1, x1_dataEthGet)(node->id)->capCost == file_short(batdat_ether(node->id), 4));
    CHECK(((node->flags & 0x01) != 0) == (X1_OVERLAY_CALL(1, x1_dataEtherLearnGet)(chr, node->id) != 0));
    printf("    %*s%2d %-20s cost %4d E.Pts, Wt %d%s\n", depth * 2, "", node->id,
           X1_OVERLAY_CALL(1, x1_dataEthNameGet)(node->id)[0], X1_OVERLAY_CALL(1, x1_dataEthGet)(node->id)->pointCost,
           X1_OVERLAY_CALL(1, x1_dataEthGet)(node->id)->capCost, (node->flags & 1) ? ", learned" : "");
    for (i = 0; i < 3; i++) {
        if (record[i] != 0) {
            CHECK(node->children[i] != 0 && node->children[i]->id == record[i]);
            CHECK(node->children[i] != 0 && node->children[i]->parent == node);
            CHECK(record[i] > node->id);
            /* A child sits 57 units right of its parent. */
            CHECK(node->children[i] != 0 && node->children[i]->position.x == node->position.x + 57.0f);
            if (node->children[i] != 0)
                count += walk_node(node->children[i], chr, depth + 1);
            expected++;
        } else {
            CHECK(node->children[i] == 0);
        }
    }
    CHECK(node->childCount == expected);
    return count + 1;
}

static void check_ether_trees(void) {
    int chr;

    printf("ether trees:\n");
    for (chr = 1; chr <= 7; chr++) {
        PlayerRecord saved = *((PlayerRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(chr));
        const EtherTreeObjectData *root;
        int nodes = 0;
        int jouto = 0;
        int i;

        /* A character that knows no ether gets no tree. Teach the first root, and one ether of
         * another owner, which the tree shows in the grid of transferred ethers. */
        if (chr != CHR_SHION)
            X1_OVERLAY_CALL(1, x1_dataEtherLearnSet)(chr, tree_roots[chr - 1][0], 0);
        X1_OVERLAY_CALL(1, x1_dataEtherLearnSet)(chr, chr == CHR_SHION ? 27 : 1, 0);
        x1_EtherTreeObjectSet(chr);
        CHECK(x1_EtherTreeSystem->flags & 1);
        CHECK(x1_EtherTreeSystem->firstDataIndex == chr);
        root = &x1_EtherTreeObject[0];
        CHECK(root->flags & 0x20);
        printf("  character %d (%s):\n", chr, x1_MenuCharNameGet(chr));
        for (i = 0; i < 3; i++) {
            if (tree_roots[chr - 1][i] != 0) {
                CHECK(root->children[i] != 0 && root->children[i]->id == tree_roots[chr - 1][i]);
                if (root->children[i] != 0)
                    nodes += walk_node(root->children[i], chr, 2);
            } else {
                CHECK(root->children[i] == 0);
            }
        }
        /* The transferred ethers follow the tree's nodes in the object table, flagged drawn, in
         * a grid of four columns 57 units apart. */
        for (i = nodes + 1; i < 80 && x1_EtherTreeObject[i].id != 0; i++) {
            CHECK(x1_MenuEtherWhoCheck(x1_EtherTreeObject[i].id) != chr);
            CHECK(x1_EtherTreeObject[i].flags & 0x08);
            CHECK(x1_EtherTreeObject[i].position.x == 57.0f + (jouto % 4) * 57.0f);
            printf("    transferred %d (%s) at %.1f, %.1f\n", x1_EtherTreeObject[i].id,
                   X1_OVERLAY_CALL(1, x1_dataEthNameGet)(x1_EtherTreeObject[i].id)[0], x1_EtherTreeObject[i].position.x,
                   x1_EtherTreeObject[i].position.y);
            jouto++;
        }
        CHECK(jouto == 1);
        CHECK(nodes <= 16); /* the line table holds 16 lines */
        printf("    %d ethers in the tree, %d transferred\n", nodes, jouto);
        *((PlayerRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(chr)) = saved;
    }
}

/* ---- The ether page: an evolution ---- */
static void ether_page(void) {
    PlayerRecord *shion = ((PlayerRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(CHR_SHION));
    int etherId = 0;
    int childId = 0;
    int childSlot = 0;
    int row = -1;
    int cost;
    int pointsBefore;
    int frame;
    int evolved = 0;
    int pictures = 0;
    int quiet;
    int id;

    /* The first learned ether of Shion with a child she does not know. */
    for (id = 1; id < ETHER_COUNT && etherId == 0; id++) {
        int i;

        if (x1_MenuEtherWhoCheck(id) != CHR_SHION || X1_OVERLAY_CALL(1, x1_dataEtherLearnGet)(CHR_SHION, id) == 0)
            continue;
        for (i = 0; i < 3; i++) {
            int child = etree_file[(id - 1) * 4 + i];

            if (child != 0 && X1_OVERLAY_CALL(1, x1_dataEtherLearnGet)(CHR_SHION, child) == 0) {
                etherId = id;
                childId = child;
                childSlot = i;
                break;
            }
        }
    }
    printf("ether page: Shion evolves %d (%s) into %d (%s)\n", etherId,
           etherId ? X1_OVERLAY_CALL(1, x1_dataEthNameGet)(etherId)[0] : "", childId,
           childId ? X1_OVERLAY_CALL(1, x1_dataEthNameGet)(childId)[0] : "");
    CHECK(etherId != 0);
    if (etherId == 0)
        return;
    cost = X1_OVERLAY_CALL(1, x1_dataEthGet)(etherId)->pointCost;
    CHECK(cost == file_short(batdat_ether(etherId), 8));
    shion->ether_points = cost + 7;
    pointsBefore = shion->ether_points;

    menu_open(LEVEL_ETHER);
    for (frame = 0; frame < MAX_FRAMES && x1_MenuWork.menu_state[1] == LEVEL_ETHER; frame++) {
        int state = page_state();

        if (frame > 0 && page_ready()) {
            switch (state) {
            case 0x10:
                if (!evolved)
                    steer(frame, 0, 0); /* Shion, the first of the party */
                else if (!(frame & 1))
                    held_pressed = PAD_CROSS;
                break;
            case 0x20: steer(frame, x1_MenuWork.listCursor, evolved ? 3 : 2); break; /* Use E.Pts, then Cancel */
            case 0x70:
                if (evolved) {
                    if (!(frame & 1))
                        held_pressed = PAD_CROSS;
                    break;
                }
                if (row < 0) {
                    int i;

                    for (i = 0; i < x1_MenuSortCheck(0); i++)
                        if ((x1_MenuSortGet(0, i) & MENU_ENTRY_ID_MASK) == etherId)
                            row = i;
                    CHECK(row >= 0);
                }
                steer(frame, x1_MenuWork.selectedTechnique, row);
                break;
            case 0x72: steer(frame, x1_MenuWork.mode, 0); break;           /* Evolve */
            case 0x74: steer(frame, x1_MenuWork.rowCursor, childSlot); break;
            case 0x76: steer(frame, x1_MenuWork.unmodeled_34[0], 0); break; /* Yes */
            case 0x78:
                if (!evolved) {
                    evolved = 1;
                    printf("  E.Pts %d -> %d, %d learned %d\n", pointsBefore, shion->ether_points, childId,
                           X1_OVERLAY_CALL(1, x1_dataEtherLearnGet)(CHR_SHION, childId) != 0);
                }
                if (!(frame & 1))
                    held_pressed = PAD_CIRCLE;
                break;
            }
        }
        quiet = !held_pressed && !held_direction;
        page_frame(x1_MenuEther);
        if (pictures < 8 && quiet && (state == 0x20 || state == 0x70 || state == 0x74 || state == 0x76 || state == 0x78) &&
            page_ready() && frame > 30) {
            static int shot[0x100];

            if (!shot[state]++) {
                char name[64];

                snprintf(name, sizeof(name), "ether_%02x.png", state);
                write_picture(name);
                pictures++;
            }
        }
    }
    printf("  the page closed after %d frames\n", frame);
    CHECK(evolved);
    CHECK(x1_MenuWork.menu_state[1] == 0);
    CHECK(X1_OVERLAY_CALL(1, x1_dataEtherLearnGet)(CHR_SHION, childId) != 0);
    CHECK(shion->ether_points == pointsBefore - cost);
}

/* ---- The technique page: TECH, SPEED and WAIT ---- */
typedef struct TecDataFileRecord {
    int levelPointIncrement;
    int levelPointBase;
    int speedPointCost;
    int waitPointCost;
} TecDataFileRecord;

/* tecdata.bin record chr - 1, technique point, as the format describes it. */
static TecDataFileRecord tecdata(int chr, int point) {
    const unsigned char *record = tecdata_file + (chr - 1) * 0x40;
    TecDataFileRecord out;

    out.levelPointIncrement = record[0x08 + point];
    out.levelPointBase = (unsigned short)file_short(record, 0x10 + point * 2);
    out.speedPointCost = (unsigned short)file_short(record, 0x20 + point * 2);
    out.waitPointCost = (unsigned short)file_short(record, 0x30 + point * 2);
    return out;
}

static void tec_page(void) {
    PlayerRecord *shion = ((PlayerRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(CHR_SHION));
    TecInitEntry *save = x1_MenuTecSaveDataGet(CHR_SHION);
    TecInitEntry before;
    TecDataFileRecord costs;
    int tecId = 0;
    int point;
    int rowsDone = 0;
    int rowTarget = 0;
    int expectedPoints;
    int frame;
    int pictures = 0;
    int quiet;
    int id;

    for (id = 0x3C; id <= 0x43 && tecId == 0; id++)
        if (X1_OVERLAY_CALL(1, x1_dataSpecLearnGet)(CHR_SHION, id) != 0)
            tecId = id;
    printf("technique page: Shion's first technique %d (%s)\n", tecId,
           tecId ? X1_OVERLAY_CALL(1, x1_dataSpcNameGet)(tecId)[0] : "");
    CHECK(tecId != 0);
    if (tecId == 0)
        return;
    point = x1_BitToTecNo(tecId);
    before = *save;
    costs = tecdata(CHR_SHION, point);
    printf("  level %d of %d, speed %d, wait %d; costs: TECH %d + %d x (level + 1), SPEED %d, WAIT %d\n",
           save->level[point], save->levelLimit[point], save->speed[point], save->wait[point], costs.levelPointBase,
           costs.levelPointIncrement, costs.speedPointCost, costs.waitPointCost);
    CHECK(save->level[point] < save->levelLimit[point]);
    CHECK(save->speed[point] != 1);
    CHECK(save->wait[point] != 0);
    shion->tech_points = 9000;
    expectedPoints = shion->tech_points;
    expectedPoints -= costs.levelPointBase + costs.levelPointIncrement * (before.level[point] + 1);
    expectedPoints -= costs.speedPointCost;
    expectedPoints -= costs.waitPointCost;

    menu_open(LEVEL_TEC);
    for (frame = 0; frame < MAX_FRAMES && x1_MenuWork.menu_state[1] == LEVEL_TEC; frame++) {
        int state = page_state();

        if (frame > 0 && page_ready()) {
            switch (state) {
            case 0x10:
                if (rowsDone < 3)
                    steer(frame, 0, 0);
                else if (!(frame & 1))
                    held_pressed = PAD_CROSS;
                break;
            case 0x20:
                if (rowsDone < 3)
                    steer(frame, x1_MenuWork.listCursor, 1); /* Use T.Pts */
                else if (!(frame & 1))
                    held_pressed = PAD_CROSS;
                break;
            case 0x50:
                if (rowsDone < 3)
                    steer(frame, x1_MenuWork.selectedTechnique, 0);
                else if (!(frame & 1))
                    held_pressed = PAD_CROSS;
                break;
            case 0x52:
                if (rowsDone < 3)
                    steer(frame, x1_MenuWork.rowCursor, rowTarget); /* TECH, SPEED, WAIT */
                else if (!(frame & 1))
                    held_pressed = PAD_CROSS;
                break;
            case 0x54: steer(frame, x1_MenuWork.selectCursor, 0); break; /* Yes */
            case 0x56:
                if (!(frame & 1)) {
                    held_pressed = PAD_CIRCLE;
                    if (rowTarget == rowsDone) {
                        rowsDone++;
                        rowTarget = rowsDone;
                    }
                }
                break;
            }
        }
        quiet = !held_pressed && !held_direction;
        page_frame(x1_MenuTec);
        if (pictures < 8 && quiet && page_ready() && frame > 30) {
            static int shot[0x100];

            if ((state == 0x20 || state == 0x50 || state == 0x52 || state == 0x56) && !shot[state]++) {
                char name[64];

                snprintf(name, sizeof(name), "tec_%02x.png", state);
                write_picture(name);
                pictures++;
            }
        }
    }
    printf("  the page closed after %d frames: level %d -> %d, speed %d -> %d, wait %d -> %d, T.Pts 9000 -> %d\n",
           frame, before.level[point], save->level[point], before.speed[point], save->speed[point], before.wait[point],
           save->wait[point], shion->tech_points);
    CHECK(rowsDone == 3);
    CHECK(x1_MenuWork.menu_state[1] == 0);
    CHECK(save->level[point] == before.level[point] + 1);
    CHECK(shion->special[point].levelAdjustment == save->level[point] * 3 - 3);
    CHECK(save->speed[point] == 1);
    CHECK(save->wait[point] == before.wait[point] - 1);
    CHECK(shion->special[point].waitAdjustment == save->wait[point]);
    CHECK(shion->tech_points == expectedPoints);
}

/* ---- The skill page: an extraction ---- */
static void skill_page(void) {
    PlayerRecord *shion = ((PlayerRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(CHR_SHION));
    PartyDataPrefix *party = x1_PartyDataGet();
    int accessory = 0;
    int skill = 0;
    int tab = 0;
    int cost = 0;
    int row = -1;
    int extracted = 0;
    int pointsBefore;
    long long counterBefore;
    int frame;
    int pictures = 0;
    int quiet;
    int id;

    /* The page's first frame loads skilldat.bin, which the cost getters read. */
    menu_open(LEVEL_SKILL);
    page_frame(x1_MenuSkill);

    /* The first character accessory with a skill Shion can extract at skill level 1. */
    for (id = 1; id < 129 && accessory == 0; id++) {
        BattleAccessoryPriceRecord *record = ((BattleAccessoryPriceRecord *)X1_OVERLAY_CALL(1, x1_dataAccGet)(id));

        if (record->associatedId != 0 && record->category <= 2 && x1_SkillSetLvGet(id) <= 1 &&
            x1_SkillGetPtGet(id) > 0 && X1_OVERLAY_CALL(1, x1_dataSkillLearnGet)(CHR_SHION, record->associatedId) == 0) {
            accessory = id;
            skill = record->associatedId;
            tab = record->category == 1 ? 0 : record->category == 0 ? 1 : 2;
            cost = x1_SkillGetPtGet(id);
        }
    }
    printf("skill page: Shion extracts skill %d (%s) from accessory %d (%s), %d S.Pts, tab %d\n", skill,
           skill ? X1_OVERLAY_CALL(1, x1_dataSklNameGet)(skill)[0] : "", accessory,
           accessory ? X1_OVERLAY_CALL(1, x1_dataAccNameGet)(accessory)[0] : "", cost, tab);
    CHECK(accessory != 0);
    if (accessory == 0)
        return;
    x1_dataAccBoxInc(accessory);
    shion->skill_points = cost + 5;
    pointsBefore = shion->skill_points;
    counterBefore = party->next_level_points[CHR_SHION - 1];
    CHECK(x1_SkillCharSkillLvGet(CHR_SHION) == 1);
    CHECK(counterBefore == x1_SkillNextLvGet(1));

    for (frame = 1; frame < MAX_FRAMES && x1_MenuWork.menu_state[1] == LEVEL_SKILL; frame++) {
        int state = page_state();

        if (frame > 0 && page_ready()) {
            switch (state) {
            case 0x10:
                if (!extracted)
                    steer(frame, 0, 0);
                else if (!(frame & 1))
                    held_pressed = PAD_CROSS;
                break;
            case 0x20:
                if (!extracted)
                    steer(frame, x1_MenuWork.listCursor, 0); /* Extract */
                else
                    steer(frame, x1_MenuWork.listCursor, 1); /* Set */
                break;
            case 0x30:
                if (extracted) {
                    if (!(frame & 1))
                        held_pressed = PAD_CROSS;
                } else if (x1_MenuWork.mode != tab) {
                    if (!(frame & 1))
                        held_direction = x1_MenuWork.mode < tab ? PAD_RIGHT : PAD_LEFT;
                } else {
                    int i;

                    for (i = 0; i < x1_MenuSortCheck(0); i++)
                        if ((x1_MenuSortGet(0, i) & MENU_ENTRY_ID_MASK) == accessory)
                            row = i;
                    if (row >= 0)
                        steer(frame, x1_MenuWork.selectedTechnique, row);
                }
                break;
            case 0x32: steer(frame, x1_MenuWork.rowCursor, 0); break; /* Yes */
            case 0x34:
                if (!extracted) {
                    extracted = 1;
                    printf("  S.Pts %d -> %d, points to the next skill level %lld -> %lld, skill %d learned %d\n",
                           pointsBefore, shion->skill_points, counterBefore, party->next_level_points[CHR_SHION - 1],
                           skill, X1_OVERLAY_CALL(1, x1_dataSkillLearnGet)(CHR_SHION, skill) != 0);
                }
                if (!(frame & 1))
                    held_pressed = PAD_CIRCLE;
                break;
            case 0x40:
                /* The Set page lists the extracted skill: set it, then leave. */
                if (((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[0] != skill &&
                    ((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[1] != skill &&
                    ((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[2] != skill) {
                    int i;

                    row = -1;
                    for (i = 0; i < x1_MenuSortCheck(0); i++)
                        if ((x1_MenuSortGet(0, i) & MENU_ENTRY_ID_MASK) == skill)
                            row = i;
                    CHECK(row >= 0);
                    steer(frame, x1_MenuWork.selectedTechnique, row);
                } else if (!(frame & 1)) {
                    static int waited;

                    if (waited++ > 20)
                        held_pressed = PAD_CROSS;
                }
                break;
            }
        }
        if (state == 0x20 && extracted && x1_MenuWork.listCursor == 1 && page_ready() && !(frame & 1)) {
            /* Leave the command list once the Set page was seen. */
            static int setSeen;

            if (((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[0] == skill)
                setSeen = 1;
            if (setSeen) {
                held_direction = 0;
                held_pressed = PAD_CROSS;
            }
        }
        quiet = !held_pressed && !held_direction;
        page_frame(x1_MenuSkill);
        if (pictures < 8 && quiet && page_ready() && frame > 30) {
            static int shot[0x100];

            if ((state == 0x20 || state == 0x30 || state == 0x32 || state == 0x34 || state == 0x40) && !shot[state]++) {
                char name[64];

                snprintf(name, sizeof(name), "skill_%02x.png", state);
                write_picture(name);
                pictures++;
            }
        }
    }
    printf("  the page closed after %d frames, Shion's skills %d %d %d\n", frame,
           ((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[0],
           ((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[1],
           ((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[2]);
    CHECK(extracted);
    CHECK(x1_MenuWork.menu_state[1] == 0);
    CHECK(X1_OVERLAY_CALL(1, x1_dataSkillLearnGet)(CHR_SHION, skill) != 0);
    CHECK(shion->skill_points == pointsBefore - cost);
    /* SkillCharPointPlus: the cost also counts toward the next skill level. */
    if (counterBefore - cost > 0) {
        CHECK(party->next_level_points[CHR_SHION - 1] == counterBefore - cost);
        CHECK(x1_SkillCharSkillLvGet(CHR_SHION) == 1);
    } else {
        CHECK(x1_SkillCharSkillLvGet(CHR_SHION) == 2);
        CHECK(party->next_level_points[CHR_SHION - 1] == x1_SkillNextLvGet(2) + (counterBefore - cost));
    }
    CHECK(((UnitOrgRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(CHR_SHION))->skillId[0] == skill);
}

/* ---- The test ---- */
static int run_ok;

void x1_ControlEntry(void *argument) {
    int i;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglFontInitial();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u);
    x1_xglSleep();
    x1_endPrintInit();

    /* New Game: the party data, the battle data and its start records, the first party. */
    x1_PartyDataInit();
    x1_dataBatDatLoad();
    x1_dataPlUnitInit();
    x1_PartyDataInit2();
    load_pack_files();
    for (i = 1; i <= 3; i++) {
        const PlayerRecord *player = ((PlayerRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(i));
        printf("character %d: T.Pts %d, E.Pts %d, S.Pts %d\n", i, player->tech_points, player->ether_points,
               player->skill_points);
    }

    /* What MainMenu loads before its levels run: the menu font and both window textures. */
    x1_MenuFontLoad(1, 1);
    x1_WindowTexLoad(0, 0x10000 | 1);
    x1_WindowTexLoad(0, 0x10000 | 2);
    while (x1_MenuLoadSync() || x1_xglCdSync())
        x1_xglSleep();

    /* The ether page's first frame loads etree.bin and carves the tree's tables. */
    menu_open(LEVEL_ETHER);
    page_frame(x1_MenuEther);
    check_ether_trees();

    ether_page();
    tec_page();
    skill_page();

    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);
    run_ok = 1;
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

    setvbuf(stdout, 0, _IOLBF, 0);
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
    /* The names of ethers, techniques, skills and characters are game text: the project data
     * pack the build writes holds them. */
    if (zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot read the game text of %s\n", X1_PROJECT_PACK);
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_overlay_init();
    x1_overlay_load(1);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures\n", checks, failures);
    if (!run_ok)
        return 1;
    return failures ? 1 : 0;
}
