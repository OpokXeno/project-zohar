/* header_harvest: hand-maintained (owner header of main/tu169; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_MENUSTATUSWINDOWS_H
#define INCLUDE_MAIN_MENUSTATUSWINDOWS_H

/* Functions of main/tu169 used by other TUs. */

#include "main/battle_stats.h"
#include "main/fontQueue.h"
#include "main/cameraActor.h"
#include "main/pagedTable.h"
#include "shared.h"

/* Placement of the parts of a status card, 0x2C bytes: offsets from the card position in GS units, the name in
   cells. The character card and the unit card share the box and the portrait and lay out the rest differently. */
typedef struct StatusCardLayout {
    u16 boxX;             /* +0x00 */
    u16 boxY;             /* +0x02 */
    u16 boxWidth;         /* +0x04 */
    u16 boxHeight;        /* +0x06 */
    ScreenPoint portrait; /* +0x08: the glyph of the character or unit */
    union {
        struct {
            ScreenPoint gauge;        /* +0x0C: the level gauge */
            ScreenPoint cursorMark;   /* +0x10: the roster cursor mark or '*' */
            s16 nameCellX;            /* +0x14 */
            s16 nameCellY;            /* +0x16 */
            ScreenPoint levelCaption; /* +0x18: its number sits 0x13 cells to the right */
            ScreenPoint hpCaption;    /* +0x1C: also the caption of the shown stat */
            ScreenPoint epCaption;    /* +0x20 */
            ScreenPoint hpValue;      /* +0x24: hp / maxHp */
            ScreenPoint epValue;      /* +0x28: ep / maxEp, or the shown stat */
        } character;
        struct {
            ScreenPoint cursorMark;      /* +0x0C: the roster cursor mark or '*' */
            s16 nameCellX;               /* +0x10 */
            s16 nameCellY;               /* +0x12 */
            ScreenPoint hpCaption;       /* +0x14 */
            ScreenPoint epCaption;       /* +0x18 */
            ScreenPoint hpValue;         /* +0x1C: hp / maxHp */
            ScreenPoint epValue;         /* +0x20 */
            ScreenPoint linkedGlyphs[2]; /* +0x24: the glyphs of the two linked entries */
        } unit;
    };
} StatusCardLayout;

/* Draws the caption of captionId at cell (x, y): its icon cell, then its message text. */
void x3_iconCaptionDraw(s32 x, s32 y, s32 captionId);
/* Draws the skill points panel of unitId at cell (x, y). */
void x3_skillPointsPanelDraw(s32 x, s32 y, s32 unitId);

/* Draws a centred window at cell (x, y) with a title line and a body line (either may be null). */
void x3_centeredTextWindowDraw(s32 x, s32 y, const char *titleText, const char *bodyText);
/* Draws a fixed-width window centred at cell (x, y) with a centred title and a multi-line body (either may be
   null). */
void x3_multiLineTextWindowDraw(s32 x, s32 y, const char *titleText, const char *bodyText);

/* Draws the help bar at cell (x, y) with text, at least minWidth pixels wide (0: 0x90). */
void x3_helpBarDraw(s32 x, s32 y, const char *text, s32 minWidth);

/* Sets the help bar text that helpBarTextFlush draws. */
void x3_helpBarTextSet(const char *value);
void x3_helpBarTextFlush(void);

/* Draw text in a box at (x, y) width pixels wide. */
void x3_entryTextBoxDrawKeepColour(s32 x, s32 y, char *text, s32 width);
void x3_entryTextBoxTallDrawKeepColour(s32 x, s32 y, char *text, s32 width);

/* Draws the framed entry text of width cells at cell (x, y) in the default text colour. */
void x3_entryTextBoxDraw(s32 x, s32 y, char *text, s32 width);

/* Draws the two help messages of slot of the one-based row at cell (x, y); nothing for slots 2 and up. */
void x3_slotHelpTextDraw(s32 x, s32 y, s32 row, s32 slot);

/* Draws a half-width highlight bar of the font state's colour over the box at (x, y). */
void x3_highlightBarDraw(u16 x, u16 y, u16 width, u16 height);

/* Draws the entry page of table at cell (x, y) plus its text box origin; reveal counts the fade-in steps. */
void x3_pagedTableDrawPage(PagedTable *table, s32 x, s32 y, s32 reveal);

/* Draws the skills carried by accessory (kind 3) or unit skill (kind 7) record entryNumber at cell (x, y). */
void x3_poolEntryListDraw(s32 x, s32 y, s32 skillCarrierKind, s32 entryNumber);

/* Draws the skill-board node list of the row actor points at, at cell (x, y): one line per entry of table. */
void x3_skillBoardNodeListDraw(s32 x, s32 y, CameraActor *actor, PagedTable *table);

/* Draws a row of pageCount page markers ending left of position, selectedPage lit, with label above it (may be
   null). */
void x3_pageTabsDraw(ScreenPoint *position, s32 selectedPage, s32 pageCount, const char *label);
/* Draws a vertical scroll bar inside rect for totalCount items, visibleCount of them visible from scrollIndex. */
void x3_scrollBarDraw(FontRect *rect, s32 totalCount, s32 visibleCount, s32 scrollIndex);

/* Draw a level frame for rect with a bar of level & 0xFF; dimmed != 0 picks the dimmed frame colour. The Fixed variant
   draws the highlight panel at shade 0x80 instead of the level. */
void x3_rectDrawLevelFrame(FontRect *rect, s32 level, s32 dimmed);
void x3_rectDrawLevelFrameFixed(FontRect *rect, s32 level, s32 dimmed);
/* Draws a boxed play time (hours, minutes, seconds) at cell (x, y). */
void x3_playTimeBoxDraw(s32 x, s32 y, u32 totalSeconds);

/* Draw the status card of a character (roster ids 1 to 12) or of a unit (ids 13 to 17) at position;
   rosterEntryStatusCardDraw picks the one that fits entryId. */
void x3_characterStatusCardDraw(ScreenPoint *position, s32 character, s32 layout, s32 highlight, s32 extended);
void x3_unitStatusCardDraw(ScreenPoint *position, s32 unit, s32 layout, s32 highlight);
void x3_rosterEntryStatusCardDraw(ScreenPoint *position, s32 entryId, s32 layout, s32 highlight, s32 extended);
/* Draws the status cards of roster flags & 1 in a column at cell x with the cursor frames of the two tables. */
void x3_rosterCardsDraw(s32 x, s32 flags, PagedTable *primaryTable, PagedTable *secondaryTable);
/* Draws the detail panel of a character at cell (x, y): level, HP, EP, experience and name. */
void x3_characterStatusPanelDraw(s32 x, s32 y, s32 character);
/* Draws the experience panel of a character at cell (x, y): portrait, level, experience points and name. */
void x3_characterExpPanelDraw(s32 x, s32 y, s32 character);
/* Draws the detail panel of character at cell (x, y): portrait, linked members, maximum EP, HP and the name. */
void x3_characterPanelDraw(s32 x, s32 y, s32 character);
/* Draw the stat table of a character at cell (x, y), each value coloured against comparedStats (null: its own
   stats); the short table leaves out the last two rows. */
void x3_statTableDraw(s32 x, s32 y, s32 character, BattleStats *comparedStats);
void x3_statTableShortDraw(s32 x, s32 y, s32 character, BattleStats *comparedStats);
/* Draws the options list of table at cell (x, y): option names and their values; with separateLast the last entry
   is drawn apart below the list. */
void x3_optionListDraw(s32 x, s32 y, PagedTable *table, s32 separateLast);
/* Draws skill-board cell cellIndex of character at position; flags bit 0 spins it, flags 3 takes the row colour. */
void x3_skillBoardCellDraw(ScreenPoint *position, s32 character, s32 cellIndex, s32 flags);
/* Draws the equipment slot row of a character at cell (x, y). */
void x3_equipSlotRowDraw(s32 x, s32 y, s32 character, s32 slot);

/* Draws the box with the caption pairs firstPair and secondPair at cell (x, y). */
void x3_rectDrawCaptionPairBox(s32 x, s32 y, s32 firstPair, s32 secondPair);
/* Draws a labelled number box at cell (cellX, cellY). */
void x3_labelledValueBoxDraw(s32 cellX, s32 cellY, s32 value);
void x3_statusCardShownStatSet(u8 shownStat);
/* Draws the help text of lookupEntryKey in the lookup table of lookupTableId at (context, tag). */
void x3_entryTextBoxDrawByTable(s32 context, s32 tag, s32 lookupTableId, s32 lookupEntryKey);

#endif /* INCLUDE_MAIN_MENUSTATUSWINDOWS_H */
