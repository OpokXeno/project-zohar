#include "common.h"
#include "shared.h"
#include "sdv.h"
#include "main/xgl_task.h"
#include "main/xgl_font.h"
#include "main/xgl_studio.h"
#include "main/xgl_render.h"
#include "seisan_count_init1.h"
#include "main/step_loop.h"
#include "x1_text.h"
#include "x1_frame.h"

/* SeisanWork->state values, one per settlement results page. */
#define SEISAN_STATE_RESULTS 0x20 /* experience / level-up counters */
#define SEISAN_STATE_SKILLS 0x50  /* newly learned skills */
#define SEISAN_STATE_ETHERS 0x58  /* newly learned ethers */
#define SEISAN_STATE_ITEMS 0x60   /* acquired items */
#define SEISAN_STATE_HINT 0x80    /* closing hint page */
#define SEISAN_FLAG_CLOSE_REQUESTED 4

#define SEISAN_CHARACTER_COUNT 12
#define SEISAN_LEVEL_MAX 99
#define SEISAN_POINTS_MAX 9999 /* tech / skill / special point cap */
#define SEISAN_EXPERIENCE_MAX 9999999
#define SEISAN_MONEY_MAX 999999999
#define SEISAN_TRANSITION_TICKS 16
#define SEISAN_SLIDE_SPEED 3.0f
#define SEISAN_SE_COUNT_UP 14
#define SEISAN_DEPTH_PANEL 0xfffff0
#define SEISAN_DEPTH_TOP 0xffffff
#define SEISAN_SCREEN_WIDTH 512
#define SEISAN_SCREEN_HEIGHT 448
#define SEISAN_FRAMES_PER_SECOND 30

typedef union SeisanNumberCoordinates {
    struct {
        short x, y;
    } axes;
    unsigned int packed;
} SeisanNumberCoordinates;

static void tskSeisanStatus(TskObject *task, void *data);

const SeisanRibbonData x1_seisanRibbonTable = {{{0, 0, 0xFFFF, {0, 0, 0, 0x80}},
                                                  {0, 0x1C0, 0xFFFF, {0, 0, 0, 0x80}},
                                                  {0x200, 0, 0xFFFF, {0, 0, 0, 0x80}},
                                                  {0x200, 0x1C0, 0xFFFF, {0, 0, 0, 0x80}},
                                                  {0, 0, 0, {0, 0, 0, 0}}}};

static const unsigned short *msg_number[10] = {
    X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT0_TEXT), X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT1_TEXT),
    X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT2_TEXT), X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT3_TEXT),
    X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT4_TEXT), X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT5_TEXT),
    X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT6_TEXT), X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT7_TEXT),
    X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT8_TEXT), X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_DIGIT9_TEXT)};

static const char *msg00_0_0036DAB8[3] = {X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_PARTY_TEXT),
                                          X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_CLEAR_TIME_TEXT),
                                          X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_MONEY_TEXT)};

static const char *msg00_1_0036DAC8[] = {X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_NEXT_HINT_TEXT),
                                         X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_END_HINT_TEXT)};

static const char *msg00_2_0036DAD0[] = {X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_ITEM_ACQUIRED_TEXT),
                                         X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_NO_ITEMS_TEXT)};

static const char *msg00_3_0036DAD8[4] = {
    X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_TOTAL_POINTS_TEXT), X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_END_POINTS_TEXT),
    X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_START_POINTS_TEXT), X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_LEVEL_UP_TEXT)};

static const char *msg01_4_0036DAE8[] = {X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_NEW_ATTACK_TEXT),
                                         X1_TEXT_CELL(X1_TEXT_MAIN_SEISAN_NEW_ETHER_TEXT)};

static SeisanCountData SeisanCN;

/* The settlement is set up and has not finished: its pictures can be drawn again. */
static int seisanLive;

static inline int SeisanLearnedCount(int partySlot) {
    const SeisanHissatuEntry *results = x1_SeisanResult->entries;
    return results[partySlot].count;
}

static inline int SeisanLearnedId(const SeisanHissatuEntry *results, int partySlot, int learnedIndex) {
    return results[partySlot].learnedIds[learnedIndex];
}

static inline int SeisanRewardCharacter(int partySlot) {
    const SeisanHissatuEntry *results = x1_SeisanResult->entries;
    return results[partySlot].characterNo;
}

static inline SeisanHissatuEntry *SeisanRewardRow(int partySlot, SeisanResultData *results) {
    return &results->entries[partySlot];
}

static inline SeisanControlState *SeisanControlGet(void) {
    return x1_SeisanWork;
}

static inline void SeisanItemBoxClear(SeisanItemEntry *item) {
    int itemSlot;
    for (itemSlot = 0; itemSlot < 8; itemSlot++) {
        item->itemId = 0;
        item->count = 0;
        item++;
    }
}

/* Clears the settlement counter block and caches each character's nextExp. */
void x1_SeisanCountInit1(void) {
    int chrNo;

    memset(&SeisanCN, 0, sizeof(SeisanCN));
    for (chrNo = 1; chrNo < SEISAN_CHARACTER_COUNT + 1; chrNo++) {
        SeisanCN.nextExp[chrNo - 1] = ((SeisanCharRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(chrNo))->nextExp;
    }
}

static inline void SeisanRollbackStats(SeisanUnitRecord *unit, SeisanCharRecord *character,
                                       const SeisanHissatuEntry *row) {
    unit->hp -= row->hp;
    unit->ep -= row->ep;
    character->techPoints -= row->techPoints;
    character->skillPoints -= row->skillPoints;
    character->specialPoints -= row->specialPoints;
    unit->level -= row->level;
}

/*
 * Snapshots the current stats of up to three result characters into
 * SeisanCN.targets, then subtracts this battle's gains from the live stats
 * and restores each character's cached nextExp.
 */
void x1_SeisanCountInit2(void) {
    int i;
    SeisanHissatuEntry *result = x1_SeisanResult->entries;

    SeisanCN.state = 0;
    for (i = 0; i < 3; i++) {
        int characterNo = result[i].characterNo;
        if ((unsigned int)(characterNo - 1) < SEISAN_CHARACTER_COUNT) {
            SeisanUnitRecord *unit = X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(characterNo);
            SeisanCharRecord *character = (SeisanCharRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(characterNo);

            SeisanCN.targets[i].level = unit->level;
            SeisanCN.targets[i].hp = unit->hp;
            SeisanCN.targets[i].ep = unit->ep;
            {
                SeisanCN.targets[i].experience = character->experience;
                SeisanCN.targets[i].nextExp = character->nextExp;
                SeisanCN.targets[i].techPoints = character->techPoints;
                SeisanCN.targets[i].skillPoints = character->skillPoints;
                SeisanCN.targets[i].specialPoints = character->specialPoints;
                SeisanRollbackStats(unit, character, &x1_SeisanResult->entries[i]);
                {
                    SeisanResultData *freshResults = x1_SeisanResult;
                    result = freshResults->entries;
                    character->experience -= (freshResults->entries + i)->experience;
                }
                character->nextExp = SeisanCN.nextExp[characterNo - 1];
            }
        }
    }
    SeisanCN.countedMoney = 0;
}

/*
 * Steps current toward target by step, clamping at target. Sets *moving to 1
 * when a step was taken without overshooting. Returns the new value.
 */
int x1_SeisanNumberCount(int current, int target, int step, int *moving) {
    int overshot;
    int next;
    next = current;
    if (next != target) {
        if (next < target) {
            next += step;
            overshot = target < next;
        } else {
            next -= step;
            overshot = next < target;
        }
        if (overshot) {
            next = target;
        } else {
            *moving = 1;
        }
    }
    return next;
}

/* Advances the settlement count-up by one frame for the current SeisanCN.state. */
void x1_SeisanCountMain(int mode) {
    const BattleExperienceAndParameters *levelData =
        (const BattleExperienceAndParameters *)X1_OVERLAY_CALL(1, x1_dataExpTblGet)();
    int moving = 0;
    int i;
    SeisanHissatuEntry *entries;
    SeisanUnitRecord *unit;
    SeisanCharRecord *character;
    int characterNo;

    switch (SeisanCN.state) {
    case 0:
    case 3: x1_xglSoundEffectStopID(SEISAN_SE_COUNT_UP, 0); return;
    case 1:
        /* Count each result value toward its snapshot target. */
        for (i = 0; i < 3; i++) {
            entries = x1_SeisanResult->entries;
            characterNo = entries[i].characterNo;
            if ((unsigned int)(characterNo - 1) < SEISAN_CHARACTER_COUNT) {
                unit = X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(characterNo);
                character = (SeisanCharRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(characterNo);

                unit->hp = x1_SeisanNumberCount(unit->hp, SeisanCN.targets[i].hp, 1, &moving);
                unit->ep = x1_SeisanNumberCount(unit->ep, SeisanCN.targets[i].ep, 1, &moving);
                character->techPoints =
                    x1_SeisanNumberCount(character->techPoints, SeisanCN.targets[i].techPoints, 1, &moving);
                character->skillPoints =
                    x1_SeisanNumberCount(character->skillPoints, SeisanCN.targets[i].skillPoints, 1, &moving);
                character->specialPoints =
                    x1_SeisanNumberCount(character->specialPoints, SeisanCN.targets[i].specialPoints, 1, &moving);
                character->experience =
                    x1_SeisanNumberCount(character->experience, SeisanCN.targets[i].experience, 2, &moving);
                if (unit->level != SeisanCN.targets[i].level) {
                    character->nextExp -= 2;
                    if (character->nextExp <= 0) {
                        unit->level = x1_SeisanNumberCount(unit->level, SeisanCN.targets[i].level, 1, &moving);
                        /* At level 99 the original reads the first parameter pair,
                         * immediately after the 99 real experience entries. */
                        character->nextExp = (&levelData->experience[unit->level])->value + character->nextExp;
                        x1_xglSoundEffectNormalID(4, 0);
                    }
                } else {
                    character->nextExp = x1_SeisanNumberCount(character->nextExp, SeisanCN.targets[i].nextExp, 2, &moving);
                }
            }
        }
        if (x1_SeisanMg->money != SeisanCN.countedMoney) {
            SeisanCN.countedMoney += 5;
            if (SeisanCN.countedMoney >= x1_SeisanMg->money)
                SeisanCN.countedMoney = x1_SeisanMg->money;
            else
                moving = 1;
        }
        x1_xglSoundEffectNormalID(SEISAN_SE_COUNT_UP, 0);
        if (!moving)
            SeisanCN.state = 3;
        break;
    case 2:
        /* Play the level-up sound once if any result character gained a level. */
        for (i = 0; i < 3; i++) {
            entries = x1_SeisanResult->entries;
            characterNo = entries[i].characterNo;
            if ((unsigned int)(characterNo - 1) < SEISAN_CHARACTER_COUNT && entries[i].level != 0) {
                x1_xglSoundEffectNormalID(4, 0);
                break;
            }
        }
        /* Restore the snapshot values in one step. */
        for (i = 0; i < 3; i++) {
            entries = x1_SeisanResult->entries;
            characterNo = entries[i].characterNo;
            if ((unsigned int)(characterNo - 1) < SEISAN_CHARACTER_COUNT) {
                unsigned short restoredHP;
                unsigned short restoredEP;
                unit = X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(characterNo);
                character = (SeisanCharRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(characterNo);

                restoredHP = SeisanCN.targets[i].hp;
                restoredEP = SeisanCN.targets[i].ep;
                character->techPoints = SeisanCN.targets[i].techPoints;
                unit->hp = restoredHP;
                character->skillPoints = SeisanCN.targets[i].skillPoints;
                unit->ep = restoredEP;
                character->specialPoints = SeisanCN.targets[i].specialPoints;
                character->experience = SeisanCN.targets[i].experience;
                character->nextExp = SeisanCN.targets[i].nextExp;
                unit->level = SeisanCN.targets[i].level;
            }
        }
        SeisanCN.countedMoney = x1_SeisanMg->money;
        x1_xglSoundEffectNormalID(SEISAN_SE_COUNT_UP, 0);
        SeisanCN.state = 3;
        break;
    }
}

void x1_TskObjectSet2(TskObject *task, TskObjectWorker worker, void *data) {
    task->data = data;
    task->worker = worker;
    task->state = 0;
}

/*
 * Runs the task worker and removes the task once the settlement state is
 * finished. The task slot passes the task prefix (the start of the TskObject),
 * and the scheduler ignores the result.
 */
int x1_tskTskMain2(XglTaskPrefix *prefix) {
    TskObject *task = (TskObject *)prefix;
    TskObjectWorker worker = task->worker;

    if (x1_StepDrawRun) {
        /* A draw run draws the tasks that are set up and changes nothing else: no setup, no removal. */
        if (x1_SeisanWork->state == SEISAN_STATE_FINISHED || task->state != 2)
            return 0;
        worker(task, task->data);
        return 0;
    }

    if (x1_SeisanWork->state == SEISAN_STATE_FINISHED) {
        x1_xglTaskWaitRemove(&task->base);
        return 0;
    }

    if (task->state != 0) {
        if (task->state != 2)
            return 0;
    } else {
        worker(task, task->data);
        task->state = 2;
    }

    worker(task, task->data);
    return 0;
}

/*
 * Time-and-money panel task: state 0 builds its window, tags, numbers and
 * sprites; state 2 slides the panel in or out and redraws it. The worker slot
 * passes the panel as its data pointer.
 */
static void SeisanTimeEx(TskObject *task, void *data) {
    SeisanTimePanel *panel = data;
    XglClock elapsed;
    short targetY;
    int i;

    switch (task->state) {
    case 0:
        panel->depth = SEISAN_DEPTH_PANEL;
        x1_WindowDXSet(&panel->window);
        panel->window.x = 16;
        panel->window.y = -64;
        panel->window.style = panel->depth;
        panel->window.width = 480;
        panel->window.height = 32;
        panel->window.tag_id = msg00_0_0036DAB8[0];
        panel->window.state = 1;
        x1_WindowDXMain(&panel->window);
        panel->window.state = 3;
        for (i = 0; i < 2; i++) {
            x1_eTagFontSet(&panel->tags[i], msg00_0_0036DAB8[i + 1]);
            panel->tags[i].work = panel->depth + 2;
        }
        for (i = 0; i < 3; i++) {
            x1_eNumberSet(&panel->numbers[i], 0);
            panel->numbers[i].work = panel->depth + 2;
        }
        x1_xglClockUInt2DayTime(&elapsed, X1_OVERLAY_CALL(1, x1_battleTimeGet)() / SEISAN_FRAMES_PER_SECOND);
        x1_PartyTimeLimitCheck(&elapsed);
        x1_PartyTimeDispChange(&elapsed);
        panel->numbers[0].format = 2;
        /* The number receives the first four display-clock bytes as one word. */
        __builtin_memcpy(&panel->numbers[0].value, &elapsed, sizeof(int));
        {
            int money = x1_dataMoneyBoxChk();
            panel->numbers[1].x1_digits = 9;
            panel->numbers[1].format = 0;
            panel->numbers[1].value = money;
        }
        panel->numbers[2].value = x1_SeisanMg->money;
        panel->numbers[2].x1_digits = panel->numbers[1].x1_digits;
        panel->numbers[2].format = 7;
        for (i = 0; i < 2; i++) {
            x1_eSpriteSet(&panel->sprites[i], i + 0x707);
            panel->sprites[i].depth = panel->depth + 2;
        }
        break;
    case 2: {
        SeisanControlState *control = x1_SeisanWork;
        /* Slide toward the open height, or the closed height while closing. */
        targetY = 32;
        if (control->state == SEISAN_STATE_CLOSING)
            targetY = -64;
        x1_MoveSlide(&panel->window.y, &targetY, SEISAN_SLIDE_SPEED);
        x1_WindowDXMain(&panel->window);
        panel->numbers[0].x = panel->window.x + 91;
        panel->numbers[0].y = panel->window.y + 8;
        x1_eNumberMain(&panel->numbers[0]);
        panel->tags[0].x = panel->numbers[0].x - 8;
        panel->tags[0].y = panel->window.y + 8;
        x1_eTagFontMain(&panel->tags[0]);
        panel->numbers[1].x = panel->window.x + 238;
        panel->numbers[1].y = panel->window.y + 8;
        panel->numbers[1].value = x1_dataMoneyBoxChk() - x1_SeisanMg->money + SeisanCN.countedMoney;
        x1_eNumberMain(&panel->numbers[1]);
        panel->tags[1].x = panel->numbers[1].x - 8;
        panel->tags[1].y = panel->window.y + 8;
        x1_eTagFontMain(&panel->tags[1]);
        panel->sprites[0].x = panel->window.x + 340;
        panel->sprites[0].y = panel->numbers[2].y = panel->window.y + 8;
        x1_eSpriteMain(&panel->sprites[0]);
        panel->numbers[2].x = panel->window.x + 350;
        panel->numbers[2].value = SeisanCN.countedMoney;
        panel->numbers[2].y = panel->window.y + 8;
        x1_eNumberMain(&panel->numbers[2]);
        panel->sprites[1].x = panel->window.x + 461;
        panel->sprites[1].y = panel->numbers[2].y = panel->window.y + 8;
        x1_eSpriteMain(&panel->sprites[1]);
        break;
    }
    }
}

/* Button task: state 0 sets up the sprite and message; state 2 slides them toward their target. */
static void tskSeisanButton(TskObject *task, void *data) {
    SeisanButtonWork *button = data;
    short targetY;

    switch (task->state) {
    case 0: {
        button->color = SEISAN_DEPTH_PANEL;
        x1_eSpriteSet(&button->sprite, 0x200);
        /* It waits beyond the left edge of the wide picture too. */
        button->sprite.x = -0x70 - x1_frame_picture_extend();
        button->sprite.y = 0x1a4;
        button->sprite.color = button->color;
        x1_eMessageSet(&button->message, msg00_1_0036DAC8[0]);
        button->message.mode = 0x20;
        button->message.x = button->sprite.x + 0x14;
        button->message.y = button->sprite.y;
        button->message.draw_parameter = button->color;
        break;
    }
    case 2: {
        SeisanControlState *control = x1_SeisanWork;
        unsigned char flags = control->flags;
        targetY = 0x180;
        if (flags & 4)
            button->message.text = msg00_1_0036DAC8[1];
        if (control->state == SEISAN_STATE_CLOSING)
            targetY = 0x220 + x1_frame_picture_extend();
        x1_MoveSlide(&button->sprite.x, &targetY, SEISAN_SLIDE_SPEED);
        x1_eSpriteMain(&button->sprite);
        button->message.x = button->sprite.x + 0x14;
        button->message.y = button->sprite.y;
        x1_eMessageMain(&button->message);
        break;
    }
    }
}

/*
 * Item-list panel task: state 0 counts the held items and sets up the two
 * windows and their rows; state 2 slides the panel and draws the list.
 */
static void tskSeisanItem(TskObject *task, void *data) {
    SeisanItemPanel *panel = data;
    SeisanGlyphText ordinalText;
    SeisanGlyphText quantityText;
    short targetX;
    int i;

    switch (task->state) {
    case 0:
        panel->active = 0;
        panel->itemCount = 0;
        panel->depth = SEISAN_DEPTH_PANEL;
        for (i = 0; i < x1_SeisanMg->itemCount; i++) {
            if (x1_SeisanItemBox[i].count != 0)
                panel->itemCount++;
        }
        panel->windows[0].y = 128;
        panel->windows[0].height = 32;
        panel->windows[1].y = 160;
        panel->windows[1].height = panel->itemCount * 24 + 6;
        for (i = 0; i < 2; i++) {
            x1_WindowDXSet(&panel->windows[i]);
            /* Hidden places lie beyond the wide picture's edges as they do beyond the original's. */
            panel->windows[i].x = 832 + x1_frame_picture_extend();
            panel->windows[i].width = 288;
            panel->windows[i].style = panel->depth;
            panel->windows[i].state = 1;
            x1_WindowDXMain(&panel->windows[i]);
            panel->windows[i].state = 3;
        }
        if (panel->itemCount)
            x1_eMessageSet(&panel->title, msg00_2_0036DAD0[0]);
        else
            x1_eMessageSet(&panel->title, msg00_2_0036DAD0[1]);
        panel->title.mode = 32;
        panel->title.draw_parameter = panel->depth + 2;
        for (i = 0; i < panel->itemCount; i++) {
            x1_eMessageSet(&panel->items[i], x1_MenuTextGet(x1_SeisanItemBox[i].itemId)->name);
            panel->items[i].mode = 32;
            panel->items[i].draw_parameter = panel->depth + 2;
        }
        break;
    case 2: {
        const unsigned char *screenState = &x1_SeisanWork->state;
        /* Slide target depends on the settlement page. */
        targetX = 112;
        switch (*screenState) {
        case SEISAN_STATE_RESULTS:
        case 0x30:
        case SEISAN_STATE_SKILLS:
        case SEISAN_STATE_ETHERS:
        case SEISAN_STATE_ITEMS: targetX = 832 + x1_frame_picture_extend(); break;
        case SEISAN_STATE_HINT: panel->active = 1; break;
        case SEISAN_STATE_CLOSING: targetX = -320 - x1_frame_picture_extend(); break;
        }
        if (panel->active) {
            x1_MoveSlide(&panel->windows[0].x, &targetX, SEISAN_SLIDE_SPEED);
            x1_WindowDXMain(&panel->windows[0]);
            panel->title.x = panel->windows[0].x + 64;
            panel->title.y = panel->windows[0].y + 3;
            if (panel->itemCount == 0)
                panel->title.x += 20;
            x1_eMessageMain(&panel->title);
            if (panel->itemCount) {
                panel->windows[1].x = panel->windows[0].x;
                x1_WindowDXMain(&panel->windows[1]);
                for (i = 0; i < panel->itemCount; i++) {
                    const unsigned short *ordinalSource;
                    const unsigned short *quantitySource;
                    unsigned short ordinalGlyph;
                    unsigned short quantityGlyph;
                    SeisanLabelBytes *quantityLabel = &quantityText.label;
                    int printX;
                    int printY;
                    panel->items[i].x = panel->windows[1].x + 43;
                    panel->items[i].y = panel->windows[1].y + i * 24 + 3;
                    x1_eMessageMain(&panel->items[i]);
                    /* Label template: two-byte glyphs followed by a terminator byte. */
                    ordinalSource = msg_number[i + 1];
                    printY = panel->windows[1].y + i * 24 + 2;
                    printX = panel->windows[1].x + 3;
                    ordinalGlyph = ordinalSource[0];
                    __builtin_memcpy(&ordinalText.label, x1_seisanOrdinalPrefixText, sizeof(SeisanLabelBytes));
                    ordinalText.glyphs[0] = ordinalGlyph;
                    x1_xglFontPrint(printX, printY, 0xffffff, ordinalText.text);
                    quantitySource = msg_number[x1_SeisanItemBox[i].count];
                    printY = panel->windows[1].y + i * 24 + 2;
                    printX = panel->windows[1].x + 221;
                    *quantityLabel = x1_seisanQuantityMarkText[0];
                    quantityGlyph = quantitySource[0];
                    quantityText.glyphs[1] = quantityGlyph;
                    x1_xglFontPrint(printX, printY, 0xffffff, quantityText.text);
                }
            }
        }
        break;
    }
    }
}

/*
 * Per-party-member status panel task: state 0 builds the window and its
 * widgets; state 2 slides the panel, refreshes the stat readouts and draws
 * the learned-skill or item list when one is shown.
 */
static void tskSeisanStatus(TskObject *task, void *data) {
    SeisanStatusPanel *panel = data;
    short targetX;
    int i;
    int columnX;
    int baselineY;
    SeisanHissatuEntry *entries;

    switch (task->state) {
    case 0:
        panel->enabled = 0;
        panel->displayFlags = 1;
        panel->depth = SEISAN_DEPTH_PANEL;
        {
            SeisanHissatuEntry *initialEntries = x1_SeisanResult->entries;
            if ((unsigned int)(initialEntries[panel->partySlot].characterNo - 1) >= SEISAN_CHARACTER_COUNT) {
                panel->state = 3;
                break;
            }
        }
        panel->enabled = 1;
        x1_WindowDXSet(&panel->window);
        panel->window.x = 1024 + x1_frame_picture_extend();
        panel->window.ribbon_initialized = 1;
        panel->window.style = panel->depth;
        panel->window.width = 480;
        panel->window.height = 99;
        panel->window.y = panel->partySlot * 116 + 88;
        panel->window.tag_id = x1_text(X1_TEXT_MAIN_COMBATANT_TITLE_TEXT);
        panel->window.close_callback = x1_MenuStatusDisp;
        panel->window.close_callback_arg = &panel->profile;
        panel->profile.chrNo = -1;
        panel->profile.offsetX = 0;
        panel->profile.offsetY = 0;
        {
            SeisanHissatuEntry *profileEntries = x1_SeisanResult->entries;
            panel->profile.guestChrNo = profileEntries[panel->partySlot].characterNo;
        }
        panel->window.state = 1;
        panel->profile.enabled = 0;
        x1_WindowDXMain(&panel->window);
        panel->window.state = 3;
        for (i = 0; i < 10; i++) {
            x1_eNumberSet(&panel->numbers[i], 0);
            panel->numbers[i].work = 0xffffff;
        }
        for (i = 0; i < 4; i++) {
            x1_eTagFontSet(&panel->tags[i], msg00_3_0036DAD8[i]);
            panel->tags[i].work = 0xffffff;
            if (i == 3)
                continue;
            panel->tags[i].color[0] = 112;
        }
        x1_eMessageSet(&panel->learnedTitle, 0);
        panel->learnedTitle.draw_parameter = 0xffffff;
        panel->learnedTitle.mode = 32;
        for (i = 0; i < 6; i++) {
            x1_eMessageSet(&panel->learned[i], 0);
            panel->learned[i].draw_parameter = 0xffffff;
            panel->learned[i].mode = 32;
        }
        for (i = 0; i < 14; i++) {
            panel->sprites[i].uv = (i & 1) + 0x707;
            x1_endSpriteSet(&panel->sprites[i], 255);
            panel->sprites[i].depth = SEISAN_DEPTH_TOP;
        }
        panel->learnedVisible = 0;
        panel->levelFlashTimer = 0;
        {
            SeisanHissatuEntry *levelEntries = x1_SeisanResult->entries;
            panel->previousLevel = ((SeisanUnitRecord *)X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(levelEntries[panel->partySlot].characterNo))->level;
        }
        break;
    case 2: {
        SeisanUnitRecord *unit;
        SeisanCharRecord *character;
        WindowDX *window;

        if (!panel->enabled)
            break;
        targetX = 16;
        {
            SeisanHissatuEntry *unitEntries = x1_SeisanResult->entries;
            unit = X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)(unitEntries[panel->partySlot].characterNo);
        }
        {
            unsigned int partySlot = panel->partySlot;
            SeisanHissatuEntry *characterEntries = x1_SeisanResult->entries;
            character = (SeisanCharRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(characterEntries[partySlot].characterNo);
        }
        /* The page logic (the flash counter and the page's texts and slide target) belongs to a logic
         * frame: a draw run draws the panel as the last logic frame left it. */
        if (!x1_StepDrawRun && panel->levelFlashTimer)
            panel->levelFlashTimer--;
        switch (x1_StepDrawRun ? -1 : x1_SeisanWork->state) {
        case SEISAN_STATE_RESULTS:
            if (panel->previousLevel != unit->level) {
                panel->previousLevel = unit->level;
                panel->levelFlashTimer = 32;
            }
            break;
        case SEISAN_STATE_SKILLS:
        case SEISAN_STATE_ETHERS: {
            if (SeisanLearnedCount(panel->partySlot) != 0) {
                const char *learnedTitle = msg01_4_0036DAE8[0];
                panel->profile.chrNo = -2;
                panel->displayFlags = 16;
                panel->learnedTitle.text = learnedTitle;
                for (i = 0; i < SeisanLearnedCount(panel->partySlot); i++) {
                    panel->learned[i].text =
                        *X1_OVERLAY_CALL(1, x1_dataSpcNameGet)(SeisanLearnedId(x1_SeisanResult->entries, panel->partySlot, i));
                }
                for (; i < 6; i++)
                    panel->learned[i].text = 0;
                panel->learnedVisible = 1;
            } else {
                targetX = -512 - x1_frame_picture_extend();
            }
            break;
        }
        case SEISAN_STATE_ITEMS:
            panel->learnedTitle.text = msg01_4_0036DAE8[1];
            panel->displayFlags = 16;
            panel->profile.chrNo = 0;
            break;
        case SEISAN_STATE_HINT:
        case SEISAN_STATE_CLOSING: targetX = -512 - x1_frame_picture_extend(); break;
        }
        window = &panel->window;
        x1_MoveSlide(&window->x, &targetX, SEISAN_SLIDE_SPEED);
        x1_WindowDXMain(window);
        if (panel->displayFlags & 1) {
            /* HP and EP readouts in the left column. */
            {
                columnX = panel->window.x + 228;
                baselineY = panel->window.y + 31;

                panel->sprites[0].x = columnX - 11;
                panel->sprites[0].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[0]);
                panel->numbers[0].x = columnX;
                ((SeisanNumberCoordinates *)(void *)&panel->numbers[0])->axes.y = baselineY + 1;
                entries = x1_SeisanResult->entries;
                panel->numbers[0].value =
                    entries[panel->partySlot].hp - (SeisanCN.targets[panel->partySlot].hp - unit->hp);
                if (panel->numbers[0].value != 0) {
                    panel->numbers[0].x1_digits = 4;
                    panel->numbers[0].format = 8;
                } else {
                    panel->numbers[0].x1_digits = 5;
                    panel->numbers[0].format = 9;
                }
                x1_eNumberMain(&panel->numbers[0]);
                panel->sprites[1].x = columnX + 54;
                panel->sprites[1].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[1]);
            }
            {
                columnX = panel->window.x + 228;
                baselineY = panel->window.y + 47;

                panel->sprites[2].x = columnX - 11;
                panel->sprites[2].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[2]);
                panel->numbers[1].x = columnX;
                panel->numbers[1].y = baselineY + 1;
                entries = x1_SeisanResult->entries;
                panel->numbers[1].value =
                    entries[panel->partySlot].ep - (SeisanCN.targets[panel->partySlot].ep - unit->ep);
                if (panel->numbers[1].value != 0) {
                    panel->numbers[1].x1_digits = 2;
                    panel->numbers[1].format = 8;
                } else {
                    panel->numbers[1].x1_digits = 3;
                    panel->numbers[1].format = 9;
                }
                x1_eNumberMain(&panel->numbers[1]);
                panel->sprites[3].x = columnX + 34;
                panel->sprites[3].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[3]);
            }
            panel->tags[0].x = panel->window.x + 344;
            panel->tags[0].y = panel->window.y + 30;
            x1_eTagFontMain(&panel->tags[0]);
            panel->numbers[2].x = panel->window.x + 352;
            panel->numbers[2].value = character->techPoints;
            panel->numbers[2].y = panel->window.y + 32;
            panel->numbers[2].format = 1;
            panel->numbers[2].x1_digits = 4;
            x1_eNumberMain(&panel->numbers[2]);
            panel->tags[1].x = panel->window.x + 344;
            panel->tags[1].y = panel->window.y + 46;
            x1_eTagFontMain(&panel->tags[1]);
            panel->numbers[3].x = panel->window.x + 352;
            panel->numbers[3].value = character->skillPoints;
            panel->numbers[3].y = panel->window.y + 48;
            panel->numbers[3].format = 1;
            panel->numbers[3].x1_digits = 4;
            x1_eNumberMain(&panel->numbers[3]);
            panel->tags[2].x = panel->window.x + 344;
            panel->tags[2].y = panel->window.y + 62;
            x1_eTagFontMain(&panel->tags[2]);
            panel->numbers[4].x = panel->window.x + 352;
            panel->numbers[4].y = panel->window.y + 64;
            panel->numbers[4].value = character->specialPoints;
            panel->numbers[4].format = 1;
            panel->numbers[4].x1_digits = 4;
            x1_eNumberMain(&panel->numbers[4]);
            /* Tech, skill and special point rows in the right column. */
            {
                columnX = panel->window.x + 409;
                baselineY = panel->window.y + 31;

                panel->sprites[4].x = columnX - 11;
                panel->sprites[4].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[4]);
                panel->numbers[5].x = columnX;
                panel->numbers[5].y = baselineY + 1;
                entries = x1_SeisanResult->entries;
                panel->numbers[5].value = entries[panel->partySlot].techPoints -
                                          (SeisanCN.targets[panel->partySlot].techPoints - character->techPoints);
                if (panel->numbers[5].value != 0) {
                    panel->numbers[5].x1_digits = 4;
                    panel->numbers[5].format = 8;
                } else {
                    panel->numbers[5].x1_digits = 5;
                    panel->numbers[5].format = 9;
                }
                x1_eNumberMain(&panel->numbers[5]);
                panel->sprites[5].x = columnX + 54;
                panel->sprites[5].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[5]);
            }
            {
                columnX = panel->window.x + 409;
                baselineY = panel->window.y + 47;

                panel->sprites[6].x = columnX - 11;
                panel->sprites[6].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[6]);
                panel->numbers[6].x = columnX;
                panel->numbers[6].y = baselineY + 1;
                entries = x1_SeisanResult->entries;
                panel->numbers[6].value = entries[panel->partySlot].skillPoints -
                                          (SeisanCN.targets[panel->partySlot].skillPoints - character->skillPoints);
                if (panel->numbers[6].value != 0) {
                    panel->numbers[6].x1_digits = 4;
                    panel->numbers[6].format = 8;
                } else {
                    panel->numbers[6].x1_digits = 5;
                    panel->numbers[6].format = 9;
                }
                x1_eNumberMain(&panel->numbers[6]);
                panel->sprites[7].x = columnX + 54;
                panel->sprites[7].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[7]);
            }
            {
                columnX = panel->window.x + 409;
                baselineY = panel->window.y + 63;

                panel->sprites[8].x = columnX - 11;
                panel->sprites[8].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[8]);
                panel->numbers[7].x = columnX;
                panel->numbers[7].y = baselineY + 1;
                entries = x1_SeisanResult->entries;
                panel->numbers[7].value = entries[panel->partySlot].specialPoints -
                                          (SeisanCN.targets[panel->partySlot].specialPoints - character->specialPoints);
                if (panel->numbers[7].value != 0) {
                    panel->numbers[7].x1_digits = 4;
                    panel->numbers[7].format = 8;
                } else {
                    panel->numbers[7].x1_digits = 5;
                    panel->numbers[7].format = 9;
                }
                x1_eNumberMain(&panel->numbers[7]);
                panel->sprites[9].x = columnX + 54;
                panel->sprites[9].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[9]);
            }
            /* Level and experience rows in the left column. */
            {
                columnX = panel->window.x + 228;
                baselineY = panel->window.y + 64;

                panel->sprites[10].x = columnX - 11;
                panel->sprites[10].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[10]);
                panel->numbers[8].x = columnX;
                panel->numbers[8].y = baselineY + 1;
                if (unit->level == SEISAN_LEVEL_MAX) {
                    panel->numbers[8].value = -1;
                    panel->numbers[8].format = 1;
                    panel->numbers[8].x1_digits = 6;
                } else {
                    entries = x1_SeisanResult->entries;
                    panel->numbers[8].value = (SeisanCN.targets[panel->partySlot].experience - character->experience) -
                                              entries[panel->partySlot].experience;
                    panel->numbers[8].format = 8;
                    panel->numbers[8].x1_digits = 5;
                }
                x1_eNumberMain(&panel->numbers[8]);
                panel->sprites[11].x = columnX + 64;
                panel->sprites[11].y = baselineY - 1;
                x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[11]);
            }
            columnX = panel->window.x + 228;
            baselineY = panel->window.y + 80;
            panel->sprites[12].x = columnX - 11;
            panel->sprites[12].y = baselineY - 1;
            x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[12]);
            panel->numbers[9].x = columnX;
            panel->numbers[9].y = baselineY + 1;
            entries = x1_SeisanResult->entries;
            panel->numbers[9].value = entries[panel->partySlot].experience -
                                      (SeisanCN.targets[panel->partySlot].experience - character->experience);
            panel->numbers[9].x1_digits = 5;
            panel->numbers[9].format = 8;
            x1_eNumberMain(&panel->numbers[9]);
            panel->sprites[13].x = columnX + 64;
            panel->sprites[13].y = baselineY - 1;
            x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_SPRITE, &panel->sprites[13]);
            if (panel->levelFlashTimer) {
                panel->tags[3].x = panel->window.x + 306;
                panel->tags[3].y = panel->window.y + 7;
                x1_eTagFontMain(&panel->tags[3]);
            }
        }
        /* Separator lines: the layout differs on the results page. */
        if (x1_SeisanWork->state == SEISAN_STATE_RESULTS) {
            panel->separator[0].y = panel->window.y + 28;
            panel->separator[0].x = panel->separator[1].x = panel->window.x + 304;
            panel->separator[1].y = panel->window.y + panel->window.height - 3;
        } else {
            panel->separator[0].y = panel->window.y + 3;
            panel->separator[0].x = panel->separator[1].x = panel->window.x + 238;
            panel->separator[1].y = panel->window.y + panel->window.height - 3;
        }
        panel->separator[0].depth = panel->separator[1].depth = 0xfffffe;
        panel->separator[1].alpha = panel->separator[0].alpha = 128;
        panel->separator[0].red = panel->separator[0].green = panel->separator[0].blue = 192;
        panel->separator[1].red = panel->separator[1].green = panel->separator[1].blue = 192;
        panel->separator[2].depth = 0;
        x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_LINE, panel->separator);
        /* Highlight ribbon around the learned-skill list. */
        if (panel->learnedVisible) {
            int topY;
            int rightX;
            int bottomY;
            for (i = 0; i < 4; i++) {
                panel->highlight[i].blue = 0;
                panel->highlight[i].green = 0;
                panel->highlight[i].red = 0;
                panel->highlight[i].alpha = i < 2 ? 64 : 0;
                panel->highlight[i].depth = panel->depth + 2;
            }
            panel->highlight[0].x = panel->highlight[1].x = window->x + 238;
            panel->highlight[i].depth = 0;
            topY = (unsigned short)panel->window.y + 3;
            rightX = (unsigned short)window->x + (unsigned short)panel->window.width - 3;
            bottomY = (unsigned short)panel->window.y + (unsigned short)panel->window.height - 3;
            panel->highlight[2].x = panel->highlight[3].x = rightX;
            panel->highlight[1].y = panel->highlight[3].y = bottomY;
            panel->highlight[0].y = panel->highlight[2].y = topY;
            x1_endPrintExtFunc(panel->depth, END_PRINT_CMD_RIBBON, panel->highlight);
        }
        /* Learned-list title, then the numbered labels for each row. */
        if (panel->displayFlags & 16) {
            SeisanGlyphText firstLabels;
            SeisanGlyphText lastLabels;

            panel->learnedTitle.x = panel->window.x + 88;
            panel->learnedTitle.y = panel->window.y + 32;
            x1_eMessageMain(&panel->learnedTitle);
            if (x1_SeisanWork->state == SEISAN_STATE_SKILLS) {
                for (i = 0; i < 4; i++) {
                    panel->learned[i].x = panel->window.x + 288;
                    panel->learned[i].y = panel->window.y + i * 24 + 3;
                    x1_eMessageMain(&panel->learned[i]);
                    if (panel->learned[i].text) {
                        const unsigned short *ordinalSource = msg_number[i + 1];
                        int printX = panel->learned[i].x - 40;
                        int printY = panel->learned[i].y - 2;
                        const SeisanLabelBytes *prefix = x1_seisanOrdinalPrefixText;
                        SeisanLabelBytes *label = &firstLabels.label;
                        *label = *prefix;
                        firstLabels.glyphs[0] = ordinalSource[0];
                        x1_xglFontPrint(printX, printY, 0xffffff, firstLabels.text);
                    }
                }
            } else {
                for (i = 0; i < 2; i++) {
                    panel->learned[i + 4].x = panel->window.x + 288;
                    panel->learned[i + 4].y = panel->window.y + i * 24 + 3;
                    x1_eMessageMain(&panel->learned[i + 4]);
                    if (panel->learned[i + 4].text) {
                        const unsigned short *ordinalSource = msg_number[i + 5];
                        int printX = panel->learned[i + 4].x - 40;
                        int printY = panel->learned[i + 4].y - 2;
                        const SeisanLabelBytes *prefix = x1_seisanOrdinalPrefixText;
                        SeisanLabelBytes *label = &lastLabels.label;
                        *label = *prefix;
                        lastLabels.glyphs[0] = ordinalSource[0];
                        x1_xglFontPrint(printX, printY, 0xffffff, lastLabels.text);
                    }
                }
            }
        }
        break;
    }
    }
}

/* The fade's alpha before and after the last logic frame: the picture shows it between them. */
static int seisanFadeFrom;
static int seisanFadeTo;

static inline void SeisanDrawFade(SeisanFadeData *fade) {
    /* The fade covers the whole picture: a plain black quad with no shape to distort. */
    x1_frame_anchor_set(ZR_ANCHOR_FILL);
    x1_endPrintExtFunc(0x02ffffff, END_PRINT_CMD_RIBBON, fade->vertices);
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
}

/* Full-screen fade task: state 0 sets up the quad. State 2 draws it, darkening while closing: the
 * alpha steps once per logic frame and is drawn between its values before and after the step. */
void x1_SeisanFadeMain(void) {
    SeisanFadeData *fade = x1_SeisanFade;
    int i;

    /* A draw run draws a fade that is set up. */
    if (x1_StepDrawRun && fade->state != 2)
        return;
    switch (fade->state) {
    case 0:
        fade->mode = 0;
        for (i = 0; i < 4; i++) {
            fade->vertices[i].alpha = 0;
            fade->vertices[i].blue = 0;
            fade->vertices[i].green = 0;
            fade->vertices[i].red = 0;
            fade->vertices[i].depth = SEISAN_DEPTH_TOP;
        }
        fade->vertices[0].x = 0;
        fade->vertices[0].y = 0;
        fade->vertices[1].x = 0;
        fade->vertices[1].y = SEISAN_SCREEN_HEIGHT;
        fade->vertices[2].x = SEISAN_SCREEN_WIDTH;
        fade->vertices[2].y = 0;
        fade->vertices[3].x = SEISAN_SCREEN_WIDTH;
        fade->vertices[3].y = SEISAN_SCREEN_HEIGHT;
        fade->state = 2;
        fade->terminatorDepth = 0;
        seisanFadeFrom = 0;
        seisanFadeTo = 0;
    case 2:
        if (x1_SeisanWork->state == SEISAN_STATE_CLOSING) {
            int alpha;

            if (!x1_StepDrawRun) {
                seisanFadeFrom = seisanFadeTo;
                seisanFadeTo = (16 - x1_SeisanWork->transitionTicks) * 8;
            }
            alpha = x1_StepBetween(seisanFadeFrom, seisanFadeTo, x1_StepDrawReached);
            fade->vertices[3].alpha = alpha;
            fade->vertices[2].alpha = alpha;
            fade->vertices[1].alpha = alpha;
            fade->vertices[0].alpha = alpha;
        }
        SeisanDrawFade(fade);
        break;
    }
}

/* Returns SEISAN_STATE_SKILLS when a party member learned a skill, otherwise 0. */
int x1_subSeisanHissatuCheck00(SeisanControlState *seisanWork) {
    int i;

    for (i = 0; i < x1_SeisanWork->partySize; i++) {
        if (x1_SeisanResult->entries[i].count != 0) {
            return SEISAN_STATE_SKILLS;
        }
    }
    return 0;
}

/* Returns SEISAN_STATE_ETHERS when a party member learned five or more skills, otherwise 0. */
int x1_subSeisanHissatuCheck01(void) {
    int i;

    for (i = 0; i < x1_SeisanWork->partySize; i++) {
        if (x1_SeisanResult->entries[i].count >= 5) {
            return SEISAN_STATE_ETHERS;
        }
    }
    return 0;
}

int x1_subSeisanEtherCheck(void) {
    return 0;
}

int x1_subSeisanItemCheck(void) {
    return SEISAN_STATE_HINT;
}

/*
 * Picks the next settlement state. Each page falls through to the following
 * check until one returns a page; otherwise the settlement closes.
 */
void x1_subSeisanCheck(void) {
    switch (x1_SeisanWork->state) {
    case SEISAN_STATE_RESULTS:
        x1_SeisanWork->nextState = x1_subSeisanHissatuCheck00(x1_SeisanWork);
        if (x1_SeisanWork->nextState != 0)
            break;
        /* fallthrough */
    case SEISAN_STATE_SKILLS:
        x1_SeisanWork->nextState = x1_subSeisanHissatuCheck01();
        if (x1_SeisanWork->nextState != 0)
            break;
        /* fallthrough */
    case SEISAN_STATE_ETHERS:
        x1_SeisanWork->nextState = x1_subSeisanEtherCheck();
        if (x1_SeisanWork->nextState != 0)
            break;
        /* fallthrough */
    case SEISAN_STATE_ITEMS:
        x1_SeisanWork->nextState = x1_subSeisanItemCheck();
        if (x1_SeisanWork->nextState != 0)
            break;
        /* fallthrough */
    case SEISAN_STATE_HINT:
        x1_SeisanWork->nextState = SEISAN_STATE_CLOSING;
        x1_SeisanWork->flags |= SEISAN_FLAG_CLOSE_REQUESTED;
        break;
    }
}

/* Applies a requested state change, then runs the handler for the current state. */
void x1_subSeisanMain(void) {
    if (x1_SeisanWork->state != x1_SeisanWork->requestedState) {
        x1_SeisanWork->state = x1_SeisanWork->requestedState;
        x1_SeisanWork->flags |= 1;
    } else {
        x1_SeisanWork->flags &= 0xfe;
    }
    if (x1_SeisanWork->transitionTicks != 0)
        x1_SeisanWork->transitionTicks--;

    switch (x1_SeisanWork->state) {
    case SEISAN_STATE_RESULTS:
        if ((unsigned char)(x1_SeisanWork->flags & 1)) {
            x1_SeisanWork->transitionTicks = 0x20;
            x1_subSeisanCheck();
        }
        if (x1_SeisanWork->transitionTicks == 0 && SeisanCN.state == 0)
            SeisanCN.state = 1;
        if ((x1_PadData.half_2a & PAD_CIRCLE) && x1_SeisanWork->transitionTicks == 0) {
            if (SeisanCN.state == 3)
                x1_SeisanWork->requestedState = x1_SeisanWork->nextState;
            else
                SeisanCN.state = 2;
        }
        x1_SeisanCountMain(0);
        break;
    case 0x30: break;
    case SEISAN_STATE_SKILLS:
        if ((unsigned char)(x1_SeisanWork->flags & 1)) {
            x1_SeisanWork->transitionTicks = SEISAN_TRANSITION_TICKS;
            x1_subSeisanCheck();
        }
        if ((x1_PadData.half_2a & PAD_CIRCLE) && x1_SeisanWork->transitionTicks == 0)
            x1_SeisanWork->requestedState = x1_SeisanWork->nextState;
        break;
    case SEISAN_STATE_ETHERS:
        if ((unsigned char)(x1_SeisanWork->flags & 1)) {
            x1_SeisanWork->transitionTicks = SEISAN_TRANSITION_TICKS;
            x1_subSeisanCheck();
        }
        if ((x1_PadData.half_2a & PAD_CIRCLE) && x1_SeisanWork->transitionTicks == 0)
            x1_SeisanWork->requestedState = x1_SeisanWork->nextState;
        break;
    case SEISAN_STATE_ITEMS:
        if ((unsigned char)(x1_SeisanWork->flags & 1)) {
            x1_SeisanWork->transitionTicks = SEISAN_TRANSITION_TICKS;
            x1_subSeisanCheck();
        }
        if ((x1_PadData.half_2a & PAD_CIRCLE) && x1_SeisanWork->transitionTicks == 0)
            x1_SeisanWork->requestedState = x1_SeisanWork->nextState;
        break;
    case SEISAN_STATE_HINT:
        if ((unsigned char)(x1_SeisanWork->flags & 1)) {
            x1_SeisanWork->transitionTicks = SEISAN_TRANSITION_TICKS;
            x1_subSeisanCheck();
        }
        if ((x1_PadData.half_2a & PAD_CIRCLE) && x1_SeisanWork->transitionTicks == 0)
            x1_SeisanWork->requestedState = x1_SeisanWork->nextState;
        break;
    case SEISAN_STATE_CLOSING:
        if ((unsigned char)(x1_SeisanWork->flags & 1))
            x1_SeisanWork->transitionTicks = SEISAN_TRANSITION_TICKS;
        if (x1_SeisanWork->transitionTicks == 0) {
            SeisanControlState *control;
            x1_MenuBgTaskBreak();
            control = x1_SeisanWork;
            control->requestedState = SEISAN_STATE_FINISHED;
            control->state = SEISAN_STATE_FINISHED;
            seisanLive = 0;
        } else {
            x1_SeisanWork->transitionTicks--;
        }
        break;
    }
    x1_SeisanWork->flags &= 0xfd;
}

/* Runs one frame of the settlement. Returns 0 once it has finished. */
int x1_SeisanMain(void) {
    x1_subSeisanMain();
    return x1_SeisanWork->state != SEISAN_STATE_FINISHED;
}

/* The part of the settlement that every picture draws, with the steps of the last logic frame drawn
 * as far as x1_StepDrawReached says. While menu data is loading, only the background task runs. */
static void SeisanDrawAll(void) {
    SeisanRibbonData ribbon;

    ribbon = x1_seisanRibbonTable;
    /* The darkening behind the panels covers the whole picture. */
    x1_frame_anchor_set(ZR_ANCHOR_FILL);
    x1_endPrintDirectRibbon(&ribbon);
    x1_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x1_endPrintExtFunc(0, END_PRINT_CMD_EXT_BASE + END_PRINT_EXT_FLUSH, 0);
    if (x1_MenuLoadSync()) {
        x1_xglTaskExecute(x1_SeisanBgTask);
    } else {
        x1_MenuBgTaskMain();
        x1_xglTaskExecute(x1_SeisanBgTask);
        x1_xglTaskExecute(x1_SeisanTask);
        x1_SeisanFadeMain();
    }
}

/*
 * Draws the picture of a logic frame, in the logic frame that follows x1_SeisanMain. The tasks
 * make this frame's steps here (the slides, the background and the fade), and the picture shows
 * them reached of the way (0 to 1) from where they were: 1 draws the logic frame whole, the only
 * value at the original rate.
 */
void x1_SeisanDispReached(float reached) {
    const float kept = x1_StepDrawReached;
    X1StepPass none = X1_STEP_PASS_INIT;

    /* The slides of the last logic frame take their own values back before they move again. */
    x1_StepPassLeave(&none);
    x1_StepDrawReached = reached;
    SeisanDrawAll();
    x1_StepDrawReached = kept;
}

/* Draws one frame, whole. */
void x1_SeisanDisp(void) {
    x1_SeisanDispReached(1.0f);
}

/* 1 when the settlement can be drawn again between its logic frames (x1_SeisanDrawAgain). */
int x1_SeisanDrawable(void) {
    return seisanLive;
}

/*
 * Draws the picture of a frame that starts no logic frame: the steps of the last logic frame,
 * reached of the way (0 to 1). Nothing of the settlement changes: no state, counter, slide, sound
 * or button handling.
 */
void x1_SeisanDrawAgain(float reached) {
    const int keptRun = x1_StepDrawRun;
    const float keptReached = x1_StepDrawReached;

    if (!seisanLive)
        return;
    x1_StepDrawRun = 1;
    x1_StepDrawReached = reached;
    SeisanDrawAll();
    x1_StepDrawRun = keptRun;
    x1_StepDrawReached = keptReached;
}

/*
 * Builds the settlement work area and its tasks, applies the battle rewards
 * (points, experience and money, capped to their limits) and merges the
 * acquired items into the item box.
 */
void x1_SeisanInit(void) {
    SeisanRewardSnapshot before[16];
    SeisanItemCategoryTable itemGroups;
    int itemCodes[8];
    unsigned char background[4];
    unsigned char *work;
    TskObject *object;
    SeisanStatusPanel *status;
    int oldMoney;
    int rewardTotal;
    int withinCap;
    int partySlot;
    int i;
    int entrySlot;

    seisanLive = 1;
    work = x1_MenuWorkEndGet();
    work = __builtin_align_up(work, 128);
    x1_endPrintInit();
    work = x1_MenuBgTaskInit(work, 3);
    x1_xglStudioGetCamera2(3)->active = 1;
    x1_SeisanTask = (void *)work;
    work = x1_xglTaskInitial(work, 16, 0);
    object = (TskObject *)x1_xglTaskEntryNext(x1_SeisanTask, x1_tskTskMain2,
                                           x1_SeisanTask ? x1_SeisanTask->active_tail : 0);
    x1_TskObjectSet2(object, SeisanTimeEx, work);
    work += sizeof(SeisanTimePanel);
    object = (TskObject *)x1_xglTaskEntryNext(x1_SeisanTask, x1_tskTskMain2,
                                           x1_SeisanTask ? x1_SeisanTask->active_tail : 0);
    x1_TskObjectSet2(object, tskSeisanButton, work);
    work += sizeof(SeisanButtonWork);
    object = (TskObject *)x1_xglTaskEntryNext(x1_SeisanTask, x1_tskTskMain2,
                                           x1_SeisanTask ? x1_SeisanTask->active_tail : 0);
    x1_TskObjectSet2(object, tskSeisanItem, work);
    work += sizeof(SeisanItemPanel);
    for (partySlot = 0; partySlot < 3; partySlot++) {
        status = (void *)work;
        object = (TskObject *)x1_xglTaskEntryNext(x1_SeisanTask, x1_tskTskMain2,
                                               x1_SeisanTask ? x1_SeisanTask->active_tail : 0);
        x1_TskObjectSet2(object, tskSeisanStatus, status);
        status->partySlot = partySlot;
        work += sizeof(*status);
    }
    x1_SeisanFade = (void *)work;
    work += sizeof(*x1_SeisanFade);
    x1_SeisanFade->state = 0;
    x1_SeisanWork = (void *)work;
    work += sizeof(*x1_SeisanWork);
    memset(x1_SeisanWork, 0, sizeof(*x1_SeisanWork));
    SeisanControlGet()->requestedState = 32;
    x1_SeisanItemBox = (void *)work;
    {
        SeisanItemEntry *item = (void *)work;
        work += 8 * sizeof(*item);
        SeisanItemBoxClear(item);
    }
    x1_SeisanResult = (void *)work;
    work += sizeof(*x1_SeisanResult);
    memset(x1_SeisanResult, 0, sizeof(*x1_SeisanResult));
    x1_SeisanCountInit1();
    {
        int snapshotCharacter;
        for (snapshotCharacter = 1; snapshotCharacter < 13; snapshotCharacter++) {
            SeisanCharRecord *character = (SeisanCharRecord *)X1_OVERLAY_CALL(1, x1_dataPlChaGet)(snapshotCharacter);
            before[snapshotCharacter - 1].techPoints = character->techPoints;
            before[snapshotCharacter - 1].skillPoints = character->skillPoints;
            before[snapshotCharacter - 1].specialPoints = character->specialPoints;
            before[snapshotCharacter - 1].experience = character->experience;
        }
    }
    oldMoney = x1_dataMoneyBoxChk();
    X1_OVERLAY_CALL(1, x1_calcResult)((int *)x1_SeisanResult);
    x1_SeisanMg = (SeisanMoneyData *)X1_OVERLAY_CALL(1, x1_monsGainPtrGet)();
    /* Add each reward to the character's snapshot total, clamping at the caps. */
    for (i = 0; i < 3; i++) {
        int characterNo = SeisanRewardCharacter(i);
        withinCap = (unsigned int)(characterNo - 1) < SEISAN_CHARACTER_COUNT;
        if (withinCap) {
            X1_OVERLAY_CALL(1, x1_dataPlChaGet)(characterNo);
            {
                int rewardCharacter = SeisanRewardCharacter(i);
                SeisanHissatuEntry *reward = SeisanRewardRow(i, x1_SeisanResult);
                {
                    rewardTotal = before[rewardCharacter - 1].techPoints + reward->techPoints;
                    if (rewardTotal >= SEISAN_POINTS_MAX + 1)
                        reward->techPoints = reward->techPoints - rewardTotal + SEISAN_POINTS_MAX;
                }
                {
                    int total = before[SeisanRewardCharacter(i) - 1].skillPoints + reward->skillPoints;
                    withinCap = total < SEISAN_POINTS_MAX + 1;
                    if (!withinCap)
                        reward->skillPoints = reward->skillPoints - total + SEISAN_POINTS_MAX;
                }
                {
                    int total = before[SeisanRewardCharacter(i) - 1].specialPoints + reward->specialPoints;
                    withinCap = total < SEISAN_POINTS_MAX + 1;
                    if (!withinCap)
                        reward->specialPoints = reward->specialPoints - total + SEISAN_POINTS_MAX;
                }
                {
                    int total = before[SeisanRewardCharacter(i) - 1].experience + reward->experience;
                    withinCap = total > SEISAN_EXPERIENCE_MAX;
                    if (withinCap)
                        reward->experience = reward->experience - total + SEISAN_EXPERIENCE_MAX;
                }
            }
        }
    }
    rewardTotal = oldMoney + x1_SeisanMg->money;
    if (rewardTotal > SEISAN_MONEY_MAX)
        x1_SeisanMg->money = x1_SeisanMg->money - rewardTotal + SEISAN_MONEY_MAX;
    x1_SeisanCountInit2();
    itemGroups = x1_seisanItemCategoryTable[0];
    {
        int itemIndex;
        /* Build each item code from its id and its category group. */
        for (itemIndex = 0; itemIndex < x1_SeisanMg->itemCount; itemIndex++) {
            int type = x1_SeisanMg->itemTypes[itemIndex];
            if (type != 10)
                itemCodes[itemIndex] = (unsigned short)x1_SeisanMg->itemIds[itemIndex] + (itemGroups.entries[type] << 16);
        }
        /* Count into a matching box entry, or take the first empty slot. */
        for (itemIndex = 0; itemIndex < x1_SeisanMg->itemCount; itemIndex++) {
            entrySlot = 0;
            if (x1_SeisanMg->itemCount > 0) {
                do {
                    if (itemCodes[itemIndex] == x1_SeisanItemBox[entrySlot].itemId) {
                        x1_SeisanItemBox[entrySlot].itemId = itemCodes[itemIndex];
                        x1_SeisanItemBox[entrySlot].count++;
                        break;
                    }
                    entrySlot++;
                } while (entrySlot < x1_SeisanMg->itemCount);
            }
            if (x1_SeisanMg->itemCount == entrySlot) {
                entrySlot = 0;
                if (x1_SeisanMg->itemCount > 0) {
                    SeisanItemEntry *empty = x1_SeisanItemBox;
                    do {
                        if (empty->count == 0) {
                            int itemCode = itemCodes[itemIndex];
                            empty->count = 1;
                            empty->itemId = itemCode;
                            break;
                        }
                        entrySlot++;
                        empty++;
                    } while (entrySlot < x1_SeisanMg->itemCount);
                }
            }
        }
    }
    {
        int partyIndex;
        for (partyIndex = 0; partyIndex < 3; partyIndex++) {
            if (SeisanRewardCharacter(partyIndex) != 0)
                x1_SeisanWork->partySize++;
        }
    }
    /* Copies the last battle picture into the back buffer (main/end_print.c). */
    x1_endPrintDirectFrameCopy(0, x1_sRender.height << 5, x1_sRender.flip_base << 5);
    memset(&background, 0, sizeof(background));
    x1_endBackTexDraw(background);
    x1_MenuLoadInit();
    x1_MenuFontLoad(1, 1);
    x1_WindowTexLoad(0, 0x10001);
    x1_GameResourcePreLoad(x1_GameLoopState.current_event_id);
    x1_MenuWorkEndCheck();
}

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
/* JP: ・
 * EN: . */
SeisanLabelBytes x1_seisanOrdinalPrefixText[1] = {{X1_TEXT_ARRAY(X1_TEXT_MAIN_SEISAN_ORDINAL_PREFIX_TEXT)}};

/* JP: ×
 * EN: X */
SeisanLabelBytes x1_seisanQuantityMarkText[1] = {{X1_TEXT_ARRAY(X1_TEXT_MAIN_SEISAN_QUANTITY_MARK_TEXT)}};

const SeisanItemCategoryTable x1_seisanItemCategoryTable[1] = {{.entries = {1, 3, 4, 5}}};

SeisanControlState *x1_SeisanWork = 0;

XglTaskScheduler *x1_SeisanBgTask = 0;

XglTaskScheduler *x1_SeisanTask = 0;

SeisanResultData *x1_SeisanResult = 0;

/* Remaining small data globals. */
SeisanMoneyData *x1_SeisanMg = 0;

SeisanItemEntry *x1_SeisanItemBox = 0;

SeisanFadeData *x1_SeisanFade = 0;

/* TEXT: cells of the tables of this file that x1_text_mount fills. */
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_POINTER_CELL(msg_number[0], X1_TEXT_MAIN_SEISAN_DIGIT0_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[1], X1_TEXT_MAIN_SEISAN_DIGIT1_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[2], X1_TEXT_MAIN_SEISAN_DIGIT2_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[3], X1_TEXT_MAIN_SEISAN_DIGIT3_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[4], X1_TEXT_MAIN_SEISAN_DIGIT4_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[5], X1_TEXT_MAIN_SEISAN_DIGIT5_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[6], X1_TEXT_MAIN_SEISAN_DIGIT6_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[7], X1_TEXT_MAIN_SEISAN_DIGIT7_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[8], X1_TEXT_MAIN_SEISAN_DIGIT8_TEXT),
    X1_TEXT_POINTER_CELL(msg_number[9], X1_TEXT_MAIN_SEISAN_DIGIT9_TEXT),
    X1_TEXT_POINTER_CELL(msg00_0_0036DAB8[0], X1_TEXT_MAIN_SEISAN_PARTY_TEXT),
    X1_TEXT_POINTER_CELL(msg00_0_0036DAB8[1], X1_TEXT_MAIN_SEISAN_CLEAR_TIME_TEXT),
    X1_TEXT_POINTER_CELL(msg00_0_0036DAB8[2], X1_TEXT_MAIN_SEISAN_MONEY_TEXT),
    X1_TEXT_POINTER_CELL(msg00_1_0036DAC8[0], X1_TEXT_MAIN_SEISAN_NEXT_HINT_TEXT),
    X1_TEXT_POINTER_CELL(msg00_1_0036DAC8[1], X1_TEXT_MAIN_SEISAN_END_HINT_TEXT),
    X1_TEXT_POINTER_CELL(msg00_2_0036DAD0[0], X1_TEXT_MAIN_SEISAN_ITEM_ACQUIRED_TEXT),
    X1_TEXT_POINTER_CELL(msg00_2_0036DAD0[1], X1_TEXT_MAIN_SEISAN_NO_ITEMS_TEXT),
    X1_TEXT_POINTER_CELL(msg00_3_0036DAD8[0], X1_TEXT_MAIN_SEISAN_TOTAL_POINTS_TEXT),
    X1_TEXT_POINTER_CELL(msg00_3_0036DAD8[1], X1_TEXT_MAIN_SEISAN_END_POINTS_TEXT),
    X1_TEXT_POINTER_CELL(msg00_3_0036DAD8[2], X1_TEXT_MAIN_SEISAN_START_POINTS_TEXT),
    X1_TEXT_POINTER_CELL(msg00_3_0036DAD8[3], X1_TEXT_MAIN_SEISAN_LEVEL_UP_TEXT),
    X1_TEXT_POINTER_CELL(msg01_4_0036DAE8[0], X1_TEXT_MAIN_SEISAN_NEW_ATTACK_TEXT),
    X1_TEXT_POINTER_CELL(msg01_4_0036DAE8[1], X1_TEXT_MAIN_SEISAN_NEW_ETHER_TEXT),
    X1_TEXT_ARRAY_CELL(x1_seisanOrdinalPrefixText[0].bytes, X1_TEXT_MAIN_SEISAN_ORDINAL_PREFIX_TEXT),
    X1_TEXT_ARRAY_CELL(x1_seisanQuantityMarkText[0].bytes, X1_TEXT_MAIN_SEISAN_QUANTITY_MARK_TEXT),
};
X1_TEXT_CELLS(x1_text_cells)
