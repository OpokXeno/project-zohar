/*
 * Declarations of src/main/menu_1.c for the menu files that use them (menu_1.c,
 * menu_para_pt_rate_get.c, menu_model.c and menu_system.c).
 */

#ifndef SRC_MAIN_MENU_1_H
#define SRC_MAIN_MENU_1_H
#include "main/menu_1.h"
#include "main/e_message.h"
#include "main/menu_top_command_check.h"

/*
 * The record the help bar callback MenuInfoWindow (main/menu_top_command_check.c) takes as
 * its argument: the help text in `text`, the rest its own drawing state. It is that file's
 * MenuTopInfoPanel, which it keeps in its private header next to declarations these files
 * cannot share, so the menu screens that open a help bar declare the same record here. A
 * window's callback writes the whole record, so a screen must reserve all of it.
 */
typedef struct MenuInfoBarScroll {
    short x;
    short y;
    int color;
    unsigned char unmodeled_08[4];
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
    short image;
    unsigned char unmodeled_12[2];
} MenuInfoBarScroll;

typedef struct MenuInfoBarBox {
    short x;
    short y;
    int color;
    short width;
    short height;
} MenuInfoBarBox;

typedef struct MenuInfoBarQuad {
    unsigned char mode;
    unsigned char flag;
    short image;
    unsigned char unmodeled_04[12];
    struct {
        int x;
        int y;
        int color;
        unsigned char unmodeled_0c[4];
    } vertex[4];
    struct {
        unsigned char r;
        unsigned char g;
        unsigned char b;
        unsigned char a;
    } rgba[4];
} MenuInfoBarQuad;

typedef struct MenuInfoBar {
    short x;
    short y;
    signed char flag;
    unsigned char page;
    unsigned char lineCount;
    unsigned char blink;
    int inputLock;
    const char *text;
    EMessageParam message;
    MenuInfoBarScroll scroll;
    MenuInfoBarBox box;
    MenuInfoBarBox clip;
    int texture;
    unsigned char unmodeled_84[12];
    MenuInfoBarQuad footer;
    MenuInfoBarQuad header;
    MenuInfoBarQuad border;
} MenuInfoBar;

/* The record of a choice window, the argument of MenuSelectWindow (main/menu_top_command_check.c):
 * MenuTopMenuPanel of include/main/menu_top_command_check.h. */
typedef MenuTopMenuPanel MenuSelectBar;

unsigned char *x1_MenuSaveDataGet(void);
int x1_MenuShionMwsCheck(void);
int x1_MenuEquipStealMaskCheck(void);
int x1_MenuScenarioNoGet(void);
int x1_MenuCursorKeepCheck(void);
char *x1_MenuSegmentInfoTextGet(int segment);
char *x1_MenuSegmentMapNameGet(int segment);
char *x1_MenuSegmentItemNameGet(int segment);
unsigned char *x1_MenuMapExTextLoad(unsigned char *work, int mode);
const unsigned char *x1_MenuSaveMapNameGet(int mapId);
void *x1_MenuSaveMapTextLoad(void *work, int mode);
int x1_MenuCharHpCheck(int charId);
int x1_MenuCharEpCheck(int charId);
int x1_MenuMaryIdChange(int characterId);
int x1_MenuMainCharCheck(int charId);
int x1_MenuMainAgwsCheck(int charId);
char *x1_MenuNumberTextGet(long long number, int digitsBeforeUnits, int leadingZeroes);
const char *x1_MenuTagTextGet(int index);
unsigned short x1_MenuFaceEpidGet(int charId, int smallPortrait);
const char *x1_MenuParaNameGet(int index);
const char *x1_MenuParaNameGet2(int index);
const char *x1_MenuCharNameGet(unsigned int charId);
MenuTextEntry *x1_MenuTextGet(int index);
int x1_MenuBoxChk(int index);
int x1_MenuBoxInc(unsigned int index);
int x1_MenuBoxDec(unsigned int index);
int x1_MenuBoxMoneyGet(int index, int priceMode);
int x1_MenuSkillEquipCheck(short charId, short skillId);
void x1_MenuSkillEquip(short charId, short skillId, int slot);
int x1_MenuRWeaponCheck(int weaponId, x1_s64 equipType);
int x1_MenuRWeaponCheck2(int weaponId);
unsigned char x1_PosEquipToOptMnt(int posEquip);
int x1_OptMntToPosEquip(int mountCode);
int x1_OptMntToPosEquip2(int mountCode);
int x1_OptMntToWpnPos(int mountCode);
int x1_WpnPosToOptMnt(int mountId, int weaponId);
int x1_MenuWpnMountIdChange(int unused, int mountIndex);
int x1_PosEquipToMntPos(void);
int x1_MenuWeaponEquipCheck(int charId, int weaponId);
int x1_MenuWeaponEquipPosCheck(int charId, int weaponId, int weaponPosition, int replacementSlot);
int x1_MenuAccessoryEquipCheck(int charId, int accessoryId, int slotIndex);
int x1_MenuBulletCheck(int weaponId, int ammoId);
int x1_MenuBulletCheck2(int weaponId, int charNo);
int x1_MenuFrameEquipCheck(int charId, int frameId);
int x1_MenuEngineEquipCheck(int charId, int engineId);
int x1_MenuAgwsPilotCheck(int agwsId);
int x1_MenuAgwsWaglGet(int chrNo);
void x1_MenuSortChange(int bufferIndex, int sortMode);
int x1_MenuSortCheck(int listIndex);
void x1_MenuSortSet(int bufferIndex, int categoryMask, int filter);
void *x1_MenuSortAddrGet(int listIndex);
int x1_MenuSortGet(int listIndex, int entryIndex);
int x1_MenuIdChange(short id, int highPart);
void x1_subListMake00(MenuListEntry *entry, int index);
void x1_subListMake01(MenuListEntry *entry, int index);
MenuListEntry *x1_MenuListMake(int listIndex, int mode);
MenuListEntry *x1_MenuListGet(int listIndex);
char *x1_MenuFileNameGet(int id, unsigned int resourceKind);

#endif /* SRC_MAIN_MENU_1_H */
