/*
 * OV10 original TU 8: 0x00a21768..0x00a324b8 (68 functions)
 */
#include "common.h"
#include "cgp.h"
#include "main/xgl_font.h"
#include "main/xgl_sound.h"
#include "main/xgl_2.h"
#include "main/nml_model_set.h"
#include "ov10/card_id.h"
#include "ov10/ccu_038_exec_sub.h"
#include "ov10/card_play_sound1.h"
#include "ov10/card_fread.h"
#include "ov10/card_enemy.h"
#include "ov10/card_deck_chk.h"
#include "ov10/card_disp.h"
#include "x1_card_files.h"
#include "engine/zgs_console_float.h"
#include "x1_original_defect.h"
#include "zohar/zlog.h"
#include "x1_text.h"
#include "ov10/card_show.h"

/*
 * The files of the card game are found by the name they were read under (x1_card_files.h).
 * The original read them to fixed addresses and drew from those: an address inside a file
 * becomes the data of the file plus the offset inside it.
 */
#define CGP_FILE(name) x1_card_file(name)

/* Cards a hand holds at most before one must be discarded. */
#define CGP_HAND_LIMIT 7

/* Layout CGPCheckTeMax gives the hand's card list window. */
#define CGP_HAND_LIST_BASE_COLOR 7
#define CGP_HAND_LIST_CURSOR_COLOR 15
#define CGP_HAND_LIST_X 0x150
#define CGP_HAND_LIST_Y 0x30
#define CGP_HAND_LIST_TEXT_LENGTH 14
#define CGP_HAND_LIST_ROWS 10

/* Phases of a turn: 0..6 belong to side 0 and 7..13 to the other side. */
#define CGP_PHASE_COUNT 14
#define CGP_SIDE1_FIRST_PHASE 7

/* Sound ids CGPNextTurnSub plays. */
#define CGP_SE_NEXT_TURN 0x20001 /* a new turn and the switch to the other side */
#define CGP_SE_NEXT_PHASE 6      /* every other phase change */

/* Error message id CGPDispoSub0 and CGPDisposeSub use for "play points fall short" (CGPSetErrorMess reason 12). */
#define CGP_ERR_NOT_ENOUGH_POINTS 12
#define CGP_ERR_CARDS_TO_PLAY 14 /* "Move Error: There are cards still available to play." */

/* Cards 7, 9 and 10..13 are paired with the card seven ids below them. */
#define CGP_PAIRED_CARD_OFFSET 7

/*
 * Board areas of the cursor, as CGPCursor2Pos reports them in its zone field
 * (the cases that index disposal and battle slots): each side's disposal row
 * and battle row.
 */
#define CGP_AREA_ENEMY_HAND 0
#define CGP_AREA_ENEMY_DISPOSAL 2
#define CGP_AREA_ENEMY_BATTLE 4
#define CGP_AREA_PLAYER_BATTLE 5
#define CGP_AREA_PLAYER_DISPOSAL 6
#define CGP_AREA_PLAYER_HAND 9

/* Frames the interrupt message of a new phase stays up. */
#define CGP_INTERRUPT_MESS_FRAMES 45

/* Text colour of the card game's font strings. */
#define CGP_TEXT_COLOR 0xFFF0

/* Vertical distance between the text lines of one error message. */
#define CGP_ERROR_MESS_LINE_PITCH 24

/* The textures the game screen draws with. CGP_PANEL_TEXTURE is the one texture of the title window models
 * title\window1..8.lex (hand, piles, message window, prompts, card backdrop, phase lamp and turn plate);
 * ov10/card_play_sound1.c loads all three. */
#define CGP_PANEL_TEXTURE CGP_FILE("title\\window.bin")
#define CGP_MAT_FG_TEXTURE CGP_FILE("game\\mat_fg.xtx")
#define CGP_CARD_INFO_TEXTURE CGP_FILE("CardInfo0.bin")

/* Models of the information panel and the phase guide. The turn digits are the layouts o0.lex .. o9.lex,
 * which the original read 0x400 bytes apart. */
#define CGP_TURN_DIGIT_MODEL(n) CGP_FILE(CGPTurnDigitLex[n])
#define CGP_PHASE_LAMP_MODEL CGP_FILE("title\\window7.lex")  /* lit marker drawn over each entry of CPIPhaseMdlLst */
#define CGP_TURN_PLATE_MODEL CGP_FILE("title\\window8.lex")  /* turn counter plate, lit with turnColor */
#define CGP_TURN_NUMBER_MODEL CGP_FILE("game\\tern.lex")     /* turn counter number frame, 0.05 in front of the plate */
#define CGP_INFO_PANEL_SIDE_MODEL CGP_FILE("title\\window6.lex") /* side nameplate, lit 1P or 2P */

/* The message window model. */
#define CGP_ERROR_MESS_MODEL CGP_FILE("title\\window2.lex")

#define CARD_EFFECT_COUNT 64
#define CARD_EFFECT_SE_HIT 0x20008
#define CARD_EFFECT_SE_BURST 0x2000A
#define CARD_EFFECT_ALPHA 0x48                        /* nmlModelSetAlpha argument */
#define CARD_EFFECT_SPRITE_MODEL CGP_FILE("effect\\effect0.lex") /* entry model of an unscaled effect sprite */
#define CARD_EFFECT_SCALED_MODEL CGP_FILE("effect\\effect1.lex") /* entry model after xglMatrixScale */

/* Animation strips: a strip file is a chain of texture sets of one size, frame n at n * frame size. */
#define CARD_EFFECT_SMALL_FRAME 0x1480 /* 41 * 128 */
#define CARD_EFFECT_LARGE_FRAME 0x1D80 /* 59 * 128 */
#define CARD_EFFECT_FRAME(strip, index, size) CGPStripFrame(strip, index, size)
#define CARD_EFFECT_STRIP_TRAVEL_1 "effect\\atac_c.bin"
#define CARD_EFFECT_STRIP_TRAVEL_2 "effect\\atac_d.bin"
#define CARD_EFFECT_STRIP_TRAVEL_3 "effect\\atac_b.bin"
#define CARD_EFFECT_STRIP_TRAVEL_4 "effect\\atac_a.bin"
#define CARD_EFFECT_STRIP_BURST_1 "effect\\zan.bin"
#define CARD_EFFECT_STRIP_BURST_2 "effect\\shot.bin"
#define CARD_EFFECT_STRIP_BURST_3 "effect\\rang.bin"
#define CARD_EFFECT_STRIP_BURST_4 "effect\\misl.bin"
#define CARD_EFFECT_STRIP_FADE "effect\\bom.bin"
#define CARD_EFFECT_STRIP_SWIRL "effect\\flas.bin" /* code 10 */

/* Damage digits: model n of a digit set is the layout <set>n.lex (the original read them 0x400 bytes apart). */
#define CARD_EFFECT_DIGIT_TEXTURE CGP_FILE("CardInfo2.bin")
#define CARD_EFFECT_DIGITS_FIRST CGPDigitLexL /* code 12 while phase is 0 */
#define CARD_EFFECT_DIGITS CGPDigitLexR
#define CARD_EFFECT_DIGIT_MODEL(set, n) CGP_FILE((set)[n])

#define CGP_FLAG_HELD_TRIANGLE 0x80 /* triangle was held when the game started */
/* Steps of the information panel's animation (infoPanelPhase, CardPlayDispInfo): it appears scaled up and shrinks in,
 * waits, slides toward its corner and rests there; the draw fades it in during CGP_INFO_PANEL_ZOOM. */
#define CGP_INFO_PANEL_INIT 0
#define CGP_INFO_PANEL_ZOOM 1
#define CGP_INFO_PANEL_HOLD 2
#define CGP_INFO_PANEL_SLIDE 3
#define CGP_INFO_PANEL_SETTLE 4

#define CGP_EFFECT_COUNT 64 /* counts down to zero */
#define CGP_QUEUE_SLOTS 40

/* Rotation vector the stage starts from. */
#define CGP_ROT_STAGE_START_X (-0.9f)
#define CGP_ROT_STAGE_START_Y (-20.0f)
#define CGP_ROT_STAGE_COOLDOWN 20 /* frames before the stage may rotate again (CGPRotStageSub and CardGameProc) */

/* CardDefinition.kind: a battle card is paid from playPoints[0] and a situation card from playPoints[1]; the
 * situation card is the one CardPlayDesertOperation removes; an event card cannot be played from the hand
 * (error 11) and is the one the hand discard step accepts. */
/* CardLayerStack.flags bit set on a locked battle slot. */
/* Operation card 122 in play on the defending side lowers the attack power. */

/*
 * The cursor of a controller steps over the board zones (CGP_AREA_*), four
 * slots per zone. A card pile can also be walked: cursorMoveStep[0] is the
 * player's discard pile and cursorMoveStep[1] the enemy's.
 */
#define CGP_PILE_BOARD 0  /* the cursor is on the board */
#define CGP_PILE_TOP 1    /* the cursor sits on the pile and shows its top card */
#define CGP_PILE_BROWSE 2 /* the cards of the pile are walked one by one */

/*
 * Cursor slot that stands for a pile: slot 3 of the player's hand zone and slot 0
 * of the enemy's hand zone.
 */
#define CGP_PLAYER_PILE_SLOT 3

/* Highlight of the cursor over a hand. */
#define CGP_HAND_HIGHLIGHT 0.175f

/* Card id bits 8..11 are cleared before the preview draws the card. */
#define CGP_CARD_ID_MASK 0xF0FF

/*
 * Card preview, shown while the preview button is held: the card under the
 * cursor in the middle, the card stacked under it on the right and the card
 * the side is playing on the left. CardDisp's last argument is the display
 * mode: CGP_CARD_MODE_FULL draws the card at full size with its text,
 * CGP_CARD_MODE_ICON a plain card. The two side cards are shown small and
 * enlarged while their zoom button is held (PAD_L1/RIGHT); small
 * they get a frame model, the enlarged ones sit nearer the middle.
 */
#define CGP_CARD_MODE_ICON 0
#define CGP_CARD_MODE_FULL 5
#define CGP_PREVIEW_FULL_Y 0.369f
#define CGP_PREVIEW_FULL_Z 0.5f
#define CGP_PREVIEW_FULL_SCALE 1.1f
#define CGP_PREVIEW_SMALL_Y 0.096f
#define CGP_PREVIEW_SMALL_Z 0.48f
#define CGP_PREVIEW_SMALL_SCALE 0.55f
#define CGP_PREVIEW_SIDE_X 1.904f /* small side cards stand this far from the middle */
#define CGP_PREVIEW_ZOOMED_X 0.9f /* enlarged side cards */
#define CGP_PREVIEW_FRAME_Z 0.29f /* frame model behind a small side card */
#define CGP_PREVIEW_FRAME_TEXTURE CGP_FILE("game\\up_LR.bin")
#define CGP_PREVIEW_FRAME_RIGHT CGP_FILE("game\\up_R.lex")
#define CGP_PREVIEW_FRAME_LEFT CGP_FILE("game\\up_L.lex")

/* Situation cards CGPChkOpePlayable checks the board for before they may be discarded (switch cases 0x8B, 0x8D, 0x8F).
 */

/*
 * While this operation card is in play a dying CARD_ATTR_GNOSIS card goes to
 * the discard (sute) pile instead of the junk pile.
 */

/*
 * A card leaving the board slides to its pile in this many frames: the move
 * record's timer and the divisor of its per-frame step.
 */
#define CGP_PILE_MOVE_FRAMES 10
#define CGP_PILE_MOVE_Z 0.12f  /* height of the sliding card */
#define CGP_SUTE_PILE_X 1.265f /* discard pile position */
#define CGP_SUTE_PILE_Y (-1.81f)

/*
 * Attack types CardChkAttackType reports for the card in play and the battle
 * command an attack runs under (CGPBattleSub attacks only when they agree).
 */
#define CGP_ATTACK_FRONT 1   /* front slots only, at the opposing card */
#define CGP_ATTACK_PIERCE 2  /* also hits the card behind its target */
#define CGP_ATTACK_SUPPORT 3 /* strikes the stack passed as `support` */
#define CGP_ATTACK_DIRECT 4  /* no target card */

#define CGP_STACK_TOP_LAYER 39 /* highest layer searched for the top card */

#define CGP_HAND_FLAG_NO_DAMAGE 0x01 /* CardHand.commandFlags bit 0 */
#define CGP_LIFE_WEAR_LIMIT 64       /* a stacked card below this life wears down */
#define CGP_POWER_MAX 99

#define CGP_SE_ATTACK 0x20004
#define CGP_SE_ATTACK_ALT 0x20009
#define CGP_SE_FRONT_ATTACK 0x20002
#define CGP_SE_FRONT_ATTACK_ALT 0x20005
#define CGP_SE_DIRECT_ATTACK 0x20007
#define CGP_SE_DIRECT_VOLUME 60
#define CGP_SE_DIRECT_PAN 64

/* Steps of CGPDrawFaseProc (command.phaseTimer). */
#define CGP_DRAW_STEP_BEGIN 0
#define CGP_DRAW_STEP_EXCHANGE_OFFER 1
#define CGP_DRAW_STEP_EXCHANGE_PROMPT 2
#define CGP_DRAW_STEP_EXCHANGE 3
#define CGP_DRAW_STEP_EFFECT_BEGIN 10
#define CGP_DRAW_STEP_EFFECT_COUNT 11
#define CGP_DRAW_STEP_EFFECT_PAY 12
#define CGP_DRAW_STEP_EFFECT_WAIT 13
#define CGP_DRAW_STEP_OPE_CURSOR 20
#define CGP_DRAW_STEP_ADD_PROMPT 21
#define CGP_DRAW_STEP_BONUS_COUNT 30
#define CGP_DRAW_STEP_DRAW 31
#define CGP_DRAW_STEP_DRAW_WAIT 32

/* Interrupt message the fase shows on entry. */
#define CGP_DRAW_INTERRUPT_MESS 22
/* Exchanges of the opening hand a side is offered. */
#define CGP_DRAW_EXCHANGES 3
/* Cards drawn for the opening hand. */
#define CGP_DRAW_HAND_SIZE 6
/* Frames the draw step waits after each card. */
#define CGP_DRAW_WAIT_FRAMES 50

/*
 * Error messages (ErrorMessTbl rows) of the fase: 33..35 "Exchange Cards - Is
 * this hand okay? You have 3/2/1 more exchange(s)", 26 "Select Card - Add this
 * card to your hand?" and 36 "Use Card Effect - Executing this card's text".
 */
#define CGP_ERR_EXCHANGE_THREE 33
#define CGP_ERR_EXCHANGE_TWO 34
#define CGP_ERR_EXCHANGE_ONE 35
#define CGP_ERR_ADD_TO_HAND 26

/*
 * Operation card 132 (0x84): its duration is refilled from definitions[132].operationDuration
 * while a card with CARD_ATTR_GNOSIS stands on the board. CGPDrawFaseProc highlights it on the board.
 */

/* Operation slot rows of the cursor (CGP_AREA_* continued). */
#define CGP_AREA_ENEMY_OPERATION 3
#define CGP_AREA_PLAYER_OPERATION 7

/* Whether the card list of the side is drawn upside down: the player's hand when the stage is rotated, the other hand
 * when it is not. */
#define CGP_HAND_FLIPPED(side, work)                                                                                   \
    (((side) != 0 && (work)->rotStageId == 0) || ((side) == 0 && (work)->rotStageId != 0))

/* CGPMoveFaseProc steps (command.phaseTimer). */
#define CGP_MOVE_STEP_PICK 0   /* put the cursor on the first occupied slot */
#define CGP_MOVE_STEP_LIST 1   /* light up the slots a card can be picked from */
#define CGP_MOVE_STEP_SELECT 2 /* confirm the card to move */
#define CGP_MOVE_STEP_TARGET 3 /* confirm the slot to move it to */
#define CGP_MOVE_STEP_DONE 4   /* back to the first step */
#define CGP_MOVE_STEP_END 20   /* nothing left to move: wait one frame */
#define CGP_MOVE_STEP_NEXT_TURN 21

/* Cursor modes CardCursorActive takes. */
#define CGP_CURSOR_SELECTABLE 4
#define CGP_CURSOR_BLOCKED 3 /* a Gnosis card while Hilbert Effect is in play */
#define CGP_CURSOR_PICKED 2  /* the card that was picked up */
#define CGP_CURSOR_TARGET 1  /* a slot it can be moved to */

/* CardSaveData.flags bits that make the side's moves automatic. */
#define CGP_SAVE_FLAG_SIDE0_AUTO 0x08
#define CGP_SAVE_FLAG_SIDE1_AUTO 0x04

#define CGP_ERR_NO_MOVABLE_CARD 6
#define CGP_ERR_NO_CARD_THERE 11 /* hand area chosen */
#define CGP_ERR_MOVE_REFUSED 15

/*
 * Steps of CGPSetFaseProc (command.phaseTimer): the fase in which the side puts hand cards on the
 * board. The hand is sorted first (0), then the cursor picks a card (1). A card that fits is placed by
 * CGPDisposeSub; weapon cards go through the attach steps (2, 3); a card that finds no free slot needs
 * cards discarded first (10..13) or, for the Lv 10 cards, replaces the Lv 1 card seven ids below it (20).
 */
#define CGP_SET_STEP_SORT_HAND 0
#define CGP_SET_STEP_PICK_CARD 1
#define CGP_SET_STEP_ATTACH_LIGHT 2 /* light the cards the picked weapon card can attach to */
#define CGP_SET_STEP_ATTACH_PICK 3
#define CGP_SET_STEP_DISCARD_BEGIN 10
#define CGP_SET_STEP_DISCARD_PICK 11 /* "Cards to be discarded: N" */
#define CGP_SET_STEP_DISCARD_NEXT 12
#define CGP_SET_STEP_PUT_DOWN 13 /* "Where do you want to put it?" */
#define CGP_SET_STEP_PAIRED_SLOT 20

/* CGPDisposeSub's result for a card that finds no free slot. */
#define CGP_DISPOSE_NO_FREE_SLOT 15

#define CGP_CARD_FLAG_RESET 14 /* its layer flag is cleared unless the side has exactly one battle card */

#define CGP_ERR_FLAG_RESET 0x25
#define CGP_ERR_NO_WEAPON_TARGET 2

/* Cursor zones the sorted hand starts on: the zone beside the hand while the hand is empty. */
#define CGP_AREA_PLAYER_NO_HAND 8
#define CGP_AREA_ENEMY_NO_HAND (-1)

/* CardCursorActive mode that lights a slot as selectable. */
#define CGP_CURSOR_LIGHT 1
/* CGCPHandDispSub2/3 mode of the hand while a card is picked. */
#define CGP_HAND_DISP_PICK 5

#define CGP_SET_DISCARD_TEXT_X 143
#define CGP_SET_DISCARD_COUNT_X 363
#define CGP_SET_PUT_DOWN_TEXT_X 160
#define CGP_SET_PROMPT_Y 213
#define CGP_SET_TEXT_COLOR 0xFFF8
#define CGP_ZENKAKU_GLYPH_SIZE 2 /* full-width digit tables hold two bytes per glyph */

/* Prompt panel: model and texture of the card frame, placed 0.91 in front for the discard prompt. */
#define CGP_SET_PROMPT_MODEL CGP_FILE("title\\window5.lex")
#define CGP_SET_PROMPT_SCALE_X 1.5f
#define CGP_SET_PROMPT_Z 0.91f

/* A card put on the board starts its slide at this height and takes ten frames. */
#define CGP_PLACE_START_Z 0.12f
#define CGP_PLACE_FRAMES 10
#define CGP_PLACE_SLIDE_DIVISOR 10.0f

/* CardDefinition.discardRequirements has one byte per requirement. */
#define CGP_REQUIREMENT_COUNT 4

/*
 * Message ids the command steps hand to CGPSetErrorMess / CGPDispErrorMess /
 * CGPDispErrorMessPlus (rows of ErrorMessTbl).
 */
#define CGP_ERR_COMMAND_FAILED 13 /* "Command Error" */

/* Sound CardSetEffect starts with an operation effect. */
#define CGP_SE_COMMAND_EFFECT 0x20008

/* Prompt "Cards to be discarded" of command 131 and its card model. */
#define CGP_DISCARD_PROMPT_X 0x8F
#define CGP_DISCARD_PROMPT_Y 0xD5
#define CGP_DISCARD_PROMPT_COLOR 0xFFF8
#define CGP_DISCARD_PROMPT_MODEL CGP_FILE("title\\window5.lex")
#define CGP_DISCARD_PROMPT_SCALE_X 1.5f

/* Life command 139 takes off the card it targets. */
#define CGP_TARGET_LIFE_LOSS 3

/* Frames Rhine Maiden pays its cost cards for, and Unknown Armament waits before and after its effect. */
#define CGP_COST_REPEAT 4
#define CGP_EFFECT_DELAY 10
#define CGP_EFFECT_HOLD 15

/* Cursor modes CardCursorActive takes for the selectable cards of these commands. */
#define CGP_CURSOR_PICK 1

/*
 * Models and textures of the card game's files: the card backdrop and its texture
 * (CardViewProc draws the same ones) and the cursor frame model that CardMainInit
 * loads from game\\Cur_WakuW.lex, which the prompt reuses as its frame.
 */
#define CGP_CARD_BACKDROP_MODEL CGP_FILE("title\\window3.lex")
#define CGP_ANSWER_FRAME_MODEL CGP_FILE("game\\Cur_WakuW.lex")

#define CGP_ANSWER_PROMPT_X 0x7C
#define CGP_ANSWER_PROMPT_Y 0x82
#define CGP_ANSWER_HINT_X 0x18
#define CGP_ANSWER_HINT_Y 0x127

/*
 * Answer cards are drawn in a row: each one 0.5663 wide in x and 0.02 higher in z than
 * the one before, starting at -1.4193; the right-hand panel is shifted by half a pitch.
 */
#define CGP_ANSWER_CARD_PITCH 0.5663f
#define CGP_ANSWER_CARD_START_X (-1.4193f)
#define CGP_ANSWER_CARD_STEP_Z 0.02f
#define CGP_ANSWER_PANEL_SHIFT 0.28315f
#define CGP_ANSWER_ROW_Y 0.25f
#define CGP_ANSWER_CARD_SCALE 0.35f

/* Placement of the prompt's backdrop and of the card being answered. */
#define CGP_BACKDROP_Z 0.1f
#define CGP_BACKDROP_SCALE_Y 0.75f
#define CGP_MAIN_CARD_X (-1.9785f)
#define CGP_MAIN_CARD_Z 0.01f
#define CGP_MAIN_CARD_SCALE 0.4f

/* Cards in the second row face the other way: a half turn about z. */
#define CGP_HALF_TURN 3.1415927f


/* Steps of CGPCommFaseSub (command.phaseTimer). */
#define CGP_COMM_STEP_JUNK_CHECK 0
#define CGP_COMM_STEP_SORT_HAND 1
#define CGP_COMM_STEP_PICK 2
#define CGP_COMM_STEP_CONFIRM 3
#define CGP_COMM_STEP_OPERATION 4
#define CGP_COMM_STEP_RESTART 5
#define CGP_COMM_STEP_CONDITION 10
#define CGP_COMM_STEP_DISCARD 11
#define CGP_COMM_STEP_OFFER 12
#define CGP_COMM_STEP_SHOW 13
#define CGP_COMM_STEP_PLAY 14
#define CGP_COMM_STEP_AFTER_PLAY 15
#define CGP_COMM_STEP_ADVANCE 20
#define CGP_COMM_STEP_FOE_ANSWER 21
#define CGP_COMM_STEP_OWN_ANSWER 22
#define CGP_COMM_STEP_JUNK_ANSWERS 23
#define CGP_COMM_STEP_ANSWER_NOTE 24
#define CGP_COMM_STEP_FINISH 25
#define CGP_COMM_STEP_END_PHASE 30
#define CGP_COMM_STEP_NEXT_TURN 31
#define CGP_COMM_STEP_ENEMY_REQUEST 40
#define CGP_COMM_STEP_ENEMY_OPERATION 41

/* Messages of CGPCommFaseSub (CGPSetErrorMess / CGPDispErrorMess reasons). */
#define CGP_MESS_JUNK_COUNTED 0x24 /* card 14 takes the junk count */
#define CGP_ERR_NO_PLAYABLE_CARD 30
#define CGP_ERR_NOT_PLAYABLE 17    /* CGPChkPlayable refused the card */
#define CGP_ERR_NOT_DISCARDABLE 18 /* hand card without kind bit 1 */
#define CGP_ERR_SLOT_LOCKED 38     /* battle slot with flag 2 set */
#define CGP_ERR_WRONG_AREA 19
#define CGP_ERR_ANSWERS_DONE 29
#define CGP_MESS_ANSWER_OFFER 22 /* shown to the answering side */
#define CGP_MESS_ANSWER_NOTE 28

#define CGP_PAD_DISMISS 0x00F0 /* any face button closes the answer note */

#define CGP_COMMAND_CARD_Z 0.02f
#define CGP_COMMAND_CARD_SCALE 0.355f
#define CGP_DEGREES_HALF_TURN 180.0f
#define CGP_COMMAND_BACK_MODEL CGP_FILE("game\\Cur_WakuG.lex")

/*
 * CardLayerStack.flags bit CGPBattleAfterEffect sets on an attacking stack; the
 * end phase clears it on every slot of the side.
 */

/*
 * An operation card with a duration below this counts down once per end phase;
 * higher durations never expire.
 */
#define CGP_OPE_PERMANENT_DURATION 64

/* CardSetEffect codes of the attack and damage effects: CardDispEffect plays codes 1-4 as a travelling strip
 * followed by a burst, 21-24 and 31-34 as the variants after one and several destroyed cards, and 11/15/16 as the
 * damage number for the same three cases. */
#define CGP_EFFECT_FRONT_ATTACK 1
#define CGP_EFFECT_PIERCE_ATTACK 2
#define CGP_EFFECT_SUPPORT_ATTACK                                                                                      \
    3 /* CardSetEffect turns code 23 into it; CardDispEffect plays it as the third strip */
#define CGP_EFFECT_DIRECT_ATTACK 4
#define CGP_EFFECT_BURST 5
#define CGP_EFFECT_FRONT_ATTACK_ONE_DESTROYED 21
#define CGP_EFFECT_PIERCE_ATTACK_ONE_DESTROYED 22
#define CGP_EFFECT_DIRECT_ATTACK_ONE_DESTROYED 24
#define CGP_EFFECT_DOUBLE_BURST 25 /* a burst that repeats once, 0.25 further along */
#define CGP_EFFECT_FRONT_ATTACK_MANY_DESTROYED 31
#define CGP_EFFECT_PIERCE_ATTACK_MANY_DESTROYED 32
#define CGP_EFFECT_DIRECT_ATTACK_MANY_DESTROYED 34
#define CGP_EFFECT_SWIRL 10 /* swirl around a card (strip CARD_EFFECT_STRIP_SWIRL) */
#define CGP_EFFECT_DAMAGE 11
#define CGP_EFFECT_NUMBER 12 /* number that rises over a card */
#define CGP_SE_REGEN 0x2000D

/* CardEffect.phase of the attack effects 1-4 (travel, burst, check whether the card was destroyed, fade), of
 * the delayed attack effects 21-24 and 31-34 (travel, hold, burst, check, fade) and of the damage numbers
 * 11 and 14-16 (wait, show). */
#define CGP_EFFECT_PHASE_TRAVEL 0
#define CGP_EFFECT_PHASE_BURST 1
#define CGP_EFFECT_PHASE_CHECK 2
#define CGP_EFFECT_PHASE_FADE 3
#define CGP_EFFECT_PHASE_DELAY 1
#define CGP_EFFECT_PHASE_DELAYED_BURST 2
#define CGP_EFFECT_PHASE_DELAYED_CHECK 3
#define CGP_EFFECT_PHASE_DELAYED_FADE 4
#define CGP_EFFECT_PHASE_WAIT 0
#define CGP_EFFECT_PHASE_SHOW 1

/* CardEffect.phase of CGP_EFFECT_NUMBER: where the number rises (y -1.81 at the bottom, 1.81 at the top) and which
 * digit set it uses. */
#define CGP_NUMBER_BOTTOM 0
#define CGP_NUMBER_TOP 1
#define CGP_EFFECT_NUMBER_TOP                                                                                          \
    13 /* CardSetEffect turns it into CGP_EFFECT_NUMBER with phase 1: the number rises at the top of the screen        \
          (y 1.81) with the second digit set */
#define CGP_EFFECT_DAMAGE_LEFT 14 /* damage-style number whose digits sit left of the position (-0.35, -0.25) */
#define CGP_EFFECT_DAMAGE_ONE_DESTROYED 15
#define CGP_EFFECT_DAMAGE_MANY_DESTROYED 16

/*
 * Steps of CGPBattleFaseProc (command.phaseTimer), the values of its switch on the s16 phaseTimer.
 */
#define CGP_BATTLE_STEP_BEGIN 0   /* check that a battle can take place */
#define CGP_BATTLE_STEP_COMMAND 1 /* queued battle command, then the front attacks */
#define CGP_BATTLE_STEP_END 5     /* nothing (more) to fight: next turn */
#define CGP_BATTLE_STEP_FRONT 10  /* CGP_ATTACK_FRONT attacks, one slot per step */
#define CGP_BATTLE_STEP_FRONT_WAIT 11
#define CGP_BATTLE_STEP_PIERCE 20 /* CGP_ATTACK_PIERCE attacks */
#define CGP_BATTLE_STEP_PIERCE_WAIT 21
#define CGP_BATTLE_STEP_PIERCE_COMMAND 22 /* after the command of a CARD_ID_GARGOYLE card */
#define CGP_BATTLE_STEP_COUNTER 30        /* the foe's counter cards strike back */
#define CGP_BATTLE_STEP_COUNTER_ATTACK 31
#define CGP_BATTLE_STEP_COUNTER_WAIT 32
#define CGP_BATTLE_STEP_SUPPORT_CHARGE 40 /* support cards count down and show their effect */
#define CGP_BATTLE_STEP_SUPPORT 41        /* CGP_ATTACK_SUPPORT attacks on each foe slot */
#define CGP_BATTLE_STEP_SUPPORT_NEXT 42
#define CGP_BATTLE_STEP_SUPPORT_COMMAND 43 /* after the command of a CARD_ID_SIMEON card */
#define CGP_BATTLE_STEP_DIRECT 50          /* CGP_ATTACK_DIRECT attacks */
#define CGP_BATTLE_STEP_DIRECT_WAIT 51
#define CGP_BATTLE_STEP_FINISH 52
#define CGP_BATTLE_STEP_CLOSE 60
#define CGP_BATTLE_STEP_CLOSE_WAIT 61

/* Foe battle cards that strike back during this side's battle. */
/* Operation card in play on either side that stops the battle. */
/* Card whose attack is followed by its queued command. */
/* Support card that plays CARD_COMMAND_GARGOYLE_TRIGGER after its attacks. */
/* A support card's second layer below this life wears down after the attacks. */
#define CGP_SUPPORT_WEAR_LIMIT 80

/* Error messages of the phase. */
#define CGP_ERR_NO_BATTLE 6
#define CGP_ERR_BATTLE_BLOCKED 20
#define CGP_ERR_BATTLE_DONE 21
/* Value shown with CGP_ERR_BATTLE_BLOCKED while command.recoveryApplied is set. */

/* Frames the phase waits after an attack  and after a strong support effect. */
#define CGP_BATTLE_WAIT_FRAMES 30
#define CGP_BATTLE_SUPPORT_WAIT_FRAMES 45
/* Frames of the slide of the command window and of the closing wait. */
#define CGP_BATTLE_SLIDE_FRAMES 10

/* CardSetEffect codes and sound of a charged support card. Power 3 or more shows the strong effect. */
#define CGP_EFFECT_SUPPORT_STRONG 33
#define CGP_EFFECT_SUPPORT 23
#define CGP_SUPPORT_STRONG_POWER 3
#define CGP_SE_SUPPORT 0x20006

/* Interrupt message CGPEndFaseProc shows when the hand is over the limit ("Too many cards in your hand"). */
#define CGP_MESS_HAND_FULL 0x2B
/* Error message of the discard prompt ("Throw away this card?"). */
#define CGP_ERR_DISCARD_CONFIRM 25
/* Frames the hand list stays inert after it opens. */
#define CGP_DISCARD_INPUT_DELAY 25

/* Where the enlarged card of the discard selection is drawn. */
#define CGP_DISCARD_PREVIEW_Y 0.369f
#define CGP_DISCARD_PREVIEW_Z 0.3f

/* Steps of CGPEndFaseProc (command.phaseTimer). */
#define CGP_END_STEP_BEGIN 0
#define CGP_END_STEP_DRAW 1
#define CGP_END_STEP_HAND_CHECK 2
#define CGP_END_STEP_SELECT 3
#define CGP_END_STEP_CONFIRM 4
#define CGP_END_STEP_NEXT_TURN 10

/*
 * The d-pad bits of a pad word on a turned stage: the 0xC000 pair moves down to 0x3000 and the
 * 0x3000 pair up to 0xC000, the low 12 bits stay.
 */
static u16 CGPPadFlip(u16 pad) {
    u16 turned = ((pad & 0xF000) << 2) & 0xC000;

    return (((pad & 0xF000) >> 2) & 0x3000) | turned | (pad & 0x0FFF);
}

/* Situation cards CardGameProc checks on either side. D.S.S.S., Compulsory Sortie and Override Code refuse the end of
 * a turn while the turn's side still has a card to place and a disposal card that is a Gnosis (D.S.S.S.), a Realian
 * (Override Code) or any disposal card (Compulsory Sortie), waiting. Analyze shows the hands. */

/* Buttons that dismiss the error message window. */
#define CGP_PAD_FACE_BUTTONS 0x00F0
/* Button that asks for the phase change. */
#define CGP_PAD_SQUARE 0x0080
/* Start button of either pad, which opens the menu. */
#define CGP_PAD_START 0x0800
/* Button that turns the stage. */
#define CGP_PAD_ROTATE_STAGE 0x0001
/* CardGameWork.flags bit that hides the hands. */
#define CGP_FLAG_HIDE_HANDS 0x80
/* The model the error window of CardGameProc enters after the texture. */
#define CGP_GAME_MESS_MODEL CGP_FILE("title\\window4.lex")
#define PI_F 3.1415927f



/* The placement matrix CardDispEffect starts every effect from. */
typedef struct CardEffectMatrix {
    float m[4][4];
} CardEffectMatrix;


/* Defined in this translation unit, used before its definition. */
extern s32 x1_CGPCursor2Area(CardGameWork *work);

/* Defined here: data that is read before its definition. */
extern char x1_PermMess000Txt[];
extern char x1_PermMess001Txt[];
extern char x1_PermMess002Txt[];
extern char x1_PermMess003Txt[];
extern char x1_PermMess004Txt[];
extern char x1_PermMess005Txt[];
extern char x1_PermMess006Txt[];
extern char x1_PermMess007Txt[];
extern char x1_PermMess008Txt[];
extern char x1_PermMess009Txt[];
extern char x1_PermMess010Txt[];
extern char x1_PermMess011Txt[];
extern char x1_PermMess012Txt[];
extern char x1_PermMess013Txt[];
extern char x1_PermMess014Txt[];
extern const char x1_cgpPrintYamaFormat[];
extern const char x1_cgpPrintCardFormat[];
extern const char x1_cgpPrintNewline[];
extern const char x1_cgpPrintJunkFormat[];
extern const char x1_cgpPrintSuteFormat[];
extern const char x1_cgpMessFontCode[8];
extern const char x1_cgpMessColorCode[8];
extern float *x1_CursorTbl[32];
extern u8 x1_HelpPageList[14];
extern char x1_EMTitle03Txt[24];
extern char x1_EMMess072Txt[32];
extern char x1_EMMess016Txt[32];
extern char x1_EMMess060Txt[32];
extern char x1_EMTitle90Txt[24];
extern char x1_EMMess091Txt[32];
extern char x1_EMMess092Txt[32];
extern char x1_EMMess102Txt[40];
extern char x1_EMTitle95Txt[24];
extern char x1_EMMess018Txt[32];
extern char x1_EMMess084Txt[40];
extern char x1_EMMess902Txt[];
extern char x1_EMMess062Txt[40];
extern char x1_EMMess991Txt[16];
extern char x1_EMMess017Txt[32];
extern char x1_EMMess057Txt[8];
extern char x1_EMTitle93Txt[24];
extern char x1_EMMess078Txt[32];
extern char x1_EMMess900Txt[24];
extern char x1_EMMess103Txt[8];
extern char x1_EMMess001Txt[24];
extern char x1_EMMess070Txt[32];
extern char x1_EMMess020Txt[40];
extern char x1_EMMess014Txt[40];
extern char x1_EMMess012Txt[40];
extern char x1_EMMess000Txt[32];
extern char x1_EMMess052Txt[40];
extern char x1_EMMess013Txt[24];
extern char x1_EMMess074Txt[32];
extern char x1_EMMess110Txt[40];
extern char x1_EMMess073Txt[24];
extern char x1_EMMess111Txt[24];
extern char x1_EMMess094Txt[40];
extern char x1_EMMess054Txt[24];
extern char x1_EMMess077Txt[32];
extern char x1_EMMess063Txt[32];
extern char x1_EMMess061Txt[32];
extern char x1_EMMess010Txt[32];
extern char x1_EMMess040Txt[32];
extern char x1_EMTitle02Txt[24];
extern char x1_EMMess910Txt[24];
extern char x1_EMMess056Txt[32];
extern char x1_EMMess080Txt[24];
extern char x1_EMMess093Txt[32];
extern char x1_EMTitle01Txt[24];
extern char x1_EMMess041Txt[32];
extern char x1_EMTitle00Txt[24];
extern char x1_EMTitle99Txt[24];
extern char x1_EMMess030Txt[32];
extern char x1_EMMess076Txt[8];
extern char x1_EMMess990Txt[16];
extern char x1_EMTitle94Txt[24];
extern char x1_EMMess903Txt[];
extern char x1_EMMess050Txt[32];
extern char x1_EMMess101Txt[8];
extern char x1_EMTitle04Txt[32];
extern char x1_EMMess015Txt[24];
extern char x1_EMTitle92Txt[24];
extern char x1_EMMess071Txt[24];
extern char x1_EMMess090Txt[24];
extern char x1_EMMess901Txt[];
extern char x1_EMMess083Txt[40];
extern char x1_EMMess031Txt[24];
extern char x1_EMMess082Txt[24];
extern char x1_EMMess053Txt[32];
extern char x1_EMTitle91Txt[24];
extern char x1_EMMess055Txt[32];
extern char x1_EMMess051Txt[32];
extern char x1_EMMess019Txt[24];
extern char x1_EMMess100Txt[40];
extern char x1_EMMess075Txt[40];
extern char x1_EMMess011Txt[24];
extern char x1_EMMess081Txt[40];

static char OLMess0000Txt[8];
static char OLMess0010Txt[32];
static char OLMess0011Txt[48];
static char OLMess0020Txt[56];
static char OLMess0030Txt[48];
static char OLMess0040Txt[56];
static char OLMess0041Txt[40];
static char OLMess0042Txt[40];
static char OLMess0050Txt[32];
static char OLMess0060Txt[32];
static char OLMess0061Txt[48];
static char OLMess0070Txt[56];
static char OLMess0080Txt[48];
static char OLMess0090Txt[56];

static const char *const CPISMdlLst[14] = {"game\\dlow.lex", "game\\move.lex", "game\\event.lex", "game\\set.lex", "game\\block.lex", "game\\battle.lex", "game\\adjust.lex", "game\\dlow2.lex", "game\\move2.lex", "game\\event2.lex", "game\\set2.lex", "game\\block2.lex", "game\\battle2.lex", "game\\adjust2.lex"};

static const char *const CPIPhaseMdlLst[14] = {"game\\phase1.lex", "game\\phase2.lex", "game\\phase4.lex", "game\\phase3.lex", "game\\phase5.lex", "game\\phase6.lex", "game\\phase7.lex", "game\\phase1.lex", "game\\phase2.lex", "game\\phase4.lex", "game\\phase3.lex", "game\\phase5.lex", "game\\phase6.lex", "game\\phase7.lex"};

/* The digit layouts: o0..o9 the turn counter, L0..L9 and R0..R9 the two sets of the rising numbers. */
static const char *const CGPTurnDigitLex[10] = {"o0.lex", "o1.lex", "o2.lex", "o3.lex", "o4.lex",
                                                "o5.lex", "o6.lex", "o7.lex", "o8.lex", "o9.lex"};
static const char *const CGPDigitLexL[10] = {"L0.lex", "L1.lex", "L2.lex", "L3.lex", "L4.lex",
                                             "L5.lex", "L6.lex", "L7.lex", "L8.lex", "L9.lex"};
static const char *const CGPDigitLexR[10] = {"R0.lex", "R1.lex", "R2.lex", "R3.lex", "R4.lex",
                                             "R5.lex", "R6.lex", "R7.lex", "R8.lex", "R9.lex"};

/* Enters a model of a card file. A file that is not loaded draws nothing (the original always had them). */
static void CGPEntryCard(void *model) {
    if (model != 0) {
        x1_nmlModelEntryCard(model);
    }
}

static void CGPEntry(void *model) {
    if (model != 0) {
        x1_nmlModelEntry(model);
    }
}

/* Frame index of an effect strip: the texture set index * size bytes into the strip file. */
static char *CGPStripFrame(const char *strip, s32 index, s32 size) {
    char *data = x1_card_file(strip);

    if (data == 0 || index < 0 || (index + 1) * size > x1_card_file_size(strip)) {
        return 0;
    }
    return data + index * size;
}

float x1_Player1Color[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.8f, 0.8f, 1.2f, 1.0f}};

float x1_Player2Color[4][4] = {
    {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, {1.2f, 0.8f, 0.8f, 1.0f}};

char *x1_PermMessTbl[16] = {x1_PermMess000Txt, x1_PermMess001Txt, x1_PermMess002Txt, x1_PermMess003Txt, x1_PermMess004Txt, x1_PermMess005Txt,
                         x1_PermMess006Txt, x1_PermMess007Txt, x1_PermMess008Txt, x1_PermMess009Txt, x1_PermMess010Txt, x1_PermMess011Txt,
                         x1_PermMess012Txt, x1_PermMess013Txt, x1_PermMess014Txt, x1_PermMess000Txt};

char *x1_OLMessTbl[16] = {OLMess0010Txt, OLMess0020Txt, OLMess0040Txt, OLMess0030Txt, OLMess0042Txt, OLMess0050Txt,
                       OLMess0000Txt, OLMess0060Txt, OLMess0070Txt, OLMess0090Txt, OLMess0080Txt, OLMess0041Txt,
                       OLMess0050Txt, OLMess0000Txt, OLMess0011Txt, OLMess0061Txt};

static s16 CGPCPTbl[9] = {0x003F, 0x0040, 0x0041, 0x0083, 0x0085, 0x008B, 0x008D, 0x008E, 0x008F};

unsigned char x1_SampleDeck0[40] = {0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93,
                                 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x04, 0x04,
                                 0x93, 0x93, 0x93, 0x54, 0x93, 0x00, 0x21, 0x32, 0x03, 0x00, 0x21, 0x02};

unsigned char x1_SampleDeck1[40] = {0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93,
                                 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93, 0x93,
                                 0x93, 0x93, 0x93, 0x16, 0x16, 0x1B, 0x1C, 0x1C, 0x1C, 0x1B, 0x17, 0x16};

unsigned char x1_SampleDeck2[40] = {0x13, 0x14, 0x14, 0x14, 0x15, 0x15, 0x15, 0x16, 0x16, 0x16, 0x18, 0x1B, 0x1B, 0x1B,
                                 0x1C, 0x1C, 0x1C, 0x31, 0x31, 0x31, 0x32, 0x32, 0x32, 0x57, 0x57, 0x57, 0x6A, 0x6A,
                                 0x6A, 0x6D, 0x6D, 0x6D, 0x11, 0x81, 0x17, 0x17, 0x17, 0x18, 0x18, 0x18};

unsigned char x1_SampleDeck3[40] = {0x00, 0x00, 0x00, 0x04, 0x04, 0x04, 0x07, 0x07, 0x0F, 0x0F, 0x0F, 0x11, 0x11, 0x11,
                                 0x12, 0x12, 0x1F, 0x1F, 0x1F, 0x21, 0x21, 0x21, 0x24, 0x24, 0x24, 0x27, 0x27, 0x27,
                                 0x2B, 0x2B, 0x2B, 0x2C, 0x2C, 0x2C, 0x2D, 0x2D, 0x2D, 0x56, 0x56, 0x56};

unsigned char x1_SampleDeck4[40] = {0x00, 0x10, 0x10, 0x10, 0x11, 0x11, 0x11, 0x12, 0x12, 0x12, 0x13, 0x13, 0x13, 0x14,
                                 0x14, 0x14, 0x43, 0x43, 0x43, 0x45, 0x45, 0x45, 0x4A, 0x4A, 0x4A, 0x4B, 0x4B, 0x4B,
                                 0x58, 0x58, 0x58, 0x5A, 0x5A, 0x5A, 0x61, 0x61, 0x61, 0x72, 0x72, 0x72};

unsigned char x1_SampleDeck5[40] = {0x00, 0x00, 0x00, 0x02, 0x02, 0x02, 0x0F, 0x0F, 0x0F, 0x12, 0x12, 0x12, 0x13, 0x13,
                                 0x13, 0x14, 0x14, 0x14, 0x15, 0x15, 0x15, 0x16, 0x16, 0x16, 0x1E, 0x1E, 0x1F, 0x1F,
                                 0x24, 0x24, 0x24, 0x32, 0x32, 0x32, 0x33, 0x33, 0x33, 0x7B, 0x7B, 0x7B};

unsigned char x1_SampleDeck6[40] = {0x00, 0x00, 0x04, 0x04, 0x07, 0x0F, 0x0F, 0x14, 0x14, 0x15, 0x16, 0x16, 0x16, 0x1E,
                                 0x1E, 0x1E, 0x1F, 0x1F, 0x20, 0x23, 0x25, 0x27, 0x2C, 0x2C, 0x2C, 0x52, 0x52, 0x52,
                                 0x55, 0x55, 0x56, 0x56, 0x5B, 0x5B, 0x5D, 0x5D, 0x5D, 0x78, 0x7A, 0x7A};

unsigned char x1_SampleDeck7[40] = {0x10, 0x10, 0x10, 0x11, 0x11, 0x11, 0x12, 0x12, 0x12, 0x13, 0x13, 0x13, 0x14, 0x14,
                                 0x14, 0x1F, 0x1F, 0x24, 0x24, 0x24, 0x38, 0x38, 0x38, 0x56, 0x56, 0x56, 0x57, 0x57,
                                 0x57, 0x58, 0x6A, 0x6A, 0x6A, 0x6D, 0x6D, 0x6D, 0x80, 0x80, 0x8C, 0x8C};

unsigned char x1_SampleDeck8[40] = {0x10, 0x10, 0x10, 0x11, 0x11, 0x11, 0x12, 0x12, 0x12, 0x13, 0x13, 0x13, 0x14, 0x14,
                                 0x14, 0x15, 0x15, 0x15, 0x76, 0x76, 0x10, 0x10, 0x10, 0x11, 0x11, 0x11, 0x12, 0x12,
                                 0x12, 0x13, 0x13, 0x13, 0x14, 0x14, 0x14, 0x15, 0x15, 0x15, 0x76, 0x76};

unsigned char x1_SampleDeck9[40] = {0x10, 0x10, 0x10, 0x16, 0x5F, 0x5F, 0x5F, 0x5F, 0x18, 0x18, 0x18, 0x37, 0x37, 0x37,
                                 0x39, 0x39, 0x39, 0x3A, 0x3A, 0x3A, 0x3E, 0x3E, 0x3E, 0x3D, 0x3D, 0x3D, 0x1D, 0x1D,
                                 0x1D, 0x5B, 0x74, 0x74, 0x65, 0x76, 0x18, 0x0C, 0x0D, 0x8B, 0x8B, 0x8B};

unsigned char *x1_EnemyDeckLst[CPU_DECK_COUNT] = {0};

unsigned char *x1_DeckDataLst[CPU_DECK_COUNT] = {0};

unsigned char *x1_DeckGeneLst[CPU_DECK_COUNT] = {0};

unsigned char *x1_EnemyDeckListStr[CPU_DECK_COUNT] = {0};

CpuDeckRecord x1_cpudeck[CPU_DECK_COUNT] = {{0}};

unsigned char x1_CardDat[0x100] = {
    0x3C, 0x1E, 0x3C, 0x37, 0x50, 0x50, 0x41, 0x64, 0x1E, 0x64, 0x64, 0x64, 0x64, 0x64, 0x64, 0x3C, 0x1E, 0x1E, 0x1E,
    0x1E, 0x32, 0x32, 0x4B, 0x14, 0x14, 0x14, 0x14, 0x28, 0x28, 0x0F, 0x50, 0x69, 0x82, 0x4B, 0x6E, 0x64, 0x46, 0x4F,
    0x50, 0x50, 0x50, 0x50, 0x1E, 0x3C, 0x19, 0x32, 0x32, 0x14, 0x0A, 0x1E, 0x28, 0x32, 0x32, 0x32, 0x64, 0x3C, 0x64,
    0x32, 0x32, 0x32, 0x46, 0x46, 0x32, 0x2D, 0x1E, 0x2D, 0x3C, 0x32, 0x46, 0x32, 0x3C, 0x3C, 0x6E, 0x3C, 0x64, 0x5A,
    0x8C, 0x3C, 0x50, 0x32, 0x64, 0x37, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

/*
 * Copies each occupied slot's effect position into the shunt position of the next slot,
 * the disposal board first and then the battle board. CardEnemyMove calls it before the
 * computer opponent moves.
 */
/*
 * The shunt position of the slot after slot i of a board. The original addressed it as the
 * next slot of the array: past the last battle slot that is the first disposal slot, past the
 * last disposal slot the side's lastShuntPosition.
 */
static float *CGPNextShunt(CardPlaySide *side, CardBoardSlot *board, s32 i) {
    if (i + 1 < CARD_BOARD_SLOTS) {
        return board[i + 1].shuntPosition;
    }
    return board == side->battle ? side->disposal[0].shuntPosition : side->lastShuntPosition;
}

/*
 * The first free entry of a side's answer list. On a full list the original wrote one entry
 * past it, which is battle[0].cmdView.playedCard.
 */
static s16 *CGPAnswerFree(CardPlaySide *side) {
    s32 i;

    for (i = 0; i < CARD_ANSWER_COUNT; i++) {
        if (*x1_CardAnswerCard(side, i) < 0) {
            return x1_CardAnswerCard(side, i);
        }
    }
    return &side->battle[0].cmdView.playedCard;
}

void x1_CGPShuntPosSub(CardPlaySide *side) {
    s32 i;

    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        if (side->disposal[i].battle.layers[0].cardId >= 0) {
            CGPNextShunt(side, side->disposal, i)[0] = side->disposal[i].battle.position[0];
            CGPNextShunt(side, side->disposal, i)[1] = side->disposal[i].battle.position[1];
            CGPNextShunt(side, side->disposal, i)[2] = side->disposal[i].battle.position[2];
        }
    }

    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        if (side->battle[i].battle.layers[0].cardId >= 0) {
            CGPNextShunt(side, side->battle, i)[0] = side->battle[i].battle.position[0];
            CGPNextShunt(side, side->battle, i)[1] = side->battle[i].battle.position[1];
            CGPNextShunt(side, side->battle, i)[2] = side->battle[i].battle.position[2];
        }
    }
}

/*
 * Retargets the cards in play after the board shifted: each occupied slot keeps its old
 * destination, takes the shunt position of the next slot as its new position, and steps
 * there over ten frames.
 */
void x1_CGPRecalcPosSub(CardPlaySide *side) {
    CardLayerStack *stack;
    float dest[3];
    s32 i;

    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        stack = &side->disposal[i].battle;
        if (stack->layers[0].cardId >= 0) {
            dest[0] = stack->position[0] + stack->step[0] * stack->moveFrames;
            dest[1] = stack->position[1] + stack->step[1] * stack->moveFrames;
            dest[2] = stack->position[2] + stack->step[2] * stack->moveFrames;
            stack->position[0] = CGPNextShunt(side, side->disposal, i)[0];
            stack->position[1] = CGPNextShunt(side, side->disposal, i)[1];
            stack->position[2] = CGPNextShunt(side, side->disposal, i)[2];
            stack->step[0] = (dest[0] - stack->position[0]) / 10.0f;
            stack->step[1] = (dest[1] - stack->position[1]) / 10.0f;
            stack->step[2] = (dest[2] - stack->position[2]) / 10.0f;
        }
    }
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        stack = &side->battle[i].battle;
        if (stack->layers[0].cardId >= 0) {
            dest[0] = stack->position[0] + stack->step[0] * stack->moveFrames;
            dest[1] = stack->position[1] + stack->step[1] * stack->moveFrames;
            dest[2] = stack->position[2] + stack->step[2] * stack->moveFrames;
            stack->position[0] = CGPNextShunt(side, side->battle, i)[0];
            stack->position[1] = CGPNextShunt(side, side->battle, i)[1];
            stack->position[2] = CGPNextShunt(side, side->battle, i)[2];
            stack->step[0] = (dest[0] - stack->position[0]) / 10.0f;
            stack->step[1] = (dest[1] - stack->position[1]) / 10.0f;
            stack->step[2] = (dest[2] - stack->position[2]) / 10.0f;
        }
    }
}

/*
 * Unknown Armament takes two life off every card on a battle or disposal slot of either side,
 * clamped at zero, and starts effects 5 and 13 on each of those stacks. Effects of the foe's
 * cards are played for the other side.
 */
void x1_CCO143ExecSub(s32 side, CardGameWork *work, CardPlaySide *ownSide, CardPlaySide *foeSide) {
    s32 otherSide;
    s32 i;

    x1_xglSoundEffectNormalID(0x20008, 0);
    otherSide = (side == 0);
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        if (ownSide->battle[i].battle.layers[0].cardId >= 0) {
            ownSide->battle[i].battle.layers[0].life -= 2;
            if (ownSide->battle[i].battle.layers[0].life < 0) {
                ownSide->battle[i].battle.layers[0].life = 0;
            }
            x1_CardSetEffect(side, work, CGP_EFFECT_BURST, 0, 0, ownSide->battle[i].battle.position, 0);
            x1_CardSetEffect(side, work, 13, 2, 0, ownSide->battle[i].battle.position, &ownSide->battle[i].battle);
        }
        if (foeSide->battle[i].battle.layers[0].cardId >= 0) {
            foeSide->battle[i].battle.layers[0].life -= 2;
            if (foeSide->battle[i].battle.layers[0].life < 0) {
                foeSide->battle[i].battle.layers[0].life = 0;
            }
            x1_CardSetEffect(otherSide, work, CGP_EFFECT_BURST, 0, 0, foeSide->battle[i].battle.position, 0);
            x1_CardSetEffect(otherSide, work, 13, 2, 0, foeSide->battle[i].battle.position, &foeSide->battle[i].battle);
        }
    }
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        if (ownSide->disposal[i].battle.layers[0].cardId >= 0) {
            ownSide->disposal[i].battle.layers[0].life -= 2;
            if (ownSide->disposal[i].battle.layers[0].life < 0) {
                ownSide->disposal[i].battle.layers[0].life = 0;
            }
            x1_CardSetEffect(side, work, CGP_EFFECT_BURST, 0, 0, ownSide->disposal[i].battle.position, 0);
            x1_CardSetEffect(side, work, 13, 2, 0, ownSide->disposal[i].battle.position, &ownSide->disposal[i].battle);
        }
        if (foeSide->disposal[i].battle.layers[0].cardId >= 0) {
            foeSide->disposal[i].battle.layers[0].life -= 2;
            if (foeSide->disposal[i].battle.layers[0].life < 0) {
                foeSide->disposal[i].battle.layers[0].life = 0;
            }
            x1_CardSetEffect(otherSide, work, CGP_EFFECT_BURST, 0, 0, foeSide->disposal[i].battle.position, 0);
            x1_CardSetEffect(otherSide, work, 13, 2, 0, foeSide->disposal[i].battle.position,
                          &foeSide->disposal[i].battle);
        }
    }
}

/* Prints a side's deck, ten card ids per line, each row headed by its first index. */
void x1_CGPPrintYama(CardPlaySide *side) {
    s32 col;
    s32 i;

    col = 0;
    for (i = 0; i < 40; i++) {
        if (col == 0) {
            printf(x1_cgpPrintYamaFormat, i);
        }
        col++;
        printf(x1_cgpPrintCardFormat, side->deck[i]);
        if (col == 10) {
            col = 0;
            printf(x1_cgpPrintNewline);
        }
    }
    printf(x1_cgpPrintNewline);
}

/* Prints a side's junk pile, ten card ids per line, each row headed by its first index. */
void x1_CGPPrintJunk(CardPlaySide *side) {
    s32 col;
    s32 i;

    col = 0;
    for (i = 0; i < 40; i++) {
        if (col == 0) {
            printf(x1_cgpPrintJunkFormat, i);
        }
        col++;
        printf(x1_cgpPrintCardFormat, side->junk[i]);
        if (col == 10) {
            col = 0;
            printf(x1_cgpPrintNewline);
        }
    }
    printf(x1_cgpPrintNewline);
}

/* Prints a side's sute pile, ten card ids per line, each row headed by its first index. */
void x1_CGPPrintSute(CardPlaySide *side) {
    s32 col;
    s32 i;

    col = 0;
    for (i = 0; i < 40; i++) {
        if (col == 0) {
            printf(x1_cgpPrintSuteFormat, i);
        }
        col++;
        printf(x1_cgpPrintCardFormat, side->sute[i]);
        if (col == 10) {
            col = 0;
            printf(x1_cgpPrintNewline);
        }
    }
    printf(x1_cgpPrintNewline);
}

void x1_CGPSetMessage(CardGameWork *work, s32 index) {
    work->mess = x1_OLMessTbl[index];
}

void x1_CGPSetInterruptMess(CardGameWork *work, s32 index) {
    work->interruptMess = x1_CardPlayTMessList[index];
}

void x1_CGPSetPermanentMess(CardGameWork *work, s32 index) {
    if (index == 0) {
        work->permanentMess = 0;
        return;
    }
    work->permanentMess = x1_PermMessTbl[index];
}

void x1_CGPSetErrorMess(s32 side, CardGameWork *work, s32 reason) {
    work->errorMessSide = side;
    work->errorMessKind = 1;
    work->errorMessReason = reason;
    work->errorMessValue = -1;
}

void x1_CGPSetErrorMessPlus(s32 side, CardGameWork *work, u8 reason, s16 value) {
    work->errorMessSide = side;
    work->flags |= CGP_FLAG_ERROR_PLUS;
    work->errorMessKind = 3;
    work->errorMessReason = reason;
    work->errorMessValue = value;
}

/*
 * Draws the lines of one ErrorMessTbl row, then the message window model at the given
 * position, scaled 1.35 across and lit for the side that caused the message (a negative
 * side keeps the current light).
 */
void x1_CGPDispErrorMessCore(s32 side, u16 reason, u16 x, u16 y, const float position[4]) {
    float matrix[4][4];
    float scale[4];

    x1_xglFontPrint(x, y, CGP_TEXT_COLOR, x1_cgpMessFontCode);
    x1_xglFontPrint(0, 0, 0, x1_cgpMessColorCode);
    x1_xglFontPrint(x, y, CGP_TEXT_COLOR, x1_ErrorMessTbl[reason][0]);
    if (x1_ErrorMessTbl[reason][1] != 0) {
        x1_xglFontPrint(x, y + 1 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_cgpMessFontCode);
        x1_xglFontPrint(0, 0, 0, x1_cgpMessColorCode);
        x1_xglFontPrint(x, y + 1 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_ErrorMessTbl[reason][1]);
    }
    if (x1_ErrorMessTbl[reason][2] != 0) {
        x1_xglFontPrint(x, y + 2 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_cgpMessFontCode);
        x1_xglFontPrint(0, 0, 0, x1_cgpMessColorCode);
        x1_xglFontPrint(x, y + 2 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_ErrorMessTbl[reason][2]);
    }
    if (x1_ErrorMessTbl[reason][3] != 0) {
        x1_xglFontPrint(x, y + 3 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_cgpMessFontCode);
        x1_xglFontPrint(0, 0, 0, x1_cgpMessColorCode);
        x1_xglFontPrint(x, y + 3 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_ErrorMessTbl[reason][3]);
    }
    if (x1_ErrorMessTbl[reason][4] != 0) {
        x1_xglFontPrint(x, y + 4 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_cgpMessFontCode);
        x1_xglFontPrint(0, 0, 0, x1_cgpMessColorCode);
        x1_xglFontPrint(x, y + 4 * CGP_ERROR_MESS_LINE_PITCH, CGP_TEXT_COLOR, x1_ErrorMessTbl[reason][4]);
    }
    x1_xglMatrixUnit(matrix);
    x1_xglMatrixTrans(matrix, matrix, position);
    scale[0] = 1.35f;
    scale[1] = scale[2] = scale[3] = 1.0f;
    x1_xglMatrixScale(matrix, matrix, scale);
    x1_nmlModelSetPlace(&matrix);
    if (side >= 0) {
        if (side == 0) {
            x1_nmlModelSetLight(&x1_Player1Color, &x1_asDir);
        } else {
            x1_nmlModelSetLight(&x1_Player2Color, &x1_asDir);
        }
    }
    x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
    CGPEntryCard(CGP_ERROR_MESS_MODEL);
}

/* Shows the error message at the right-hand screen position (x 1.1). */
void x1_CGPDispErrorMess3(s32 side, s32 reason) {
    float position[4];

    position[0] = 1.1f;
    position[1] = 0.0f;
    position[2] = 0.5f;
    position[3] = 1.0f;
    x1_CGPDispErrorMessCore(side, reason, 230, 164, position);
}

/*
 * Shows the message of CGPDispErrorMess3 and the card it is about, at 0.8 scale, in the
 * lower left corner of that line. CardDisp's last two arguments are the owned flag (1) and
 * the display mode (5).
 */
void x1_CGPDispErrorMessPlus(s32 side, u16 reason, s32 cardId) {
    float matrix[4][4];
    float vec[4];

    x1_CGPDispErrorMess3(side, reason);
    x1_xglMatrixUnit(matrix);
    vec[0] = -1.5f;
    vec[1] = 0.2f;
    vec[2] = 0.3f;
    vec[3] = 1.0f;
    x1_xglMatrixTrans(matrix, matrix, vec);
    vec[0] = vec[1] = 0.8f;
    vec[2] = 1.0f;
    x1_xglMatrixScale(matrix, matrix, vec);
    x1_CardDisp(&matrix, cardId, 1, 5);
}

/* Shows the error message at the standard position for the side. */
void x1_CGPDispErrorMess(s32 side, s32 reason) {
    float position[4];

    position[0] = 0.0f;
    position[1] = 0.0f;
    position[2] = 0.5f;
    position[3] = 1.0f;
    x1_CGPDispErrorMessCore(side, reason, 124, 164, position);
}

/* Shows the error message at the second fixed position (y 0.48). */
void x1_CGPDispErrorMess2(s32 side, s32 reason) {
    float position[4];

    position[0] = 0.0f;
    position[1] = 0.48f;
    position[2] = 0.5f;
    position[3] = 1.0f;
    x1_CGPDispErrorMessCore(side, reason, 124, 116, position);
}

/*
 * Draws the message line, the error message, the information panel with the turn counter,
 * and the phase guide of the side whose phase is running. Phases 0..6 belong to the player
 * and 7..13 to the opponent; a negative phase means no side is playing.
 */
void x1_CardPlayDispInfo(CardGameWork *workAddress) {
    CardGameWork *work = workAddress;
    float place[4][4];
    float guidePlace[4][4];
    float shadowPos[4];
    float pos[4];
    float guideScale[4];
    float color1P[4][4];
    float color2P[4][4];
    float turnColor[4][4];
    char *text;
    s32 flag;
    void *model;
    s32 area;
    float transparency;
    s32 tens;
    s32 i;

    /* The interrupt and permanent messages replace the base message. */
    text = work->mess;
    if (work->interruptMess != 0) {
        text = work->interruptMess;
    }
    if (work->permanentMess != 0) {
        text = work->permanentMess;
    }

    /* Error message for the side that caused it, or for both sides when that side plays automatically. */
    if (work->errorMessKind != 0) {
        s32 bothSides;

        bothSides = 0;
        if (work->errorMessSide == 0) {
            if (work->flags & CGP_FLAG_SIDE0_AUTO) {
                bothSides = 1;
            }
        } else {
            if (work->flags & CGP_FLAG_SIDE1_AUTO) {
                bothSides = 1;
            }
        }
        if (bothSides == 0) {
            if (work->errorMessKind & CGP_FLAG_ERROR_PLUS) {
                x1_CGPDispErrorMessPlus(work->errorMessSide, work->errorMessReason, work->errorMessValue);
            } else {
                x1_CGPDispErrorMess(work->errorMessSide, work->errorMessReason);
            }
        } else if (work->errorMessKind & CGP_FLAG_ERROR_PLUS) {
            x1_CGPDispErrorMessPlus(-1, work->errorMessReason, work->errorMessValue);
        } else {
            x1_CGPDispErrorMess(-1, work->errorMessReason);
        }
    }

    flag = 1;
    if (work->infoPanelPhase == CGP_INFO_PANEL_ZOOM) {
        flag = work->resultWait < 4;
    }
    switch (work->command.phase) {
    case CARD_PHASE_EVENT:
    case CARD_PHASE_BLOCK:
    case CARD_PHASE_EVENT + CARD_PHASES_PER_SIDE:
    case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
        if ((u32)(work->command.phaseTimer - 20) < 10) {
            flag = 0;
        }
        break;
    }
    if (flag && text != 0) {
        x1_xglFontPrint(2, 2, CGP_TEXT_COLOR, x1_cgpMessFontCode);
        x1_xglFontPrint(0, 0, 0, x1_cgpMessColorCode);
        x1_xglFontPrint(2, 2, CGP_TEXT_COLOR, text);
    }

    /* Outside a turn (phase -1) the original read the word in front of the table. Nothing is drawn then. */
    model = (u16)work->command.phase < CGP_PHASE_COUNT ? CGP_FILE(CPISMdlLst[work->command.phase]) : 0;
    flag = 1;
    if (work->command.phase < CARD_PHASES_PER_SIDE) {
        if (work->command.phase >= 0) {
            flag = 0;
        }
    }
    /* Animation step of the information panel. */
    switch (work->infoPanelPhase) {
    case CGP_INFO_PANEL_INIT:
    default:
        work->infoPanelPos[0] = 0.0f;
        work->infoPanelPos[1] = 0.0f;
        work->infoPanelPos[2] = 0.5f;
        work->infoPanelPos[3] = 1.0f;
        work->infoPanelPosStep[0] = 0.0f;
        work->infoPanelPosStep[1] = 0.0f;
        work->infoPanelPosStep[2] = 0.0f;
        work->infoPanelPosStep[3] = 1.0f;
        work->infoPanelScale[0] = 20.0f;
        work->infoPanelScale[1] = 20.0f;
        work->infoPanelScale[2] = 1.0f;
        work->infoPanelScale[3] = 1.0f;
        work->infoPanelScaleStep[0] = -1.9f;
        work->infoPanelScaleStep[1] = -1.9f;
        work->infoPanelScaleStep[2] = 0.0f;
        work->infoPanelScaleStep[3] = 1.0f;
        work->resultWait = 10;
        work->infoPanelPhase = CGP_INFO_PANEL_ZOOM;
        break;
    case CGP_INFO_PANEL_ZOOM:
        if (work->resultWait <= 0) {
            work->resultWait = 15;
            work->infoPanelPhase++;
        } else {
            work->resultWait--;
            work->infoPanelScale[0] += work->infoPanelScaleStep[0];
            work->infoPanelScale[1] += work->infoPanelScaleStep[1];
            work->infoPanelScale[2] += work->infoPanelScaleStep[2];
            work->infoPanelPos[0] += work->infoPanelPosStep[0];
            work->infoPanelPos[1] += work->infoPanelPosStep[1];
            work->infoPanelPos[2] += work->infoPanelPosStep[2];
        }
        break;
    case CGP_INFO_PANEL_HOLD:
        if (work->resultWait <= 0) {
            work->infoPanelPhase++;
            work->resultWait = 6;
            if (work->command.phase < CARD_PHASES_PER_SIDE) {
                if (work->command.phase >= 0) {
                    work->infoPanelPosStep[0] = -0.25833334f;
                    work->infoPanelPosStep[1] = 0.27166668f;
                } else {
                    work->infoPanelPosStep[0] = 0.25833334f;
                    work->infoPanelPosStep[1] = -0.305f;
                }
            } else {
                work->infoPanelPosStep[0] = 0.25833334f;
                work->infoPanelPosStep[1] = -0.305f;
            }
            work->infoPanelScaleStep[0] = -0.083333336f;
            work->infoPanelPosStep[2] = -0.033333333f;
            work->infoPanelScaleStep[1] = -0.083333336f;
        } else {
            work->resultWait--;
        }
        break;
    case CGP_INFO_PANEL_SLIDE:
        if (work->resultWait <= 0) {
            work->infoPanelPhase++;
        } else {
            work->resultWait--;
            work->infoPanelPos[0] += work->infoPanelPosStep[0];
            work->infoPanelPos[1] += work->infoPanelPosStep[1];
            work->infoPanelPos[2] += work->infoPanelPosStep[2];
            work->infoPanelScale[0] += work->infoPanelScaleStep[0];
            work->infoPanelScale[1] += work->infoPanelScaleStep[1];
            work->infoPanelScale[2] += work->infoPanelScaleStep[2];
        }
        break;
    case CGP_INFO_PANEL_SETTLE:
        if (work->resultWait > 0) {
            work->resultWait--;
            work->infoPanelPos[0] += work->infoPanelPosStep[0];
            work->infoPanelPos[1] += work->infoPanelPosStep[1];
        }
        break;
    }

    if ((work->command.phase == CARD_PHASE_BATTLE || work->command.phase == CARD_PHASE_BATTLE + CARD_PHASES_PER_SIDE) &&
        work->infoPanelPhase >= CGP_INFO_PANEL_SETTLE && (s16)work->command.phaseTimer >= 10) {
        return;
    }
    if (work->command.flowRequest == CARD_FLOW_ENEMY_DECK_OUT) {
        return;
    }
    if (work->command.flowRequest == CARD_FLOW_PLAYER_DECK_OUT) {
        return;
    }
    if (work->command.flowRequest == CARD_FLOW_FINAL_ROUND) {
        return;
    }

    /* Information panel and its shadow, lit for player 1 when flag is 0 and for player 2 otherwise. */
    x1_xglMatrixUnit(place);
    x1_xglMatrixTrans(place, place, work->infoPanelPos);
    x1_xglMatrixScale(place, place, work->infoPanelScale);
    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
    x1_nmlModelSetPlace(&place);
    x1_nmlModelSetTexture(CGP_MAT_FG_TEXTURE);
    if (work->infoPanelPhase == CGP_INFO_PANEL_ZOOM) {
        transparency = 1.0f;
        transparency -= (work->resultWait * 0.3f) / 10.0f;
        x1_nmlModelSetToumei(1);
        x1_nmlModelSetTransparency(transparency);
    }
    CGPEntryCard(model);

    memset(color1P, 0, sizeof(color1P));
    color1P[0][3] = 1.0f;
    color1P[1][3] = 1.0f;
    color1P[2][3] = 1.0f;
    color1P[3][0] = 0.5f;
    color1P[3][1] = 0.5f;
    color1P[3][2] = 1.0f;
    color1P[3][3] = 1.0f;
    memset(color2P, 0, sizeof(color2P));
    color2P[0][3] = 1.0f;
    color2P[1][3] = 1.0f;
    color2P[2][3] = 1.0f;
    color2P[3][0] = 1.0f;
    color2P[3][1] = 0.4f;
    color2P[3][2] = 0.4f;
    color2P[3][3] = 1.0f;
    memset(turnColor, 0, sizeof(turnColor));
    turnColor[0][3] = 1.0f;
    turnColor[1][3] = 1.0f;
    turnColor[2][3] = 1.0f;
    turnColor[3][0] = 1.0f;
    turnColor[3][1] = 0.9f;
    turnColor[3][2] = 0.4f;
    turnColor[3][3] = 1.0f;

    x1_xglMatrixUnit(place);
    shadowPos[0] = work->infoPanelPos[0];
    shadowPos[1] = work->infoPanelPos[1];
    shadowPos[2] = work->infoPanelPos[2] - 0.01f;
    shadowPos[3] = 1.0f;
    x1_xglMatrixTrans(place, place, shadowPos);
    x1_xglMatrixScale(place, place, work->infoPanelScale);
    if (flag == 0) {
        x1_nmlModelSetLight(&color1P, &x1_asDir);
    } else {
        x1_nmlModelSetLight(&color2P, &x1_asDir);
    }
    x1_nmlModelSetPlace(&place);
    x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
    if (work->infoPanelPhase == CGP_INFO_PANEL_ZOOM) {
        transparency = 1.0f;
        transparency -= (work->resultWait * 0.3f) / 10.0f;
        x1_nmlModelSetToumei(1);
        x1_nmlModelSetTransparency(transparency);
    }
    CGPEntry(CGP_INFO_PANEL_SIDE_MODEL);

    /* Turn counter: the plate, then the number frame and the two digit models. */
    pos[0] = 0.0f;
    pos[1] = 1.72f;
    pos[2] = 0.0f;
    pos[3] = 1.0f;
    x1_xglMatrixUnit(place);
    x1_xglMatrixTrans(place, place, pos);
    x1_nmlModelSetLight(&turnColor, &x1_asDir);
    x1_nmlModelSetPlace(&place);
    x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
    CGPEntryCard(CGP_TURN_PLATE_MODEL);

    pos[0] = 0.0f;
    pos[1] = -0.02f;
    pos[2] = 0.05f;
    pos[3] = 1.0f;
    x1_xglMatrixTrans(place, place, pos);
    x1_nmlModelSetPlace(&place);
    x1_nmlModelSetTexture(CGP_MAT_FG_TEXTURE);
    CGPEntryCard(CGP_TURN_NUMBER_MODEL);

    tens = (work->command.turn + 1) / 10;
    /* From turn 100 on the original took the layouts read after o9.lex for the tens; the port draws no tens digit then. */
    if (tens != 0 && tens < 10) {
        model = CGP_TURN_DIGIT_MODEL(tens);
        pos[0] = 0.213f;
        pos[1] = -0.003f;
        pos[2] = 0.0f;
        x1_xglMatrixTrans(guidePlace, place, pos);
        x1_nmlModelSetPlace(&guidePlace);
        x1_nmlModelSetTexture(CGP_CARD_INFO_TEXTURE);
        CGPEntryCard(model);
    }
    model = CGP_TURN_DIGIT_MODEL((work->command.turn + 1) % 10);
    pos[0] = 0.311f;
    pos[1] = -0.003f;
    pos[2] = 0.0f;
    x1_xglMatrixTrans(guidePlace, place, pos);
    x1_nmlModelSetPlace(&guidePlace);
    x1_nmlModelSetTexture(CGP_CARD_INFO_TEXTURE);
    CGPEntryCard(model);

    pos[0] = -2.3f;
    pos[2] = 0.0f;
    pos[3] = 1.0f;
    guideScale[0] = 0.5f;
    guideScale[1] = 0.5f;
    guideScale[2] = 1.0f;
    guideScale[3] = 1.0f;
    if (work->save->flags & CARD_SAVE_HIDE_TURN) {
        return;
    }

    /* Phase guide of the side whose phase is running: one lamp model per phase of that side. */
    if (work->command.phase < CARD_PHASES_PER_SIDE) {
        area = x1_CGPCursor2Area(workAddress);
        pos[1] = 1.53f;
        if (work->rotStageId == 0) {
            if (area == 3 || work->cursorMoveStep[1] != 0) {
                pos[1] = -0.31000006f;
            }
        } else {
            pos[1] = -0.31000006f;
            if (area == 2) {
                pos[1] = 1.53f;
            }
        }
        x1_xglMatrixUnit(place);
        for (i = 0; i < 7; i++) {
            model = CGP_FILE(CPIPhaseMdlLst[i]);
            x1_xglMatrixTrans(guidePlace, place, pos);
            x1_xglMatrixScale(guidePlace, guidePlace, guideScale);
            x1_nmlModelSetPlace(&guidePlace);
            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
            x1_nmlModelSetTexture(CGP_MAT_FG_TEXTURE);
            CGPEntryCard(model);
            x1_xglMatrixTrans(guidePlace, place, pos);
            x1_xglMatrixScale(guidePlace, guidePlace, guideScale);
            if (i == 4) {
                if (work->command.phase == i) {
                    x1_nmlModelSetLight(&x1_CLP2Color, &x1_asDir);
                } else {
                    x1_nmlModelSetLight(&color2P, &x1_asDir);
                }
            } else if (work->command.phase == i) {
                x1_nmlModelSetLight(&x1_CLP1Color, &x1_asDir);
            } else {
                x1_nmlModelSetLight(&color1P, &x1_asDir);
            }
            x1_nmlModelSetPlace(&guidePlace);
            x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
            CGPEntryCard(CGP_PHASE_LAMP_MODEL);
            pos[1] -= 0.23f;
        }
    } else {
        pos[0] = 2.3f;
        area = x1_CGPCursor2Area(workAddress);
        pos[1] = -0.31000006f;
        if (work->rotStageId == 0) {
            if (area == 7 || work->cursorMoveStep[0] != 0) {
                pos[1] = 1.53f;
            }
        } else {
            pos[1] = 1.53f;
            if (area == 6) {
                pos[1] = -0.31000006f;
            }
        }
        x1_xglMatrixUnit(place);
        for (i = 0; i < 7; i++) {
            model = CGP_FILE(CPIPhaseMdlLst[i]);
            x1_xglMatrixTrans(guidePlace, place, pos);
            x1_xglMatrixScale(guidePlace, guidePlace, guideScale);
            x1_nmlModelSetPlace(&guidePlace);
            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
            x1_nmlModelSetTexture(CGP_MAT_FG_TEXTURE);
            CGPEntryCard(model);
            x1_xglMatrixTrans(guidePlace, place, pos);
            x1_xglMatrixScale(guidePlace, guidePlace, guideScale);
            if (i == 4) {
                if (work->command.phase - CARD_PHASES_PER_SIDE == i) {
                    x1_nmlModelSetLight(&x1_CLP1Color, &x1_asDir);
                } else {
                    x1_nmlModelSetLight(&color1P, &x1_asDir);
                }
            } else if (work->command.phase - CARD_PHASES_PER_SIDE == i) {
                x1_nmlModelSetLight(&x1_CLP2Color, &x1_asDir);
            } else {
                x1_nmlModelSetLight(&color2P, &x1_asDir);
            }
            x1_nmlModelSetPlace(&guidePlace);
            x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
            CGPEntryCard(CGP_PHASE_LAMP_MODEL);
            pos[1] -= 0.23f;
        }
    }
}

/*
 * Whether the Square request for the confirm prompt (CARD_FLOW_CONFIRM) is allowed in the
 * current phase. Phases 0, 5, 6, 7, 12 and 13 never allow it and a phase outside 0..13 always
 * does. Phases 1 and 8 refuse it when their flag is set; phases 2, 3, 4, 9, 10 and 11 refuse it
 * then too and also once the phase timer has reached 3.
 */
s32 x1_CGPChkFaseLock(CardGameWork *work) {
    s32 allowed;

    allowed = 1;
    switch (work->command.phase) {
    case CARD_PHASE_DRAW:
    case CARD_PHASE_BATTLE:
    case CARD_PHASE_ADJUST:
    case CARD_PHASE_DRAW + CARD_PHASES_PER_SIDE:
    case CARD_PHASE_BATTLE + CARD_PHASES_PER_SIDE:
    case CARD_PHASE_ADJUST + CARD_PHASES_PER_SIDE: allowed = 0; break;
    case CARD_PHASE_MOVE:
        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
            allowed = 0;
        }
        break;
    case CARD_PHASE_MOVE + CARD_PHASES_PER_SIDE:
        if (work->flags & CGP_FLAG_SIDE1_AUTO) {
            allowed = 0;
        }
        break;
    case CARD_PHASE_EVENT:
    case CARD_PHASE_SET:
    case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
        if ((work->flags & CGP_FLAG_SIDE0_AUTO) || (s16)work->command.phaseTimer >= 3) {
            allowed = 0;
        }
        break;
    case CARD_PHASE_BLOCK:
    case CARD_PHASE_EVENT + CARD_PHASES_PER_SIDE:
    case CARD_PHASE_SET + CARD_PHASES_PER_SIDE:
        if ((work->flags & CGP_FLAG_SIDE1_AUTO) || (s16)work->command.phaseTimer >= 3) {
            allowed = 0;
        }
        break;
    }
    return allowed;
}

/*
 * Registers one effect of the card game in the first free entry of the work's effect table
 * (64 entries; nothing happens when all are busy). position is where the effect starts (NULL
 * leaves the start each code picks), stack the board slot it travels to.
 */
void x1_CardSetEffect(s32 side, CardGameWork *workAddress, u8 code, s8 value, s32 soundId, float *position,
                   CardLayerStack *stack) {
    CardGameWork *work = workAddress;
    CardEffect *effect;
    s32 i;

    effect = 0;
    for (i = 0; i < 64; i++) {
        if (work->effects[i].code == 0) {
            effect = &work->effects[i];
            break;
        }
    }
    if (effect == 0) {
        return;
    }

    effect->side = side;
    effect->timer = 15;
    effect->soundId = soundId;
    effect->phase = 0;
    effect->code = code;
    effect->stack = 0;
    if (position != 0) {
        effect->position[0] = position[0];
        effect->position[1] = position[1];
        effect->position[2] = position[2] + 0.1f;
    }
    effect->scale[0] = effect->scale[1] = effect->scale[2] = 1.0f;
    effect->velocity[0] = effect->velocity[1] = effect->velocity[2] = 0.0f;
    effect->scale[3] = 1.0f;
    effect->velocity[3] = 1.0f;
    effect->position[3] = 1.0f;

    /* Per-code start position, timer, sound and travel velocity. */
    switch (code) {
    case CGP_EFFECT_SWIRL:
        x1_xglSoundEffectNormalID(CGP_SE_REGEN, 0);
        if (position == 0) {
            if (value == 0) {
                effect->position[1] = -1.81f;
            } else {
                effect->position[1] = 1.81f;
            }
            effect->position[2] = 0.1f;
        }
        effect->timer = 30;
        if (stack != 0) {
            effect->stack = stack;
            effect->velocity[0] = (-stack->position[0] - position[0]) / 15.0f;
            effect->velocity[1] = (-stack->position[1] - position[1]) / 15.0f;
        }
        effect->scale[1] = 1.5f;
        effect->scale[0] = 1.5f;
        effect->scale[2] = 1.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        break;
    case CGP_EFFECT_DAMAGE:
        effect->stack = stack;
        effect->position[2] = 0.1f;
        effect->position[0] = 0.0f;
        effect->position[1] = 0.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        if (value != 0) {
            if (value >= 100) {
                value = 99;
            }
            effect->value = value;
            effect->velocity[1] = 0.0053333333f;
        } else {
            effect->code = 0;
        }
        break;
    case CGP_EFFECT_DAMAGE_ONE_DESTROYED:
        effect->timer = 24;
        effect->stack = stack;
        effect->position[2] = 0.1f;
        effect->position[0] = 0.0f;
        effect->position[1] = 0.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        if (value != 0) {
            if (value >= 100) {
                value = 99;
            }
            effect->value = value;
            effect->velocity[1] = 0.0053333333f;
        } else {
            effect->code = 0;
        }
        break;
    case CGP_EFFECT_DAMAGE_MANY_DESTROYED:
        effect->timer = 33;
        effect->stack = stack;
        effect->position[2] = 0.1f;
        effect->position[0] = 0.0f;
        effect->position[1] = 0.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        if (value != 0) {
            if (value >= 100) {
                value = 99;
            }
            effect->value = value;
            effect->velocity[1] = 0.0053333333f;
        } else {
            effect->code = 0;
        }
        break;
    case CGP_EFFECT_NUMBER:
        effect->stack = stack;
        effect->code = CGP_EFFECT_NUMBER;
        effect->position[2] = 0.1f;
        effect->phase = CGP_NUMBER_BOTTOM;
        effect->position[0] = 0.0f;
        effect->position[1] = 0.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        if (value >= 0) {
            if (value == 0) {
                effect->code = 0;
            } else {
                effect->value = value;
                effect->velocity[1] = 0.0053333333f;
            }
        } else {
            effect->value = -value;
            effect->velocity[1] = -0.0033333334f;
        }
        break;
    case CGP_EFFECT_NUMBER_TOP:
        effect->stack = stack;
        effect->phase = CGP_NUMBER_TOP;
        effect->code = CGP_EFFECT_NUMBER;
        effect->position[2] = 0.1f;
        effect->position[0] = 0.0f;
        effect->position[1] = 0.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        if (value >= 0) {
            if (value == 0) {
                effect->code = 0;
            } else {
                effect->value = value;
                effect->velocity[1] = 0.0053333333f;
            }
        } else {
            effect->value = -value;
            effect->velocity[1] = -0.0033333334f;
        }
        break;
    case CGP_EFFECT_DAMAGE_LEFT:
        effect->stack = stack;
        effect->position[2] = 0.1f;
        effect->position[0] = 0.0f;
        effect->position[1] = 0.0f;
        if (value == 0) {
            effect->code = 0;
        } else {
            effect->value = value;
            effect->velocity[1] = 0.0053333333f;
        }
        break;
    case CGP_EFFECT_BURST:
        if (effect->soundId != 0) {
            x1_xglSoundEffectNormalID(effect->soundId, 0);
        }
        if (position == 0) {
            effect->position[1] = 1.81f;
            effect->position[2] = 0.15f;
            effect->position[0] = 0.0f;
        }
        effect->scale[1] = 1.5f;
        effect->scale[0] = 1.5f;
        effect->scale[2] = 1.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        break;
    case CGP_EFFECT_DOUBLE_BURST:
        if (effect->soundId != 0) {
            x1_xglSoundEffectNormalID(effect->soundId, 0);
        }
        if (position == 0) {
            effect->position[1] = 1.81f;
            effect->position[2] = 0.15f;
            effect->position[0] = 0.0f;
        }
        effect->position[0] -= 0.125f;
        effect->position[1] -= 0.125f;
        effect->scale[1] = 1.5f;
        effect->scale[0] = 1.5f;
        effect->scale[2] = 1.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        break;
    default:
        if (effect->soundId != 0) {
            x1_xglSoundEffectNormalID(effect->soundId, 0);
        }
        if (stack != 0) {
            if (code == CGP_EFFECT_SUPPORT) {
                effect->code = CGP_EFFECT_SUPPORT_ATTACK;
                effect->velocity[2] = 0.006666667f;
                effect->velocity[0] = -effect->position[0] / 15.0f;
                effect->velocity[1] = (0.7885f - effect->position[1]) / 15.0f;
            } else if (code == CGP_EFFECT_SUPPORT_STRONG) {
                effect->velocity[2] = 0.006666667f;
                effect->velocity[0] = -effect->position[0] / 15.0f;
                effect->velocity[1] = (0.7885f - effect->position[1]) / 15.0f;
            }
            effect->stack = stack;
            effect->velocity[0] = (-stack->position[0] - position[0]) / 15.0f;
            effect->velocity[1] = (-stack->position[1] - position[1]) / 15.0f;
        } else {
            switch (code) {
            case CGP_EFFECT_PIERCE_ATTACK:
            case CGP_EFFECT_DIRECT_ATTACK:
            case CGP_EFFECT_PIERCE_ATTACK_ONE_DESTROYED:
            case CGP_EFFECT_DIRECT_ATTACK_ONE_DESTROYED:
            case CGP_EFFECT_PIERCE_ATTACK_MANY_DESTROYED:
            case CGP_EFFECT_DIRECT_ATTACK_MANY_DESTROYED:
                effect->velocity[2] = 0.006666667f;
                effect->velocity[0] = -effect->position[0] / 15.0f;
                effect->velocity[1] = (1.81f - effect->position[1]) / 15.0f;
                break;
            case CGP_EFFECT_SUPPORT:
                effect->code = CGP_EFFECT_SUPPORT_ATTACK;
                /* fallthrough */
            case CGP_EFFECT_SUPPORT_STRONG:
                effect->velocity[2] = 0.006666667f;
                effect->velocity[0] = -effect->position[0] / 15.0f;
                effect->velocity[1] = (0.7885f - effect->position[1]) / 15.0f;
                break;
            }
        }
        effect->scale[1] = 1.5f;
        effect->scale[0] = 1.5f;
        effect->scale[2] = 1.0f;
        effect->scale[3] = 1.0f;
        effect->velocity[3] = 1.0f;
        effect->position[3] = 1.0f;
        break;
    }
    work->effectsSet++;
}

/*
 * Resets an effect's transform matrix to identity while preserving its
 * fourth row: CardDispEffect and CardSetEffect keep four color or scale
 * values there, aliased with the row xglMatrixUnit would otherwise clear.
 */
void x1_CDEMatrixSub(float matrix[4][4]) {
    float row3[4];

    row3[0] = matrix[3][0];
    row3[1] = matrix[3][1];
    row3[2] = matrix[3][2];
    row3[3] = matrix[3][3];
    x1_xglMatrixUnit(matrix);
    matrix[3][0] = row3[0];
    matrix[3][1] = row3[1];
    matrix[3][2] = row3[2];
    matrix[3][3] = row3[3];
}

/*
 * Draws and advances the 64 card-game effects of one side. Each effect starts from a fresh
 * copy of the caller's placement matrix.
 */
void x1_CardDispEffect(s32 side, CardGameWork *work, const CardEffectMatrix *matrix) {
    CardEffect *effect;
    s32 i;

    effect = work->effects;
    for (i = 0; i < CARD_EFFECT_COUNT; i++, effect++) {
        CardEffectMatrix local;
        float offset[4];
        CardEffectMatrix quad;
        void *texture;
        void *digitModel;
        s32 digit;

        local = *matrix;

        /* Attack effects 1-4: travelling strip, burst, destroyed check, then fade. */
        switch (effect->code) {
        case CGP_EFFECT_FRONT_ATTACK:
        case CGP_EFFECT_PIERCE_ATTACK:
        case CGP_EFFECT_SUPPORT_ATTACK:
        case CGP_EFFECT_DIRECT_ATTACK:
            if (side != effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_TRAVEL:
                if (effect->timer != 0) {
                    effect->timer--;
                    switch (effect->code) {
                    case CGP_EFFECT_FRONT_ATTACK:
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_TRAVEL_1, 14 - effect->timer, CARD_EFFECT_SMALL_FRAME);
                        break;
                    case CGP_EFFECT_PIERCE_ATTACK:
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_TRAVEL_2, 14 - effect->timer, CARD_EFFECT_SMALL_FRAME);
                        break;
                    case CGP_EFFECT_SUPPORT_ATTACK:
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_TRAVEL_3, 14 - effect->timer, CARD_EFFECT_SMALL_FRAME);
                        break;
                    default:
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_TRAVEL_4, 14 - effect->timer, CARD_EFFECT_SMALL_FRAME);
                        break;
                    }
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    x1_nmlModelSetTexture(texture);
                    x1_nmlModelSetPlace(&local.m);
                    x1_nmlModelSetToumei(1);
                    x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                    CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
                } else {
                    effect->phase = CGP_EFFECT_PHASE_BURST;
                    switch (effect->code) {
                    case CGP_EFFECT_FRONT_ATTACK:
                        effect->timer = 13;
                        x1_xglSoundEffectNormalID(CARD_EFFECT_SE_BURST, 0);
                        break;
                    case CGP_EFFECT_PIERCE_ATTACK:
                        x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                        effect->timer = 16;
                        break;
                    case CGP_EFFECT_SUPPORT_ATTACK:
                        x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                        effect->timer = 11;
                        break;
                    case CGP_EFFECT_DIRECT_ATTACK:
                        x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                        effect->timer = 15;
                        break;
                    }
                }
                break;
            case CGP_EFFECT_PHASE_BURST:
                switch (effect->code) {
                case CGP_EFFECT_FRONT_ATTACK:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_1, 12 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase = CGP_EFFECT_PHASE_CHECK;
                    }
                    break;
                case CGP_EFFECT_PIERCE_ATTACK:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_2, 15 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase = CGP_EFFECT_PHASE_CHECK;
                    }
                    break;
                case CGP_EFFECT_SUPPORT_ATTACK:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_3, 10 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase = CGP_EFFECT_PHASE_CHECK;
                    }
                    break;
                case CGP_EFFECT_DIRECT_ATTACK:
                    if (effect->timer == 0) {
                        effect->code = 0;
                        break;
                    }
                    effect->timer--;
                    texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_4, 14 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    x1_xglMatrixScale(local.m, local.m, effect->scale);
                    x1_nmlModelSetTexture(texture);
                    x1_nmlModelSetPlace(&local.m);
                    x1_nmlModelSetToumei(1);
                    x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                    CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    break;
                }
                break;
            case CGP_EFFECT_PHASE_CHECK:
                if (effect->stack == 0 || effect->stack->layers[0].life > 0) {
                    effect->code = 0;
                } else {
                    effect->phase = CGP_EFFECT_PHASE_FADE;
                    effect->timer = 20;
                }
                break;
            case CGP_EFFECT_PHASE_FADE:
                if (effect->timer == 0) {
                    effect->code = 0;
                    break;
                }
                effect->timer--;
                texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_FADE, 10 - effect->timer / 2, CARD_EFFECT_SMALL_FRAME);
                x1_xglMatrixTrans(local.m, local.m, effect->position);
                x1_CDEMatrixSub(local.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&local.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
                break;
            }
            break;
        /* Delayed attack effects 21-24: travel, hold, burst, destroyed check, then fade. */
        case CGP_EFFECT_FRONT_ATTACK_ONE_DESTROYED:
        case CGP_EFFECT_PIERCE_ATTACK_ONE_DESTROYED:
        case CGP_EFFECT_SUPPORT:
        case CGP_EFFECT_DIRECT_ATTACK_ONE_DESTROYED:
            if (side != effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_TRAVEL:
                if (effect->timer != 0) {
                    effect->timer--;
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                } else {
                    effect->timer = 9;
                    effect->phase++;
                }
                break;
            case CGP_EFFECT_PHASE_DELAY:
                if (effect->timer != 0) {
                    effect->timer--;
                    break;
                }
                effect->phase++;
                switch (effect->code) {
                case CGP_EFFECT_FRONT_ATTACK_ONE_DESTROYED:
                    effect->timer = 13;
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_BURST, 0);
                    break;
                case CGP_EFFECT_PIERCE_ATTACK_ONE_DESTROYED:
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                    effect->timer = 16;
                    break;
                case CGP_EFFECT_SUPPORT:
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                    effect->timer = 11;
                    break;
                case CGP_EFFECT_DIRECT_ATTACK_ONE_DESTROYED:
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                    effect->timer = 15;
                    break;
                }
                break;
            case CGP_EFFECT_PHASE_DELAYED_BURST:
                switch (effect->code) {
                case CGP_EFFECT_FRONT_ATTACK_ONE_DESTROYED:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_1, 12 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase++;
                    }
                    break;
                case CGP_EFFECT_PIERCE_ATTACK_ONE_DESTROYED:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_2, 15 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase++;
                    }
                    break;
                case CGP_EFFECT_SUPPORT:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_3, 10 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase++;
                    }
                    break;
                case CGP_EFFECT_DIRECT_ATTACK_ONE_DESTROYED:
                    if (effect->timer == 0) {
                        effect->code = 0;
                        break;
                    }
                    effect->timer--;
                    texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_4, 14 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    x1_xglMatrixScale(local.m, local.m, effect->scale);
                    x1_nmlModelSetTexture(texture);
                    x1_nmlModelSetPlace(&local.m);
                    x1_nmlModelSetToumei(1);
                    x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                    CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    break;
                }
                break;
            case CGP_EFFECT_PHASE_DELAYED_CHECK:
                if (effect->stack == 0 || effect->stack->layers[0].life > 0) {
                    effect->code = 0;
                } else {
                    effect->timer = 20;
                    effect->phase++;
                }
                break;
            case CGP_EFFECT_PHASE_DELAYED_FADE:
                if (effect->timer == 0) {
                    effect->code = 0;
                    break;
                }
                effect->timer--;
                texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_FADE, 10 - effect->timer / 2, CARD_EFFECT_SMALL_FRAME);
                x1_xglMatrixTrans(local.m, local.m, effect->position);
                x1_CDEMatrixSub(local.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&local.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
                break;
            }
            break;
        /* Delayed attack effects 31-34: the same steps as 21-24. */
        case CGP_EFFECT_FRONT_ATTACK_MANY_DESTROYED:
        case CGP_EFFECT_PIERCE_ATTACK_MANY_DESTROYED:
        case CGP_EFFECT_DIRECT_ATTACK_MANY_DESTROYED:
            if (side != effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_TRAVEL:
                if (effect->timer != 0) {
                    effect->timer--;
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                } else {
                    effect->timer = 18;
                    effect->phase++;
                }
                break;
            case CGP_EFFECT_PHASE_DELAY:
                if (effect->timer != 0) {
                    effect->timer--;
                    break;
                }
                effect->phase++;
                switch (effect->code) {
                case CGP_EFFECT_FRONT_ATTACK_MANY_DESTROYED:
                    effect->timer = 13;
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_BURST, 0);
                    break;
                case CGP_EFFECT_PIERCE_ATTACK_MANY_DESTROYED:
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                    effect->timer = 16;
                    break;
                case CGP_EFFECT_SUPPORT_STRONG:
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                    effect->timer = 11;
                    break;
                case CGP_EFFECT_DIRECT_ATTACK_MANY_DESTROYED:
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                    effect->timer = 15;
                    break;
                }
                break;
            case CGP_EFFECT_PHASE_DELAYED_BURST:
                switch (effect->code) {
                case CGP_EFFECT_FRONT_ATTACK_MANY_DESTROYED:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_1, 12 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase++;
                    }
                    break;
                case CGP_EFFECT_PIERCE_ATTACK_MANY_DESTROYED:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_2, 15 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase++;
                    }
                    break;
                case CGP_EFFECT_SUPPORT_STRONG:
                    if (effect->timer != 0) {
                        effect->timer--;
                        texture =
                            CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_3, 10 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                        x1_xglMatrixTrans(local.m, local.m, effect->position);
                        x1_xglMatrixScale(local.m, local.m, effect->scale);
                        x1_nmlModelSetTexture(texture);
                        x1_nmlModelSetPlace(&local.m);
                        x1_nmlModelSetToumei(1);
                        x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                        CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    } else {
                        effect->phase++;
                    }
                    break;
                case CGP_EFFECT_DIRECT_ATTACK_MANY_DESTROYED:
                    if (effect->timer == 0) {
                        effect->code = 0;
                        break;
                    }
                    effect->timer--;
                    texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_4, 14 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    x1_xglMatrixScale(local.m, local.m, effect->scale);
                    x1_nmlModelSetTexture(texture);
                    x1_nmlModelSetPlace(&local.m);
                    x1_nmlModelSetToumei(1);
                    x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                    CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                    break;
                }
                break;
            case CGP_EFFECT_PHASE_DELAYED_CHECK:
                if (effect->stack == 0 || effect->stack->layers[0].life > 0) {
                    effect->code = 0;
                } else {
                    effect->timer = 20;
                    effect->phase++;
                }
                break;
            case CGP_EFFECT_PHASE_DELAYED_FADE:
                if (effect->timer == 0) {
                    effect->code = 0;
                    break;
                }
                effect->timer--;
                texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_FADE, 10 - effect->timer / 2, CARD_EFFECT_SMALL_FRAME);
                x1_xglMatrixTrans(local.m, local.m, effect->position);
                x1_CDEMatrixSub(local.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&local.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
                break;
            }
            break;
        /* Strong support attack: travel, delay, then the burst repeated at four corners around the target. */
        case CGP_EFFECT_SUPPORT_STRONG:
            if (side != effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_TRAVEL:
                if (effect->timer != 0) {
                    effect->timer--;
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                    texture =
                        CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_TRAVEL_3, 14 - effect->timer, CARD_EFFECT_SMALL_FRAME);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    x1_nmlModelSetTexture(texture);
                    x1_nmlModelSetPlace(&local.m);
                    x1_nmlModelSetToumei(1);
                    x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                    CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
                } else {
                    effect->phase = CGP_EFFECT_PHASE_DELAY;
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                    effect->timer = 11;
                }
                break;
            case CGP_EFFECT_PHASE_DELAY:
                if (effect->timer != 0) {
                    effect->timer--;
                    texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_3, 10 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    x1_xglMatrixScale(local.m, local.m, effect->scale);
                    x1_nmlModelSetTexture(texture);
                    x1_nmlModelSetPlace(&local.m);
                    x1_nmlModelSetToumei(1);
                    x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                    CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                } else {
                    effect->timer = 15;
                    effect->phase = CGP_EFFECT_PHASE_DELAYED_BURST;
                    x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                }
                break;
            case CGP_EFFECT_PHASE_DELAYED_BURST:
                if (effect->timer == 0) {
                    effect->code = 0;
                    break;
                }
                effect->timer--;
                texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_2, 15 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                offset[2] = effect->position[2];
                offset[3] = 1.0f;
                offset[0] = effect->position[0] - 0.54f;
                offset[1] = effect->position[1] + 0.3915f;
                x1_xglMatrixTrans(quad.m, local.m, offset);
                x1_CDEMatrixSub(quad.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&quad.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                offset[0] = effect->position[0] + 0.54f;
                offset[1] = effect->position[1] + 0.3915f;
                x1_xglMatrixTrans(quad.m, local.m, offset);
                x1_CDEMatrixSub(quad.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&quad.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                offset[0] = effect->position[0] - 0.54f;
                offset[1] = effect->position[1] - 0.3915f;
                x1_xglMatrixTrans(quad.m, local.m, offset);
                x1_CDEMatrixSub(quad.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&quad.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                offset[0] = effect->position[0] + 0.54f;
                offset[1] = effect->position[1] - 0.3915f;
                x1_xglMatrixTrans(quad.m, local.m, offset);
                x1_CDEMatrixSub(quad.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&quad.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SCALED_MODEL);
                break;
            }
            break;
        case CGP_EFFECT_BURST:
            if (side != effect->side) {
                break;
            }
            if (effect->timer == 0) {
                effect->code = 0;
                break;
            }
            effect->timer--;
            texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_2, 15 - effect->timer, CARD_EFFECT_LARGE_FRAME);
            x1_xglMatrixTrans(local.m, local.m, effect->position);
            x1_CDEMatrixSub(local.m);
            x1_nmlModelSetTexture(texture);
            x1_nmlModelSetPlace(&local.m);
            x1_nmlModelSetToumei(1);
            x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
            CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
            break;
        case CGP_EFFECT_DOUBLE_BURST:
            if (side != effect->side) {
                break;
            }
            if (effect->timer != 0) {
                effect->timer--;
                texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_BURST_2, 15 - effect->timer, CARD_EFFECT_LARGE_FRAME);
                x1_xglMatrixTrans(local.m, local.m, effect->position);
                x1_CDEMatrixSub(local.m);
                x1_nmlModelSetTexture(texture);
                x1_nmlModelSetPlace(&local.m);
                x1_nmlModelSetToumei(1);
                x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
                CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
            } else if (effect->phase != 0) {
                effect->code = 0;
            } else {
                effect->phase++;
                effect->timer = 15;
                x1_xglSoundEffectNormalID(CARD_EFFECT_SE_HIT, 0);
                effect->position[0] += 0.25f;
                effect->position[1] += 0.25f;
            }
            break;
        case CGP_EFFECT_SWIRL:
            if (side != effect->side) {
                break;
            }
            if (effect->timer == 0) {
                effect->code = 0;
                break;
            }
            effect->timer--;
            texture = CARD_EFFECT_FRAME(CARD_EFFECT_STRIP_SWIRL, 29 - effect->timer, CARD_EFFECT_SMALL_FRAME);
            x1_xglMatrixTrans(local.m, local.m, effect->position);
            x1_CDEMatrixSub(local.m);
            x1_nmlModelSetTexture(texture);
            x1_xglMatrixScale(local.m, local.m, effect->scale);
            x1_nmlModelSetPlace(&local.m);
            x1_nmlModelSetToumei(1);
            x1_nmlModelSetAlpha(CARD_EFFECT_ALPHA);
            CGPEntryCard(CARD_EFFECT_SPRITE_MODEL);
            break;
        /* Damage digits, drawn for the side other than the effect's own: wait, then show the value. */
        case CGP_EFFECT_DAMAGE:
            if (side == effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_WAIT:
                if (effect->timer != 0) {
                    effect->timer--;
                } else {
                    effect->phase = CGP_EFFECT_PHASE_SHOW;
                    effect->timer = 15;
                }
                break;
            case CGP_EFFECT_PHASE_SHOW:
                if (effect->timer != 0) {
                    effect->timer--;
                    offset[3] = 1.0f;
                    if (effect->stack != 0) {
                        offset[0] = effect->stack->position[0];
                        offset[1] = effect->stack->position[1];
                        offset[2] = effect->stack->position[2];
                    } else {
                        offset[0] = 0.0f;
                        offset[1] = -1.81f;
                        offset[2] = 0.0f;
                    }
                    x1_xglMatrixTrans(local.m, local.m, offset);
                    x1_CDEMatrixSub(local.m);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    offset[0] = 0.15f;
                    offset[1] = 0.0f;
                    offset[2] = 0.1f;
                    offset[3] = 1.0f;
                    digit = effect->value / 10;
                    if (digit != 0) {
                        x1_xglMatrixTrans(quad.m, local.m, offset);
                        digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                        x1_nmlModelSetPlace(&quad.m);
                        x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                        x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        CGPEntryCard(digitModel);
                    }
                    offset[0] = 0.25f;
                    digit = effect->value % 10;
                    digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                    x1_xglMatrixTrans(quad.m, local.m, offset);
                    x1_nmlModelSetPlace(&quad.m);
                    x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                    CGPEntryCard(digitModel);
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                } else {
                    effect->code = 0;
                }
                break;
            }
            break;
        case CGP_EFFECT_DAMAGE_ONE_DESTROYED:
            if (side == effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_WAIT:
                if (effect->timer != 0) {
                    effect->timer--;
                } else {
                    effect->phase = CGP_EFFECT_PHASE_SHOW;
                    effect->timer = 15;
                }
                break;
            case CGP_EFFECT_PHASE_SHOW:
                if (effect->timer != 0) {
                    effect->timer--;
                    offset[3] = 1.0f;
                    if (effect->stack != 0) {
                        offset[0] = effect->stack->position[0];
                        offset[1] = effect->stack->position[1];
                        offset[2] = effect->stack->position[2];
                    } else {
                        offset[0] = 0.0f;
                        offset[1] = -1.81f;
                        offset[2] = 0.0f;
                    }
                    x1_xglMatrixTrans(local.m, local.m, offset);
                    x1_CDEMatrixSub(local.m);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    offset[0] = 0.15f;
                    offset[1] = 0.0f;
                    offset[2] = 0.1f;
                    offset[3] = 1.0f;
                    digit = effect->value / 10;
                    if (digit != 0) {
                        x1_xglMatrixTrans(quad.m, local.m, offset);
                        digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                        x1_nmlModelSetPlace(&quad.m);
                        x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                        x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        CGPEntryCard(digitModel);
                    }
                    offset[0] = 0.25f;
                    digit = effect->value % 10;
                    digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                    x1_xglMatrixTrans(quad.m, local.m, offset);
                    x1_nmlModelSetPlace(&quad.m);
                    x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                    CGPEntryCard(digitModel);
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                } else {
                    effect->code = 0;
                }
                break;
            }
            break;
        /* Number effect: digits at the stack or at the bottom or top of the screen. */
        case CGP_EFFECT_NUMBER:
            if (side != effect->side) {
                break;
            }
            if (effect->timer == 0) {
                effect->code = 0;
                break;
            }
            effect->timer--;
            offset[3] = 1.0f;
            if (effect->stack != 0) {
                offset[0] = effect->stack->position[0];
                offset[1] = effect->stack->position[1];
                offset[2] = effect->stack->position[2];
            } else {
                if (effect->phase == CGP_NUMBER_BOTTOM) {
                    offset[1] = -1.81f;
                } else {
                    offset[1] = 1.81f;
                }
                offset[0] = 0.0f;
                offset[2] = 0.0f;
            }
            x1_xglMatrixTrans(local.m, local.m, offset);
            x1_CDEMatrixSub(local.m);
            x1_xglMatrixTrans(local.m, local.m, effect->position);
            offset[0] = 0.15f;
            offset[1] = 0.0f;
            offset[2] = 0.1f;
            digit = effect->value / 10;
            if (digit != 0) {
                x1_xglMatrixTrans(quad.m, local.m, offset);
                if (effect->phase == CGP_NUMBER_BOTTOM) {
                    digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS_FIRST, digit);
                } else {
                    digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                }
                x1_nmlModelSetPlace(&quad.m);
                x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                CGPEntryCard(digitModel);
            }
            offset[0] = 0.25f;
            digit = effect->value % 10;
            if (effect->phase == CGP_NUMBER_BOTTOM) {
                digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS_FIRST, digit);
            } else {
                digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
            }
            x1_xglMatrixTrans(quad.m, local.m, offset);
            x1_nmlModelSetPlace(&quad.m);
            x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
            x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
            CGPEntryCard(digitModel);
            effect->position[0] += effect->velocity[0];
            effect->position[1] += effect->velocity[1];
            effect->position[2] += effect->velocity[2];
            break;
        case CGP_EFFECT_DAMAGE_LEFT:
            if (side == effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_WAIT:
                if (effect->timer != 0) {
                    effect->timer--;
                } else {
                    effect->phase = CGP_EFFECT_PHASE_SHOW;
                    effect->timer = 15;
                }
                break;
            case CGP_EFFECT_PHASE_SHOW:
                if (effect->timer != 0) {
                    effect->timer--;
                    offset[3] = 1.0f;
                    if (effect->stack != 0) {
                        offset[0] = effect->stack->position[0];
                        offset[1] = effect->stack->position[1];
                        offset[2] = effect->stack->position[2];
                    } else {
                        offset[0] = 0.0f;
                        offset[1] = -1.81f;
                        offset[2] = 0.0f;
                    }
                    x1_xglMatrixTrans(local.m, local.m, offset);
                    x1_CDEMatrixSub(local.m);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    offset[0] = -0.35f;
                    offset[1] = 0.0f;
                    offset[2] = 0.1f;
                    offset[3] = 1.0f;
                    digit = effect->value / 10;
                    if (digit != 0) {
                        x1_xglMatrixTrans(quad.m, local.m, offset);
                        digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                        x1_nmlModelSetPlace(&quad.m);
                        x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                        x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        CGPEntryCard(digitModel);
                    }
                    offset[0] = -0.25f;
                    digit = effect->value % 10;
                    digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                    x1_xglMatrixTrans(quad.m, local.m, offset);
                    x1_nmlModelSetPlace(&quad.m);
                    x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                    CGPEntryCard(digitModel);
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                } else {
                    effect->code = 0;
                }
                break;
            }
            break;
        case CGP_EFFECT_DAMAGE_MANY_DESTROYED:
            if (side == effect->side) {
                break;
            }
            switch (effect->phase) {
            case CGP_EFFECT_PHASE_WAIT:
                if (effect->timer != 0) {
                    effect->timer--;
                } else {
                    effect->phase = CGP_EFFECT_PHASE_SHOW;
                    effect->timer = 15;
                }
                break;
            case CGP_EFFECT_PHASE_SHOW:
                if (effect->timer != 0) {
                    effect->timer--;
                    offset[3] = 1.0f;
                    if (effect->stack != 0) {
                        offset[0] = effect->stack->position[0];
                        offset[1] = effect->stack->position[1];
                        offset[2] = effect->stack->position[2];
                    } else {
                        offset[0] = 0.0f;
                        offset[1] = -1.81f;
                        offset[2] = 0.0f;
                    }
                    x1_xglMatrixTrans(local.m, local.m, offset);
                    x1_CDEMatrixSub(local.m);
                    x1_xglMatrixTrans(local.m, local.m, effect->position);
                    offset[0] = 0.15f;
                    offset[1] = 0.0f;
                    offset[2] = 0.1f;
                    offset[3] = 1.0f;
                    digit = effect->value / 10;
                    if (digit != 0) {
                        x1_xglMatrixTrans(quad.m, local.m, offset);
                        digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                        x1_nmlModelSetPlace(&quad.m);
                        x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                        x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                        CGPEntryCard(digitModel);
                    }
                    offset[0] = 0.25f;
                    digit = effect->value % 10;
                    digitModel = CARD_EFFECT_DIGIT_MODEL(CARD_EFFECT_DIGITS, digit);
                    x1_xglMatrixTrans(quad.m, local.m, offset);
                    x1_nmlModelSetPlace(&quad.m);
                    x1_nmlModelSetTexture(CARD_EFFECT_DIGIT_TEXTURE);
                    x1_nmlModelSetLight(&x1_asColor, &x1_asDir);
                    CGPEntryCard(digitModel);
                    effect->position[0] += effect->velocity[0];
                    effect->position[1] += effect->velocity[1];
                    effect->position[2] += effect->velocity[2];
                } else {
                    effect->code = 0;
                }
                break;
            }
            break;
        }
    }
}

/*
 * Opens a card list window on the cards of a hand that has reached the hand limit. Returns
 * -1 once the window is laid out and 0 when the hand is below the limit.
 */
s32 x1_CGPCheckTeMax(CardListWindow *list, CardHand *hand) {
    s32 count;
    s32 i;

    count = x1_CardPlayHandCnt(hand);
    if (count >= CGP_HAND_LIMIT) {
        list->baseColor = CGP_HAND_LIST_BASE_COLOR;
        list->cursorColor = CGP_HAND_LIST_CURSOR_COLOR;
        list->x = CGP_HAND_LIST_X;
        list->y = CGP_HAND_LIST_Y;
        list->textLength = CGP_HAND_LIST_TEXT_LENGTH;
        list->rows = CGP_HAND_LIST_ROWS;
        list->active = 0;
        list->x1_cursor = 0;
        list->top = 0;
        list->count = count;
        for (i = 0; i < count; i++) {
            list->entries[i].cardId = hand->cards[i];
        }
        return -1;
    }
    return 0;
}

/*
 * Finishes a played command: takes the card from hand slot index (when index is not -1), pays
 * its reserve cost and puts the card on the junk pile.
 */
void x1_CGPCommFinishSub(CardGameWork *work, CardPlaySide *side, s32 index) {
    s32 cost;
    s32 j;
    s32 junkCnt;

    if (index >= 0) {
        side->battle[0].cmdView.playedCard = side->hand.cards[index];
        side->hand.cards[index] = -1;
        x1_CardPlayCleanHand(&side->hand);
    }

    cost = work->definitions[side->battle[0].cmdView.playedCard].reserveCost;
    for (j = 0; j < cost; j++) {
        x1_CardPlayCostCard(side);
    }

    junkCnt = x1_CardPlayJunkCnt(side);
    side->junk[junkCnt] = side->battle[0].cmdView.playedCard;
    side->battle[0].cmdView.playedCard = -1;
}

/*
 * Original bug, reproduced: effect\atac_a.bin (0x13380 bytes) was read to 0x01A01000 and
 * effect\atac_b.bin right after it to 0x01A14000, 0x380 bytes before the end of the first file.
 * The second read overwrote the end of the palette of the last atac_a frame, which the direct
 * attack effect shows. Each file has its own allocation here, so the overwritten bytes are
 * copied. x1_card_set_atac_overlap(0) turns it off.
 */
#define CGP_ATAC_A_SIZE 0x13380
#define CGP_ATAC_OVERLAP_OFFSET 0x13000 /* where atac_b began inside atac_a */
static void CGPAtacOverlap(void) {
    char *first = x1_card_file("effect\\atac_a.bin");
    char *second = x1_card_file("effect\\atac_b.bin");

    if (first == 0 || second == 0 || !x1_card_atac_overlap()) {
        return;
    }
    if (x1_card_file_size("effect\\atac_a.bin") < CGP_ATAC_A_SIZE ||
        x1_card_file_size("effect\\atac_b.bin") < CGP_ATAC_A_SIZE - CGP_ATAC_OVERLAP_OFFSET) {
        return;
    }
    X1_ORIGINAL_DEFECT(C1, "atac_b.bin overwrites the end of atac_a.bin");
    memcpy(first + CGP_ATAC_OVERLAP_OFFSET, second, CGP_ATAC_A_SIZE - CGP_ATAC_OVERLAP_OFFSET);
}

/*
 * Starts a card game: clears the game flags, the command control, the messages,
 * the effect table and both command queues, resets the cursor and the stage
 * models, then reads the game's model, texture and effect files.
 */
void x1_CardGameInit(CardGameWork *work) {
    s32 i;
    s32 shown;

    /* Game flags, command control and messages. */
    work->flags = 0;
    if (work->command.input[0].held & PAD_TRIANGLE) {
        work->flags = CGP_FLAG_HELD_TRIANGLE;
    }
    work->command.interruptMessId = 1;
    work->command.interruptMessTimer = CGP_INTERRUPT_MESS_FRAMES;
    work->command.turn = 0;
    work->command.phase = 0;
    work->command.phaseTimer = 0;
    work->command.step = 0;
    work->command.flowRequest = 0;
    work->command.turnCountdown = 0;
    work->command.recoveryApplied = 0;
    work->command.commandIndex = 0;
    work->command.exitMenuItem = 0;
    work->aiStep = 0;
    work->command.aiPhase = 0;
    work->errorMessSide = 0;
    work->errorMessKind = 0;
    work->infoPanelPhase = CGP_INFO_PANEL_INIT;
    work->resultWait = 0;
    work->errorMessReason = 0;
    work->mess = 0;
    work->interruptMess = 0;
    work->permanentMess = 0;
    work->cursorMoveStep[0] = 0;
    work->cursorMoveStep[1] = 0;
    work->effectsActive = 0;
    work->effectsSet = 0;
    work->helpTopic = CARD_HELP_PAGE_DRAW_PHASE;
    work->errorMessValue = -1;
    for (i = 0; i < CGP_EFFECT_COUNT; i++) {
        work->effects[i].side = 0;
        work->effects[i].code = 0;
        work->effects[i].phase = 0;
        work->effects[i].timer = 0;
    }
    /* Both command queues: a free mark in the first word of every entry, no command in the second. */
    for (i = 0; i < CGP_QUEUE_SLOTS; i++) {
        work->commandQueue[0][i][0] = -1;
        work->commandQueue[0][i][1] = 0;
        work->commandQueue[1][i][0] = -1;
        work->commandQueue[1][i][1] = 0;
    }
    /* Cursor, stage models and rotation. */
    x1_CardCursorPassive(&work->x1_cursor);
    x1_CGPSetMessage(work, 0);
    work->command.slideDirection = 0;
    work->rotStageVector[1] = CGP_ROT_STAGE_START_Y;
    work->rotStageVector[0] = CGP_ROT_STAGE_START_X;
    for (i = 15; i >= 0; i--) {
        work->models[i].visible = 0;
    }
    /* models 4..7 and 15 are drawn from the start, together with the rotating stage */
    shown = 1;
    work->models[4].visible = shown;
    work->models[5].visible = shown;
    work->models[6].visible = shown;
    work->models[7].visible = shown;
    work->models[15].visible = shown;
    work->rotStageActive = shown;
    work->rotStageCooldown = 0;
    work->rotStageFlag = 0;
    work->rotStageId = 0;
    work->rotStageVector[1] = CGP_ROT_STAGE_START_Y;
    work->rotStageVector[2] = 0.0f;
    work->rotStageVector[0] = CGP_ROT_STAGE_START_X;
    /* Model, texture and effect files of the card game. */
    x1_CardFread(0, "game\\E_L.lex");
    x1_CardFread(0, "game\\E_S.lex");
    x1_CardFread(0, "game\\down_L.lex");
    x1_CardFread(0, "game\\down_s.lex");
    x1_CardFread(0, "game\\on.lex");
    x1_CardFread(0, "game\\off.lex");
    x1_CardFread(0, "game\\NewYama.lex");
    x1_CardFread(0, "game\\Ptern.lex");
    x1_CardFread(0, "game\\Etern.lex");
    x1_CardFread(0, "game\\P1tern.lex");
    x1_CardFread(0, "game\\P2tern.lex");
    x1_CardFread(0, "game\\Pwin.lex");
    x1_CardFread(0, "game\\Ewin.lex");
    x1_CardFread(0, "game\\P1win.lex");
    x1_CardFread(0, "game\\P2win.lex");
    x1_CardFread(0, "game\\dlow.lex");
    x1_CardFread(0, "game\\move.lex");
    x1_CardFread(0, "game\\set.lex");
    x1_CardFread(0, "game\\event.lex");
    x1_CardFread(0, "game\\battle.lex");
    x1_CardFread(0, "game\\adjust.lex");
    x1_CardFread(0, "game\\block.lex");
    x1_CardFread(0, "game\\NewYama1P.lex");
    x1_CardFread(0, "game\\NewYama2P.lex");
    x1_CardFread(0, "game\\HPbar.lex");
    x1_CardFread(0, "game\\dlow2.lex");
    x1_CardFread(0, "game\\move2.lex");
    x1_CardFread(0, "game\\set2.lex");
    x1_CardFread(0, "game\\event2.lex");
    x1_CardFread(0, "game\\battle2.lex");
    x1_CardFread(0, "game\\adjust2.lex");
    x1_CardFread(0, "game\\block2.lex");
    x1_CardFread(0, "game\\tern.lex");
    x1_CardFread(0, "game\\phase1.lex");
    x1_CardFread(0, "game\\phase2.lex");
    x1_CardFread(0, "game\\phase3.lex");
    x1_CardFread(0, "game\\phase4.lex");
    x1_CardFread(0, "game\\phase5.lex");
    x1_CardFread(0, "game\\phase6.lex");
    x1_CardFread(0, "game\\phase7.lex");
    x1_CardFread(0, "game\\up_R.lex");
    x1_CardFread(0, "game\\up_L.lex");
    x1_CardFread(0, "game\\up_LR.bin");
    x1_CardFread(0, "game\\yama.xtx");
    x1_CardFread(0, "game\\HPbar.xtx");
    x1_CardFread(0, "game\\mat_mojiJ.lex");
    x1_CardFread(0, "game\\mat_mojiJ.xtx");
    x1_CardFread(0, "deckmake\\battlewin1.lex");
    x1_CardFread(0, "deckmake\\battlewin2.lex");
    x1_CardFread(0, "deckmake\\battlewin3.lex");
    x1_CardFread(0, "deckmake\\battlewin4.lex");
    x1_CardFread(0, "deckmake\\battlewin5.lex");
    x1_CardFread(0, "deckmake\\battlewin.bin");
    x1_CardFread(0, "game\\pop1.lex");
    x1_CardFread(0, "game\\pop2.lex");
    x1_CardFread(0, "game\\pop.xtx");
    x1_CardFread(0, "game\\NewPop1P.lex");
    x1_CardFread(0, "game\\NewPop2P.lex");
    x1_CardFread(0, "game\\NewPop.xtx");
    x1_CardFread(0, "game\\victory1.lex");
    x1_CardFread(0, "game\\victory2.lex");
    x1_CardFread(0, "game\\victory3.lex");
    x1_CardFread(0, "game\\victory4.lex");
    x1_CardFread(0, "game\\victory5.lex");
    x1_CardFread(0, "game\\victory6.lex");
    x1_CardFread(0, "game\\victory7.lex");
    x1_CardFread(0, "game\\NewLost1.lex");
    x1_CardFread(0, "game\\NewLost2.lex");
    x1_CardFread(0, "game\\victory.bin");
    x1_CardFread(0, "game\\NewLost1.xtx");
    x1_CardFread(0, "game\\NewLost2.xtx");
    x1_CardFread(0, "game\\NewLost3.xtx");
    x1_CardFread(0, "effect\\effect0.lex");
    x1_CardFread(0, "effect\\effect1.lex");
    x1_CardFread(0, "effect\\atac_a.bin");
    x1_CardFread(0, "effect\\atac_b.bin");
    CGPAtacOverlap();
    x1_CardFread(0, "effect\\bom.bin");
    x1_CardFread(0, "effect\\flas.bin");
    x1_CardFread(0, "effect\\misl.bin");
    x1_CardFread(0, "effect\\rang.bin");
    x1_CardFread(0, "effect\\shot.bin");
    x1_CardFread(0, "effect\\zan.bin");
    x1_CardFread(0, "effect\\atac_c.bin");
    x1_CardFread(0, "effect\\atac_d.bin");
}

/*
 * Starts the next phase: phases 0..6 belong to one side and 7..13 to the other, and after
 * phase 13 the turn counter advances. Clears the per-phase state and shows the phase's
 * messages. Called by the computer player's phase handlers (card_enemy.c) and the phase
 * routines of this TU.
 */
void x1_CGPNextTurnSub(CardGameWork *work) {
    work->infoPanelPhase = CGP_INFO_PANEL_INIT;
    work->command.phase++;
    if (work->command.phase >= CGP_PHASE_COUNT) {
        work->command.phase = 0;
        work->command.turn++;
        x1_xglSoundEffectNormalID(CGP_SE_NEXT_TURN, 0);
    } else if (work->command.phase == CGP_SIDE1_FIRST_PHASE) {
        x1_xglSoundEffectNormalID(CGP_SE_NEXT_TURN, 0);
    } else {
        x1_xglSoundEffectNormalID(CGP_SE_NEXT_PHASE, 0);
    }
    work->command.interruptMessId = work->command.phase + 1;
    work->command.interruptMessTimer = CGP_INTERRUPT_MESS_FRAMES;
    work->command.phaseTimer = 0;
    work->command.step = 0;
    work->aiStep = 0;
    work->command.aiPhase = 0;
    x1_CardCursorPassive(&work->x1_cursor);
    work->x1_cursor.controllingSide = -1;
    work->cursorMoveStep[0] = 0;
    work->cursorMoveStep[1] = 0;
    x1_CGPSetMessage(work, work->command.phase);
    x1_CGPSetInterruptMess(work, work->command.phase + 1);
    work->helpTopic = x1_HelpPageList[work->command.phase];
    work->rotStageVector[1] = -20.0f;
    work->command.slideDirection = 0;
    work->rotStageVector[0] = -0.9f;
}

/*
 * The shunt position that follows a board slot's stack: the original treated the stack and the
 * 12 bytes after it as one record. Every stack is the `battle` member of a CardBoardSlot, and
 * the slot is followed by the next slot of the side (battle[3] by disposal[0]) or, after
 * disposal[3], by CardPlaySide.lastShuntPosition. All of them start with a shunt position.
 */
_Static_assert(offsetof(CardBoardSlot, battle) + sizeof(CardLayerStack) == sizeof(CardBoardSlot),
               "a slot ends with its stack");
_Static_assert(offsetof(CardPlaySide, disposal) == offsetof(CardPlaySide, battle) + 4 * sizeof(CardBoardSlot),
               "the disposal slots follow the battle slots");
_Static_assert(offsetof(CardPlaySide, lastShuntPosition) ==
                   offsetof(CardPlaySide, disposal) + 4 * sizeof(CardBoardSlot),
               "the last shunt position follows the disposal slots");
static float *CGPStackShunt(CardLayerStack *stack) {
    CardBoardSlot *slot = (CardBoardSlot *)((char *)stack - offsetof(CardBoardSlot, battle));

    return (slot + 1)->shuntPosition;
}

/*
 * Swap a disposal slot's stack with a battle slot's and start the ten-frame
 * slide that carries each of them to the other's position. The shunt positions
 * after the two stacks are exchanged with them.
 */
void x1_CGPMoveDSBATTLEwork(CardLayerStack *disposal, CardLayerStack *battle) {
    float *disposalShunt = CGPStackShunt(disposal);
    float *battleShunt = CGPStackShunt(battle);
    CardLayerStack moved;
    float movedShunt[3];
    s32 i;

    if (disposal->moveFrames != 0) {
        float steps = disposal->moveFrames;

        disposal->position[0] += disposal->step[0] * steps;
        disposal->position[1] += disposal->step[1] * steps;
        disposal->position[2] += disposal->step[2] * steps;
    }
    if (battle->moveFrames != 0) {
        float steps = battle->moveFrames;

        battle->position[0] += battle->step[0] * steps;
        battle->position[1] += battle->step[1] * steps;
        battle->position[2] += battle->step[2] * steps;
    }

    moved.flags = disposal->flags;
    moved.power = disposal->power;
    moved.powerLimit = disposal->powerLimit;
    moved.position[0] = disposal->position[0];
    moved.position[1] = disposal->position[1];
    moved.position[2] = disposal->position[2];
    movedShunt[0] = disposalShunt[0];
    movedShunt[1] = disposalShunt[1];
    movedShunt[2] = disposalShunt[2];
    for (i = 0; i < 40; i++) {
        moved.layers[i].powerPlus = disposal->layers[i].powerPlus;
        moved.layers[i].flag = disposal->layers[i].flag;
        moved.layers[i].boostCount = disposal->layers[i].boostCount;
        moved.layers[i].life = disposal->layers[i].life;
        moved.layers[i].shownLife = disposal->layers[i].shownLife;
        moved.layers[i].damageTimer = disposal->layers[i].damageTimer;
        moved.layers[i].cardId = disposal->layers[i].cardId;
    }

    /* The disposal stack takes only the life and the card of each layer: its other layer bytes stay. */
    disposal->flags = battle->flags;
    disposal->power = battle->power;
    disposal->powerLimit = battle->powerLimit;
    disposal->moveFrames = 10;
    disposal->step[0] = (disposal->position[0] - battle->position[0]) / 10.0f;
    disposal->step[1] = (disposal->position[1] - battle->position[1]) / 10.0f;
    disposal->step[2] = 0.0f;
    disposal->position[0] = battle->position[0];
    disposal->position[1] = battle->position[1];
    disposal->position[2] = 0.12f;
    disposalShunt[0] = battleShunt[0];
    disposalShunt[1] = battleShunt[1];
    disposalShunt[2] = battleShunt[2];
    for (i = 0; i < 40; i++) {
        disposal->layers[i].life = battle->layers[i].life;
        disposal->layers[i].cardId = battle->layers[i].cardId;
    }

    battle->flags = moved.flags;
    battle->power = moved.power;
    battle->powerLimit = moved.powerLimit;
    battle->moveFrames = 10;
    battle->step[0] = (battle->position[0] - moved.position[0]) / 10.0f;
    battle->step[1] = (battle->position[1] - moved.position[1]) / 10.0f;
    battle->step[2] = 0.0f;
    battle->position[0] = moved.position[0];
    battle->position[1] = moved.position[1];
    battle->position[2] = 0.12f;
    for (i = 0; i < 40; i++) {
        battle->layers[i].powerPlus = moved.layers[i].powerPlus;
        battle->layers[i].flag = moved.layers[i].flag;
        battle->layers[i].boostCount = moved.layers[i].boostCount;
        battle->layers[i].life = moved.layers[i].life;
        battle->layers[i].shownLife = moved.layers[i].shownLife;
        battle->layers[i].damageTimer = moved.layers[i].damageTimer;
        battle->layers[i].cardId = moved.layers[i].cardId;
    }
    battleShunt[0] = movedShunt[0];
    battleShunt[1] = movedShunt[1];
    battleShunt[2] = movedShunt[2];
}

/*
 * Attaches the equipment card at hand position index to a weapon stack: the
 * weapon's displaced previous equipment card goes to the junk pile, the new
 * card becomes layer one with its operation duration as life, takes the card's
 * reserve cost from the draw pile and its play cost from the play points, and
 * leaves the hand. Shield, Battle Suit and Eyeglasses keep the stack's power.
 */
void x1_CGPequipSub(CardGameWork *work, CardPlaySide *side, CardLayerStack *stack, s32 index) {
    s32 i;
    s32 junkCount;

    if (stack->layers[1].cardId >= 0) {
        junkCount = x1_CardPlayJunkCnt(side);
        stack->power = work->definitions[stack->layers[0].cardId].basePower;
        stack->powerLimit = work->definitions[stack->layers[0].cardId].basePower;
        side->junk[junkCount] = stack->layers[1].cardId;
    }
    stack->layers[1].life = work->definitions[side->hand.cards[index]].operationDuration;
    if (side->hand.cards[index] != CARD_ID_SHIELD && side->hand.cards[index] != CARD_ID_BATTLE_SUIT &&
        side->hand.cards[index] != CARD_ID_EYEGLASSES) {
        stack->power = work->definitions[side->hand.cards[index]].basePower;
        stack->powerLimit = work->definitions[side->hand.cards[index]].basePower;
    }
    stack->layers[1].powerPlus = 0;
    stack->layers[1].flag = 0;
    stack->layers[1].boostCount = 0;
    stack->layers[1].cardId = side->hand.cards[index];
    for (i = 0; i < work->definitions[side->hand.cards[index]].reserveCost; i++) {
        x1_CardPlayCostCard(side);
    }
    side->hand.playPoints[0] -= work->definitions[side->hand.cards[index]].playCost;
    side->hand.cards[index] = -1;
    x1_CardPlayCleanHand(&side->hand);
}

/*
 * Whether one equipment card may be attached to one weapon card. Both must be battle cards.
 * A Mech-only weapon takes a Mech card (not Lv 1 or Lv 10 KOS-MOS, Durandal or Zohar Emulator;
 * Lv 10 KOS-MOS only on the Third Armament). A Human weapon takes a Human or Realian card, except
 * the Ziggy cards and Albedo. Every other weapon takes none.
 */
s32 x1_CGPWeaponEquipChk(CardGameWork *work, s32 weaponId, s32 equipId) {
    u8 weaponKind;
    u8 equipKind;
    u16 weaponFlags;
    u16 equipFlags;
    s32 allowed;

    weaponKind = work->definitions[weaponId].kind;
    equipKind = work->definitions[equipId].kind;
    weaponFlags = work->definitions[weaponId].flags;
    equipFlags = work->definitions[equipId].flags;
    allowed = 0;
    if ((weaponKind & CARD_KIND_BATTLE) && (equipKind & CARD_KIND_BATTLE)) {
        switch (weaponFlags) {
        case CARD_ATTR_WEAPON_MECH:
            if ((equipFlags & CARD_ATTR_MECH) && equipId != CARD_ID_LV_1_KOS_MOS && equipId != CARD_ID_DURANDAL &&
                equipId != CARD_ID_ZOHAR_EMULATOR) {
                if (equipId != CARD_ID_LV_10_KOS_MOS) {
                    allowed = 1;
                } else if (weaponId == CARD_ID_THIRD_ARMAMENT) {
                    allowed = 1;
                }
            }
            break;
        case CARD_ATTR_WEAPON_HUMAN:
            if (((equipFlags & CARD_ATTR_HUMAN) || (equipFlags & CARD_ATTR_REALIAN)) && equipId != CARD_ID_LV_1_ZIGGY &&
                equipId != CARD_ID_LV_10_ZIGGY && equipId != CARD_ID_ALBEDO) {
                allowed = 1;
            }
            break;
        }
    }
    return allowed;
}

/* Equips the held hand card to the target stack, plays the decide sound and restarts the phase timer. */
static inline void CGPAttachHeldCard(CardGameWork *work, CardPlaySide *ownSide, CardLayerStack *stack, s32 handIndex) {
    x1_CGPequipSub(work, ownSide, stack, handIndex);
    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
    work->command.phaseTimer = 1;
}

/*
 * Attaches the picked-up hand card (held) to the card under the cursor (target), which must hold a card
 * in the acting side's disposal or battle row; every refusal plays the buzzer. The Third Armament attaches
 * only to Lv 10 KOS-MOS, a Mech weapon to a Mech card except Lv 1 and Lv 10 KOS-MOS, Durandal and Zohar
 * Emulator, and a Human weapon to a Human or Realian card other than the Ziggy cards and Albedo.
 */
void x1_CGPDisposeWeaponSub(s32 side, CardGameWork *work, CardCursorPosition held, CardCursorPosition target) {
    CardPlaySide *ownSide;
    CardLayerStack *stack;
    s32 disposalArea;
    s32 battleArea;
    s32 area;
    u16 targetFlags;

    ownSide = &work->player;
    disposalArea = CGP_AREA_PLAYER_DISPOSAL;
    battleArea = CGP_AREA_PLAYER_BATTLE;
    if (side != 0) {
        ownSide = &work->enemy;
        disposalArea = CGP_AREA_ENEMY_DISPOSAL;
        battleArea = CGP_AREA_ENEMY_BATTLE;
    }
    area = target.zone;
    if ((disposalArea == area || battleArea == area) && target.cardId >= 0) {
        if (disposalArea == area) {
            stack = &ownSide->disposal[target.index].battle;
        } else {
            stack = &ownSide->battle[target.index].battle;
        }
        if (held.cardId == CARD_ID_THIRD_ARMAMENT) {
            if (target.cardId == CARD_ID_LV_10_KOS_MOS) {
                CGPAttachHeldCard(work, ownSide, stack, held.index);
            } else {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            }
        } else if ((work->definitions[held.cardId].flags & CARD_ATTR_WEAPON_MECH) &&
                   (work->definitions[target.cardId].flags & CARD_ATTR_MECH)) {
            if (target.cardId != CARD_ID_LV_1_KOS_MOS && target.cardId != CARD_ID_LV_10_KOS_MOS &&
                target.cardId != CARD_ID_DURANDAL && target.cardId != CARD_ID_ZOHAR_EMULATOR) {
                CGPAttachHeldCard(work, ownSide, stack, held.index);
            } else {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            }
        } else if (work->definitions[held.cardId].flags & CARD_ATTR_WEAPON_HUMAN) {
            targetFlags = work->definitions[target.cardId].flags;
            if (((targetFlags & CARD_ATTR_HUMAN) || (targetFlags & CARD_ATTR_REALIAN)) &&
                target.cardId != CARD_ID_LV_1_ZIGGY && target.cardId != CARD_ID_LV_10_ZIGGY &&
                target.cardId != CARD_ID_ALBEDO) {
                CGPAttachHeldCard(work, ownSide, stack, held.index);
            } else {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            }
        } else {
            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
        }
    } else {
        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
    }
}

/*
 * Board area the cursor points at. Zone 0 is the enemy hand (area 0 on one of its cards, 1 past
 * them) and zone 9 the player hand (area 9 on a card, 8 past them). Zones 1..4 are the enemy board
 * row (area 2 for its last column, 3 for its first, 4 otherwise) and zones 5..8 the player's
 * (area 7 for its last column, 6 for its first, 5 otherwise).
 */
s32 x1_CGPCursor2Area(CardGameWork *work) {
    s32 area;
    s32 count;

    if (work->cursorZone < 5) {
        area = 4;
        if (work->cursorZone == 0) {
            count = x1_CardPlayHandCnt(&work->enemy.hand);
            area = 1;
            if (work->cursorIndex < count) {
                area = 0;
            }
        } else {
            if (work->cursorIndex == 0) {
                area = 3;
            }
            if (work->cursorIndex == 3) {
                area = 2;
            }
        }
    } else {
        area = 5;
        if (work->cursorZone == 9) {
            count = x1_CardPlayHandCnt(&work->player.hand);
            area = 8;
            if (work->cursorIndex < count) {
                area = 9;
            }
        } else {
            if (work->cursorIndex == 0) {
                area = 6;
            }
            if (work->cursorIndex == 3) {
                area = 7;
            }
        }
    }
    return area;
}

/*
 * Fills the cursor position for the area under the cursor: its slot index, the card id there and
 * the card stacked on it (-1 when none).
 */
void x1_CGPCursor2Pos(CardCursorPosition *position, CardGameWork *work) {
    position->cardId = -1;
    position->stackedCard = -1;
    position->zone = x1_CGPCursor2Area(work);
    switch (position->zone) {
    case 0:
        position->index = work->cursorIndex;
        position->cardId = work->enemy.hand.cards[position->index];
        break;
    case 9:
        position->index = work->cursorIndex;
        position->cardId = work->player.hand.cards[position->index];
        break;
    case 2:
        position->index = 4 - work->cursorZone;
        position->cardId = work->enemy.disposal[position->index].battle.layers[0].cardId;
        if (position->cardId >= 0 && work->enemy.disposal[position->index].battle.layers[1].cardId >= 0) {
            position->stackedCard = work->enemy.disposal[position->index].battle.layers[1].cardId;
        }
        break;
    case 3:
        position->index = 4 - work->cursorZone;
        position->cardId = work->enemy.operations[position->index];
        break;
    case 4:
        position->index = 5 - work->cursorIndex - work->cursorZone;
        position->cardId = work->enemy.battle[position->index].battle.layers[0].cardId;
        if (position->cardId >= 0 && work->enemy.battle[position->index].battle.layers[1].cardId >= 0) {
            position->stackedCard = work->enemy.battle[position->index].battle.layers[1].cardId;
        }
        break;
    case 6:
        position->index = work->cursorZone - 5;
        position->cardId = work->player.disposal[position->index].battle.layers[0].cardId;
        if (position->cardId >= 0 && work->player.disposal[position->index].battle.layers[1].cardId != 0) {
            position->stackedCard = work->player.disposal[position->index].battle.layers[1].cardId;
        }
        break;
    case 7:
        position->index = work->cursorZone - 5;
        position->cardId = work->player.operations[position->index];
        break;
    case 5:
        position->index = work->cursorIndex + work->cursorZone - 6;
        position->cardId = work->player.battle[position->index].battle.layers[0].cardId;
        if (position->cardId >= 0 && work->player.battle[position->index].battle.layers[1].cardId != 0) {
            position->stackedCard = work->player.battle[position->index].battle.layers[1].cardId;
        }
        break;
    case 8:
        position->index = work->cursorIndex - x1_CardPlayHandCnt(&work->player.hand);
        position->cardId = work->player.junk[position->index];
        break;
    case 1:
        position->index = work->cursorIndex - x1_CardPlayHandCnt(&work->enemy.hand);
        position->cardId = work->enemy.junk[position->index];
        break;
    }
}

/*
 * Clamps the cursor index to 0..3 and resolves the card under the cursor (CGPCursor2Pos). Zones 2,
 * 3, 6 and 7 get a highlight of 0.175; zones 4 and 5 get 0.355 and their cursor zone is rounded down
 * to the nearest odd value. Returns the resolved card id.
 */
s16 x1_CGPCMSub(CardGameWork *work) {
    CardCursorPosition position;

    work->highlightScaleX = work->highlightScaleY = 1.0f;
    if (work->cursorIndex < 0) {
        work->cursorIndex = 3;
    }
    if (work->cursorIndex >= 4) {
        work->cursorIndex = 0;
    }
    x1_CGPCursor2Pos(&position, work);
    switch (position.zone) {
    case 2:
    case 3:
    case 6:
    case 7: work->highlightX = work->highlightY = 0.175f; break;
    case 4:
    case 5:
        work->cursorZone = ((work->cursorZone - 1) & 0xFE) + 1;
        work->highlightX = work->highlightY = 0.355f;
        break;
    }
    return position.cardId;
}

/*
 * Spacing of the cards of a row: the distance from its first to its last
 * position (entries 0 and 3 of the position table) divided by the gaps between
 * count cards. A pile is placed as a row of one card, whose gap count is -1.
 */
static inline float CGPRowSpacing(float pos[][3], s32 count) {
    /* A row of one card divides by 0: the console's largest float, times the slot index 0,
     * puts the card on the first position, where IEEE gives infinity and then NaN. */
    return zgs_console_div(pos[0][0] - pos[3][0], (float)(count - 1));
}

/*
 * Puts the cursor on the table position of its zone and slot (zones 1..8, four
 * slots each) and resolves the zone's highlight (CGPCMSub).
 */
static inline void CGPCursorToSlot(CardGameWork *work) {
    float *slot;

    x1_CGPCMSub(work);
    slot = x1_CursorTbl[(work->cursorZone - 1) * 4 + work->cursorIndex];
    work->cursorPos[0] = slot[0];
    work->cursorPos[1] = slot[1];
    work->cursorPos[2] = slot[2];
}

/*
 * Moves one controller's cursor (side 0 or 1) over the board zones and the two card piles, and draws
 * the card preview while the preview button is held (returns 1 when it was drawn). Entering the player's
 * pile slot (zone 9, slot 3) or the enemy's (zone 0, slot 0) walks that pile when it holds cards; a move
 * that starts a pile leaves the position's zone unset, as the original does.
 */
s32 x1_CGPCursorMove2(s32 side, CardGameWork *work) {
    CardCursorPosition position;
    CardPlaySide *ownSide;
    u16 held;
    u16 repeat;
    u16 pressed;
    s32 canPreview = 1;

    ownSide = &work->player;
    held = work->command.input[0].held;
    pressed = work->command.input[0].pressed;
    repeat = work->command.input[0].repeat;
    if (side != 0) {
        held = work->command.input[1].held;
        ownSide = &work->enemy;
        pressed = work->command.input[1].pressed;
        repeat = work->command.input[1].repeat;
    }
    if (work->cursorMoveStep[0] != 0) {
        s32 junkCnt;

        junkCnt = x1_CardPlayJunkCnt(&work->player);
        work->cursorPos[0] = x1_JunkPos1P[0][0];
        work->cursorPos[1] = x1_JunkPos1P[0][1];
        work->cursorPos[2] = x1_JunkPos1P[0][2];
        switch (work->cursorMoveStep[0]) {
        case CGP_PILE_TOP:
            if (pressed & PAD_UP) {
                work->cursorMoveStep[0] = CGP_PILE_BOARD;
                work->cursorZone--;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
            } else if (pressed & PAD_CIRCLE) {
                work->junkPick[0] = 0;
                work->cursorMoveStep[0] = CGP_PILE_BROWSE;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                x1_CardPlayCleanJunk(&work->player);
            }
            position.stackedCard = -1;
            position.cardId = work->player.junk[junkCnt - 1];
            break;
        case CGP_PILE_BROWSE:
            if (repeat & PAD_LEFT) {
                if (work->junkPick[0] != 0) {
                    work->junkPick[0]--;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
            } else if (repeat & PAD_RIGHT) {
                if (work->junkPick[0] < junkCnt - 1) {
                    work->junkPick[0]++;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
            }
            if (pressed & PAD_CROSS) {
                work->cursorMoveStep[0] = CGP_PILE_TOP;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
            x1_CGCPJunkDispSub(&work->player, work->junkPick[0]);
            position.cardId = work->player.junk[work->junkPick[0]];
            position.stackedCard = -1;
            break;
        }
    } else if (work->cursorMoveStep[1] != 0) {
        CardPlaySide *enemy;
        s32 junkCnt;

        enemy = &work->enemy;
        junkCnt = x1_CardPlayJunkCnt(enemy);
        work->cursorPos[0] = x1_JunkPos2P[0][0];
        work->cursorPos[1] = x1_JunkPos2P[0][1];
        work->cursorPos[2] = x1_JunkPos2P[0][2];
        switch (work->cursorMoveStep[1]) {
        case CGP_PILE_TOP:
            if (pressed & PAD_DOWN) {
                work->cursorMoveStep[1] = CGP_PILE_BOARD;
                work->cursorZone++;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
            } else if (pressed & PAD_CIRCLE) {
                work->junkPick[1] = 0;
                work->cursorMoveStep[1] = CGP_PILE_BROWSE;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                x1_CardPlayCleanJunk(enemy);
            }
            position.stackedCard = -1;
            position.cardId = work->enemy.junk[junkCnt - 1];
            break;
        case CGP_PILE_BROWSE:
            if (repeat & PAD_LEFT) {
                if (work->junkPick[1] != 0) {
                    work->junkPick[1]--;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
            } else if (repeat & PAD_RIGHT) {
                if (work->junkPick[1] < junkCnt - 1) {
                    work->junkPick[1]++;
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                }
            }
            if (pressed & PAD_CROSS) {
                work->cursorMoveStep[1] = CGP_PILE_TOP;
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            }
            x1_CGCPJunkDispSub(enemy, work->junkPick[1]);
            position.cardId = work->enemy.junk[work->junkPick[1]];
            position.stackedCard = -1;
            break;
        }
    } else {
        float spacing;
        s16 prevZone;
        s16 area;
        s32 flag;
        s32 started;

        if (pressed & (PAD_UP | PAD_RIGHT | PAD_DOWN | PAD_LEFT)) {
            x1_xglSoundEffectNormalID(SE_CURSOR, 0);
        }
        prevZone = work->cursorZone;
        area = x1_CGPCursor2Area(work);
        /* flag: the cursor stands in one of the two middle columns of a board row, which up/down skips */
        flag = area == CGP_AREA_ENEMY_BATTLE || area == CGP_AREA_PLAYER_BATTLE;
        if (pressed & PAD_UP) {
            work->cursorZone--;
            if (flag && work->cursorZone != 0) {
                work->cursorZone--;
            }
        }
        if (pressed & PAD_DOWN) {
            work->cursorZone++;
            if (flag && work->cursorZone != CGP_AREA_PLAYER_HAND) {
                work->cursorZone++;
            }
        }
        if (work->cursorZone < 0) {
            work->cursorZone = CGP_AREA_PLAYER_HAND;
        }
        if (work->cursorZone >= 10) {
            work->cursorZone = 0;
        }
        /* Entering a pile slot starts walking that pile when it holds cards. */
        started = 0;
        if (prevZone != CGP_AREA_PLAYER_HAND && work->cursorZone == CGP_AREA_PLAYER_HAND &&
            work->cursorIndex == CGP_PLAYER_PILE_SLOT) {
            s32 junkCnt = x1_CardPlayJunkCnt(&work->player);

            if (junkCnt != 0) {
                started++;
                work->cursorMoveStep[0] = CGP_PILE_TOP;
                position.cardId = work->player.junk[junkCnt - 1];
            }
        }
        if (prevZone != CGP_AREA_ENEMY_HAND && work->cursorZone == CGP_AREA_ENEMY_HAND && work->cursorIndex == 0) {
            s32 junkCnt = x1_CardPlayJunkCnt(&work->enemy);

            if (junkCnt != 0) {
                work->cursorMoveStep[1] = CGP_PILE_TOP;
                started++;
                position.cardId = work->enemy.junk[junkCnt - 1];
            }
        }
        if (started == 0) {
            area = x1_CGPCursor2Area(work);
            /*
             * Left and right swap when the stage is rotated, because the hand row is mirrored.
             * Phases 1-3 of a side use the player hand row (zone 9) and phase 4 the other one (zone 0);
             * CGP_SIDE1_FIRST_PHASE gives the phases of the second side.
             */
            flag = 0;
            switch (work->command.phase) {
            case CARD_PHASE_MOVE:
            case CARD_PHASE_EVENT:
            case CARD_PHASE_SET:
            case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
                if (work->cursorZone == CGP_AREA_PLAYER_HAND && work->rotStageId != 0) {
                    flag = 1;
                }
                break;
            case CARD_PHASE_BLOCK:
            case CARD_PHASE_MOVE + CARD_PHASES_PER_SIDE:
            case CARD_PHASE_EVENT + CARD_PHASES_PER_SIDE:
            case CARD_PHASE_SET + CARD_PHASES_PER_SIDE:
                if (work->cursorZone == CGP_AREA_ENEMY_HAND) {
                    flag = work->rotStageId != 0;
                }
                break;
            }
            if (flag) {
                if (pressed & PAD_RIGHT) {
                    work->cursorIndex--;
                }
                if (pressed & PAD_LEFT) {
                    work->cursorIndex++;
                }
            } else {
                if (pressed & PAD_RIGHT) {
                    work->cursorIndex++;
                }
                if (pressed & PAD_LEFT) {
                    work->cursorIndex--;
                }
            }
            if (work->cursorZone == CGP_AREA_ENEMY_HAND) {
                CardPlaySide *enemy = &work->enemy;
                s32 handCnt = x1_CardPlayHandCnt(&enemy->hand);
                s32 junkCnt = x1_CardPlayJunkCnt(enemy);

                work->highlightX = work->highlightY = CGP_HAND_HIGHLIGHT;
                work->highlightScaleX = work->highlightScaleY = 1.0f;
                if (handCnt == 0 && junkCnt == 0) {
                    work->cursorZone = 1;
                    CGPCursorToSlot(work);
                } else {
                    if (work->cursorIndex < 0) {
                        work->cursorIndex = handCnt - 1;
                    }
                    if (work->cursorIndex >= handCnt) {
                        work->cursorIndex = 0;
                    }
                    /* the enemy's hand is laid out from the right: slot 0 is the last card */
                    work->cursorPos[0] =
                        x1_HandPos2P[0][0] - zgs_console_div(x1_HandPos2P[0][0] - x1_HandPos2P[3][0], (float)(handCnt - 1)) *
                                                 (handCnt - work->cursorIndex - 1);
                    work->cursorPos[1] = x1_HandPos2P[0][1];
                    work->cursorPos[2] = x1_HandPos2P[0][2];
                }
            } else if (work->cursorZone == CGP_AREA_PLAYER_HAND) {
                s32 handCnt = x1_CardPlayHandCnt(&work->player.hand);
                s32 junkCnt = x1_CardPlayJunkCnt(&work->player);

                work->highlightX = work->highlightY = CGP_HAND_HIGHLIGHT;
                work->highlightScaleX = work->highlightScaleY = 1.0f;
                if (handCnt == 0 && junkCnt == 0) {
                    work->cursorZone = 1;
                    CGPCursorToSlot(work);
                } else {
                    if (prevZone != work->cursorZone) {
                        /* coming from another zone: the left side lands on the first card */
                        if (work->cursorIndex < 3) {
                            work->cursorIndex = 0;
                        } else {
                            work->cursorIndex = handCnt;
                        }
                    }
                    if (work->cursorIndex < 0) {
                        work->cursorIndex = handCnt - 1;
                    }
                    if (work->cursorIndex >= handCnt) {
                        work->cursorIndex = 0;
                    }
                    if (handCnt != 0 && work->cursorIndex < handCnt) {
                        spacing = CGPRowSpacing(x1_HandPos1P, handCnt);
                        work->cursorPos[0] = x1_HandPos1P[0][0] - spacing * work->cursorIndex;
                        work->cursorPos[1] = x1_HandPos1P[0][1];
                        work->cursorPos[2] = x1_HandPos1P[0][2];
                    } else {
                        spacing = CGPRowSpacing(x1_JunkPos1P, 0);
                        work->cursorPos[0] = x1_JunkPos1P[0][0] - spacing * (work->cursorIndex - handCnt);
                        work->cursorPos[1] = x1_JunkPos1P[0][1];
                        work->cursorPos[2] = x1_JunkPos1P[0][2];
                    }
                }
            } else {
                CGPCursorToSlot(work);
            }
        }
        if (work->cursorMoveAny == 0) {
            x1_CGPCursor2Pos(&position, work);
        }
        /*
         * A card in the hand row that is not shown (the opponent's, or the
         * player's in the phases the zone-0 row is the active one) is not
         * previewed.
         */
        switch (work->command.phase) {
        case CARD_PHASE_DRAW:
        case CARD_PHASE_MOVE:
        case CARD_PHASE_EVENT:
        case CARD_PHASE_SET:
        case CARD_PHASE_BATTLE:
        case CARD_PHASE_ADJUST:
        case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
            if (position.zone == CGP_AREA_ENEMY_HAND) {
                canPreview = 0;
            }
            break;
        default: canPreview = position.zone != CGP_AREA_PLAYER_HAND; break;
        }
    }
    if (held & PAD_TRIANGLE) {
        if (canPreview && position.cardId >= 0) {
            Matrix4 matrix;
            float place[4];
            float scale[4];
            s32 mode;

            position.cardId &= CGP_CARD_ID_MASK;
            place[0] = 0.0f;
            place[1] = CGP_PREVIEW_FULL_Y;
            place[2] = CGP_PREVIEW_FULL_Z;
            place[3] = 1.0f;
            scale[1] = CGP_PREVIEW_FULL_SCALE;
            scale[0] = CGP_PREVIEW_FULL_SCALE;
            scale[3] = 1.0f;
            scale[2] = 1.0f;
            mode = CGP_CARD_MODE_FULL;
            if ((position.stackedCard >= 0 && (held & PAD_R1)) ||
                (ownSide->battle[0].cmdView.playedCard >= 0 && (held & PAD_L1))) {
                /* a side card is enlarged: the middle card shrinks to make room */
                mode = CGP_CARD_MODE_ICON;
                place[1] = CGP_PREVIEW_SMALL_Y;
                place[2] = CGP_PREVIEW_SMALL_Z;
                scale[1] = CGP_PREVIEW_SMALL_SCALE;
                scale[0] = CGP_PREVIEW_SMALL_SCALE;
            }
            x1_xglMatrixUnit(matrix);
            x1_xglMatrixTrans(matrix, matrix, place);
            x1_xglMatrixScale(matrix, matrix, scale);
            x1_CardDisp(&matrix, position.cardId, 1, mode);
            if (position.stackedCard >= 0) {
                mode = CGP_CARD_MODE_ICON;
                place[0] = CGP_PREVIEW_SIDE_X;
                place[1] = CGP_PREVIEW_SMALL_Y;
                place[2] = CGP_PREVIEW_SMALL_Z;
                scale[1] = CGP_PREVIEW_SMALL_SCALE;
                scale[0] = CGP_PREVIEW_SMALL_SCALE;
                scale[3] = 1.0f;
                scale[2] = 1.0f;
                if (held & PAD_R1) {
                    mode = CGP_CARD_MODE_FULL;
                    place[0] = CGP_PREVIEW_ZOOMED_X;
                    place[1] = CGP_PREVIEW_FULL_Y;
                    place[2] = CGP_PREVIEW_FULL_Z;
                    scale[1] = CGP_PREVIEW_FULL_SCALE;
                    scale[0] = CGP_PREVIEW_FULL_SCALE;
                }
                x1_xglMatrixUnit(matrix);
                x1_xglMatrixTrans(matrix, matrix, place);
                x1_xglMatrixScale(matrix, matrix, scale);
                x1_CardDisp(&matrix, position.stackedCard, 1, mode);
                if (!(held & PAD_R1)) {
                    place[0] = CGP_PREVIEW_SIDE_X;
                    place[1] = CGP_PREVIEW_SMALL_Y;
                    place[2] = CGP_PREVIEW_FRAME_Z;
                    x1_xglMatrixUnit(matrix);
                    x1_xglMatrixTrans(matrix, matrix, place);
                    x1_nmlModelSetPlace(&matrix);
                    x1_nmlModelSetTexture(CGP_PREVIEW_FRAME_TEXTURE);
                    CGPEntryCard(CGP_PREVIEW_FRAME_RIGHT);
                }
            }
            if (ownSide->battle[0].cmdView.playedCard >= 0) {
                mode = CGP_CARD_MODE_ICON;
                place[0] = -CGP_PREVIEW_SIDE_X;
                place[1] = CGP_PREVIEW_SMALL_Y;
                place[2] = CGP_PREVIEW_SMALL_Z;
                scale[1] = CGP_PREVIEW_SMALL_SCALE;
                scale[0] = CGP_PREVIEW_SMALL_SCALE;
                scale[3] = 1.0f;
                scale[2] = 1.0f;
                if (held & PAD_L1) {
                    mode = CGP_CARD_MODE_FULL;
                    place[0] = -CGP_PREVIEW_ZOOMED_X;
                    place[1] = CGP_PREVIEW_FULL_Y;
                    place[2] = CGP_PREVIEW_FULL_Z;
                    scale[1] = CGP_PREVIEW_FULL_SCALE;
                    scale[0] = CGP_PREVIEW_FULL_SCALE;
                }
                x1_xglMatrixUnit(matrix);
                x1_xglMatrixTrans(matrix, matrix, place);
                x1_xglMatrixScale(matrix, matrix, scale);
                x1_CardDisp(&matrix, ownSide->battle[0].cmdView.playedCard, 1, mode);
                if (!(held & PAD_L1)) {
                    place[0] = -CGP_PREVIEW_SIDE_X;
                    place[1] = CGP_PREVIEW_SMALL_Y;
                    place[2] = CGP_PREVIEW_FRAME_Z;
                    x1_xglMatrixUnit(matrix);
                    x1_xglMatrixTrans(matrix, matrix, place);
                    x1_nmlModelSetPlace(&matrix);
                    x1_nmlModelSetTexture(CGP_PREVIEW_FRAME_TEXTURE);
                    CGPEntryCard(CGP_PREVIEW_FRAME_LEFT);
                }
            }
            return 1;
        }
    }
    return 0;
}

/*
 * Moves the cursor (CGPCursorMove2) and discards its result. It is void here, but
 * ov10/ccu_038_exec_sub.h declares it as s32 for its callers, so it is not in
 * include/ov10/cgp.h.
 */
void x1_CGPCursorMove(s32 flag, CardGameWork *work) {
    x1_CGPCursorMove2(flag, work);
}

/*
 * Puts the cursor on a board area and slot, undoing any pile walk in progress. The area
 * codes are the ones CGPCursor2Area returns: 0 and 1 the enemy hand, 2 and 3 the last and
 * first column of the enemy board row, 4 its two middle columns, 5 the two middle columns
 * of the player board row, 6 and 7 its first and last column, 8 and 9 the player hand.
 */
void x1_CGPSetCursor(CardGameWork *work, u16 area, u16 slot) {
    work->cursorMoveStep[0] = 0;
    work->cursorMoveStep[1] = 0;
    switch (area) {
    case 0:
    case 1:
        work->cursorZone = 0;
        work->cursorIndex = 0;
        break;
    case 2:
        work->cursorIndex = 3;
        work->cursorZone = 4 - slot;
        break;
    case 3:
        work->cursorIndex = 0;
        work->cursorZone = 4 - slot;
        break;
    case 4:
        if (slot < 2) {
            work->cursorZone = 3;
            work->cursorIndex = 2 - (slot & 1);
        } else {
            work->cursorZone = 2;
            work->cursorIndex = 2 - (slot & 1);
        }
        break;
    case 5:
        if (slot < 2) {
            work->cursorZone = 5;
            work->cursorIndex = (slot & 1) + 1;
        } else {
            work->cursorZone = 6;
            work->cursorIndex = (slot & 1) + 1;
        }
        break;
    case 6:
        work->cursorIndex = 0;
        work->cursorZone = slot + 5;
        break;
    case 7:
        work->cursorIndex = 3;
        work->cursorZone = slot + 5;
        break;
    case 8:
    case 9:
        work->cursorIndex = 0;
        work->cursorZone = 9;
        break;
    }
    x1_CGPCMSub(work);
    if (work->cursorZone == 9) {
        work->cursorPos[0] = x1_HandPos1P[0][0];
        work->cursorPos[1] = x1_HandPos1P[0][1];
        work->cursorPos[2] = x1_HandPos1P[0][2];
    } else {
        work->cursorPos[0] = x1_HandPos2P[0][0];
        work->cursorPos[1] = x1_HandPos2P[0][1];
        work->cursorPos[2] = x1_HandPos2P[0][2];
    }
}

const char x1_cgpPrintYamaFormat[16] = "Yama[%2d]:";
const char x1_cgpPrintCardFormat[8] = "%3d,";
const char x1_cgpPrintNewline[8] = "\n";
const char x1_cgpPrintJunkFormat[16] = "Junk[%2d]:";
const char x1_cgpPrintSuteFormat[16] = "Sute[%2d]:";
const char x1_cgpMessFontCode[8] = "\x0b\x0d";
const char x1_cgpMessColorCode[8] = "\x19\x03";
/* Returns 1 when the command id is one of the entries of CGPCPTbl, otherwise 0. */
s32 x1_CGPChkPlayable(s16 command) {
    s32 i;

    for (i = 0; i < 9; i++) {
        if (command == CGPCPTbl[i]) {
            return 1;
        }
    }
    return 0;
}

/* Playability test for a command card: 0 when CGPChkPlayable refuses the id, otherwise it checks
 * the cards in play on both sides. */
s32 x1_CGPChkOpePlayable(s32 side, CardGameWork *work, s16 command) {
    CardPlaySide *own;
    CardPlaySide *foe;
    s32 playable;
    s32 found;
    s32 i;

    own = &work->player;
    foe = &work->enemy;
    playable = x1_CGPChkPlayable(command);
    if (playable == 0) {
        return 0;
    }
    /* Both arms do the same, as in the original. */
    if (command == 0) {
        found = 0;
        i = 0;
    } else {
        found = 0;
        i = 0;
    }
    switch (command) {
    case CARD_ID_SO_WEAK:
        found = 0;
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            s32 ownCard = own->battle[i].battle.layers[0].cardId;
            if (ownCard >= 0) {
                found = 1;
                break;
            }
            if (foe->battle[i].battle.layers[0].cardId >= 0) {
                found = 1;
                break;
            }
        }
        if (found) {
            break;
        }
        return 0;
    case CARD_ID_PHENOMENON_CHANGE:
        found = 0;
        for (i = 0; i < CARD_OPERATION_SLOTS; i++) {
            if (foe->operations[i] >= 0) {
                found = 1;
                break;
            }
        }
        if (found) {
            break;
        }
        return 0;
    case CARD_ID_UNKNOWN_ARMAMENT:
        found = 0;
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            s32 ownCard = own->disposal[i].battle.layers[0].cardId;
            if (ownCard >= 0) {
                found = 1;
                break;
            }
            if (foe->disposal[i].battle.layers[0].cardId >= 0) {
                found = 1;
                break;
            }
        }
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            s32 ownCard = own->battle[i].battle.layers[0].cardId;
            if (ownCard >= 0) {
                found = 1;
                break;
            }
            if (foe->battle[i].battle.layers[0].cardId >= 0) {
                found = 1;
                break;
            }
        }
        if (found) {
            break;
        }
        return 0;
    default: return 1;
    }
    return 1;
}

/* Clears the end flag of every disposal slot of the side. */
void x1_CardPlayClearEndflg(CardPlaySide *side) {
    s32 i;

    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        side->disposal[i].battle.flags &= ~CARD_STACK_FLAG_END;
    }
    for (i = 0; i < CARD_OPERATION_SLOTS; i++) {
        side->operationFlags[i] &= ~1;
    }
}

/*
 * Cards a card reserves from the draw pile, zero once its partner is already in
 * play on the side that would play it: VX-7000 is free while Lv 1 or Lv 10 Jr.
 * stands on the board, Lv 1 KOS-MOS and VX-10000 while a Shion card does.
 */
s32 x1_CGPChkCardPlayCost(CardGameWork *work, CardPlaySide *side, s32 command) {
    s32 cost;

    cost = work->definitions[command].reserveCost;
    switch (command) {
    case CARD_ID_LV_1_KOS_MOS:
    case CARD_ID_VX_10000:
        if (x1_CardPlayCntBtl(side, CARD_ID_LV_1_SHION) || x1_CardPlayCntBtl(side, CARD_ID_SWIM_SUIT_SHION) ||
            x1_CardPlayCntBtl(side, CARD_ID_LV_10_SHION)) {
            cost = 0;
        }
        break;
    case CARD_ID_VX_7000:
        if (x1_CardPlayCntBtl(side, CARD_ID_LV_1_JR) || x1_CardPlayCntBtl(side, CARD_ID_LV_10_JR)) {
            cost = 0;
        }
        break;
    }
    return cost;
}

/* Plays the hand card at index: a battle card runs its command and takes the first empty disposal
 * slot; nothing happens when no slot is free. */
void x1_CardPlayDisployment(u16 side, CardGameWork *workAddress, CardPlaySide *ownSide, s32 index) {
    CardGameWork *work = workAddress;
    CardDefinition *defs;
    s32 cost;
    s32 i;
    s32 slot;

    defs = work->definitions;
    cost = 0;
    switch (defs[ownSide->hand.cards[index]].kind) {
    case CARD_KIND_BATTLE:
        for (i = 0, slot = -1; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId < 0) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            return;
        }
        x1_CardPlayCommandPlay(side, work->commandIds[ownSide->hand.cards[index]], workAddress, 0, 0);
        ownSide->disposal[slot].battle.flags = 1;
        ownSide->disposal[slot].battle.power = defs[ownSide->hand.cards[index]].basePower;
        ownSide->disposal[slot].battle.powerLimit = defs[ownSide->hand.cards[index]].basePower;
        ownSide->disposal[slot].battle.layers[0].cardId = ownSide->hand.cards[index];
        ownSide->disposal[slot].battle.layers[0].life = defs[ownSide->hand.cards[index]].operationDuration;
        cost = x1_CGPChkCardPlayCost(workAddress, ownSide, ownSide->hand.cards[index]);
        ownSide->disposal[slot].battle.position[0] = ownSide->handMove[index].position[0];
        ownSide->disposal[slot].battle.position[1] = ownSide->handMove[index].position[1];
        ownSide->disposal[slot].battle.position[2] = ownSide->handMove[index].position[2];
        ownSide->disposal[slot].battle.step[0] = (x1_DisposePos1P[slot][0] - ownSide->handMove[index].position[0]) / 10.0f;
        ownSide->disposal[slot].battle.step[1] = (x1_DisposePos1P[slot][1] - ownSide->handMove[index].position[1]) / 10.0f;
        ownSide->disposal[slot].battle.step[2] = (x1_DisposePos1P[slot][2] - ownSide->handMove[index].position[2]) / 10.0f;
        ownSide->disposal[slot].battle.moveFrames = 10;
        ownSide->hand.cards[index] = -1;
        break;
    case CARD_KIND_SITUATION:
        for (i = 0, slot = -1; i < CARD_OPERATION_SLOTS; i++) {
            if (ownSide->operations[i] < 0) {
                slot = i;
                break;
            }
        }
        if (slot < 0) {
            return;
        }
        ownSide->operationFlags[slot] |= 1;
        ownSide->operations[slot] = ownSide->hand.cards[index];
        ownSide->operationDuration[slot] = defs[ownSide->hand.cards[index]].operationDuration;
        cost = x1_CGPChkCardPlayCost(workAddress, ownSide, ownSide->hand.cards[index]);
        ownSide->operationMove[slot].position[0] = ownSide->handMove[index].position[0];
        ownSide->operationMove[slot].position[1] = ownSide->handMove[index].position[1];
        ownSide->operationMove[slot].position[2] = ownSide->handMove[index].position[2];
        ownSide->operationMove[slot].step[0] = (x1_OperationPos1P[slot][0] - ownSide->handMove[index].position[0]) / 10.0f;
        ownSide->operationMove[slot].step[1] = (x1_OperationPos1P[slot][1] - ownSide->handMove[index].position[1]) / 10.0f;
        ownSide->operationMove[slot].step[2] = (x1_OperationPos1P[slot][2] - ownSide->handMove[index].position[2]) / 10.0f;
        ownSide->operationMove[slot].moveTimer = 10;
        ownSide->hand.cards[index] = -1;
        break;
    }

    for (i = 0; i < cost; i++) {
        x1_CardPlayCostCard(ownSide);
    }
    x1_CardPlayCleanHand(&ownSide->hand);
}

/*
 * Why one side may not play the card at the given hand position, or zero when
 * it may. Event cards are never playable (11) and battle and situation cards
 * need enough play points (12); a Gnosis card or weapon also has to pass the
 * equipment checks, where a Gnosis card has no free slot (15), a Human weapon
 * needs a light slot (13) and every other such card a heavy one (14), and 16
 * means the card is equipment the slot search accepted.
 */
s32 x1_CGPDispoSub0(s32 side, CardGameWork *work, s32 index) {
    s32 error;
    CardPlaySide *ownSide;
    ownSide = &work->player;
    if (side != 0) {
        ownSide = &work->enemy;
    }
    error = 0;
    if (work->definitions[ownSide->hand.cards[index]].kind == CARD_KIND_EVENT) {
        error = 11;
    } else {
        if (work->definitions[ownSide->hand.cards[index]].kind == CARD_KIND_BATTLE) {
            if (ownSide->hand.playPoints[0] < work->definitions[ownSide->hand.cards[index]].playCost) {
                error = 12;
            }
        } else if (work->definitions[ownSide->hand.cards[index]].kind == CARD_KIND_SITUATION) {
            if (ownSide->hand.playPoints[1] < work->definitions[ownSide->hand.cards[index]].playCost) {
                error = 12;
            }
        }
        if (error == 0) {
            if (work->definitions[ownSide->hand.cards[index]].flags & (CARD_ATTR_GNOSIS | CARD_ATTR_WEAPON)) {
                error = x1_CardPlayChkCost(work->definitions, ownSide, ownSide->hand.cards[index], work);
                if (error == 0) {
                    error = x1_CardPlayChkCondition(work->definitions, ownSide, ownSide->hand.cards[index], work);
                    if (error == 0) {
                        error = 16;
                        if (work->definitions[ownSide->hand.cards[index]].flags & CARD_ATTR_GNOSIS) {
                            error = 15;
                        } else if (work->definitions[ownSide->hand.cards[index]].flags & CARD_ATTR_WEAPON_HUMAN) {
                            if (x1_CardPlayCntLight(work, ownSide) != 0) {
                                error = 13;
                            }
                        } else if (x1_CardEquipCntHeavy(work, ownSide, ownSide->hand.cards[index]) != 0) {
                            error = 14;
                        }
                    }
                }
            } else {
                error = x1_CardPlayChkCost(work->definitions, ownSide, ownSide->hand.cards[index], work);
                if (error == 0) {
                    error = x1_CardPlayChkCondition(work->definitions, ownSide, ownSide->hand.cards[index], work);
                }
            }
        }
    }
    return error;
}

/*
 * Plays the hand card at the given position for the side whose controller just
 * pressed the confirm button, and returns the result code the caller acts on:
 * zero (played, or nothing to do), 13..15 (CGPDispoSub0's codes for a card that
 * still needs a board slot, answered with the decide sound) or 15 as well when
 * the card paired with the played one (the id 7 below it) stands on the battle
 * row. The Lv 10 cards are refused when the play points fall short (12)
 * or when the card, or the card paired with it, is already in the disposal row
 * (5 and 9); a refusal shows its error message with the buzzer and returns zero.
 */
s32 x1_CGPDisposeSub(s32 side, CardGameWork *work, s32 index) {
    CardPlaySide *ownSide;
    u16 pressed;
    s32 result;
    s32 pairedOnBattle;
    s32 i;

    result = 0;
    ownSide = &work->player;
    pressed = work->command.input[0].pressed;
    if (side != 0) {
        pressed = work->command.input[1].pressed;
        ownSide = &work->enemy;
    }
    if (index < x1_CardPlayHandCnt(&ownSide->hand) && (pressed & PAD_CIRCLE)) {
        pairedOnBattle = 0;
        switch (ownSide->hand.cards[index]) {
        case CARD_ID_LV_10_MOMO:
        case CARD_ID_LV_10_KOS_MOS:
        case CARD_ID_LV_10_JR:
        case CARD_ID_LV_10_CHAOS:
            result = x1_CGPDispoSub0(side, work, index);
            if (result == 5 || result == 1) {
                result = 0;
            }
            /* fall through */
        case CARD_ID_LV_10_SHION:
        case CARD_ID_LV_10_ZIGGY:
            if (result == 0) {
                if (ownSide->hand.playPoints[0] < work->definitions[ownSide->hand.cards[index]].playCost) {
                    result = CGP_ERR_NOT_ENOUGH_POINTS;
                } else {
                    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                        s32 slotCard = ownSide->disposal[i].battle.layers[0].cardId;

                        if (ownSide->hand.cards[index] - CGP_PAIRED_CARD_OFFSET == slotCard) {
                            result = 9;
                            break;
                        }
                        if (ownSide->hand.cards[index] == ownSide->disposal[i].battle.layers[0].cardId) {
                            result = 5;
                            break;
                        }
                    }
                    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                        if (ownSide->hand.cards[index] - CGP_PAIRED_CARD_OFFSET ==
                            ownSide->battle[i].battle.layers[0].cardId) {
                            pairedOnBattle = 1;
                            result = 15;
                            break;
                        }
                    }
                }
            }
        }
        if (!pairedOnBattle) {
            if (result == 0) {
                result = x1_CGPDispoSub0(side, work, index);
            }
            switch (result) {
            case 0:
                if (work->definitions[ownSide->hand.cards[index]].kind == CARD_KIND_BATTLE) {
                    ownSide->hand.playPoints[0] -= work->definitions[ownSide->hand.cards[index]].playCost;
                } else {
                    ownSide->hand.playPoints[1] -= work->definitions[ownSide->hand.cards[index]].playCost;
                }
                x1_CardPlayDisployment(side, work, ownSide, index);
                /* fall through */
            case 13:
            case 14:
            case 15: x1_xglSoundEffectNormalID(SE_DECIDE, 0); return result;
            default:
                if (result == CGP_ERR_NOT_ENOUGH_POINTS) {
                    if (work->definitions[ownSide->hand.cards[index]].kind == CARD_KIND_BATTLE) {
                        x1_CGPSetErrorMess(side, work, CGP_ERR_NOT_ENOUGH_POINTS);
                    } else {
                        x1_CGPSetErrorMess(side, work, 10);
                    }
                } else {
                    x1_CGPSetErrorMess(side, work, result);
                }
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                result = 0;
                break;
            }
        }
    }
    return result;
}

/*
 * Moves the cursor (CGPCursorMove2) and resolves the card at its new
 * position (CGPCursor2Pos), then clears the resolved card id to -1 unless
 * the zone is 2 or 4 (nonzero flag) or 5 or 6 (zero flag). `unused` is never read.
 */
s16 x1_CGPMoveSub(s32 flag, void *unused, CardGameWork *work) {
    CardCursorPosition position;

    position.index = -1;
    x1_CGPCursorMove2(flag, work);
    x1_CGPCursor2Pos(&position, work);
    if (flag == 0) {
        if (position.zone != 5 && position.zone != 6) {
            position.cardId = -1;
        }
    } else {
        if (position.zone != 4 && position.zone != 2) {
            position.cardId = -1;
        }
    }
    return position.cardId;
}

/*
 * Raise or lower an attack's power before the damage is worked out. Operation
 * cards in play on either side act through the attacking card's flags, and
 * three attacking cards act on their own: Hammer counts the Mech cards in play on
 * its own board, Albedo looks for Kirschwasser there and Gargoyle plays its
 * trigger command. A power that fell below zero counts as none.
 */
s32 x1_CGPBattleBeforeEffect(s32 side, CardGameWork *work, s32 power, CardLayerStack *stack, s32 slot) {
    CardPlaySide *own;
    CardPlaySide *foe;
    s32 cardId;
    s32 i;

    cardId = stack->layers[0].cardId;
    if (side == 0) {
        own = &work->player;
        foe = &work->enemy;
    } else {
        own = &work->enemy;
        foe = &work->player;
    }

    if (x1_CardPlayCntOpe(own, CARD_ID_HILBERT_EFFECT) != 0 || x1_CardPlayCntOpe(foe, CARD_ID_HILBERT_EFFECT) != 0) {
        if (work->definitions[cardId].flags & CARD_ATTR_GNOSIS) {
            power--;
        }
    }

    i = x1_CardPlayCntOpe(own, CARD_ID_STIM);
    if (i != 0) {
        if (work->definitions[cardId].flags & CARD_ATTR_HUMAN) {
            while (i > 0) {
                i--;
                power++;
            }
        }
    }

    i = x1_CardPlayCntOpe(own, CARD_ID_MYSTERIOUS_GIRL) + x1_CardPlayCntOpe(foe, CARD_ID_MYSTERIOUS_GIRL);
    if (i != 0) {
        if (work->definitions[cardId].flags & CARD_ATTR_GNOSIS) {
            while (i > 0) {
                i--;
                power++;
            }
        }
    }

    i = x1_CardPlayCntOpe(own, CARD_ID_ZOHAR) + x1_CardPlayCntOpe(foe, CARD_ID_ZOHAR);
    if (i != 0) {
        while (i > 0) {
            i--;
            power++;
        }
    }

    switch (cardId) {
    case CARD_ID_HAMMER:
        if (stack->layers[1].cardId != CARD_ID_EYEGLASSES && stack->layers[1].cardId != CARD_ID_MISSILE_POD) {
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (own->battle[i].battle.layers[0].cardId >= 0) {
                    if (work->definitions[own->battle[i].battle.layers[0].cardId].flags & CARD_ATTR_MECH) {
                        power++;
                    }
                }
            }
        }
        break;
    case CARD_ID_ALBEDO:
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (own->battle[i].battle.layers[0].cardId == CARD_ID_KIRSCHWASSER) {
                power++;
                break;
            }
        }
        break;
    case CARD_ID_GARGOYLE: x1_CardPlayCommandPlay(side, CARD_COMMAND_GARGOYLE_TRIGGER, work, slot, 0); break;
    }

    return (power < 0) ? 0 : power;
}

/*
 * Extra battle effects the attacking card scores, added to the effect count
 * CGPBattleCalcuration keeps. An attacker whose stack has the no-damage flag scores
 * nothing at all. The MOMO cards score one for Kirschwasser standing anywhere on
 * their own battle row; they and the 100 Series score one more when the defending
 * card is a Gnosis, and any attacker stacking a Saber scores three for the
 * same reason.
 */
s32 x1_CGPBattleAttackEffect(s32 side, CardGameWork *work, s32 effect, CardLayerStack *attacker,
                          CardLayerStack *defender) {
    CardPlaySide *own;
    s16 attackCard;
    s16 i;

    own = &work->player;
    if (side != 0) {
        own = &work->enemy;
    }
    attackCard = attacker->layers[0].cardId;
    if (attacker->flags & CARD_STACK_FLAG_NO_DAMAGE) {
        effect = 0;
    } else if (defender != 0) {
        switch (attackCard) {
        case CARD_ID_LV_1_MOMO:
        case CARD_ID_SWIM_SUIT_MOMO:
        case CARD_ID_LV_10_MOMO:
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (own->battle[i].battle.layers[0].cardId == CARD_ID_KIRSCHWASSER) {
                    effect++;
                    break;
                }
            }
            if (defender->layers[0].cardId >= 0 &&
                (work->definitions[defender->layers[0].cardId].flags & CARD_ATTR_GNOSIS)) {
                effect++;
            }
            break;
        case CARD_ID_100_SERIES:
            if (defender->layers[0].cardId >= 0 &&
                (work->definitions[defender->layers[0].cardId].flags & CARD_ATTR_GNOSIS)) {
                effect++;
            }
            break;
        }
        if (attacker->layers[1].cardId == CARD_ID_SABER && defender->layers[0].cardId >= 0 &&
            (work->definitions[defender->layers[0].cardId].flags & CARD_ATTR_GNOSIS)) {
            effect += 3;
        }
    }
    return effect;
}

/*
 * Attack power left after the defender's protections: it drops by one for every
 * Tune Up in play on the defending side when the defender's base card is a
 * Mech, and by one for each defender layer that is a Shield or a Battle Suit,
 * or Lv 10 Shion while the attacker's base card is a Realian. Never below zero.
 */
s32 x1_CGPBattleDiffenceEffect(s32 side, CardGameWork *work, s32 power, CardLayerStack *defender,
                            CardLayerStack *attacker) {
    CardPlaySide *defenderSide;
    CardDefinition *defs;
    s32 cardId;
    s16 value;
    s16 i;

    defenderSide = (side == 0) ? &work->enemy : &work->player;
    value = x1_CardPlayCntOpe(defenderSide, CARD_ID_TUNE_UP);
    cardId = defender->layers[0].cardId;
    defs = work->definitions;
    if (defs[cardId].flags & CARD_ATTR_MECH) {
        for (i = 0; i < value; i++) {
            power--;
        }
    }
    for (i = 0; i < 40; i++) {
        value = defender->layers[i].cardId;
        if (value >= 0) {
            switch (value) {
            case CARD_ID_LV_10_SHION:
                if (attacker->layers[0].cardId >= 0 && (defs[attacker->layers[0].cardId].flags & CARD_ATTR_REALIAN)) {
                    power--;
                }
                break;
            case CARD_ID_SHIELD:
            case CARD_ID_BATTLE_SUIT: power--; break;
            }
        }
    }
    return (power < 0) ? 0 : power;
}

/*
 * What a destroyed card leaves behind. A MOMO card survives with one life left
 * while the other side has Joachim Mizrahi in play; U-Tic Soldier, VX-9000, Wilhelm
 * and Cherenkov each play a command of their own, and Cherenkov queues the last
 * card of the other side's junk pile again when a copy of it is destroyed there.
 * Once the card is really gone, Human Sacrifice recovers as many cards as the card
 * reserved and Supply Order plays its trigger command for every side that has one
 * in play.
 */
s32 x1_CGPBAEsub(s32 side, CardGameWork *work, s32 power, CardLayerStack *attacker, CardLayerStack *defender) {
    CardPlaySide *own;
    CardPlaySide *foe;
    s16 *command;
    s16 foeSide;
    s16 ownSlot;
    s16 i;
    s32 card;
    s32 cardId;
    s32 found;
    s32 junkIndex;

    cardId = defender->layers[0].cardId;
    if (side == 0) {
        foeSide = 1;
        own = &work->player;
        foe = &work->enemy;
    } else {
        foeSide = 0;
        own = &work->enemy;
        foe = &work->player;
    }
    if (defender->layers[0].life <= 0) {
        defender->layers[0].life = 0;

        ownSlot = -1;
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (attacker == &own->battle[i].battle) {
                ownSlot = i;
                break;
            }
        }
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (defender == &foe->battle[i].battle) {
                break;
            }
        }

        switch (cardId) {
        case CARD_ID_LV_1_MOMO:
        case CARD_ID_SWIM_SUIT_MOMO:
        case CARD_ID_LV_10_MOMO:
            if (x1_CardPlayCntBtl(foe, CARD_ID_JOACHIM_MIZRAHI) != 0) {
                defender->layers[0].life = 1;
                x1_CardPlayCommandPlay(side, CARD_COMMAND_JOACHIM_MIZRAHI_TRIGGER, work, foeSide, 0);
            }
            break;
        case CARD_ID_U_TIC_SOLDIER:
            x1_CardPlayCommandPlay(side, CARD_COMMAND_U_TIC_SOLDIER_TRIGGER, work, foeSide, 0);
            break;
        case CARD_ID_VX_9000: x1_CardPlayCommandPlay(side, CARD_COMMAND_VX_9000_BATTLE_TRIGGER, work, 0, 0); break;
        case CARD_ID_WILHELM: x1_CardPlayCommandPlay(side, CARD_COMMAND_WILHELM_TRIGGER, work, ownSlot, 0); break;
        case CARD_ID_CHERENKOV:
            found = 0;
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (foe->battle[i].battle.layers[0].cardId == CARD_ID_CHERENKOV &&
                    foe->battle[i].battle.layers[0].life <= 0) {
                    found = 1;
                    break;
                }
            }
            if (found != 0) {
                junkIndex = x1_CardPlayJunkCnt(foe) - 1;
                if (junkIndex >= 0) {
                    card = foe->junk[junkIndex];
                    if (work->definitions[card].kind == CARD_KIND_BATTLE) {
                        if ((work->definitions[card].flags & (CARD_ATTR_HUMAN | CARD_ATTR_REALIAN | CARD_ATTR_MECH)) !=
                            0) {
                            if (x1_CardPlayIdentityCheck(work, foe, work->definitions[card].identity) == 0) {
                                command = x1_CPCSearchCommWk(side, work);
                                if (command != 0) {
                                    command[CARD_QUEUE_COMMAND] = CARD_COMMAND_CHERENKOV;
                                    command[CARD_QUEUE_PHASE] = CARD_PHASE_ADJUST;
                                    if (side != 0) {
                                        command[CARD_QUEUE_PHASE] = CARD_PHASE_ADJUST + CARD_PHASES_PER_SIDE;
                                    }
                                    command[CARD_QUEUE_OPERAND] = i;
                                    command[CARD_QUEUE_TARGET] = junkIndex;
                                }
                            }
                        }
                    }
                }
            }
            break;
        }

        if (defender->layers[0].life <= 0) {
            if (x1_CardPlayCntOpe(foe, CARD_ID_HUMAN_SACRIFICE) != 0) {
                for (i = 0; i < work->definitions[defender->layers[0].cardId].reserveCost; i++) {
                    x1_CardPlayRecavery(foe);
                }
            }
            if (work->definitions[defender->layers[0].cardId].flags & CARD_ATTR_REALIAN) {
                if (x1_CardPlayCntOpe(own, CARD_ID_SUPPLY_ORDER) != 0) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_SUPPLY_ORDER_TRIGGER, work, side, 0);
                }
                if (x1_CardPlayCntOpe(foe, CARD_ID_SUPPLY_ORDER) != 0) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_SUPPLY_ORDER_TRIGGER, work, foeSide, 0);
                }
            }
        }
    }
    return 0;
}

/*
 * Effects that resolve once a battle is over. While the battle produced an
 * effect, the defending Ziggy cards down the attacking stack, AG-04, AG-02 M,
 * Goblin and Cerberus down it as well, and Lv 1 Shion plays its trigger command
 * once the attacking stack has run out of life. Both the attacking and the supporting
 * stack then run their own after-effects.
 */
void x1_CGPBattleAfterEffect(s32 side, CardGameWork *work, s32 effect, s32 operand, CardLayerStack *defender,
                          CardLayerStack *attacker, CardLayerStack *support) {
    s16 card;

    card = defender->layers[0].cardId;
    if (card == CARD_ID_LV_1_ZIGGY || card == CARD_ID_LV_10_ZIGGY) {
        if (effect != 0 && attacker != 0) {
            attacker->flags |= CARD_STACK_FLAG_FROZEN;
        }
    }
    if (effect != 0) {
        switch (card) {
        case CARD_ID_LV_1_SHION:
            if (attacker->layers[0].life <= 0) {
                x1_CardPlayCommandPlay(side, CARD_COMMAND_LV_1_SHION_TRIGGER, work, operand, 0);
            }
            break;
        case CARD_ID_AG_04:
        case CARD_ID_AG_02_M: attacker->flags |= CARD_STACK_FLAG_FROZEN; break;
        case CARD_ID_GOBLIN:
        case CARD_ID_CERBERUS: attacker->flags |= CARD_STACK_FLAG_FROZEN; break;
        }
    }
    if (attacker != 0) {
        x1_CGPBAEsub(side, work, effect, defender, attacker);
    }
    if (support != 0) {
        x1_CGPBAEsub(side, work, effect, defender, support);
    }
}

/*
 * Damage one attack deals. The attacker's effects raise the power, the
 * defender's lower it, and what is left is taken off the defending card. A card
 * stacked on the attacker that pierces (Proto Dora, AG-05, VX-7000 or Cannon) passes
 * the damage beyond the defending card's life to the card behind it. *destroyed is set
 * to 1 when the defending card is destroyed and to 2 when the card behind is too.
 * The damage still left over is returned.
 */
s32 x1_CGPBattleCalcuration(s32 side, CardGameWork *work, s32 power, s32 *battleDone, CardLayerStack *attacker,
                         CardLayerStack *defender, CardLayerStack *behind, s32 *destroyed) {
    s32 damage;
    s32 taken;
    s32 pierces;
    s32 i;

    power = x1_CGPBattleAttackEffect(side, work, power, attacker, defender);
    damage = x1_CGPBattleDiffenceEffect(side, work, power, defender, attacker);
    *battleDone = 1;
    pierces = 0;
    if (damage != 0) {
        for (i = 39; i >= 0; i--) {
            if (attacker->layers[i].cardId >= 0) {
                if (attacker->layers[i].cardId == CARD_ID_PROTO_DORA || attacker->layers[i].cardId == CARD_ID_AG_05 ||
                    attacker->layers[i].cardId == CARD_ID_VX_7000 || attacker->layers[i].cardId == CARD_ID_CANNON) {
                    pierces = 1;
                    break;
                }
            }
        }
        if (pierces != 0 && defender->layers[0].life < damage) {
            *destroyed = 1;
            taken = defender->layers[0].life;
            defender->layers[0].life = 0;
            x1_CardSetEffect(side, work, CGP_EFFECT_DAMAGE, taken, 0, defender->position, defender);
            damage -= taken;
            if (behind != 0) {
                if (behind->layers[0].life < damage) {
                    taken = behind->layers[0].life;
                    behind->layers[0].life = 0;
                    damage -= taken;
                    *destroyed = 2;
                } else {
                    taken = damage;
                    damage = 0;
                    behind->layers[0].life -= taken;
                }
                x1_CardSetEffect(side, work, CGP_EFFECT_PIERCE_ATTACK_ONE_DESTROYED, 0, 0, attacker->position, behind);
                x1_CardSetEffect(side, work, CGP_EFFECT_DAMAGE_ONE_DESTROYED, taken, 0, behind->position, behind);
            }
        } else {
            x1_CardSetEffect(side, work, CGP_EFFECT_DAMAGE, damage, 0, defender->position, defender);
            defender->layers[0].life -= damage;
            damage = 0;
        }
    }
    if (defender != 0) {
        if (defender->layers[0].life < 0) {
            defender->layers[0].life = 0;
        }
    }
    if (behind != 0) {
        if (behind->layers[0].life < 0) {
            behind->layers[0].life = 0;
        }
    }
    return damage;
}

/*
 * Base attack power of the topmost card on a stack, scanning down from the
 * last layer for the highest occupied one; Shield, Battle Suit and Eyeglasses
 * only modify a card, so the base layer (index 0) is used instead when the
 * topmost occupied layer holds one of them.
 */
s32 x1_CGPCalcPower(CardGameWork *work, CardLayerStack *stack) {
    s32 i;
    s32 cardId;

    for (i = 39; i >= 0; i--) {
        if (stack->layers[i].cardId >= 0) {
            break;
        }
    }
    cardId = stack->layers[i].cardId;
    if (cardId == CARD_ID_SHIELD || cardId == CARD_ID_BATTLE_SUIT || cardId == CARD_ID_EYEGLASSES) {
        i = 0;
    }
    return work->definitions[stack->layers[i].cardId].attackPower;
}

/*
 * Power a card in play attacks with: its base power plus the two bonuses it
 * carries, doubled once per boost. A card whose attack type is 4 spends its
 * boosts instead of doubling.
 */
s32 x1_CGPCalcPowerPlus(CardGameWork *work, CardLayerStack *card, s32 power) {
    s32 boosts;

    if (card->layers[0].cardId < 0) {
        power = 0;
    } else {
        power += card->layers[0].powerPlus;
        power += card->layers[0].flag;
        if (x1_CardChkAttackType(work->definitions, card) == 4) {
            card->layers[0].boostCount = 0;
        }
        boosts = card->layers[0].boostCount;
        if (boosts > 0) {
            do {
                boosts--;
                power *= 2;
            } while (boosts != 0);
        }
    }
    return power;
}

/*
 * Power a card gains or loses from the situation cards in play. Hilbert Effect
 * on either side costs a Gnosis card one point; every copy of Stim on this side
 * adds one to a Human, every copy of Mysterious Girl on either side one to a
 * Gnosis, and every copy of Zohar one to any card. Albedo also gains a point while Kirschwasser stands on one of
 * this side's battle slots, and Hammer one for every battle slot holding a Mech.
 */
s32 x1_CGPCalcPowerEnv(s32 side, CardGameWork *work, s32 power, s32 cardId) {
    CardPlaySide *ownSide;
    CardPlaySide *foeSide;
    s32 i;

    if (side == 0) {
        ownSide = &work->player;
        foeSide = &work->enemy;
    } else {
        ownSide = &work->enemy;
        foeSide = &work->player;
    }
    if (x1_CardPlayCntOpe(ownSide, CARD_ID_HILBERT_EFFECT) != 0 || x1_CardPlayCntOpe(foeSide, CARD_ID_HILBERT_EFFECT) != 0) {
        if (work->definitions[cardId].flags & CARD_ATTR_GNOSIS) {
            power--;
        }
    }
    i = x1_CardPlayCntOpe(ownSide, CARD_ID_STIM);
    if (i != 0) {
        if (work->definitions[cardId].flags & CARD_ATTR_HUMAN) {
            while (i > 0) {
                i--;
                power++;
            }
        }
    }
    i = x1_CardPlayCntOpe(ownSide, CARD_ID_MYSTERIOUS_GIRL) + x1_CardPlayCntOpe(foeSide, CARD_ID_MYSTERIOUS_GIRL);
    if (i != 0) {
        if (work->definitions[cardId].flags & CARD_ATTR_GNOSIS) {
            while (i > 0) {
                i--;
                power++;
            }
        }
    }
    i = x1_CardPlayCntOpe(ownSide, CARD_ID_ZOHAR) + x1_CardPlayCntOpe(foeSide, CARD_ID_ZOHAR);
    if (i != 0) {
        while (i > 0) {
            i--;
            power++;
        }
    }
    switch (cardId) {
    case CARD_ID_HAMMER:
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->battle[i].battle.layers[0].cardId >= 0 &&
                (work->definitions[ownSide->battle[i].battle.layers[0].cardId].flags & CARD_ATTR_MECH)) {
                power++;
            }
        }
        break;
    case CARD_ID_ALBEDO:
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->battle[i].battle.layers[0].cardId == CARD_ID_KIRSCHWASSER) {
                power++;
                break;
            }
        }
        break;
    }
    return power;
}

/*
 * Upkeep of one board slot: refreshes the side's deck and discard counts, counts
 * the damage timer down or copies the life for display, and keeps the power in
 * line with the base card's definition while nothing is stacked on it. A base
 * card without life left (once the damage timer ran out) sends every card of the
 * stack to the discard pile under Gnosis Phenomenon and to the junk pile otherwise;
 * a stacked card without life goes to the junk pile. Each moved card gets a move record that slides it to the pile.
 * `place` names the board area (CGP_AREA_*) and slot the stack stands on.
 */
void x1_CGPHPCheckSub(CardDefinition *definitions, CardPlaySide *side, CardLayerStack *stack, CGPBoardArea *place) {
    s32 count;
    s32 i;

    side->hand.deckCount = x1_CardPlayYamaCnt(side);
    side->hand.suteCount = x1_CardPlaySuteCnt(side);
    stack->previousFlags = stack->flags;
    if (stack->layers[0].cardId < 0) {
        return;
    }
    if (stack->layers[0].damageTimer != 0) {
        stack->layers[0].damageTimer--;
    } else {
        stack->layers[0].shownLife = stack->layers[0].life;
    }
    if (stack->layers[1].cardId < 0) {
        /* powerLimit is compared as a signed byte. */
        if (stack->powerLimit != definitions[stack->layers[0].cardId].basePower) {
            stack->power = definitions[stack->layers[0].cardId].basePower;
            stack->powerLimit = definitions[stack->layers[0].cardId].basePower;
        }
    }
    if (stack->layers[0].damageTimer == 0 && stack->layers[0].life <= 0) {
        if (x1_CardPlayCntOpe(side, CARD_ID_GNOSIS_PHENOMENON) &&
            (definitions[stack->layers[0].cardId].flags & CARD_ATTR_GNOSIS)) {
            count = x1_CardPlaySuteCnt(side);
            for (i = 0; i < 40; i++) {
                if (stack->layers[i].cardId >= 0) {
                    side->suteMove[count].moveTimer = CGP_PILE_MOVE_FRAMES;
                    side->suteMove[count].kind = 0;
                    side->suteMove[count].position[0] = stack->position[0];
                    side->sute[count] = stack->layers[i].cardId;
                    side->suteMove[count].position[1] = stack->position[1];
                    side->suteMove[count].position[2] = CGP_PILE_MOVE_Z;
                    stack->layers[i].cardId = -1;
                    side->suteMove[count].step[0] = (CGP_SUTE_PILE_X - stack->position[0]) / CGP_PILE_MOVE_FRAMES;
                    side->suteMove[count].step[1] = (CGP_SUTE_PILE_Y - stack->position[1]) / CGP_PILE_MOVE_FRAMES;
                    side->suteMove[count].step[2] = 0.0f;
                    count++;
                }
            }
        } else {
            count = x1_CardPlayJunkCnt(side);
            for (i = 0; i < 40; i++) {
                if (stack->layers[i].cardId >= 0) {
                    if (place->area == CGP_AREA_ENEMY_DISPOSAL || place->area == CGP_AREA_PLAYER_DISPOSAL) {
                        side->junkMove[count].position[0] = side->disposal[place->slot].battle.position[0];
                        side->junkMove[count].position[1] = side->disposal[place->slot].battle.position[1];
                        side->junkMove[count].position[2] = CGP_PILE_MOVE_Z;
                    } else {
                        side->junkMove[count].position[0] = side->battle[place->slot].battle.position[0];
                        side->junkMove[count].position[1] = side->battle[place->slot].battle.position[1];
                        side->junkMove[count].position[2] = CGP_PILE_MOVE_Z;
                    }
                    side->junkMove[count].step[0] =
                        (x1_JunkPos1P[1][0] - side->junkMove[count].position[0]) / CGP_PILE_MOVE_FRAMES;
                    side->junkMove[count].step[1] =
                        (x1_JunkPos1P[1][1] - side->junkMove[count].position[1]) / CGP_PILE_MOVE_FRAMES;
                    side->junkMove[count].step[2] = 0.0f;
                    side->junkMove[count].moveTimer = CGP_PILE_MOVE_FRAMES;
                    side->junk[count] = stack->layers[i].cardId;
                    stack->layers[i].cardId = -1;
                    count++;
                }
            }
        }
    }
    if (stack->layers[1].cardId >= 0 && stack->layers[1].life <= 0) {
        stack->power = definitions[stack->layers[0].cardId].basePower;
        stack->powerLimit = definitions[stack->layers[0].cardId].basePower;
        count = x1_CardPlayJunkCnt(side);
        if (place->area == CGP_AREA_ENEMY_DISPOSAL || place->area == CGP_AREA_PLAYER_DISPOSAL) {
            side->junkMove[count].position[0] = side->disposal[place->slot].battle.position[0];
            side->junkMove[count].position[1] = side->disposal[place->slot].battle.position[1];
            side->junkMove[count].position[2] = CGP_PILE_MOVE_Z;
        } else {
            side->junkMove[count].position[0] = side->battle[place->slot].battle.position[0];
            side->junkMove[count].position[1] = side->battle[place->slot].battle.position[1];
            side->junkMove[count].position[2] = CGP_PILE_MOVE_Z;
        }
        side->junkMove[count].step[0] = (x1_JunkPos1P[1][0] - side->junkMove[count].position[0]) / CGP_PILE_MOVE_FRAMES;
        side->junkMove[count].step[1] = (x1_JunkPos1P[1][1] - side->junkMove[count].position[1]) / CGP_PILE_MOVE_FRAMES;
        side->junkMove[count].step[2] = 0.0f;
        side->junkMove[count].moveTimer = CGP_PILE_MOVE_FRAMES;
        side->junk[count] = stack->layers[1].cardId;
        stack->layers[1].cardId = -1;
    }
}

/*
 * Recheck the hit points of every card standing on either board: first the
 * four disposal slots of both sides, then their four battle slots.
 */
void x1_CGPRefreshFieldHP(CardGameWork *work) {
    CGPBoardArea playerPlace;
    CGPBoardArea enemyPlace;
    CardPlaySide *player;
    CardPlaySide *enemy;
    s32 i;

    player = &work->player;
    enemy = &work->enemy;
    playerPlace.area = 6;
    enemyPlace.area = 2;
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        playerPlace.slot = i;
        enemyPlace.slot = i;
        x1_CGPHPCheckSub(work->definitions, player, &player->disposal[i].battle, &playerPlace);
        x1_CGPHPCheckSub(work->definitions, enemy, &enemy->disposal[i].battle, &enemyPlace);
    }
    playerPlace.area = 5;
    enemyPlace.area = 4;
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        playerPlace.slot = i;
        enemyPlace.slot = i;
        x1_CGPHPCheckSub(work->definitions, player, &player->battle[i].battle, &playerPlace);
        x1_CGPHPCheckSub(work->definitions, enemy, &enemy->battle[i].battle, &enemyPlace);
    }
}

/*
 * One battle step of the card in battle slot `slot` of `side`. A queued battle
 * command runs first; otherwise the top card of the stack decides the attack
 * type and power. When the command matches that type the slot is highlighted,
 * its countdown runs, and once it reaches zero the card attacks: the opposing
 * card (and the one behind it when that slot is occupied), the `support` stack, or
 * the other side directly. The damage left over is shown and paid from the foe's
 * hand, one card per point of damage. Returns 1 when a queued command ran, otherwise 0.
 */
s32 x1_CGPBattleSub(s32 side, u16 command, s32 slot, CardGameWork *work, CardPlaySide *ownSide, CardPlaySide *foeSide,
                 CardLayerStack *support) {
    CardCursorPosition x1_cursor;
    s32 battleDone;
    s32 destroyed;
    s16 *queue;
    s32 result = 0;
    s32 otherSide = (side == 0);
    s32 attackType;
    s32 power;
    s32 hasUpperLayer;
    s32 i;

    destroyed = 0;
    queue = &work->commandQueue[0][0][0];
    if (side != 0) {
        queue = &work->commandQueue[1][0][0];
    }
    if (x1_CardPlayCommandCheck(work->command.phase, queue)) {
        x1_CardPlayCommandBattleExecute(side, work->command.phase, work);
        result = 1;
        x1_CGPRefreshFieldHP(work);
    } else if (ownSide->battle[slot].battle.layers[0].cardId >= 0) {
        for (i = CGP_STACK_TOP_LAYER; i >= 0; i--) {
            if (ownSide->battle[slot].battle.layers[i].cardId >= 0) {
                break;
            }
        }
        hasUpperLayer = (i != 0);
        if (ownSide->battle[slot].battle.layers[i].cardId == CARD_ID_SHIELD ||
            ownSide->battle[slot].battle.layers[i].cardId == CARD_ID_BATTLE_SUIT ||
            ownSide->battle[slot].battle.layers[i].cardId == CARD_ID_EYEGLASSES) {
            i = 0;
        }
        power = work->definitions[ownSide->battle[slot].battle.layers[i].cardId].attackPower;
        attackType = x1_CardChkAttackType(work->definitions, &ownSide->battle[slot].battle);
        power = x1_CGPCalcPowerPlus(work, &ownSide->battle[slot].battle, power);
        if (command == attackType) {
            x1_cursor.zone = CGP_AREA_PLAYER_BATTLE;
            if (side != 0) {
                x1_cursor.zone = CGP_AREA_ENEMY_BATTLE;
            }
            x1_cursor.index = slot;
            x1_CardCursorActive(&work->x1_cursor, &x1_cursor, 2);
            if (attackType != CGP_ATTACK_SUPPORT) {
                if (ownSide->battle[slot].battle.power > 0) {
                    if (!(ownSide->battle[slot].battle.flags & CARD_STACK_FLAG_FROZEN)) {
                        ownSide->battle[slot].battle.power = ownSide->battle[slot].battle.power - 1;
                    }
                }
            }
            if (ownSide->battle[slot].battle.power <= 0 &&
                !(ownSide->battle[slot].battle.flags & CARD_STACK_FLAG_FROZEN)) {
                if (command != CGP_ATTACK_SUPPORT) {
                    ownSide->battle[slot].battle.power = ownSide->battle[slot].battle.powerLimit;
                }
                if (hasUpperLayer) {
                    if (work->definitions[ownSide->battle[slot].battle.layers[1].cardId].attackType !=
                        CGP_ATTACK_SUPPORT) {
                        if (ownSide->battle[slot].battle.layers[1].life < CGP_LIFE_WEAR_LIMIT) {
                            ownSide->battle[slot].battle.layers[1].life--;
                        }
                    }
                }
                power = x1_CGPBattleBeforeEffect(side, work, power, &ownSide->battle[slot].battle, slot);
                if (attackType == CGP_ATTACK_DIRECT) {
                    if (x1_CardPlayCntBtl(ownSide, CARD_ID_VX_10000) != 0 ||
                        x1_CardPlayCntBtl(foeSide, CARD_ID_VX_10000) != 0) {
                        power = 0;
                    }
                }
                if (ownSide->battle[slot].battle.flags & CARD_STACK_FLAG_NO_DAMAGE) {
                    power = 0;
                }
                if (power != 0) {
                    CardLayerStack *target;
                    CardLayerStack *behind;

                    battleDone = 0;
                    target = 0;
                    behind = 0;
                    if (command == CGP_ATTACK_SUPPORT) {
                        if (support != 0 && support->layers[0].cardId >= 0) {
                            target = support;
                            if (x1_CardPlayCntOpe(foeSide, CARD_ID_GOOD_LUCK)) {
                                if (work->definitions[target->layers[0].cardId].flags & CARD_ATTR_HUMAN) {
                                    power = 0;
                                }
                            }
                            if (power != 0) {
                                x1_CGPBattleCalcuration(side, work, power, &battleDone, &ownSide->battle[slot].battle,
                                                     target, 0, &destroyed);
                                x1_CardSetEffect(otherSide, work, CGP_EFFECT_BURST, 0, CARD_EFFECT_SE_HIT,
                                              target->position, target);
                            }
                        }
                        power = 0;
                    } else {
                        if (foeSide->battle[1 - (slot & 1)].battle.layers[0].cardId >= 0) {
                            target = &foeSide->battle[1 - (slot & 1)].battle;
                            if (foeSide->battle[3 - (slot & 1)].battle.layers[0].cardId >= 0) {
                                behind = &foeSide->battle[3 - (slot & 1)].battle;
                            }
                        } else if (!(attackType & 1)) {
                            if (foeSide->battle[3 - (slot & 1)].battle.layers[0].cardId >= 0) {
                                target = &foeSide->battle[3 - (slot & 1)].battle;
                            }
                        }
                        if (x1_CardPlayCntOpe(foeSide, CARD_ID_GOOD_LUCK) && target != 0) {
                            if (work->definitions[target->layers[0].cardId].flags & CARD_ATTR_HUMAN) {
                                if (behind != 0) {
                                    target = behind;
                                    behind = 0;
                                    if (work->definitions[target->layers[0].cardId].flags & CARD_ATTR_HUMAN) {
                                        target = 0;
                                    }
                                } else {
                                    target = 0;
                                }
                            }
                        }
                        if (slot < 2) {
                            switch (attackType) {
                            case CGP_ATTACK_FRONT:
                                if (target != 0) {
                                    x1_CGPBattleCalcuration(side, work, power, &battleDone, &ownSide->battle[slot].battle,
                                                         target, 0, &destroyed);
                                    if (work->definitions[ownSide->battle[slot].battle.layers[0].cardId].flags &
                                        CARD_ATTR_MECH) {
                                        x1_CardSetEffect(side, work, CGP_EFFECT_FRONT_ATTACK, 0, CGP_SE_FRONT_ATTACK_ALT,
                                                      ownSide->battle[slot].battle.position, target);
                                    } else {
                                        x1_CardSetEffect(side, work, CGP_EFFECT_FRONT_ATTACK, 0, CGP_SE_FRONT_ATTACK,
                                                      ownSide->battle[slot].battle.position, target);
                                    }
                                }
                                power = 0;
                                break;
                            case CGP_ATTACK_PIERCE:
                                if (target != 0) {
                                    s32 sound;

                                    sound = CGP_SE_ATTACK;
                                    if (work->definitions[ownSide->battle[slot].battle.layers[0].cardId].flags &
                                        CARD_ATTR_MECH) {
                                        sound = CGP_SE_ATTACK_ALT;
                                    }
                                    power =
                                        x1_CGPBattleCalcuration(side, work, power, &battleDone,
                                                             &ownSide->battle[slot].battle, target, behind, &destroyed);
                                    x1_CardSetEffect(side, work, CGP_EFFECT_PIERCE_ATTACK, 0, sound,
                                                  ownSide->battle[slot].battle.position, target);
                                }
                                break;
                            }
                        } else {
                            switch (attackType) {
                            case CGP_ATTACK_FRONT: power = 0; break;
                            case CGP_ATTACK_PIERCE:
                                if (target != 0) {
                                    s32 sound;

                                    sound = CGP_SE_ATTACK;
                                    if (work->definitions[ownSide->battle[slot].battle.layers[0].cardId].flags &
                                        CARD_ATTR_MECH) {
                                        sound = CGP_SE_ATTACK_ALT;
                                    }
                                    power =
                                        x1_CGPBattleCalcuration(side, work, power, &battleDone,
                                                             &ownSide->battle[slot].battle, target, behind, &destroyed);
                                    x1_CardSetEffect(side, work, CGP_EFFECT_PIERCE_ATTACK, 0, sound,
                                                  ownSide->battle[slot].battle.position, target);
                                }
                                break;
                            }
                        }
                    }
                    x1_CGPBattleAfterEffect(side, work, battleDone, slot, &ownSide->battle[slot].battle, target, behind);
                }
                if (power > CGP_POWER_MAX) {
                    power = CGP_POWER_MAX;
                }
                if (power != 0) {
                    s32 sound;

                    sound = CGP_SE_ATTACK;
                    if (work->definitions[ownSide->battle[slot].battle.layers[0].cardId].flags & CARD_ATTR_MECH) {
                        sound = CGP_SE_ATTACK_ALT;
                    }
                    if (attackType == CGP_ATTACK_PIERCE) {
                        if (destroyed == 0) {
                            x1_CardSetEffect(side, work, CGP_EFFECT_PIERCE_ATTACK, 0, sound,
                                          ownSide->battle[slot].battle.position, 0);
                        } else if (destroyed == 1) {
                            x1_CardSetEffect(side, work, CGP_EFFECT_PIERCE_ATTACK_ONE_DESTROYED, 0, sound,
                                          ownSide->battle[slot].battle.position, 0);
                        } else {
                            x1_CardSetEffect(side, work, CGP_EFFECT_PIERCE_ATTACK_MANY_DESTROYED, 0, sound,
                                          ownSide->battle[slot].battle.position, 0);
                        }
                    } else if (attackType == CGP_ATTACK_DIRECT) {
                        x1_xglSoundEffectParamDirect(CGP_SE_DIRECT_ATTACK, CGP_SE_DIRECT_VOLUME, CGP_SE_DIRECT_PAN);
                        x1_CardSetEffect(side, work, CGP_EFFECT_DIRECT_ATTACK, 0, 0, ownSide->battle[slot].battle.position,
                                      0);
                    }
                    if (!(foeSide->hand.commandFlags & CGP_HAND_FLAG_NO_DAMAGE)) {
                        i = x1_CardPlayCntOpe(ownSide, CARD_ID_TERRITORY_SHIFT) +
                            x1_CardPlayCntOpe(foeSide, CARD_ID_TERRITORY_SHIFT);
                        if (i != 0) {
                            if (work->definitions[ownSide->battle[slot].battle.layers[0].cardId].flags &
                                CARD_ATTR_GNOSIS) {
                                if (ownSide->hand.playPoints[2] > 0) {
                                    ownSide->hand.playPoints[2]--;
                                    x1_CardPlayCommandPlay(side, CARD_COMMAND_TERRITORY_SHIFT_TRIGGER, work, 0, 0);
                                }
                            }
                        }
                        if (destroyed == 0) {
                            x1_CardSetEffect(side, work, CGP_EFFECT_DAMAGE, power, CARD_EFFECT_SE_HIT, 0, 0);
                        } else if (destroyed == 1) {
                            x1_CardSetEffect(side, work, CGP_EFFECT_DAMAGE_ONE_DESTROYED, power, CARD_EFFECT_SE_HIT, 0, 0);
                        } else {
                            x1_CardSetEffect(side, work, CGP_EFFECT_DAMAGE_MANY_DESTROYED, power, CARD_EFFECT_SE_HIT, 0,
                                          0);
                        }
                        for (i = 0; i < power; i++) {
                            x1_CardPlayCostCard(foeSide);
                        }
                    } else {
                        x1_CardPlayCommandPlay(side, CARD_COMMAND_IMPREGNABLE_GUARD_TRIGGER, work, 0, 0);
                    }
                }
            }
        }
    }
    return result;
}

/* Starts a stage rotation to stage when the save enables it, in the 2P battle phase, once the
 * cooldown has run out. */
void x1_CGPRotStageSub(CardGameWork *work, u32 stage) {
    if ((work->save->flags & CARD_SAVE_ROTATE_STAGE) && work->fase == CARD_FASE_BATTLE_2P &&
        work->rotStageId != stage && work->rotStageCooldown == 0) {
        work->rotStageId = stage;
        work->rotStageCooldown = CGP_ROT_STAGE_COOLDOWN;
    }
}

/* Frames left to wait after a draw. */
static u8 timer_1;
/* Exchanges of the opening hand still on offer. */
static u8 change_2;
/* Hand index the exchange prompt and the draw steps highlight. */
static s8 cardno_3;
/* Cards still to pay for in the effect steps, then cards still to draw. */
static s32 cnt_0;

/*
 * First phase of a turn for one side (called with the side, the work area and
 * both sides' card records): offers the opening hand for up to three exchanges
 * ("Is this hand okay?"; cross takes a new hand, circle keeps it), highlights
 * and pays for the board cards that act at the start of the turn, offers the
 * top card of the deck ("Add this card to your hand?"), then draws the cards
 * of the turn one per step and hands over to CGPNextTurnSub once they are all
 * drawn.
 */
void x1_CGPDrawFaseProc(s32 side, CardGameWork *work, CardPlaySide *ownSide, CardPlaySide *foeSide) {
    CardPlaySide *activeSide; /* the record of `side`, the same address as ownSide */
    u16 held;
    u16 pressed;
    s32 autoPlay;
    s32 i;
    CardCursorPosition position;
    CardCursorPosition operationPosition;

    autoPlay = 0;
    if (side == 0) {
        activeSide = &work->player;
        held = work->command.input[0].held;
        pressed = work->command.input[0].pressed;
        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
            autoPlay = 1;
        }
    } else {
        activeSide = &work->enemy;
        held = work->command.input[1].held;
        pressed = work->command.input[1].pressed;
        {
            s32 autoFlag = work->flags & CGP_FLAG_SIDE1_AUTO;

            autoPlay = autoFlag != 0;
        }
    }
    switch ((s16)work->command.phaseTimer) {
    case CGP_DRAW_STEP_BEGIN:
        cnt_0 = 0;
        change_2 = CGP_DRAW_EXCHANGES;
        cardno_3 = 0;
        work->command.interruptMessId = CGP_DRAW_INTERRUPT_MESS;
        work->command.interruptMessTimer = CGP_INTERRUPT_MESS_FRAMES;
        ownSide->hand.playPoints[0] = 1;
        ownSide->hand.playPoints[1] = 1;
        ownSide->hand.playPoints[2] = 1;
        ownSide->hand.commandFlags = 0;
        work->x1_cursor.selectionSubMode = 0;
        work->x1_cursor.selectionMode = 0;
        x1_CGPRotStageSub(work, side);
        work->command.phaseTimer++;
        break;
    case CGP_DRAW_STEP_EXCHANGE_OFFER:
        if (work->command.turn != 0) {
            work->command.phaseTimer = CGP_DRAW_STEP_EFFECT_BEGIN;
        } else if (side == 0 ? (work->flags & CGP_FLAG_SIDE0_AUTO) : (work->flags & CGP_FLAG_SIDE1_AUTO)) {
            work->command.phaseTimer = CGP_DRAW_STEP_EFFECT_BEGIN;
        } else if (change_2 != 0) {
            work->command.phaseTimer++;
        } else {
            work->command.phaseTimer = CGP_DRAW_STEP_EFFECT_BEGIN;
        }
        break;
    case CGP_DRAW_STEP_EXCHANGE_PROMPT: {
        s32 count = x1_CardPlayHandCnt(&activeSide->hand);
        s32 message = 0;

        switch (change_2) {
        case 1: message = CGP_ERR_EXCHANGE_ONE; break;
        case 2: message = CGP_ERR_EXCHANGE_TWO; break;
        case 3: message = CGP_ERR_EXCHANGE_THREE; break;
        }
        /* With the stage rotated the pad's left and right swap their meaning. */
        if ((work->rotStageId == 0 && (pressed & PAD_RIGHT)) || (work->rotStageId != 0 && (pressed & PAD_LEFT))) {
            if (cardno_3 < count - 1) {
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                cardno_3++;
            }
        } else if ((work->rotStageId == 0 && (pressed & PAD_LEFT)) ||
                   (work->rotStageId != 0 && (pressed & PAD_RIGHT))) {
            if (cardno_3 > 0) {
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                cardno_3--;
            }
        }
        if (pressed & PAD_CROSS) {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer++;
        } else if (pressed & PAD_CIRCLE) {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            work->command.phaseTimer = CGP_DRAW_STEP_EFFECT_BEGIN;
        }
        if (held & PAD_TRIANGLE) {
            x1_CGPDispErrorMessPlus(side, message, activeSide->hand.cards[cardno_3]);
        } else {
            x1_CGPDispErrorMess(side, message);
        }
        if (CGP_HAND_FLIPPED(side, work)) {
            x1_CGCPHandDispSub3(work->definitions, activeSide, cardno_3, 0, 0);
        } else {
            x1_CGCPHandDispSub2(work->definitions, activeSide, cardno_3, 0);
        }
        break;
    }
    case CGP_DRAW_STEP_EXCHANGE: {
        s32 count = x1_CardPlayHandCnt(&activeSide->hand);
        s32 deckCount = x1_CardPlayYamaCnt(activeSide);

        /* The hand goes back under the deck, the deck is shuffled and a new hand is drawn. */
        for (i = 0; i < count; i++) {
            activeSide->deck[deckCount + i] = activeSide->hand.cards[i];
            activeSide->hand.cards[i] = -1;
        }
        x1_CardPlayShuffleYama(activeSide);
        for (i = CGP_DRAW_HAND_SIZE - 1; i >= 0; i--) {
            x1_CardPlayDrawCard(activeSide);
        }
        work->command.phaseTimer = CGP_DRAW_STEP_EXCHANGE_OFFER;
        change_2--;
        break;
    }
    case CGP_DRAW_STEP_EFFECT_BEGIN:
        work->command.phaseTimer++;
        /* fall through */
    case CGP_DRAW_STEP_EFFECT_COUNT: {
        s32 slot;

        /* Counts the Matthews cards on both sides: one point each in a disposal slot, two in a battle slot. */
        cnt_0 = 0;
        if (x1_CardPlayCntDsp(ownSide, CARD_ID_MATTHEWS)) {
            cnt_0 += 1;
        }
        if (x1_CardPlayCntBtl(ownSide, CARD_ID_MATTHEWS)) {
            cnt_0 += 2;
        }
        if (x1_CardPlayCntDsp(foeSide, CARD_ID_MATTHEWS)) {
            cnt_0 += 1;
        }
        if (x1_CardPlayCntBtl(foeSide, CARD_ID_MATTHEWS)) {
            cnt_0 += 2;
        }
        if (cnt_0 == 0) {
            work->command.phaseTimer = CGP_DRAW_STEP_OPE_CURSOR;
            break;
        }
        if (!autoPlay) {
            x1_CGPSetErrorMessPlus(side, work, CGP_ERR_USE_CARD_EFFECT, CARD_ID_MATTHEWS);
        }
        for (slot = 0; slot < CARD_BOARD_SLOTS; slot++) {
            if (work->player.battle[slot].battle.layers[0].cardId == CARD_ID_MATTHEWS) {
                position.zone = CGP_AREA_PLAYER_BATTLE;
                position.index = slot;
                x1_CardCursorActive(&work->x1_cursor, &position, 2);
            }
            if (work->enemy.battle[slot].battle.layers[0].cardId == CARD_ID_MATTHEWS) {
                position.zone = CGP_AREA_ENEMY_BATTLE;
                position.index = slot;
                x1_CardCursorActive(&work->x1_cursor, &position, 2);
            }
        }
        for (slot = 0; slot < CARD_BOARD_SLOTS; slot++) {
            if (work->player.disposal[slot].battle.layers[0].cardId == CARD_ID_MATTHEWS) {
                position.zone = CGP_AREA_PLAYER_DISPOSAL;
                position.index = slot;
                x1_CardCursorActive(&work->x1_cursor, &position, 2);
            }
            if (work->enemy.disposal[slot].battle.layers[0].cardId == CARD_ID_MATTHEWS) {
                position.zone = CGP_AREA_ENEMY_DISPOSAL;
                position.index = slot;
                x1_CardCursorActive(&work->x1_cursor, &position, 2);
            }
        }
        work->command.phaseTimer++;
        break;
    }
    case CGP_DRAW_STEP_EFFECT_PAY:
        x1_CardPlayCostCard(ownSide);
        cnt_0--;
        work->command.phaseTimer++;
        break;
    case CGP_DRAW_STEP_EFFECT_WAIT:
        if (cnt_0 <= 0) {
            work->command.phaseTimer = CGP_DRAW_STEP_OPE_CURSOR;
        } else {
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
        }
        break;
    case CGP_DRAW_STEP_OPE_CURSOR:
        x1_CardCursorPassive(&work->x1_cursor);
        cnt_0 = 0;
        if (!autoPlay) {
            if (x1_CardPlayCntOpe(ownSide, CARD_ID_COLLECTIVE) != 0) {
                for (i = 0; i < CARD_OPERATION_SLOTS; i++) {
                    if (ownSide->operations[i] == CARD_ID_COLLECTIVE) {
                        operationPosition.zone = CGP_AREA_PLAYER_OPERATION;
                        if (side != 0) {
                            operationPosition.zone = CGP_AREA_ENEMY_OPERATION;
                        }
                        operationPosition.index = i;
                        x1_CardCursorActive(&work->x1_cursor, &operationPosition, 2);
                    }
                }
                work->command.phaseTimer++;
            } else {
                work->command.phaseTimer = CGP_DRAW_STEP_BONUS_COUNT;
            }
        } else {
            work->command.phaseTimer = CGP_DRAW_STEP_BONUS_COUNT;
        }
        break;
    case CGP_DRAW_STEP_ADD_PROMPT:
        x1_CGPDispErrorMess3(side, CGP_ERR_ADD_TO_HAND);
        if (pressed & PAD_CROSS) {
            s16 top;
            s32 deckCount;
            s32 j;

            /* Declining sends the top card of the deck to the bottom. */
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            deckCount = x1_CardPlayYamaCnt(ownSide);
            top = ownSide->deck[deckCount - 1];
            for (j = deckCount - 1; j > 0; j--) {
                ownSide->deck[j] = ownSide->deck[j - 1];
            }
            ownSide->deck[0] = top;
            work->command.phaseTimer = CGP_DRAW_STEP_BONUS_COUNT;
        } else if (pressed & PAD_CIRCLE) {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer = CGP_DRAW_STEP_BONUS_COUNT;
        }
        {
            s32 rotated = 1;

            if (!(held & PAD_TRIANGLE)) {
                if (CGP_HAND_FLIPPED(side, work)) {
                    x1_CGCPHandDispSub3(work->definitions, activeSide, -1, 0, 0);
                } else {
                    rotated = 0;
                    x1_CGCPHandDispSub2(work->definitions, activeSide, -1, 0);
                }
            }
            x1_CGCPYamaDispSub(ownSide, 0, 1, held, rotated);
        }
        break;
    case CGP_DRAW_STEP_BONUS_COUNT:
        x1_CardCursorPassive(&work->x1_cursor);
        cnt_0 = x1_CardPlayCntAllOpe(work, CARD_ID_WASTE_MONEY);
        if (cnt_0 != 0) {
            x1_CGPSetErrorMessPlus(side, work, CGP_ERR_USE_CARD_EFFECT, CARD_ID_WASTE_MONEY);
        }
        if (x1_CardPlayCntBtl(ownSide, CARD_ID_SANCTUARY_SHIP)) {
            cnt_0 += 1;
        }
        cnt_0 += 1;
        work->command.phaseTimer++;
        break;
    case CGP_DRAW_STEP_DRAW:
        if (!autoPlay) {
            if (CGP_HAND_FLIPPED(side, work)) {
                x1_CGCPHandDispSub3(work->definitions, activeSide, cardno_3, 0, 0);
            } else {
                x1_CGCPHandDispSub2(work->definitions, activeSide, cardno_3, 0);
            }
        }
        if (x1_CardPlayCntOpe(ownSide, CARD_ID_IMAGINARY_SPACE) || x1_CardPlayCntBtl(ownSide, CARD_ID_SANCTUARY_SHIP)) {
            x1_CardPlayDrawSute(ownSide);
            timer_1 = CGP_DRAW_WAIT_FRAMES;
        } else {
            x1_CardPlayDrawCard(ownSide);
            timer_1 = CGP_DRAW_WAIT_FRAMES;
        }
        work->command.phaseTimer++;
        cnt_0--;
        break;
    case CGP_DRAW_STEP_DRAW_WAIT:
        if (!autoPlay) {
            if (CGP_HAND_FLIPPED(side, work)) {
                x1_CGCPHandDispSub3(work->definitions, activeSide, cardno_3, 0, 0);
            } else {
                x1_CGCPHandDispSub2(work->definitions, activeSide, cardno_3, 0);
            }
        }
        if (timer_1 != 0) {
            timer_1--;
        } else if (cnt_0 == 0) {
            x1_CGPNextTurnSub(work);
        } else {
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
        }
        break;
    }
}

/* Card id of the last card CGPMoveSub hovered, or -1 when the cursor is on no card. */
static s16 no_4;
/* Board position the held card was picked up from. */
static CardCursorPosition mas_5;

/* Refuses the move with an error message and the buzzer; the caller returns. */
static inline void CGPMoveRefuse(s32 side, CardGameWork *work, s16 reason) {
    x1_CGPSetErrorMessPlus(side, work, CGP_ERR_MOVE_REFUSED, reason);
    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
}

/*
 * Move phase for one side: picks a card from the disposal or battle row, lists the slots it can
 * go to and moves it there. Lv 10 MOMO, Hilbert Effect and A Rat in a Trap refuse some moves.
 */
void x1_CGPMoveFaseProc(s32 side, CardGameWork *work, CardPlaySide *ownSide) {
    u16 pressed;
    s32 disposalArea;
    s32 battleArea;
    s32 handArea;
    s32 i;
    CardCursorPosition position;
    CardCursorPosition activePosition;
    CardCursorPosition target;

    if (side == 0) {
        pressed = work->command.input[0].pressed;
        disposalArea = CGP_AREA_PLAYER_DISPOSAL;
        battleArea = CGP_AREA_PLAYER_BATTLE;
        handArea = CGP_AREA_PLAYER_HAND;
    } else {
        pressed = work->command.input[1].pressed;
        disposalArea = CGP_AREA_ENEMY_DISPOSAL;
        battleArea = CGP_AREA_ENEMY_BATTLE;
        handArea = CGP_AREA_ENEMY_HAND;
    }
    x1_CGPCursor2Pos(&position, work);
    if ((s16)work->command.phaseTimer != 0 && handArea == position.zone && work->cursorMoveAny == 0) {
        work->x1_cursor.selectionMode = 0;
        if (CGP_HAND_FLIPPED(side, work)) {
            x1_CGCPHandDispSub3(work->definitions, ownSide, position.index, 0, 0);
        } else {
            x1_CGCPHandDispSub2(work->definitions, ownSide, position.index, 0);
        }
    } else {
        work->x1_cursor.selectionMode = 1;
    }
    switch ((s16)work->command.phaseTimer) {
    case CGP_MOVE_STEP_PICK: {
        s32 disposeCount;
        s32 battleCount;

        no_4 = -1;
        disposeCount = x1_CardPlayDisposeCnt(ownSide);
        battleCount = x1_CardPlayBattleCnt(ownSide);
        if (disposeCount == 0 && battleCount == 0) {
            work->command.phaseTimer = CGP_MOVE_STEP_END;
            if ((side == 0 && (work->flags & CGP_FLAG_SIDE0_AUTO)) ||
                (side != 0 && (work->flags & CGP_FLAG_SIDE1_AUTO))) {
                return;
            }
            if ((side == 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE0_AUTO)) ||
                (side != 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE1_AUTO))) {
                return;
            }
            x1_CGPSetErrorMess(side, work, CGP_ERR_NO_MOVABLE_CARD);
            return;
        }
        if (side == 0) {
            if (disposeCount != 0) {
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    if (ownSide->disposal[i].battle.layers[0].cardId >= 0) {
                        work->cursorIndex = 0;
                        work->cursorZone = 5 + i;
                        break;
                    }
                }
            } else {
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    if (ownSide->battle[i].battle.layers[0].cardId >= 0) {
                        work->cursorIndex = 1 + (i & 1);
                        work->cursorZone = 5 + (i & 2);
                        break;
                    }
                }
            }
        } else {
            if (disposeCount != 0) {
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    if (ownSide->disposal[i].battle.layers[0].cardId >= 0) {
                        work->cursorIndex = 3;
                        work->cursorZone = 4 - i;
                        break;
                    }
                }
            } else {
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    if (ownSide->battle[i].battle.layers[0].cardId >= 0) {
                        work->cursorIndex = 2 - (i & 1);
                        work->cursorZone = 4 - (i & 2);
                        break;
                    }
                }
            }
        }
        x1_CGPRotStageSub(work, side);
        work->x1_cursor.selectionSubMode = 1;
        work->x1_cursor.selectionMode = 1;
        work->command.phaseTimer++;
        break;
    }
    case CGP_MOVE_STEP_LIST: {
        CardCursorControl *x1_cursor = &work->x1_cursor;

        x1_CardCursorPassive(x1_cursor);
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId >= 0) {
                mas_5.zone = disposalArea;
                mas_5.index = i;
                x1_CardCursorActive(x1_cursor, &mas_5, CGP_CURSOR_SELECTABLE);
            }
        }
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->battle[i].battle.layers[0].cardId >= 0) {
                s32 mode;

                mas_5.zone = battleArea;
                mas_5.index = i;
                mode = CGP_CURSOR_SELECTABLE;
                if (work->definitions[ownSide->battle[i].battle.layers[0].cardId].flags & CARD_ATTR_GNOSIS) {
                    if (x1_CardPlayCntOpe(&work->player, CARD_ID_HILBERT_EFFECT) +
                        x1_CardPlayCntOpe(&work->enemy, CARD_ID_HILBERT_EFFECT)) {
                        mode = CGP_CURSOR_BLOCKED;
                    }
                }
                x1_CardCursorActive(x1_cursor, &mas_5, mode);
            }
        }
        work->command.phaseTimer++;
        break;
    }
    case CGP_MOVE_STEP_SELECT: {
        s16 *hovered = &no_4;

        *hovered = x1_CGPMoveSub(side, ownSide, work);
        if (!(pressed & PAD_CIRCLE)) {
            return;
        }
        if (work->cursorMoveAny != 0) {
            return;
        }
        if (*hovered >= 0) {
            x1_CGPCursor2Pos(&mas_5, work);
            if (disposalArea == mas_5.zone) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                x1_CardCursorPassive(&work->x1_cursor);
                x1_CardCursorActive(&work->x1_cursor, &mas_5, CGP_CURSOR_PICKED);
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    activePosition.zone = battleArea;
                    activePosition.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &activePosition, CGP_CURSOR_TARGET);
                }
                work->command.phaseTimer++;
            } else if (battleArea == mas_5.zone) {
                if (work->definitions[*hovered].flags & CARD_ATTR_GNOSIS) {
                    if (x1_CardPlayCntBtl(&work->player, CARD_ID_LV_10_MOMO) ||
                        x1_CardPlayCntBtl(&work->enemy, CARD_ID_LV_10_MOMO)) {
                        CGPMoveRefuse(side, work, CARD_ID_LV_10_MOMO);
                        return;
                    }
                    if (work->definitions[*hovered].flags & CARD_ATTR_GNOSIS) {
                        if (x1_CardPlayCntOpe(&work->player, CARD_ID_HILBERT_EFFECT) ||
                            x1_CardPlayCntOpe(&work->enemy, CARD_ID_HILBERT_EFFECT)) {
                            CGPMoveRefuse(side, work, CARD_ID_HILBERT_EFFECT);
                            return;
                        }
                    }
                }
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                x1_CardCursorPassive(&work->x1_cursor);
                x1_CardCursorActive(&work->x1_cursor, &mas_5, CGP_CURSOR_PICKED);
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    if (battleArea != mas_5.zone || i != mas_5.index) {
                        target.zone = battleArea;
                        target.index = i;
                        x1_CardCursorActive(&work->x1_cursor, &target, CGP_CURSOR_TARGET);
                    }
                }
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    target.zone = disposalArea;
                    target.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &target, CGP_CURSOR_TARGET);
                }
                work->command.phaseTimer++;
            }
        } else {
            x1_CGPCursor2Pos(&target, work);
            if (handArea == target.zone) {
                x1_CGPSetErrorMess(side, work, CGP_ERR_NO_CARD_THERE);
            }
            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            x1_CGPCursor2Pos(&mas_5, work);
        }
        break;
    }
    case CGP_MOVE_STEP_TARGET:
        x1_CGPMoveSub(side, ownSide, work);
        if (pressed & PAD_CROSS) {
            work->command.phaseTimer = CGP_MOVE_STEP_LIST;
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            x1_CardCursorPassive(&work->x1_cursor);
        }
        if (!(pressed & PAD_CIRCLE)) {
            return;
        }
        x1_CGPCursor2Pos(&target, work);
        if (battleArea == target.zone) {
            if (disposalArea == mas_5.zone) {
                if (target.cardId >= 0) {
                    if (x1_CardPlayCntOpe(&work->player, CARD_ID_A_RAT_IN_A_TRAP) ||
                        x1_CardPlayCntOpe(&work->enemy, CARD_ID_A_RAT_IN_A_TRAP)) {
                        CGPMoveRefuse(side, work, CARD_ID_A_RAT_IN_A_TRAP);
                        return;
                    }
                }
                if (work->definitions[target.cardId].flags & CARD_ATTR_GNOSIS) {
                    if (x1_CardPlayCntBtl(&work->player, CARD_ID_LV_10_MOMO) ||
                        x1_CardPlayCntBtl(&work->enemy, CARD_ID_LV_10_MOMO)) {
                        CGPMoveRefuse(side, work, CARD_ID_LV_10_MOMO);
                        return;
                    }
                    if (work->definitions[target.cardId].flags & CARD_ATTR_GNOSIS) {
                        if (x1_CardPlayCntOpe(&work->player, CARD_ID_HILBERT_EFFECT) ||
                            x1_CardPlayCntOpe(&work->enemy, CARD_ID_HILBERT_EFFECT)) {
                            CGPMoveRefuse(side, work, CARD_ID_HILBERT_EFFECT);
                            return;
                        }
                    }
                }
                x1_CGPMoveDSBATTLEwork(&ownSide->battle[target.index].battle, &ownSide->disposal[mas_5.index].battle);
                work->command.phaseTimer++;
            } else {
                if (mas_5.index == target.index) {
                    return;
                }
                if (work->definitions[target.cardId].flags & CARD_ATTR_GNOSIS) {
                    if (x1_CardPlayCntBtl(&work->player, CARD_ID_LV_10_MOMO) ||
                        x1_CardPlayCntBtl(&work->enemy, CARD_ID_LV_10_MOMO)) {
                        CGPMoveRefuse(side, work, CARD_ID_LV_10_MOMO);
                        return;
                    }
                    if (work->definitions[target.cardId].flags & CARD_ATTR_GNOSIS) {
                        if (x1_CardPlayCntOpe(&work->player, CARD_ID_HILBERT_EFFECT) ||
                            x1_CardPlayCntOpe(&work->enemy, CARD_ID_HILBERT_EFFECT)) {
                            CGPMoveRefuse(side, work, CARD_ID_HILBERT_EFFECT);
                            return;
                        }
                    }
                }
                x1_CGPMoveDSBATTLEwork(&ownSide->battle[target.index].battle, &ownSide->battle[mas_5.index].battle);
                work->command.phaseTimer++;
            }
        } else if (disposalArea == target.zone) {
            if (x1_CardPlayCntOpe(&work->player, CARD_ID_A_RAT_IN_A_TRAP) ||
                x1_CardPlayCntOpe(&work->enemy, CARD_ID_A_RAT_IN_A_TRAP)) {
                CGPMoveRefuse(side, work, CARD_ID_A_RAT_IN_A_TRAP);
                return;
            }
            if (work->definitions[target.cardId].flags & CARD_ATTR_GNOSIS) {
                if (x1_CardPlayCntBtl(&work->player, CARD_ID_LV_10_MOMO) ||
                    x1_CardPlayCntBtl(&work->enemy, CARD_ID_LV_10_MOMO)) {
                    CGPMoveRefuse(side, work, CARD_ID_LV_10_MOMO);
                    return;
                }
                if (work->definitions[target.cardId].flags & CARD_ATTR_GNOSIS) {
                    if (x1_CardPlayCntOpe(&work->player, CARD_ID_HILBERT_EFFECT) ||
                        x1_CardPlayCntOpe(&work->enemy, CARD_ID_HILBERT_EFFECT)) {
                        CGPMoveRefuse(side, work, CARD_ID_HILBERT_EFFECT);
                        return;
                    }
                }
            }
            if (battleArea == mas_5.zone) {
                x1_CGPMoveDSBATTLEwork(&ownSide->disposal[target.index].battle, &ownSide->battle[mas_5.index].battle);
                work->command.phaseTimer++;
            } else {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            }
        } else {
            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
        }
        break;
    case CGP_MOVE_STEP_DONE:
        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
        x1_CardCursorPassive(&work->x1_cursor);
        work->command.phaseTimer = CGP_MOVE_STEP_LIST;
        break;
    case CGP_MOVE_STEP_END: work->command.phaseTimer++; break;
    case CGP_MOVE_STEP_NEXT_TURN: x1_CGPNextTurnSub(work); break;
    }
}

/* The hand card the cursor picked (CGPCursor2Pos fills it in step 1); every later step works on it. */
static CardCursorPosition mas_6;
/* Cards still to be discarded. */
static s32 OfferingCnt_7;

/*
 * Set phase for one side, run once per frame. zoneA, zoneB and zoneC start as the side's hand,
 * disposal row and battle row; the discard steps reassign zoneA and zoneB.
 */
void x1_CGPSetFaseProc(s32 side, CardGameWork *work, CardPlaySide *ownSide) {
    u8 order[3];
    CardCursorPosition position;
    CardCursorPosition target;
    CardCursorPosition highlight;
    char x1_digits[3];
    float matrix[4][4];
    float place[4];
    float scale[4];
    u16 pressed;
    s32 zoneA;
    s32 zoneB;
    s32 zoneC;
    s32 handCount;
    s32 result;

    pressed = work->command.input[0].pressed;
    zoneA = CGP_AREA_PLAYER_HAND;
    zoneB = CGP_AREA_PLAYER_DISPOSAL;
    zoneC = CGP_AREA_PLAYER_BATTLE;
    if (side != 0) {
        pressed = work->command.input[1].pressed;
        zoneA = CGP_AREA_ENEMY_HAND;
        zoneB = CGP_AREA_ENEMY_DISPOSAL;
        zoneC = CGP_AREA_ENEMY_BATTLE;
    }
    switch ((s16)work->command.phaseTimer) {
    case CGP_SET_STEP_SORT_HAND:
        handCount = x1_CardPlayHandCnt(&ownSide->hand);
        if (side == 0) {
            work->cursorIndex = 0;
            work->cursorZone = CGP_AREA_PLAYER_NO_HAND;
            if (handCount != 0) {
                work->cursorZone = CGP_AREA_PLAYER_HAND;
            }
        } else {
            work->cursorIndex = 0;
            work->cursorZone = CGP_AREA_ENEMY_NO_HAND;
            if (handCount != 0) {
                work->cursorZone = CGP_AREA_ENEMY_HAND;
            }
        }
        x1_CGPRotStageSub(work, side);
        work->x1_cursor.selectionSubMode = 1;
        work->x1_cursor.selectionMode = 1;
        work->command.phaseTimer++;
        /* Sort the hand by card kind: kinds 1, 4 and 2 first. */
        order[0] = 1;
        order[1] = 4;
        order[2] = 2;
        x1_CardPlayTypeSort(work->definitions, ownSide->hand.cards, handCount, order);
        break;
    case CGP_SET_STEP_PICK_CARD: {
        s32 i;

        if (x1_CardPlayBattleCnt(ownSide) != 1) {
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (ownSide->battle[i].battle.layers[0].cardId == CGP_CARD_FLAG_RESET) {
                    if (ownSide->battle[i].battle.layers[0].flag != 0) {
                        x1_CGPSetErrorMessPlus(side, work, CGP_ERR_FLAG_RESET, CGP_CARD_FLAG_RESET);
                        ownSide->battle[i].battle.layers[0].flag = 0;
                    }
                }
            }
        }
        x1_CardCursorPassive(&work->x1_cursor);
        x1_CGPCursorMove2(side, work);
        x1_CGPCursor2Pos(&mas_6, work);
        work->x1_cursor.selectionMode = 1;
        if (work->cursorMoveAny != 0) {
            return;
        }
        if (zoneA == mas_6.zone) {
            work->x1_cursor.selectionMode = 0;
            result = x1_CGPDisposeSub(side, work, mas_6.index);
            if (result != 0) {
                if (result == CGP_DISPOSE_NO_FREE_SLOT) {
                    /* The Lv 10 cards pair with the Lv 1 card seven ids below them (CGP_PAIRED_CARD_OFFSET). */
                    switch (mas_6.cardId) {
                    case CARD_ID_LV_10_SHION:
                    case CARD_ID_LV_10_ZIGGY:
                    case CARD_ID_LV_10_MOMO:
                    case CARD_ID_LV_10_KOS_MOS:
                    case CARD_ID_LV_10_JR:
                    case CARD_ID_LV_10_CHAOS: work->command.phaseTimer = CGP_SET_STEP_PAIRED_SLOT; break;
                    default: {
                        s32 j;

                        /* One card to discard for every requirement byte of the picked card that is set. */
                        OfferingCnt_7 = 0;
                        for (j = CGP_REQUIREMENT_COUNT - 1; j >= 0; j--) {
                            if (work->definitions[mas_6.cardId].discardRequirements[CGP_REQUIREMENT_COUNT - 1 - j] !=
                                0) {
                                OfferingCnt_7++;
                            }
                        }
                    }
                        work->command.phaseTimer = CGP_SET_STEP_DISCARD_BEGIN;
                        break;
                    }
                } else if (mas_6.cardId == CARD_ID_THIRD_ARMAMENT) {
                    if (x1_CardPlayCntBtl(ownSide, CARD_ID_LV_10_KOS_MOS) &&
                        (x1_CardPlayCntBtl(ownSide, CARD_ID_LV_1_SHION) ||
                         x1_CardPlayCntBtl(ownSide, CARD_ID_SWIM_SUIT_SHION) ||
                         x1_CardPlayCntBtl(ownSide, CARD_ID_LV_10_SHION))) {
                        work->command.phaseTimer++;
                    } else {
                        x1_CGPSetErrorMess(side, work, CGP_ERR_NO_WEAPON_TARGET);
                        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    }
                } else {
                    work->command.phaseTimer++;
                }
            }
            if (CGP_HAND_FLIPPED(side, work)) {
                x1_CGCPHandDispSub3(work->definitions, ownSide, mas_6.index, CGP_HAND_DISP_PICK, 0);
            } else {
                x1_CGCPHandDispSub2(work->definitions, ownSide, mas_6.index, CGP_HAND_DISP_PICK);
            }
        } else if (pressed & PAD_CIRCLE) {
            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
        }
        break;
    }
    case CGP_SET_STEP_ATTACH_LIGHT: {
        s32 i;

        x1_CardCursorPassive(&work->x1_cursor);
        work->x1_cursor.selectionMode = 1;
        if (mas_6.cardId == CARD_ID_THIRD_ARMAMENT) {
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (ownSide->battle[i].battle.layers[0].cardId == CARD_ID_LV_10_KOS_MOS) {
                    position.zone = zoneC;
                    position.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &position, CGP_CURSOR_LIGHT);
                }
            }
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (ownSide->disposal[i].battle.layers[0].cardId == CARD_ID_LV_10_KOS_MOS) {
                    position.zone = zoneB;
                    position.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &position, CGP_CURSOR_LIGHT);
                }
            }
        } else {
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (ownSide->battle[i].battle.layers[0].cardId >= 0 &&
                    x1_CGPWeaponEquipChk(work, mas_6.cardId, ownSide->battle[i].battle.layers[0].cardId)) {
                    position.zone = zoneC;
                    position.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &position, CGP_CURSOR_LIGHT);
                }
            }
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (ownSide->disposal[i].battle.layers[0].cardId >= 0 &&
                    x1_CGPWeaponEquipChk(work, mas_6.cardId, ownSide->disposal[i].battle.layers[0].cardId)) {
                    position.zone = zoneB;
                    position.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &position, CGP_CURSOR_LIGHT);
                }
            }
        }
        work->command.phaseTimer++;
        break;
    }
    case CGP_SET_STEP_ATTACH_PICK:
        x1_CGPCursorMove2(side, work);
        x1_CGPCursor2Pos(&position, work);
        if (pressed & PAD_CIRCLE) {
            x1_CGPDisposeWeaponSub(side, work, mas_6, position);
            return;
        }
        if (pressed & PAD_CROSS) {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            work->command.phaseTimer = CGP_SET_STEP_PICK_CARD;
        }
        break;
    case CGP_SET_STEP_DISCARD_BEGIN:
        work->x1_cursor.selectionMode = 1;
        work->command.phaseTimer++;
        break;
    case CGP_SET_STEP_DISCARD_PICK: {
        s32 area;
        s32 i;

        zoneA = CGP_AREA_PLAYER_DISPOSAL;
        zoneB = CGP_AREA_PLAYER_BATTLE;
        if (side != 0) {
            zoneA = CGP_AREA_ENEMY_DISPOSAL;
            zoneB = CGP_AREA_ENEMY_BATTLE;
        }
        if (ownSide->hand.cards[mas_6.index] == CARD_ID_SANCTUARY_SHIP) {
            x1_CardCursorPassive(&work->x1_cursor);
            highlight.zone = zoneA;
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                highlight.index = i;
                x1_CardCursorActive(&work->x1_cursor, &highlight, CGP_CURSOR_LIGHT);
                if (ownSide->disposal[i].battle.layers[0].cardId >= 0) {
                    ownSide->disposal[i].battle.layers[0].life = 0;
                }
            }
            highlight.zone = zoneB;
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                highlight.index = i;
                x1_CardCursorActive(&work->x1_cursor, &highlight, CGP_CURSOR_LIGHT);
                if (ownSide->battle[i].battle.layers[0].cardId >= 0) {
                    ownSide->battle[i].battle.layers[0].life = 0;
                }
            }
            work->command.phaseTimer = CGP_SET_STEP_PUT_DOWN;
            break;
        }
        x1_CGPCursorMove2(side, work);
        x1_CGPCursor2Pos(&target, work);
        x1_CardCursorPassive(&work->x1_cursor);
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->battle[i].battle.layers[0].cardId >= 0 &&
                (work->definitions[ownSide->battle[i].battle.layers[0].cardId].flags & CARD_ATTR_HUMAN)) {
                highlight.zone = zoneB;
                highlight.index = i;
                x1_CardCursorActive(&work->x1_cursor, &highlight, CGP_CURSOR_LIGHT);
            }
        }
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId >= 0 &&
                !(ownSide->disposal[i].battle.flags & CARD_STACK_FLAG_END) &&
                (work->definitions[ownSide->disposal[i].battle.layers[0].cardId].flags & CARD_ATTR_HUMAN)) {
                highlight.zone = zoneA;
                highlight.index = i;
                x1_CardCursorActive(&work->x1_cursor, &highlight, CGP_CURSOR_LIGHT);
            }
        }
        x1_digits[0] = x1_ZenkakuListB[OfferingCnt_7 * CGP_ZENKAKU_GLYPH_SIZE];
        x1_digits[1] = x1_ZenkakuListB[OfferingCnt_7 * CGP_ZENKAKU_GLYPH_SIZE + 1];
        x1_digits[2] = 0;
        x1_xglFontPrint(CGP_SET_DISCARD_TEXT_X, CGP_SET_PROMPT_Y, CGP_SET_TEXT_COLOR,
                        x1_text(X1_TEXT_OV10_CGP_CARDS_TO_BE_DISCARDED));
        x1_xglFontPrint(CGP_SET_DISCARD_COUNT_X, CGP_SET_PROMPT_Y, CGP_SET_TEXT_COLOR, x1_digits);
        scale[0] = CGP_SET_PROMPT_SCALE_X;
        scale[1] = scale[2] = scale[3] = 1.0f;
        place[0] = place[1] = 0.0f;
        place[2] = CGP_SET_PROMPT_Z;
        place[3] = 1.0f;
        x1_xglMatrixUnit(matrix);
        x1_xglMatrixTrans(matrix, matrix, place);
        x1_xglMatrixScale(matrix, matrix, scale);
        x1_nmlModelSetPlace(&matrix);
        x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
        CGPEntryCard(CGP_SET_PROMPT_MODEL);
        if (pressed & PAD_CIRCLE) {
            if (target.cardId < 0 || !(work->definitions[target.cardId].flags & CARD_ATTR_HUMAN)) {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                break;
            }
            area = target.zone;
            if (zoneA == area || zoneB == area) {
                if (zoneA == area) {
                    if (ownSide->disposal[target.index].battle.flags & CARD_STACK_FLAG_END) {
                        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                        break;
                    }
                    x1_CardPlayDesertBattle(ownSide, &ownSide->disposal[target.index].battle);
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->command.phaseTimer++;
                } else {
                    x1_CardPlayDesertBattle(ownSide, &ownSide->battle[target.index].battle);
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->command.phaseTimer++;
                }
            } else {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            }
        } else if (pressed & PAD_CROSS) {
            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
        }
        break;
    }
    case CGP_SET_STEP_DISCARD_NEXT: {
        s32 area;
        s32 i;

        OfferingCnt_7--;
        if (OfferingCnt_7 > 0) {
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
            break;
        }
        zoneA = CGP_AREA_PLAYER_DISPOSAL;
        zoneB = CGP_AREA_PLAYER_BATTLE;
        if (side != 0) {
            zoneA = CGP_AREA_ENEMY_DISPOSAL;
            zoneB = CGP_AREA_ENEMY_BATTLE;
        }
        x1_CardCursorPassive(&work->x1_cursor);
        highlight.zone = zoneA;
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId < 0) {
                highlight.index = i;
                x1_CardCursorActive(&work->x1_cursor, &highlight, CGP_CURSOR_LIGHT);
            }
        }
        highlight.zone = zoneB;
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->battle[i].battle.layers[0].cardId < 0) {
                highlight.index = i;
                x1_CardCursorActive(&work->x1_cursor, &highlight, CGP_CURSOR_LIGHT);
            }
        }
        work->command.phaseTimer++;
        break;
    }
    case CGP_SET_STEP_PUT_DOWN: {
        s32 area;
        s32 i;

        zoneA = CGP_AREA_PLAYER_DISPOSAL;
        zoneB = CGP_AREA_PLAYER_BATTLE;
        if (side != 0) {
            zoneA = CGP_AREA_ENEMY_DISPOSAL;
            zoneB = CGP_AREA_ENEMY_BATTLE;
        }
        x1_CGPCursorMove2(side, work);
        x1_CGPCursor2Pos(&target, work);
        x1_xglFontPrint(CGP_SET_PUT_DOWN_TEXT_X, CGP_SET_PROMPT_Y, CGP_SET_TEXT_COLOR,
                        x1_text(X1_TEXT_OV10_CGP_WHERE_DO_YOU_WANT_TO));
        scale[0] = CGP_SET_PROMPT_SCALE_X;
        scale[1] = scale[2] = scale[3] = 1.0f;
        x1_xglMatrixUnit(matrix);
        x1_xglMatrixScale(matrix, matrix, scale);
        x1_nmlModelSetPlace(&matrix);
        x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
        CGPEntryCard(CGP_SET_PROMPT_MODEL);
        if (pressed & PAD_CIRCLE) {
            if (target.cardId >= 0) {
                return;
            }
            area = target.zone;
            if (zoneA != area && zoneB != area) {
                return;
            }
            if (zoneB == area) {
                ownSide->battle[target.index].battle.flags = 0;
                ownSide->battle[target.index].battle.power =
                    work->definitions[ownSide->hand.cards[mas_6.index]].basePower;
                ownSide->battle[target.index].battle.powerLimit =
                    work->definitions[ownSide->hand.cards[mas_6.index]].basePower;
                ownSide->battle[target.index].battle.layers[0].cardId = ownSide->hand.cards[mas_6.index];
                ownSide->battle[target.index].battle.layers[0].life =
                    work->definitions[ownSide->hand.cards[mas_6.index]].operationDuration;
                ownSide->battle[target.index].battle.position[0] = ownSide->handMove[mas_6.index].position[0];
                ownSide->battle[target.index].battle.position[1] = ownSide->handMove[mas_6.index].position[1];
                ownSide->battle[target.index].battle.position[2] = CGP_PLACE_START_Z;
                ownSide->battle[target.index].battle.step[0] =
                    (x1_BattlePos1P[target.index][0] - ownSide->handMove[mas_6.index].position[0]) /
                    CGP_PLACE_SLIDE_DIVISOR;
                ownSide->battle[target.index].battle.step[1] =
                    (x1_BattlePos1P[target.index][1] - ownSide->handMove[mas_6.index].position[1]) /
                    CGP_PLACE_SLIDE_DIVISOR;
                ownSide->battle[target.index].battle.step[2] = 0;
                ownSide->battle[target.index].battle.moveFrames = CGP_PLACE_FRAMES;
            } else {
                ownSide->disposal[target.index].battle.power =
                    work->definitions[ownSide->hand.cards[mas_6.index]].basePower;
                ownSide->disposal[target.index].battle.powerLimit =
                    work->definitions[ownSide->hand.cards[mas_6.index]].basePower;
                ownSide->disposal[target.index].battle.layers[0].cardId = ownSide->hand.cards[mas_6.index];
                ownSide->disposal[target.index].battle.layers[0].life =
                    work->definitions[ownSide->hand.cards[mas_6.index]].operationDuration;
                ownSide->disposal[target.index].battle.position[0] = ownSide->handMove[mas_6.index].position[0];
                ownSide->disposal[target.index].battle.position[1] = ownSide->handMove[mas_6.index].position[1];
                ownSide->disposal[target.index].battle.position[2] = CGP_PLACE_START_Z;
                ownSide->disposal[target.index].battle.step[0] =
                    (x1_DisposePos1P[target.index][0] - ownSide->handMove[mas_6.index].position[0]) /
                    CGP_PLACE_SLIDE_DIVISOR;
                ownSide->disposal[target.index].battle.step[1] =
                    (x1_DisposePos1P[target.index][1] - ownSide->handMove[mas_6.index].position[1]) /
                    CGP_PLACE_SLIDE_DIVISOR;
                ownSide->disposal[target.index].battle.step[2] = 0;
                ownSide->disposal[target.index].battle.moveFrames = CGP_PLACE_FRAMES;
            }
            {
                s32 cost = work->definitions[ownSide->hand.cards[mas_6.index]].reserveCost;

                ownSide->hand.playPoints[0] -= work->definitions[ownSide->hand.cards[mas_6.index]].playCost;
                ownSide->hand.cards[mas_6.index] = -1;
                for (i = 0; i < cost; i++) {
                    x1_CardPlayCostCard(ownSide);
                }
            }
            x1_CardPlayCleanHand(&ownSide->hand);
            x1_CardCursorPassive(&work->x1_cursor);
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer = CGP_SET_STEP_PICK_CARD;
        }
        break;
    }
    case CGP_SET_STEP_PAIRED_SLOT: {
        CardLayerStack *stack;
        s32 slot;
        s32 i;
        s32 life;

        slot = 0;
        stack = 0;
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (mas_6.cardId - CGP_PAIRED_CARD_OFFSET == ownSide->battle[i].battle.layers[0].cardId) {
                slot = i;
                stack = &ownSide->battle[i].battle;
                break;
            }
        }
        if (stack != 0) {
            life = stack->layers[0].life - work->definitions[stack->layers[0].cardId].operationDuration;
            x1_CardPlayDesertBattle(ownSide, stack);
            stack->power = work->definitions[mas_6.cardId].basePower;
            stack->powerLimit = work->definitions[mas_6.cardId].basePower;
            stack->layers[0].cardId = mas_6.cardId;
            stack->layers[0].life = work->definitions[mas_6.cardId].operationDuration + life;
            stack->position[0] = ownSide->handMove[mas_6.index].position[0];
            stack->position[1] = ownSide->handMove[mas_6.index].position[1];
            stack->position[2] = CGP_PLACE_START_Z;
            stack->step[0] =
                (x1_BattlePos1P[slot][0] - ownSide->handMove[mas_6.index].position[0]) / CGP_PLACE_SLIDE_DIVISOR;
            stack->step[1] =
                (x1_BattlePos1P[slot][1] - ownSide->handMove[mas_6.index].position[1]) / CGP_PLACE_SLIDE_DIVISOR;
            stack->step[2] = 0;
            stack->moveFrames = CGP_PLACE_FRAMES;
            ownSide->hand.playPoints[0] -= work->definitions[ownSide->hand.cards[mas_6.index]].playCost;
            ownSide->hand.cards[mas_6.index] = -1;
            x1_CardPlayCleanHand(&ownSide->hand);
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
        }
        work->command.phaseTimer = CGP_SET_STEP_PICK_CARD;
        break;
    }
    }
}

/*
 * Runs the steps of one command card, selected by its card id and work->command.step, for the
 * side given. Returns -1 when the command is finished.
 */
s32 x1_CGPCFPlayCommOperation(s16 side, CardGameWork *work, s16 command) {
    CardPlaySide *own;
    CardPlaySide *foe;
    u16 held;
    u16 pressed;
    u16 repeat;
    s32 result;
    float firstScale[4];
    Matrix4 firstMatrix;
    float secondScale[4];
    Matrix4 secondMatrix;
    static CardCursorPosition x1_cursor;     /* cursor */
    static s16 card0[1];                  /* card0: first card picked to throw away */
    static s16 card1;                     /* card1: second card */
    static CardCursorPosition handCursor; /* work: hand slot under the cursor */
    static s32 NowNo;                     /* NowNo: deck position */
    static s32 lp;                        /* lp: cost cards still to pay */
    static s32 timer;                     /* timer: frames to wait */
    CardCursorPosition ownPos;
    CardCursorPosition foePos;
    CardCursorPosition opePos;

    result = 0;
    if (side == 0) {
        own = &work->player;
        foe = &work->enemy;
        held = work->command.input[0].held;
        pressed = work->command.input[0].pressed;
        repeat = work->command.input[0].repeat;
    } else {
        own = &work->enemy;
        foe = &work->player;
        held = work->command.input[1].held;
        pressed = work->command.input[1].pressed;
        repeat = work->command.input[1].repeat;
    }
    switch (command) {
    case CARD_ID_JULI_MIZRAHI:
        switch (work->command.step) {
        case 0: work->command.step++; break;
        case 1:
            x1_CCU063ExecSub(work, own);
            work->command.step++;
            break;
        case 2: result = -1; break;
        }
        break;
    case CARD_ID_PELLEGRI:
        switch (work->command.step) {
        case 0: work->command.step++; break;
        case 1:
            x1_CCU064ExecSub(work, own);
            work->command.step++;
            break;
        case 2: result = -1; break;
        }
        break;
    case CARD_ID_ZOHAR_EMULATOR:
        switch (work->command.step) {
        case 0: work->command.step++; break;
        case 1:
            x1_CCU065ExecSub(work, own);
            work->command.step++;
            break;
        case 2: result = -1; break;
        }
        break;
    /* Gnosify: needs two cards in hand; the player picks two different cards, which are discarded. */
    case CARD_ID_GNOSIFY: {
        s16 handCount = x1_CardPlayHandCnt(&own->hand);

        switch (work->command.step) {
        case 0:
            card0[0] = 0;
            card1 = 0;
            if (handCount < 2) {
                x1_CGPSetErrorMess(side, work, CGP_ERR_COMMAND_FAILED);
                result = 1;
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                break;
            }
            work->command.step++;
            break;
        case 1:
            x1_xglFontPrint(CGP_DISCARD_PROMPT_X, CGP_DISCARD_PROMPT_Y, CGP_DISCARD_PROMPT_COLOR,
                            x1_text(X1_TEXT_OV10_CGP_DISCARD_TWO_PROMPT));
            firstScale[0] = CGP_DISCARD_PROMPT_SCALE_X;
            firstScale[3] = 1.0f;
            firstScale[2] = 1.0f;
            firstScale[1] = 1.0f;
            x1_xglMatrixUnit(firstMatrix);
            x1_xglMatrixScale(firstMatrix, firstMatrix, firstScale);
            x1_nmlModelSetPlace(&firstMatrix);
            x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
            CGPEntryCard(CGP_DISCARD_PROMPT_MODEL);
            if (CGP_HAND_FLIPPED(side, work)) {
                x1_CGCPHandDispSub3(work->definitions, own, card0[0], 0, 0);
            } else {
                x1_CGCPHandDispSub2(work->definitions, own, card0[0], 0);
            }
            if (repeat & PAD_LEFT) {
                if (card0[0] > 0) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    card0[0]--;
                }
            } else if (repeat & PAD_RIGHT) {
                if (card0[0] < handCount - 1) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    card0[0]++;
                }
            }
            if (pressed & PAD_CIRCLE) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->command.step++;
            }
            break;
        case 2:
            x1_xglFontPrint(CGP_DISCARD_PROMPT_X, CGP_DISCARD_PROMPT_Y, CGP_DISCARD_PROMPT_COLOR,
                            x1_text(X1_TEXT_OV10_CGP_DISCARD_ONE_PROMPT));
            secondScale[0] = CGP_DISCARD_PROMPT_SCALE_X;
            secondScale[3] = 1.0f;
            secondScale[2] = 1.0f;
            secondScale[1] = 1.0f;
            x1_xglMatrixUnit(secondMatrix);
            x1_xglMatrixScale(secondMatrix, secondMatrix, secondScale);
            x1_nmlModelSetPlace(&secondMatrix);
            x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
            CGPEntryCard(CGP_DISCARD_PROMPT_MODEL);
            if (CGP_HAND_FLIPPED(side, work)) {
                x1_CGCPHandDispSub3(work->definitions, own, card1, 0, 0);
            } else {
                x1_CGCPHandDispSub2(work->definitions, own, card1, 0);
            }
            if (repeat & PAD_LEFT) {
                if (card1 > 0) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    card1--;
                }
            } else if (repeat & PAD_RIGHT) {
                if (card1 < handCount - 1) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    card1++;
                }
            }
            if (pressed & PAD_CIRCLE) {
                if (card0[0] == card1) {
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    break;
                }
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->command.step++;
            }
            break;
        case 3:
            x1_CGPDispErrorMess(side, CGP_MESS_SELECT_CARD);
            if (pressed & PAD_CIRCLE) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->command.step++;
            } else if (pressed & PAD_CROSS) {
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                work->command.step = 1;
            }
            break;
        case 4:
            result = 1;
            x1_CardPlayDesert2Card(own, card0[0], card1);
            x1_CardPlayDrawSute(own);
            break;
        }
        break;
    }
    case CARD_ID_TRANSFIGURATION:
        switch (work->command.step) {
        case 0: {
            s32 count = x1_CardPlayHandCnt(&own->hand);
            s32 found = 0;
            s32 i;

            for (i = 0; i < count; i++) {
                CardDefinition *definitions = work->definitions;

                if (definitions[own->hand.cards[i]].kind == CARD_KIND_BATTLE &&
                    (definitions[own->hand.cards[i]].flags & CARD_ATTR_GNOSIS)) {
                    found = 1;
                    break;
                }
            }
            if (!found) {
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                x1_CGPSetErrorMess(side, work, CGP_ERR_COMMAND_FAILED);
                result = 1;
            } else {
                handCursor.index = 0;
                work->command.step++;
            }
            break;
        }
        case 1: {
            s32 count;
            s32 flipped;

            if (side == 0) {
                flipped = work->rotStageId != 0;
            } else {
                flipped = work->rotStageId == 0;
            }
            x1_CGCPHandDispSub(&own->hand, handCursor.index, flipped);
            count = x1_CardPlayHandCnt(&own->hand);
            if (repeat & PAD_RIGHT) {
                if (handCursor.index < count - 1) {
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                    handCursor.index++;
                }
            } else if (repeat & PAD_LEFT) {
                if (handCursor.index > 0) {
                    x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                    handCursor.index--;
                }
            }
            if (pressed & PAD_CIRCLE) {
                if (!(work->definitions[own->hand.cards[handCursor.index]].flags & CARD_ATTR_GNOSIS)) {
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    break;
                }
                handCursor.zone = CGP_AREA_PLAYER_HAND;
                if (side != 0) {
                    handCursor.zone = CGP_AREA_ENEMY_HAND;
                }
                work->command.step++;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                break;
            }
            break;
        }
        case 2:
            x1_CGPDispErrorMessPlus(side, CGP_MESS_SELECT_DISCARD, own->hand.cards[handCursor.index]);
            if (pressed & PAD_CIRCLE) {
                NowNo = 0;
                work->command.step++;
                x1_CardPlayDesertCard(own, handCursor.index);
            }
            if (pressed & PAD_CROSS) {
                work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
            }
            break;
        case 3: {
            s32 yamaCount = x1_CardPlayYamaCnt(own);

            if (pressed & PAD_CIRCLE) {
                if (work->definitions[own->deck[NowNo]].flags & CARD_ATTR_GNOSIS) {
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    work->command.step++;
                } else {
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                }
            }
            if (pressed & PAD_CROSS) {
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                work->command.step = 0;
                result = 1;
            }
            if (repeat & PAD_RIGHT) {
                NowNo++;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                if (NowNo >= yamaCount) {
                    NowNo = yamaCount - 1;
                }
            }
            if (repeat & PAD_LEFT) {
                NowNo--;
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                if (NowNo < 0) {
                    NowNo = 0;
                }
            }
            x1_CGCPYamaDispSub(own, NowNo, yamaCount, held, 0);
            break;
        }
        case 4: work->command.step++; break;
        case 5: {
            s32 count = x1_CardPlayHandCnt(&own->hand);

            own->hand.cards[count] = own->deck[NowNo];
            own->deck[NowNo] = -1;
            x1_CardPlayCleanYama(own);
            x1_CardPlayShuffleYama(own);
            work->command.step++;
            break;
        }
        case 6: work->command.step = 10; break;
        case 10: result = 1; break;
        }
        break;
    case CARD_ID_SO_WEAK:
        switch (work->command.step) {
        case 0: {
            s32 i;

            ownPos.zone = CGP_AREA_PLAYER_BATTLE;
            foePos.zone = CGP_AREA_ENEMY_BATTLE;
            if (side != 0) {
                ownPos.zone = CGP_AREA_ENEMY_BATTLE;
                foePos.zone = CGP_AREA_PLAYER_BATTLE;
            }
            x1_CardCursorPassive(&work->x1_cursor);
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (own->battle[i].battle.layers[0].cardId >= 0) {
                    ownPos.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &ownPos, CGP_CURSOR_PICK);
                }
                if (foe->battle[i].battle.layers[0].cardId >= 0) {
                    foePos.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &foePos, CGP_CURSOR_PICK);
                }
            }
            work->command.step++;
            break;
        }
        case 1:
            x1_CGPCursorMove2(side, work);
            x1_CGPCursor2Pos(&x1_cursor, work);
            if (pressed & PAD_CIRCLE) {
                if (x1_cursor.cardId < 0 ||
                    !(x1_cursor.zone == CGP_AREA_ENEMY_BATTLE || x1_cursor.zone == CGP_AREA_PLAYER_BATTLE)) {
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    break;
                }
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->command.step++;
            }
            break;
        case 2:
            x1_CGPDispErrorMess(side, CGP_MESS_SELECT_CARD);
            if (pressed & PAD_CIRCLE) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->command.step++;
            } else if (pressed & PAD_CROSS) {
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                work->command.step = 1;
            }
            break;
        case 3: {
            CardBoardSlot *slots;
            s32 targetSide;

            if (x1_cursor.zone == CGP_AREA_ENEMY_BATTLE) {
                slots = work->enemy.battle;
                targetSide = 1;
            } else if (x1_cursor.zone == CGP_AREA_PLAYER_BATTLE) {
                slots = work->player.battle;
                targetSide = 0;
            } else {
                slots = work->enemy.battle;
                targetSide = 1;
            }
            slots[x1_cursor.index].battle.layers[0].life -= CGP_TARGET_LIFE_LOSS;
            if (slots[x1_cursor.index].battle.layers[0].life < 0) {
                slots[x1_cursor.index].battle.layers[0].life = 0;
            }
            x1_CardSetEffect(targetSide, work, CGP_EFFECT_BURST, 0, CGP_SE_COMMAND_EFFECT,
                          slots[x1_cursor.index].battle.position, &slots[x1_cursor.index].battle);
            x1_CardSetEffect(targetSide, work, CGP_EFFECT_NUMBER_TOP, 3, 0, slots[x1_cursor.index].battle.position,
                          &slots[x1_cursor.index].battle);
            result = -1;
            break;
        }
        }
        break;
    case CARD_ID_PHENOMENON_CHANGE: {
        s32 opeZone = CGP_AREA_ENEMY_OPERATION;

        if (side != 0) {
            opeZone = CGP_AREA_PLAYER_OPERATION;
        }

        switch (work->command.step) {
        case 0: {
            s32 i;

            x1_CardCursorPassive(&work->x1_cursor);
            opePos.zone = opeZone;
            for (i = 0; i < CARD_OPERATION_SLOTS; i++) {
                if (foe->operations[i] >= 0) {
                    opePos.index = i;
                    x1_CardCursorActive(&work->x1_cursor, &opePos, CGP_CURSOR_PICK);
                }
            }
            work->command.step++;
            break;
        }
        case 1:
            x1_CGPCursorMove2(side, work);
            x1_CGPCursor2Pos(&x1_cursor, work);
            if (pressed & PAD_CIRCLE) {
                if (x1_cursor.cardId < 0 || opeZone != x1_cursor.zone) {
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    break;
                }
                work->command.step++;
            }
            break;
        case 2:
            x1_CGPDispErrorMess(side, CGP_MESS_SELECT_CARD);
            if (pressed & PAD_CIRCLE) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->command.step++;
            } else if (pressed & PAD_CROSS) {
                x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                work->command.step = 1;
            }
            break;
        case 3:
            result = -1;
            x1_CardPlayDesertOperation(foe, x1_cursor.index);
            break;
        }
        break;
    }
    /* Rhine Maiden: the foe pays CGP_COST_REPEAT cost cards, one per pass. */
    case CARD_ID_RHINE_MAIDEN:
        switch (work->command.step) {
        case 0:
            work->command.step++;
            lp = CGP_COST_REPEAT;
            x1_CardSetEffect(side, work, CGP_EFFECT_BURST, 0, CGP_SE_COMMAND_EFFECT, 0, 0);
            x1_CardSetEffect(side, work, 13, 4, 0, 0, 0);
            break;
        case 1:
            x1_CardPlayCostCard(foe);
            work->command.step++;
            break;
        case 2:
            if (--lp != 0) {
                work->command.step--;
            } else {
                work->command.step++;
            }
            break;
        case 3: result = -1; break;
        }
        break;
    /* Unknown Armament: waits CGP_EFFECT_DELAY frames before its effect. */
    case CARD_ID_UNKNOWN_ARMAMENT:
        switch (work->command.step) {
        case 0:
            work->command.step++;
            timer = CGP_EFFECT_DELAY;
            break;
        case 1:
            if (timer != 0) {
                timer--;
                break;
            }
            x1_CCO143ExecSub(side, work, own, foe);
            timer = CGP_EFFECT_HOLD;
            work->command.step++;
            break;
        case 2:
            if (timer != 0) {
                timer--;
                break;
            }
            result = -1;
            break;
        }
        break;
    }
    return result;
}

/*
 * Draws the "block" prompt for the command card cardId: the card on its backdrop,
 * the prompt text ("Block this event?" while the other side has no answer card,
 * "Event blocked. Block further?" once it has one), the hint line ("If yes, select
 * card: ... No: ...") and the answer cards of both sides in two rows. The calls
 * from CGPCommFaseSub also pass a fifth halfword (p2no_18) that is not read here.
 */
void x1_CGPCFSDispSub(s32 frameSide, s32 side, CardGameWork *work, s16 cardId, s16 unusedIndex) {
    float scale[4];
    float position[4];
    Matrix4 base;
    Matrix4 place;
    s32 found;
    s32 i;
    s32 count;
    float xShift;
    float spacing;
    CardPlaySide *answerSide;

    x1_xglMatrixUnit(base);
    position[2] = CGP_BACKDROP_Z;
    scale[1] = CGP_BACKDROP_SCALE_Y;
    position[0] = 0.0f;
    position[1] = 0.0f;
    position[3] = 1.0f;
    scale[0] = 1.0f;
    scale[3] = 1.0f;
    scale[2] = 1.0f;
    x1_xglMatrixTrans(base, base, position);
    spacing = CGP_ANSWER_CARD_PITCH;
    x1_xglMatrixScale(place, base, scale);
    if (side == 0) {
        x1_nmlModelSetLight(&x1_Player1Color, &x1_asDir);
    } else {
        x1_nmlModelSetLight(&x1_Player2Color, &x1_asDir);
    }
    found = 0;
    x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
    x1_nmlModelSetPlace(&place);
    CGPEntryCard(CGP_CARD_BACKDROP_MODEL);
    position[0] = CGP_MAIN_CARD_X;
    position[1] = 0.0f;
    position[2] = CGP_MAIN_CARD_Z;
    position[3] = 1.0f;
    scale[1] = CGP_MAIN_CARD_SCALE;
    scale[0] = CGP_MAIN_CARD_SCALE;
    scale[3] = 1.0f;
    scale[2] = 1.0f;
    x1_xglMatrixTrans(place, base, position);
    x1_xglMatrixScale(place, place, scale);
    x1_CardDispCard(&place, cardId, 1);
    if (side == 0) {
        for (i = 0; i < CARD_ANSWER_COUNT; i++) {
            if (*x1_CardAnswerCard(&work->enemy, i) >= 0) {
                found = 1;
                break;
            }
        }
    } else {
        for (i = 0; i < CARD_ANSWER_COUNT; i++) {
            if (*x1_CardAnswerCard(&work->player, i) >= 0) {
                found = 1;
                break;
            }
        }
    }
    if (found == 0) {
        if (frameSide == 0) {
            x1_nmlModelSetLight(&x1_CLP1Color, &x1_asDir);
        } else {
            x1_nmlModelSetLight(&x1_CLP2Color, &x1_asDir);
        }
        x1_nmlModelSetPlace(&place);
        x1_nmlModelSetTexture(work->cursorXtx[2]);
        CGPEntryCard(CGP_ANSWER_FRAME_MODEL);
        x1_xglFontPrint(CGP_ANSWER_PROMPT_X, CGP_ANSWER_PROMPT_Y, CGP_TEXT_COLOR,
                        x1_text(X1_TEXT_OV10_CGP_BLOCK_EVENT_PROMPT));
    } else {
        x1_xglFontPrint(CGP_ANSWER_PROMPT_X, CGP_ANSWER_PROMPT_Y, CGP_TEXT_COLOR,
                        x1_text(X1_TEXT_OV10_CGP_BLOCK_FURTHER_PROMPT));
    }
    x1_xglFontPrint(CGP_ANSWER_HINT_X, CGP_ANSWER_HINT_Y, CGP_TEXT_COLOR,
                    x1_text(X1_TEXT_OV10_CGP_BLOCK_SELECT_CARD_HINT));
    scale[1] = CGP_ANSWER_CARD_SCALE;
    scale[0] = CGP_ANSWER_CARD_SCALE;
    scale[3] = 1.0f;
    scale[2] = 1.0f;
    xShift = 0.0f;
    if (frameSide == 0) {
        xShift = CGP_ANSWER_PANEL_SHIFT;
    }
    count = 0;
    answerSide = &work->player;
    for (i = 0; i < CARD_ANSWER_COUNT; i++) {
        if (*x1_CardAnswerCard(answerSide, i) >= 0) {
            count++;
        }
    }
    position[1] = -CGP_ANSWER_ROW_Y;
    if (work->rotStageId != 0) {
        position[1] = -position[1];
    }
    for (i = 0; i < count; i++) {
        position[0] = spacing * i + CGP_ANSWER_CARD_START_X + xShift;
        position[2] = i * CGP_ANSWER_CARD_STEP_Z + CGP_ANSWER_CARD_STEP_Z;
        x1_xglMatrixTrans(place, base, position);
        x1_xglMatrixScale(place, place, scale);
        if (work->rotStageId != 0) {
            x1_xglMatrixRotZ(place, place, CGP_HALF_TURN);
        }
        x1_CardDispCard(&place, *x1_CardAnswerCard(&work->player, i), 1);
    }
    if (count != 0 && side != 0) {
        x1_nmlModelSetLight(&x1_CLP1Color, &x1_asDir);
        x1_nmlModelSetPlace(&place);
        x1_nmlModelSetTexture(work->cursorXtx[2]);
        CGPEntryCard(CGP_ANSWER_FRAME_MODEL);
    }
    count = 0;
    answerSide = &work->enemy;
    for (i = 0; i < CARD_ANSWER_COUNT; i++) {
        if (*x1_CardAnswerCard(answerSide, i) >= 0) {
            count++;
        }
    }
    xShift = 0.0f;
    if (frameSide != 0) {
        xShift = CGP_ANSWER_PANEL_SHIFT;
    }
    position[1] = CGP_ANSWER_ROW_Y;
    if (work->rotStageId != 0) {
        position[1] = -position[1];
    }
    scale[1] = CGP_ANSWER_CARD_SCALE;
    scale[3] = 1.0f;
    scale[0] = CGP_ANSWER_CARD_SCALE;
    scale[2] = 1.0f;
    for (i = 0; i < count; i++) {
        position[0] = spacing * i + CGP_ANSWER_CARD_START_X + xShift;
        position[2] = i * CGP_ANSWER_CARD_STEP_Z + CGP_ANSWER_CARD_STEP_Z;
        x1_xglMatrixTrans(place, base, position);
        x1_xglMatrixScale(place, place, scale);
        if (work->rotStageId == 0) {
            x1_xglMatrixRotZ(place, place, CGP_HALF_TURN);
        }
        x1_CardDispCard(&place, *x1_CardAnswerCard(&work->enemy, i), 1);
    }
    if (count != 0 && side == 0) {
        x1_nmlModelSetLight(&x1_CLP2Color, &x1_asDir);
        x1_nmlModelSetPlace(&place);
        x1_nmlModelSetTexture(work->cursorXtx[2]);
        CGPEntryCard(CGP_ANSWER_FRAME_MODEL);
    }
}

/*
 * Records the answered card (hand->cards[cardIndex]) in the first empty slot
 * of the side's answer list, pays its cost by calling CardPlayCostCard that many
 * times, removes it from hand->cards and tail-calls CardPlayCleanHand.
 */
void x1_CGPAnswerSub(CardGameWork *work, CardPlaySide *side, s32 cardIndex) {
    s32 i;
    s32 cost;

    *CGPAnswerFree(side) = side->hand.cards[cardIndex];
    cost = work->definitions[side->hand.cards[cardIndex]].reserveCost;
    for (i = 0; i < cost; i++) {
        x1_CardPlayCostCard(side);
    }
    side->hand.cards[cardIndex] = -1;
    x1_CardPlayCleanHand(&side->hand);
}

/*
 * Commands one side's disposal slots play once its command phase ends. A slot
 * holding one of these cards whose stack carries flag 1 plays the command that
 * card ends the phase with: Bunnie, Testament, Allen, Tony, Gaignun and Margulis
 * each play their own trigger command.
 */
void x1_CGPCommFaseEndSub(s32 side, CardPlaySide *ownSide, CardGameWork *work) {
    s32 i;

    if (x1_CardPlayCntDsp(ownSide, CARD_ID_BUNNIE) != 0) {
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId == CARD_ID_BUNNIE) {
                if (ownSide->disposal[i].battle.flags & CARD_STACK_FLAG_END) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_BUNNIE_TRIGGER, work, 0, 0);
                }
            }
        }
    }
    if (x1_CardPlayCntDsp(ownSide, CARD_ID_TESTAMENT) != 0) {
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId == CARD_ID_TESTAMENT) {
                if (ownSide->disposal[i].battle.flags & CARD_STACK_FLAG_END) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_TESTAMENT_TRIGGER, work, 0, 0);
                }
            }
        }
    }
    if (x1_CardPlayCntDsp(ownSide, CARD_ID_ALLEN) != 0) {
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId == CARD_ID_ALLEN) {
                if (ownSide->disposal[i].battle.flags & CARD_STACK_FLAG_END) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_ALLEN_TRIGGER, work, 0, 0);
                }
            }
        }
    }
    if (x1_CardPlayCntDsp(ownSide, CARD_ID_TONY) != 0) {
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId == CARD_ID_TONY) {
                if (ownSide->disposal[i].battle.flags & CARD_STACK_FLAG_END) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_TONY_TRIGGER, work, 0, 0);
                }
            }
        }
    }
    if (x1_CardPlayCntDsp(ownSide, CARD_ID_GAIGNUN) != 0) {
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId == CARD_ID_GAIGNUN) {
                if (ownSide->disposal[i].battle.flags & CARD_STACK_FLAG_END) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_GAIGNUN_TRIGGER, work, 0, 0);
                }
            }
        }
    }
    if (x1_CardPlayCntDsp(ownSide, CARD_ID_MARGULIS) != 0) {
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId == CARD_ID_MARGULIS) {
                if (ownSide->disposal[i].battle.flags & CARD_STACK_FLAG_END) {
                    x1_CardPlayCommandPlay(side, CARD_COMMAND_MARGULIS_TRIGGER, work, 0, 0);
                }
            }
        }
    }
}

static CardCursorPosition mas_15;
static s16 no_16;
static s16 p1no_17;
static s16 p2no_18;

/*
 * Command phase of one side, one step per frame (CGP_COMM_STEP_*): checks the junk pile for
 * Flag Reset, sorts and picks a card from the hand, plays it and runs the answer steps of both
 * sides. cpuTurn is set when the computer plays this side.
 */
void x1_CGPCommFaseSub(s32 side, CardGameWork *work, u16 cpuTurn, u16 cpuFoe) {
    u8 order[3];
    Matrix4 matrix;
    float scale[4];
    float position[4];
    Matrix4 backMatrix;
    float backScale[4];
    float backPosition[4];
    CardPlaySide *ownSide;
    CardPlaySide *foeSide;
    u16 pressed;
    u16 pressedFoe;
    s32 foeIndex;
    s32 operationArea;
    s32 handArea;
    s32 battleArea;

    if (side == 0) {
        foeIndex = 1;
        ownSide = &work->player;
        foeSide = &work->enemy;
        pressedFoe = work->command.input[1].pressed;
        pressed = work->command.input[0].pressed;
        operationArea = CGP_AREA_PLAYER_OPERATION;
        battleArea = CGP_AREA_PLAYER_BATTLE;
        handArea = CGP_AREA_PLAYER_HAND;
    } else {
        foeIndex = 0;
        ownSide = &work->enemy;
        foeSide = &work->player;
        pressedFoe = work->command.input[0].pressed;
        pressed = work->command.input[1].pressed;
        operationArea = CGP_AREA_ENEMY_OPERATION;
        battleArea = CGP_AREA_ENEMY_BATTLE;
        handArea = CGP_AREA_ENEMY_HAND;
    }
    switch ((s16)work->command.phaseTimer) {
    case CGP_COMM_STEP_JUNK_CHECK: {
        s32 i;

        if (work->command.phase == CARD_PHASE_EVENT || work->command.phase == CARD_PHASE_EVENT + CARD_PHASES_PER_SIDE) {
            if (x1_CardPlayCntBtl(ownSide, CGP_CARD_FLAG_RESET) != 0 && x1_CardPlayBattleCnt(ownSide) == 1) {
                s32 junkCount = x1_CardPlayJunkCnt(ownSide);

                if (junkCount != 0) {
                    x1_CGPSetErrorMessPlus(side, work, CGP_MESS_JUNK_COUNTED, CGP_CARD_FLAG_RESET);
                    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                        if (ownSide->battle[i].battle.layers[0].cardId == CGP_CARD_FLAG_RESET) {
                            ownSide->battle[i].battle.layers[0].flag = junkCount;
                            break;
                        }
                    }
                    for (i = 0; i < junkCount; i++) {
                        ownSide->junk[i] = -1;
                    }
                }
            }
        }
        if (cpuTurn != 0) {
            work->command.phaseTimer = CGP_COMM_STEP_ENEMY_REQUEST;
        } else {
            work->command.phaseTimer++;
        }
        break;
    }
    case CGP_COMM_STEP_SORT_HAND: {
        s32 playable;
        s32 value;
        s32 i;

        value = CGP_AREA_PLAYER_HAND;
        if (side != 0) {
            value = CGP_AREA_ENEMY_HAND;
        }
        x1_CGPSetCursor(work, value, 0);
        value = x1_CardPlayHandCnt(&ownSide->hand);
        order[0] = 2;
        order[1] = 1;
        order[2] = 4;
        x1_CardPlayTypeSort(work->definitions, ownSide->hand.cards, value, order);
        playable = 0;
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId >= 0) {
                playable++;
                break;
            }
        }
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->battle[i].battle.layers[0].cardId >= 0) {
                playable++;
                break;
            }
        }
        for (i = 0; i < CARD_OPERATION_SLOTS; i++) {
            if (ownSide->operations[i] >= 0) {
                playable++;
                break;
            }
        }
        if (playable != 0) {
            playable = 0;
            for (i = 0; i < value; i++) {
                s32 card = ownSide->hand.cards[i];

                if (work->definitions[card].kind == CARD_KIND_EVENT) {
                    if (card != CARD_ID_MIYUKIS_EMAIL) {
                        if (card != CARD_ID_SONG) {
                            playable++;
                        }
                    }
                }
            }
            for (i = 0; i < CARD_OPERATION_SLOTS; i++) {
                if (ownSide->operations[i] >= 0) {
                    if (x1_CGPChkPlayable(ownSide->operations[i])) {
                        playable++;
                    }
                }
            }
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (ownSide->battle[i].battle.layers[0].cardId >= 0) {
                    if (x1_CGPChkPlayable(ownSide->battle[i].battle.layers[0].cardId)) {
                        playable++;
                    }
                }
            }
        }
        if (playable == 0) {
            work->command.phaseTimer = CGP_COMM_STEP_END_PHASE;
            if ((side == 0 && (work->flags & CGP_FLAG_SIDE0_AUTO)) ||
                (side != 0 && (work->flags & CGP_FLAG_SIDE1_AUTO))) {
                return;
            }
            if ((side == 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE0_AUTO)) ||
                (side != 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE1_AUTO))) {
                return;
            }
            x1_CGPSetErrorMess(side, work, CGP_ERR_NO_PLAYABLE_CARD);
            break;
        }
        x1_CGPRotStageSub(work, side);
        work->command.phaseTimer++;
        work->x1_cursor.selectionMode = 1;
        break;
    }
    case CGP_COMM_STEP_PICK: {
        u8 acted;

        x1_CGPMoveSub(side, ownSide, work);
        x1_CGPCursor2Pos(&mas_15, work);
        no_16 = mas_15.cardId;
        acted = 0;
        work->x1_cursor.selectionMode = 1;
        if (work->cursorMoveAny == 0 && handArea == mas_15.zone) {
            if (CGP_HAND_FLIPPED(side, work)) {
                work->x1_cursor.selectionMode = 0;
                x1_CGCPHandDispSub3(work->definitions, ownSide, mas_15.index, 2, 0);
            } else {
                work->x1_cursor.selectionMode = 0;
                x1_CGCPHandDispSub2(work->definitions, ownSide, mas_15.index, 2);
            }
        }
        if (pressed & PAD_CIRCLE) {
            if (work->cursorMoveAny == 0 && no_16 >= 0) {
                x1_CGPCursor2Pos(&mas_15, work);
                if ((operationArea == mas_15.zone && (ownSide->operationFlags[mas_15.index] & 1) == 0) ||
                    (battleArea == mas_15.zone &&
                     (ownSide->battle[mas_15.index].battle.flags & CARD_STACK_FLAG_FROZEN) == 0)) {
                    if (x1_CGPChkPlayable(no_16)) {
                        s32 allowed = 1;

                        if (battleArea != mas_15.zone) {
                            allowed = x1_CGPChkOpePlayable(side, work, mas_15.cardId) != 0;
                        }
                        if (allowed) {
                            x1_CardCursorActive(&work->x1_cursor, &mas_15, 2);
                            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                            work->x1_cursor.selectionMode = 1;
                            acted = 1;
                            work->command.phaseTimer++;
                        } else {
                            x1_CGPSetErrorMess(side, work, CGP_ERR_COMMAND_FAILED);
                            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                        }
                    } else {
                        x1_CGPSetErrorMess(side, work, CGP_ERR_NOT_PLAYABLE);
                        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    }
                } else if (handArea == mas_15.zone) {
                    if (work->definitions[mas_15.cardId].kind & CARD_KIND_EVENT) {
                        work->x1_cursor.selectionMode = 0;
                        work->command.phaseTimer = CGP_COMM_STEP_CONDITION;
                        acted = 1;
                    } else {
                        x1_CGPSetErrorMess(side, work, CGP_ERR_NOT_DISCARDABLE);
                        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    }
                } else {
                    if (battleArea == mas_15.zone &&
                        (ownSide->battle[mas_15.index].battle.flags & CARD_STACK_FLAG_FROZEN)) {
                        x1_CGPSetErrorMess(side, work, CGP_ERR_SLOT_LOCKED);
                    } else {
                        x1_CGPSetErrorMess(side, work, CGP_ERR_WRONG_AREA);
                    }
                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                }
            }
            if (acted != 0) {
                return;
            }
            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
        }
        break;
    }
    case CGP_COMM_STEP_CONFIRM:
        x1_CGPDispErrorMessPlus(side, CGP_MESS_CONFIRM_CARD, no_16);
        if (pressed & PAD_CIRCLE) {
            work->command.step = 0;
            work->command.phaseTimer++;
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            return;
        }
        if (pressed & PAD_CROSS) {
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
            x1_CardCursorPassive(&work->x1_cursor);
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
        }
        break;
    case CGP_COMM_STEP_OPERATION: {
        s32 result = x1_CGPCFPlayCommOperation(side, work, no_16);

        if (result == 0) {
            return;
        }
        if (result < 0) {
            if (work->definitions[no_16].kind == CARD_KIND_SITUATION) {
                x1_CardPlayDesertOperation(ownSide, mas_15.index);
            } else {
                ownSide->battle[mas_15.index].battle.layers[0].life = 0;
            }
        }
        work->command.phaseTimer++;
        break;
    }
    case CGP_COMM_STEP_RESTART:
        x1_CardCursorPassive(&work->x1_cursor);
        work->command.phaseTimer = CGP_COMM_STEP_SORT_HAND;
        break;
    case CGP_COMM_STEP_ENEMY_REQUEST: {
        s32 index = x1_CardEnemyCommandRequest(side, work);

        if (index < 0) {
            work->command.phaseTimer++;
            break;
        }
        ownSide->battle[0].cmdView.playedCard = ownSide->hand.cards[index];
        ownSide->hand.cards[index] = -1;
        x1_CardPlayCleanHand(&ownSide->hand);
        work->command.step = 0;
        work->command.phaseTimer = CGP_COMM_STEP_OFFER;
        break;
    }
    case CGP_COMM_STEP_ENEMY_OPERATION:
        if (x1_CardEnemyOperationPlay(side, work) != 0) {
            work->command.phaseTimer = CGP_COMM_STEP_END_PHASE;
        }
        break;
    case CGP_COMM_STEP_CONDITION: {
        s32 error = x1_CardPlayChkCondition(work->definitions, ownSide, mas_15.cardId, work);

        if (error == 0) {
            error = x1_CardPlayCommandCondition(side, mas_15.cardId, work);
        }
        if (error != 0) {
            x1_CGPSetErrorMess(side, work, error);
            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            work->command.phaseTimer = CGP_COMM_STEP_SORT_HAND;
        } else {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.step = 0;
            work->command.phaseTimer++;
            p1no_17 = p2no_18 = 0;
        }
        break;
    }
    case CGP_COMM_STEP_DISCARD:
        x1_CGPDispErrorMess(side, CGP_MESS_CONFIRM_CARD);
        if (pressed & PAD_CROSS) {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            work->command.phaseTimer = CGP_COMM_STEP_PICK;
            break;
        }
        if (pressed & PAD_CIRCLE) {
            ownSide->battle[0].cmdView.playedCard = ownSide->hand.cards[mas_15.index];
            ownSide->hand.cards[mas_15.index] = -1;
            x1_CardPlayCleanHand(&ownSide->hand);
            work->command.step = 0;
            work->command.phaseTimer++;
        }
        break;
    case CGP_COMM_STEP_OFFER:
        if (cpuFoe != 0) {
            if (x1_CardEnemy1stAnswer(foeIndex, work) != 0) {
                work->command.phaseTimer = CGP_COMM_STEP_ADVANCE;
            } else {
                work->command.phaseTimer++;
            }
            break;
        }
        x1_CGPDispErrorMessPlus(foeIndex, CGP_MESS_ANSWER_OFFER, ownSide->battle[0].cmdView.playedCard);
        if (pressedFoe & PAD_CROSS) {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            work->command.phaseTimer++;
        }
        if (pressedFoe & PAD_CIRCLE) {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer = CGP_COMM_STEP_ADVANCE;
            work->x1_cursor.selectionMode = 0;
        }
        break;
    case CGP_COMM_STEP_SHOW:
        switch (ownSide->battle[0].cmdView.playedCard) {
        case CARD_ID_CURE_ALL:
        case CARD_ID_CURRY:
        case CARD_ID_BIO_SPHERE:
        case CARD_ID_SUPPLY_SHIP:
        case CARD_ID_SUPPLY_FLEET:
        case CARD_ID_RETREAT:
        case CARD_ID_INVITATION:
        case CARD_ID_STIM_DX:
        case CARD_ID_WAR_CASUALTY:
        case CARD_ID_START_UP:
        case CARD_ID_DESTINY:
            if (side == 0) {
                x1_CGPSetCursor(work, CGP_AREA_PLAYER_BATTLE, 0);
            } else {
                x1_CGPSetCursor(work, CGP_AREA_ENEMY_BATTLE, 0);
            }
            break;
        case CARD_ID_WOGLINDE:
        case CARD_ID_SURPRISE_ATTACK:
        case CARD_ID_FEDERATION_CRUISER:
        case CARD_ID_LANDING_OPERATIONS:
        case CARD_ID_PREMONITION:
        case CARD_ID_DRAGON_SKULL:
        case CARD_ID_EXPULSION_ORDER:
        case CARD_ID_NOTICE:
        case CARD_ID_CHARGE:
        case CARD_ID_PRECISE_SHOOTING:
        case CARD_ID_CONFUSION:
        case CARD_ID_BREAK_THROUGH:
            if (side == 0) {
                x1_CGPSetCursor(work, CGP_AREA_ENEMY_BATTLE, 0);
            } else {
                x1_CGPSetCursor(work, CGP_AREA_PLAYER_BATTLE, 0);
            }
            break;
        default: break;
        }
        work->command.phaseTimer++;
        work->x1_cursor.selectionMode = 1;
        work->command.step = 0;
        x1_xglMatrixUnit(matrix);
        if (side != 0) {
            x1_xglMatrixRotZ(matrix, matrix, CGP_HALF_TURN);
        }
        position[0] = position[1] = 0.0f;
        position[2] = CGP_COMMAND_CARD_Z;
        position[3] = 1.0f;
        scale[0] = scale[1] = CGP_COMMAND_CARD_SCALE;
        scale[2] = scale[3] = 1.0f;
        x1_xglMatrixTrans(matrix, matrix, position);
        x1_xglMatrixScale(matrix, matrix, scale);
        x1_CardDispCard(&matrix, ownSide->battle[0].cmdView.playedCard, 1);
        break;
    case CGP_COMM_STEP_PLAY: {
        s32 played;
        s32 i;

        if (cpuTurn != 0) {
            played = x1_CardEnemyCommandPlay(side, work);
        } else {
            played = x1_CardPlayCommandPlay(side, work->commandIds[ownSide->battle[0].cmdView.playedCard], work, 0, 0);
        }
        if (played != 0) {
            s32 cost = work->definitions[ownSide->battle[0].cmdView.playedCard].reserveCost;

            for (i = 0; i < cost; i++) {
                x1_CardPlayCostCard(ownSide);
            }
            x1_CardCursorPassive(&work->x1_cursor);
            x1_CGPSetPermanentMess(work, 0);
            ownSide->junk[x1_CardPlayJunkCnt(ownSide)] = ownSide->battle[0].cmdView.playedCard;
            ownSide->battle[0].cmdView.playedCard = -1;
            x1_CardPlayCleanHand(&ownSide->hand);
            x1_CardPlayCleanJunk(ownSide);
            work->command.phaseTimer++;
            break;
        }
        {
            float halfTurn = CGP_HALF_TURN;

            x1_xglMatrixUnit(backMatrix);
            x1_xglMatrixRotZ(backMatrix, backMatrix, -work->rotStageVector[2] / CGP_DEGREES_HALF_TURN * halfTurn);
            if (side != 0) {
                x1_xglMatrixRotZ(backMatrix, backMatrix, halfTurn);
            }
            backPosition[0] = backPosition[1] = 0.0f;
            backPosition[2] = CGP_COMMAND_CARD_Z;
            backPosition[3] = 1.0f;
            backScale[0] = backScale[1] = CGP_COMMAND_CARD_SCALE;
            backScale[2] = backScale[3] = 1.0f;
            x1_xglMatrixTrans(backMatrix, backMatrix, backPosition);
            x1_xglMatrixScale(backMatrix, backMatrix, backScale);
            x1_CardDispCard(&backMatrix, ownSide->battle[0].cmdView.playedCard, 1);
            x1_nmlModelSetLight(&x1_CLColor, &x1_asDir);
            x1_nmlModelSetPlace(&backMatrix);
            x1_nmlModelSetTexture(work->cursorXtx[2]);
            CGPEntryCard(CGP_COMMAND_BACK_MODEL);
        }
        break;
    }
    case CGP_COMM_STEP_AFTER_PLAY:
        work->command.phaseTimer = CGP_COMM_STEP_PICK;
        if (cpuTurn != 0) {
            work->command.phaseTimer = CGP_COMM_STEP_ENEMY_REQUEST;
        }
        break;
    case CGP_COMM_STEP_ADVANCE: work->command.phaseTimer++; break;
    case CGP_COMM_STEP_FOE_ANSWER: {
        s32 value;
        s32 i;

        if (cpuFoe != 0) {
            if (x1_CardEnemyAnswer(foeIndex, work) != 0) {
                work->command.phaseTimer++;
            } else {
                work->command.phaseTimer = CGP_COMM_STEP_JUNK_ANSWERS;
            }
            break;
        }
        value = x1_CardPlayHandCnt(&foeSide->hand);
        if (work->rotStageId == 0) {
            if (pressedFoe & PAD_RIGHT) {
                if (p2no_18 < value - 1) {
                    p2no_18++;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            } else if (pressedFoe & PAD_LEFT) {
                if (p2no_18 > 0) {
                    p2no_18--;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            }
        } else {
            if (pressedFoe & PAD_LEFT) {
                if (p2no_18 < value - 1) {
                    p2no_18++;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            } else if (pressedFoe & PAD_RIGHT) {
                if (p2no_18 > 0) {
                    p2no_18--;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            }
        }
        x1_CGPCFSDispSub(side, foeIndex, work, ownSide->battle[0].cmdView.playedCard, p2no_18);
        if (CGP_HAND_FLIPPED(foeIndex, work)) {
            x1_CGCPHandDispSub3(work->definitions, foeSide, p2no_18, 2, 1);
        } else {
            x1_CGCPHandDispSub2(work->definitions, foeSide, p2no_18, 2);
        }
        if (pressedFoe & PAD_CIRCLE) {
            s32 card = foeSide->hand.cards[p2no_18];

            if (card != CARD_ID_MIYUKIS_EMAIL && card != CARD_ID_SONG) {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                return;
            }
            value = x1_CardPlayChkCondition(work->definitions, foeSide, foeSide->hand.cards[p2no_18], work);
            if (value != 0) {
                x1_CGPSetErrorMess(foeIndex, work, value);
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                return;
            }
            value = work->definitions[foeSide->hand.cards[p2no_18]].reserveCost;
            for (i = 0; i < value; i++) {
                x1_CardPlayCostCard(foeSide);
            }
            *CGPAnswerFree(foeSide) = foeSide->hand.cards[p2no_18];
            foeSide->hand.cards[p2no_18] = -1;
            x1_CardPlayCleanHand(&foeSide->hand);
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer++;
            break;
        }
        if (pressedFoe & PAD_CROSS) {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            work->command.phaseTimer = CGP_COMM_STEP_JUNK_ANSWERS;
        }
        break;
    }
    case CGP_COMM_STEP_OWN_ANSWER: {
        s32 value;
        s32 i;

        if (cpuTurn != 0) {
            if (x1_CardEnemyAnswer(side, work) != 0) {
                work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
            } else {
                work->command.phaseTimer = CGP_COMM_STEP_FINISH;
            }
            break;
        }
        value = x1_CardPlayHandCnt(&ownSide->hand);
        if (work->rotStageId == 0) {
            if (pressed & PAD_RIGHT) {
                if (p1no_17 < value - 1) {
                    p1no_17++;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            } else if (pressed & PAD_LEFT) {
                if (p1no_17 > 0) {
                    p1no_17--;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            }
        } else {
            if (pressed & PAD_LEFT) {
                if (p1no_17 < value - 1) {
                    p1no_17++;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            } else if (pressed & PAD_RIGHT) {
                if (p1no_17 > 0) {
                    p1no_17--;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
            }
        }
        x1_CGPCFSDispSub(side, side, work, ownSide->battle[0].cmdView.playedCard, p1no_17);
        if (CGP_HAND_FLIPPED(side, work)) {
            x1_CGCPHandDispSub3(work->definitions, ownSide, p1no_17, 2, 1);
        } else {
            x1_CGCPHandDispSub2(work->definitions, ownSide, p1no_17, 2);
        }
        if (pressed & PAD_CIRCLE) {
            s32 card = ownSide->hand.cards[p1no_17];

            if (card != CARD_ID_MIYUKIS_EMAIL && card != CARD_ID_SONG) {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                return;
            }
            value = x1_CardPlayChkCondition(work->definitions, ownSide, ownSide->hand.cards[p1no_17], work);
            if (value != 0) {
                x1_CGPSetErrorMess(side, work, value);
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                return;
            }
            value = work->definitions[ownSide->hand.cards[p1no_17]].reserveCost;
            for (i = 0; i < value; i++) {
                x1_CardPlayCostCard(ownSide);
            }
            *CGPAnswerFree(ownSide) = ownSide->hand.cards[p1no_17];
            ownSide->hand.cards[p1no_17] = -1;
            x1_CardPlayCleanHand(&ownSide->hand);
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
            break;
        }
        if (pressed & PAD_CROSS) {
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
            work->command.phaseTimer = CGP_COMM_STEP_FINISH;
        }
        break;
    }
    case CGP_COMM_STEP_JUNK_ANSWERS: {
        s32 i;
        s32 junk = x1_CardPlayJunkCnt(ownSide);

        for (i = 0; i < CARD_ANSWER_COUNT; i++) {
            if (*x1_CardAnswerCard(ownSide, i) >= 0) {
                ownSide->junk[junk++] = *x1_CardAnswerCard(ownSide, i);
                *x1_CardAnswerCard(ownSide, i) = -1;
            }
        }
        junk = x1_CardPlayJunkCnt(foeSide);
        for (i = 0; i < CARD_ANSWER_COUNT; i++) {
            if (*x1_CardAnswerCard(foeSide, i) >= 0) {
                foeSide->junk[junk++] = *x1_CardAnswerCard(foeSide, i);
                *x1_CardAnswerCard(foeSide, i) = -1;
            }
        }
        work->command.phaseTimer++;
        break;
    }
    case CGP_COMM_STEP_ANSWER_NOTE:
        if (cpuTurn != 0) {
            work->command.phaseTimer = CGP_COMM_STEP_SHOW;
            work->x1_cursor.selectionMode = 1;
            break;
        }
        x1_CGPDispErrorMessPlus(side, CGP_MESS_ANSWER_NOTE, ownSide->battle[0].cmdView.playedCard);
        if (pressed & CGP_PAD_DISMISS) {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer = CGP_COMM_STEP_SHOW;
        }
        break;
    case CGP_COMM_STEP_FINISH: {
        s32 i;
        s32 junk = x1_CardPlayJunkCnt(ownSide);

        for (i = 0; i < CARD_ANSWER_COUNT; i++) {
            if (*x1_CardAnswerCard(ownSide, i) >= 0) {
                ownSide->junk[junk++] = *x1_CardAnswerCard(ownSide, i);
                *x1_CardAnswerCard(ownSide, i) = -1;
            }
        }
        {
            s32 cost = work->definitions[ownSide->battle[0].cmdView.playedCard].reserveCost;

            for (i = 0; i < cost; i++) {
                x1_CardPlayCostCard(ownSide);
            }
        }
        ownSide->junk[junk] = ownSide->battle[0].cmdView.playedCard;
        ownSide->battle[0].cmdView.playedCard = -1;
        junk = x1_CardPlayJunkCnt(foeSide);
        for (i = 0; i < CARD_ANSWER_COUNT; i++) {
            if (*x1_CardAnswerCard(foeSide, i) >= 0) {
                foeSide->junk[junk++] = *x1_CardAnswerCard(foeSide, i);
                *x1_CardAnswerCard(foeSide, i) = -1;
            }
        }
        work->command.phaseTimer = CGP_COMM_STEP_ENEMY_REQUEST;
        if (cpuTurn == 0) {
            x1_CGPSetErrorMess(side, work, CGP_ERR_ANSWERS_DONE);
            work->command.phaseTimer = CGP_COMM_STEP_PICK;
        }
        work->x1_cursor.selectionMode = 1;
        break;
    }
    case CGP_COMM_STEP_END_PHASE:
        switch (work->command.phase) {
        case CARD_PHASE_BLOCK: x1_CGPCommFaseEndSub(0, &work->player, work); break;
        case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE: x1_CGPCommFaseEndSub(1, &work->enemy, work); break;
        }
        work->command.phaseTimer++;
        break;
    case CGP_COMM_STEP_NEXT_TURN: x1_CGPNextTurnSub(work); break;
    }
}

/*
 * End of a side's turn: clears the per-turn marks of the own battle and disposal
 * slots, counts down the command timers, expires the operation cards of both
 * sides (duration exhausted: the card moves to the junk pile), applies the
 * recovery and regeneration operation cards and the regenerating cards on the
 * own slots, and answers a foe Virgil on the battle row with its trigger command.
 */
void x1_CGPEndFaseSub(s32 side, CardPlaySide *ownSide, CardPlaySide *foeSide, CardGameWork *work) {
    s32 otherSide;
    s32 found;
    s32 count;
    s32 i;
    s32 j;
    s32 foeCard;
    s32 disposalCard;
    s32 battleCard;

    otherSide = (side == 0);
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        ownSide->battle[i].battle.flags &= ~CARD_STACK_FLAG_FROZEN;
        ownSide->battle[i].battle.layers[0].powerPlus = 0;
        ownSide->battle[i].battle.layers[0].flag = 0;
        ownSide->battle[i].battle.layers[0].boostCount = 0;
    }
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        ownSide->disposal[i].battle.flags &= ~CARD_STACK_FLAG_FROZEN;
        ownSide->disposal[i].battle.layers[0].powerPlus = 0;
        ownSide->disposal[i].battle.layers[0].flag = 0;
        ownSide->disposal[i].battle.layers[0].boostCount = 0;
    }
    if (work->command.turnCountdown != 0) {
        work->command.turnCountdown--;
    }
    if (work->command.recoveryApplied != 0) {
        work->command.recoveryApplied--;
    }
    for (i = 0; i < CARD_OPERATION_SLOTS; i++) {
        if (ownSide->operations[i] >= 0) {
            if (ownSide->operationDuration[i] < CGP_OPE_PERMANENT_DURATION) {
                if (ownSide->operations[i] == CARD_ID_COLLECTIVE) {
                    found = 0;
                    for (j = 0; j < CARD_BOARD_SLOTS; j++) {
                        if (ownSide->disposal[j].battle.layers[0].cardId >= 0 &&
                            (work->definitions[ownSide->disposal[j].battle.layers[0].cardId].flags &
                             CARD_ATTR_GNOSIS)) {
                            found = 1;
                            break;
                        }
                    }
                    for (j = 0; j < CARD_BOARD_SLOTS; j++) {
                        if (ownSide->battle[j].battle.layers[0].cardId >= 0 &&
                            (work->definitions[ownSide->battle[j].battle.layers[0].cardId].flags & CARD_ATTR_GNOSIS)) {
                            found = 1;
                            break;
                        }
                    }
                    if (found) {
                        ownSide->operationDuration[i] = work->definitions[CARD_ID_COLLECTIVE].operationDuration;
                    } else {
                        ownSide->operationDuration[i]--;
                    }
                } else {
                    ownSide->operationDuration[i]--;
                }
            }
            if (ownSide->operationDuration[i] <= 0) {
                ownSide->junk[x1_CardPlayJunkCnt(ownSide)] = ownSide->operations[i];
                ownSide->operations[i] = -1;
            }
        }
        if (foeSide->operations[i] >= 0) {
            if (foeSide->operationDuration[i] < CGP_OPE_PERMANENT_DURATION) {
                /* Tests the own side's operation card, not the foe's. */
                if (ownSide->operations[i] == CARD_ID_COLLECTIVE) {
                    found = 0;
                    for (j = 0; j < CARD_BOARD_SLOTS; j++) {
                        if (foeSide->disposal[j].battle.layers[0].cardId >= 0 &&
                            (work->definitions[foeSide->disposal[j].battle.layers[0].cardId].flags &
                             CARD_ATTR_GNOSIS)) {
                            found = 1;
                            break;
                        }
                    }
                    for (j = 0; j < CARD_BOARD_SLOTS; j++) {
                        if (foeSide->battle[j].battle.layers[0].cardId >= 0 &&
                            (work->definitions[foeSide->battle[j].battle.layers[0].cardId].flags & CARD_ATTR_GNOSIS)) {
                            found = 1;
                            break;
                        }
                    }
                    if (found) {
                        foeSide->operationDuration[i] = work->definitions[CARD_ID_COLLECTIVE].operationDuration;
                    } else {
                        foeSide->operationDuration[i]--;
                    }
                } else {
                    foeSide->operationDuration[i]--;
                }
            }
            if (foeSide->operationDuration[i] <= 0) {
                foeSide->junk[x1_CardPlayJunkCnt(foeSide)] = foeSide->operations[i];
                foeSide->operations[i] = -1;
            }
        }
    }
    i = x1_CardPlayCntOpe(ownSide, CARD_ID_DAMMERUNG);
    if (i != 0) {
        while (i > 0) {
            x1_CardPlayRecavery(ownSide);
            i--;
        }
    }
    count = x1_CardPlayCntOpe(ownSide, CARD_ID_PILGRIMAGE_FLEET) + x1_CardPlayCntOpe(foeSide, CARD_ID_PILGRIMAGE_FLEET);
    if (count != 0) {
        for (i = 0; i < CARD_BOARD_SLOTS; i++) {
            if (ownSide->disposal[i].battle.layers[0].cardId >= 0 &&
                (work->definitions[ownSide->disposal[i].battle.layers[0].cardId].flags & CARD_ATTR_GNOSIS)) {
                ownSide->disposal[i].battle.layers[0].life++;
                if (work->definitions[ownSide->disposal[i].battle.layers[0].cardId].operationDuration <
                    ownSide->disposal[i].battle.layers[0].life) {
                    ownSide->disposal[i].battle.layers[0].life =
                        work->definitions[ownSide->disposal[i].battle.layers[0].cardId].operationDuration;
                }
                x1_CardSetEffect(side, work, CGP_EFFECT_SWIRL, 0, 0, ownSide->disposal[i].battle.position, 0);
                x1_CardSetEffect(side, work, CGP_EFFECT_NUMBER, 1, CGP_SE_REGEN, ownSide->disposal[i].battle.position,
                              &ownSide->disposal[i].battle);
            }
        }
    }
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        disposalCard = ownSide->disposal[i].battle.layers[0].cardId;
        if (disposalCard >= 0) {
            switch ((s16)disposalCard) {
            case CARD_ID_LV_1_CHAOS:
                ownSide->disposal[i].battle.layers[0].life += 2;
                if (work->definitions[CARD_ID_LV_1_CHAOS].operationDuration <
                    ownSide->disposal[i].battle.layers[0].life) {
                    ownSide->disposal[i].battle.layers[0].life =
                        work->definitions[CARD_ID_LV_1_CHAOS].operationDuration;
                }
                x1_CardSetEffect(side, work, CGP_EFFECT_SWIRL, 0, 0, ownSide->disposal[i].battle.position, 0);
                x1_CardSetEffect(side, work, CGP_EFFECT_NUMBER, 2, CGP_SE_REGEN, ownSide->disposal[i].battle.position,
                              &ownSide->disposal[i].battle);
                break;
            case CARD_ID_LV_10_CHAOS:
                ownSide->disposal[i].battle.layers[0].life += 3;
                if (work->definitions[CARD_ID_LV_10_CHAOS].operationDuration <
                    ownSide->disposal[i].battle.layers[0].life) {
                    ownSide->disposal[i].battle.layers[0].life =
                        work->definitions[CARD_ID_LV_10_CHAOS].operationDuration;
                }
                x1_CardSetEffect(side, work, CGP_EFFECT_SWIRL, 0, 0, ownSide->disposal[i].battle.position, 0);
                x1_CardSetEffect(side, work, CGP_EFFECT_NUMBER, 3, CGP_SE_REGEN, ownSide->disposal[i].battle.position,
                              &ownSide->disposal[i].battle);
                break;
            }
            if (x1_CardPlayCntOpe(ownSide, CARD_ID_KUKAI_FOUNDATION) &&
                !(work->definitions[disposalCard].flags & CARD_ATTR_GNOSIS)) {
                ownSide->disposal[i].battle.layers[0].life++;
                if (work->definitions[disposalCard].operationDuration < ownSide->disposal[i].battle.layers[0].life) {
                    ownSide->disposal[i].battle.layers[0].life = work->definitions[disposalCard].operationDuration;
                }
                x1_CardSetEffect(side, work, CGP_EFFECT_SWIRL, 0, 0, ownSide->disposal[i].battle.position, 0);
                x1_CardSetEffect(side, work, CGP_EFFECT_NUMBER, 1, CGP_SE_REGEN, ownSide->disposal[i].battle.position,
                              &ownSide->disposal[i].battle);
            }
        }
    }
    for (i = 0; i < CARD_BOARD_SLOTS; i++) {
        battleCard = ownSide->battle[i].battle.layers[0].cardId;
        if (battleCard >= 0) {
            switch ((s16)battleCard) {
            case CARD_ID_LV_1_CHAOS:
                ownSide->battle[i].battle.layers[0].life += 2;
                if (work->definitions[CARD_ID_LV_1_CHAOS].operationDuration <
                    ownSide->battle[i].battle.layers[0].life) {
                    ownSide->battle[i].battle.layers[0].life = work->definitions[CARD_ID_LV_1_CHAOS].operationDuration;
                }
                x1_CardSetEffect(side, work, CGP_EFFECT_SWIRL, 0, 0, ownSide->battle[i].battle.position, 0);
                x1_CardSetEffect(side, work, CGP_EFFECT_NUMBER, 2, CGP_SE_REGEN, ownSide->battle[i].battle.position,
                              &ownSide->battle[i].battle);
                break;
            case CARD_ID_LV_10_CHAOS:
            case CARD_ID_UNICORN:
                ownSide->battle[i].battle.layers[0].life += 3;
                if (work->definitions[battleCard].operationDuration < ownSide->battle[i].battle.layers[0].life) {
                    ownSide->battle[i].battle.layers[0].life = work->definitions[battleCard].operationDuration;
                }
                x1_CardSetEffect(side, work, CGP_EFFECT_SWIRL, 0, 0, ownSide->battle[i].battle.position, 0);
                x1_CardSetEffect(side, work, CGP_EFFECT_NUMBER, 3, CGP_SE_REGEN, ownSide->battle[i].battle.position,
                              &ownSide->battle[i].battle);
                break;
            }
        }
        foeCard = foeSide->battle[i].battle.layers[0].cardId;
        if (foeCard >= 0) {
            if (foeCard == CARD_ID_VIRGIL) {
                x1_CardPlayCommandPlay(otherSide, CARD_COMMAND_VIRGIL_TRIGGER, work, i, 0);
            }
        }
    }
}

/* Battle slot (0..3) of the side's battle row the phase is working on. */
static s32 i_19;
/* Battle slot of the other side's row that the support attacks land on (steps 41 and 42). */
static s32 j_20;
/* Frames the phase still waits before its next step. */
static u8 timer_21;
/* Cleared when the support step starts. */
static u8 firstattack_22;

/*
 * Battle phase of one side, one step per call (command.phaseTimer). After a
 * queued battle command the side's battle slots attack in the order of their
 * attack type: front attacks, piercing attacks, the foe's counter cards, the
 * support cards (which first count down their power, and attack each foe slot
 * once it reaches zero) and the direct attacks. Each attack waits
 * timer_21 frames before the next one.
 */
void x1_CGPBattleFaseProc(s32 side, CardGameWork *work) {
    CardPlaySide *ownSide;
    CardPlaySide *foeSide;
    s32 attackType;
    s32 phase;

    ownSide = &work->player;
    foeSide = &work->enemy;
    if (side != 0) {
        ownSide = &work->enemy;
        foeSide = &work->player;
    }
    phase = work->command.phaseTimer;
    switch ((s16)phase) {
    case CGP_BATTLE_STEP_BEGIN: {
        s32 ownCount;
        s32 foeCount;

        x1_CardPlayClearEndflg(ownSide);
        ownCount = x1_CardPlayBattleCnt(ownSide);
        foeCount = x1_CardPlayCntBtl(foeSide, CARD_ID_LV_1_JR);
        foeCount += x1_CardPlayCntBtl(foeSide, CARD_ID_LV_10_JR);
        if (ownCount == 0 && foeCount == 0) {
            work->command.phaseTimer = CGP_BATTLE_STEP_END;
            if ((side == 0 && (work->flags & CGP_FLAG_SIDE0_AUTO)) ||
                (side != 0 && (work->flags & CGP_FLAG_SIDE1_AUTO))) {
                return;
            }
            if ((side == 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE0_AUTO)) ||
                (side != 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE1_AUTO))) {
                return;
            }
            x1_CGPSetErrorMess(side, work, CGP_ERR_NO_BATTLE);
            return;
        }
        if (work->command.recoveryApplied != 0) {
            work->command.phaseTimer = CGP_BATTLE_STEP_END;
            if ((side == 0 && (work->flags & CGP_FLAG_SIDE0_AUTO)) ||
                (side != 0 && (work->flags & CGP_FLAG_SIDE1_AUTO))) {
                return;
            }
            x1_CGPSetErrorMessPlus(side, work, CGP_ERR_BATTLE_BLOCKED, CARD_ID_INVITATION);
            return;
        }
        if (work->command.turnCountdown != 0 || x1_CardPlayCntOpe(ownSide, CARD_ID_ARMISTICE) != 0 ||
            x1_CardPlayCntOpe(foeSide, CARD_ID_ARMISTICE) != 0) {
            work->command.phaseTimer = CGP_BATTLE_STEP_END;
            x1_CGPSetErrorMessPlus(side, work, CGP_ERR_BATTLE_BLOCKED, CARD_ID_ARMISTICE);
            return;
        }
        x1_CGPRotStageSub(work, side);
        i_19 = 0;
        work->command.phaseTimer = CGP_BATTLE_STEP_COMMAND;
        return;
    }
    case CGP_BATTLE_STEP_COMMAND:
        if (x1_CardPlayCommandCheck(work->command.phase,
                                 side == 0 ? &work->commandQueue[0][0][0] : &work->commandQueue[1][0][0])) {
            work->x1_cursor.selectionMode = 1;
            x1_CardPlayCommandBattleExecute(side, work->command.phase, work);
            work->x1_cursor.selectionMode = 1;
        } else {
            work->command.slideDirection = 1;
            work->x1_cursor.selectionMode = 0;
            work->command.phaseTimer = CGP_BATTLE_STEP_FRONT;
            work->command.slideTimer = CGP_BATTLE_SLIDE_FRAMES;
            work->command.step = 0;
        }
        x1_CGPRefreshFieldHP(work);
        return;
    case CGP_BATTLE_STEP_END:
        if (x1_CardPlayCommandCheck(work->command.phase,
                                 side == 0 ? &work->commandQueue[0][0][0] : &work->commandQueue[1][0][0])) {
            work->x1_cursor.selectionMode = 1;
            x1_CardPlayCommandBattleExecute(side, work->command.phase, work);
        } else {
            x1_CGPNextTurnSub(work);
        }
        x1_CGPRefreshFieldHP(work);
        return;
    case CGP_BATTLE_STEP_FRONT:
        if (x1_CGPBattleSub(side, CGP_ATTACK_FRONT, i_19, work, ownSide, foeSide, 0)) {
            return;
        }
        attackType = x1_CardChkAttackType(work->definitions, &ownSide->battle[i_19].battle);
        timer_21 = 0;
        if (attackType == CGP_ATTACK_FRONT) {
            timer_21 = CGP_BATTLE_WAIT_FRAMES;
        }
        i_19++;
        work->command.phaseTimer++;
        break;
    case CGP_BATTLE_STEP_FRONT_WAIT:
        if (timer_21 != 0) {
            timer_21--;
            break;
        }
        x1_CGPRefreshFieldHP(work);
        x1_CardCursorPassive(&work->x1_cursor);
        work->command.step = 0;
        if (i_19 >= 4) {
            work->command.phaseTimer = CGP_BATTLE_STEP_PIERCE;
            i_19 = 0;
        } else {
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
        }
        break;
    case CGP_BATTLE_STEP_PIERCE:
        if (x1_CGPBattleSub(side, CGP_ATTACK_PIERCE, i_19, work, ownSide, foeSide, 0)) {
            return;
        }
        attackType = x1_CardChkAttackType(work->definitions, &ownSide->battle[i_19].battle);
        timer_21 = 0;
        if (attackType == CGP_ATTACK_PIERCE) {
            timer_21 = CGP_BATTLE_WAIT_FRAMES;
        }
        work->command.phaseTimer++;
        break;
    case CGP_BATTLE_STEP_PIERCE_WAIT:
        if (timer_21 != 0) {
            timer_21--;
            break;
        }
        x1_CGPRefreshFieldHP(work);
        x1_CardCursorPassive(&work->x1_cursor);
        work->command.step = 0;
        if (ownSide->battle[i_19].battle.layers[0].cardId == CARD_ID_GARGOYLE) {
            if (x1_CardPlayCommandCheck(work->command.phase,
                                     side == 0 ? &work->commandQueue[0][0][0] : &work->commandQueue[1][0][0])) {
                x1_CardPlayCommandBattleExecute(side, work->command.phase, work);
            }
            work->command.phaseTimer++;
            timer_21 = CGP_BATTLE_WAIT_FRAMES;
            i_19++;
        } else {
            i_19++;
            if (i_19 >= 4) {
                work->command.phaseTimer = CGP_BATTLE_STEP_COUNTER;
                i_19 = 0;
            } else {
                work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
            }
        }
        break;
    case CGP_BATTLE_STEP_PIERCE_COMMAND:
        if (timer_21 != 0) {
            timer_21--;
        } else {
            x1_CardCursorPassive(&work->x1_cursor);
            work->command.step = 0;
            if (i_19 >= 4) {
                work->command.phaseTimer = CGP_BATTLE_STEP_COUNTER;
                i_19 = 0;
            } else {
                work->command.phaseTimer = CGP_BATTLE_STEP_PIERCE;
            }
        }
        x1_CGPRefreshFieldHP(work);
        return;
    /* The foe's counter cards strike back at this side's slot. */
    case CGP_BATTLE_STEP_COUNTER: {
        s32 found;
        s32 i;

        found = 0;
        if (x1_CardPlayCntBtl(foeSide, CARD_ID_LV_1_JR) != 0 || x1_CardPlayCntBtl(foeSide, CARD_ID_LV_10_JR) != 0) {
            for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                if (foeSide->battle[i].battle.layers[0].cardId == CARD_ID_LV_1_JR ||
                    foeSide->battle[i].battle.layers[0].cardId == CARD_ID_LV_10_JR) {
                    if (foeSide->battle[i].battle.layers[1].cardId < 0) {
                        i_19 = i;
                        found = 1;
                        work->command.phaseTimer++;
                    }
                }
            }
        }
        if (found) {
            return;
        }
        work->command.phaseTimer = CGP_BATTLE_STEP_SUPPORT_CHARGE;
        break;
    }
    case CGP_BATTLE_STEP_COUNTER_ATTACK:
        if (x1_CGPBattleSub(side == 0, CGP_ATTACK_PIERCE, i_19, work, foeSide, ownSide, 0)) {
            return;
        }
        work->command.phaseTimer++;
        timer_21 = CGP_BATTLE_WAIT_FRAMES;
        break;
    case CGP_BATTLE_STEP_COUNTER_WAIT:
        if (timer_21 != 0) {
            timer_21--;
            break;
        }
        x1_CGPRefreshFieldHP(work);
        x1_CardCursorPassive(&work->x1_cursor);
        i_19 = 0;
        j_20 = 0;
        work->command.step = 0;
        work->command.phaseTimer = CGP_BATTLE_STEP_SUPPORT_CHARGE;
        break;
    /* Support cards count their power down before they attack. */
    case CGP_BATTLE_STEP_SUPPORT_CHARGE:
        firstattack_22 = 0;
        if (ownSide->battle[i_19].battle.layers[0].cardId >= 0) {
            if (x1_CardChkAttackType(work->definitions, &ownSide->battle[i_19].battle) == CGP_ATTACK_SUPPORT &&
                !(ownSide->battle[i_19].battle.flags & CARD_STACK_FLAG_FROZEN)) {
                s32 power;

                ownSide->battle[i_19].battle.power = ownSide->battle[i_19].battle.power - 1;
                power = x1_CardPlayBattleCnt(foeSide);
                if (ownSide->battle[i_19].battle.power == 0 && power != 0) {
                    power = x1_CGPCalcPower(work, &ownSide->battle[i_19].battle);
                    power += x1_CGPCalcPowerPlus(work, &ownSide->battle[i_19].battle, power);
                    if (power >= CGP_SUPPORT_STRONG_POWER) {
                        timer_21 = CGP_BATTLE_SUPPORT_WAIT_FRAMES;
                        x1_CardSetEffect(side, work, CGP_EFFECT_SUPPORT_STRONG, 0, CGP_SE_SUPPORT,
                                      ownSide->battle[i_19].battle.position, 0);
                    } else {
                        timer_21 = CGP_BATTLE_WAIT_FRAMES;
                        x1_CardSetEffect(side, work, CGP_EFFECT_SUPPORT, 0, CGP_SE_SUPPORT,
                                      ownSide->battle[i_19].battle.position, 0);
                    }
                }
            }
        }
        phase = work->command.phaseTimer;
        work->command.phaseTimer = phase + 1;
        break;
    case CGP_BATTLE_STEP_SUPPORT:
        if (timer_21 != 0) {
            timer_21--;
            break;
        }
        if (x1_CGPBattleSub(side, CGP_ATTACK_SUPPORT, i_19, work, ownSide, foeSide, &foeSide->battle[j_20].battle)) {
            return;
        }
        attackType = x1_CardChkAttackType(work->definitions, &ownSide->battle[i_19].battle);
        timer_21 = 0;
        if (attackType == CGP_ATTACK_SUPPORT) {
            if (foeSide->battle[j_20].battle.layers[0].cardId >= 0 && ownSide->battle[i_19].battle.power == 0) {
                timer_21 = CGP_BATTLE_WAIT_FRAMES;
            }
        }
        work->command.phaseTimer++;
        j_20++;
        break;
    case CGP_BATTLE_STEP_SUPPORT_NEXT:
        if (timer_21 != 0) {
            timer_21--;
            break;
        }
        work->command.step = 0;
        if (j_20 >= 4) {
            x1_CardCursorPassive(&work->x1_cursor);
            if (ownSide->battle[i_19].battle.layers[0].cardId >= 0) {
                if (x1_CardChkAttackType(work->definitions, &ownSide->battle[i_19].battle) == CGP_ATTACK_SUPPORT) {
                    if (ownSide->battle[i_19].battle.layers[1].cardId >= 0) {
                        if (ownSide->battle[i_19].battle.layers[1].life < CGP_SUPPORT_WEAR_LIMIT) {
                            if (!(ownSide->battle[i_19].battle.flags & CARD_STACK_FLAG_FROZEN)) {
                                ownSide->battle[i_19].battle.layers[1].life--;
                            }
                        }
                    }
                    if (ownSide->battle[i_19].battle.power <= 0) {
                        ownSide->battle[i_19].battle.power = ownSide->battle[i_19].battle.powerLimit;
                    }
                }
            }
            j_20 = 0;
            if (ownSide->battle[i_19].battle.layers[0].cardId == CARD_ID_SIMEON &&
                !(ownSide->battle[i_19].battle.flags & CARD_STACK_FLAG_FROZEN)) {
                x1_CardPlayCommandPlay(side, CARD_COMMAND_GARGOYLE_TRIGGER, work, i_19, 0);
                work->command.phaseTimer++;
                timer_21 = CGP_BATTLE_WAIT_FRAMES;
            } else {
                i_19++;
                if (i_19 >= 4) {
                    work->command.phaseTimer = CGP_BATTLE_STEP_DIRECT;
                    i_19 = 0;
                } else {
                    work->command.phaseTimer = CGP_BATTLE_STEP_SUPPORT_CHARGE;
                }
            }
        } else {
            work->command.phaseTimer = phase - 1;
        }
        x1_CGPRefreshFieldHP(work);
        return;
    case CGP_BATTLE_STEP_SUPPORT_COMMAND:
        if (x1_CardPlayCommandCheck(work->command.phase,
                                 side == 0 ? &work->commandQueue[0][0][0] : &work->commandQueue[1][0][0])) {
            x1_CardPlayCommandBattleExecute(side, work->command.phase, work);
            return;
        }
        if (timer_21 != 0) {
            timer_21--;
        } else {
            i_19++;
            if (i_19 >= 4) {
                work->command.phaseTimer = CGP_BATTLE_STEP_DIRECT;
                i_19 = 0;
            } else {
                work->command.phaseTimer = CGP_BATTLE_STEP_SUPPORT_CHARGE;
            }
        }
        x1_CGPRefreshFieldHP(work);
        return;
    /* Direct attacks hit the other side without a target card. */
    case CGP_BATTLE_STEP_DIRECT:
        if (x1_CGPBattleSub(side, CGP_ATTACK_DIRECT, i_19, work, ownSide, foeSide, 0)) {
            return;
        }
        attackType = x1_CardChkAttackType(work->definitions, &ownSide->battle[i_19].battle);
        timer_21 = 0;
        if (attackType == CGP_ATTACK_DIRECT) {
            timer_21 = CGP_BATTLE_WAIT_FRAMES;
        }
        i_19++;
        work->command.phaseTimer++;
        break;
    case CGP_BATTLE_STEP_DIRECT_WAIT:
        if (timer_21 != 0) {
            timer_21--;
            break;
        }
        x1_CardCursorPassive(&work->x1_cursor);
        work->command.step = 0;
        if (i_19 >= 4) {
            i_19 = 0;
            work->command.phaseTimer++;
        } else {
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
        }
        x1_CGPRefreshFieldHP(work);
        return;
    case CGP_BATTLE_STEP_FINISH:
        work->command.slideTimer = CGP_BATTLE_SLIDE_FRAMES;
        work->command.phaseTimer = CGP_BATTLE_STEP_CLOSE;
        work->command.slideDirection = 0;
        if ((side == 0 && (work->flags & CGP_FLAG_SIDE0_AUTO)) || (side != 0 && (work->flags & CGP_FLAG_SIDE1_AUTO))) {
            return;
        }
        if ((side == 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE0_AUTO)) ||
            (side != 0 && (work->save->flags & CGP_SAVE_FLAG_SIDE1_AUTO))) {
            return;
        }
        x1_CGPSetErrorMess(side, work, CGP_ERR_BATTLE_DONE);
        return;
    case CGP_BATTLE_STEP_CLOSE:
        x1_CGPRefreshFieldHP(work);
        timer_21 = CGP_BATTLE_SLIDE_FRAMES;
        work->command.phaseTimer++;
        break;
    case CGP_BATTLE_STEP_CLOSE_WAIT:
        x1_CGPRefreshFieldHP(work);
        if (timer_21 != 0) {
            timer_21--;
        } else {
            work->command.phaseTimer = CGP_BATTLE_STEP_END;
        }
        break;
    }
}

/* Hand index the discard selection stands on. */
static s32 Now_23;
/* Frames left before the discard selection reacts. */
static s32 Timer_24;

/*
 * Last phase of a turn for one side: runs the pending command queues, then steps
 * through the end of the turn. A hand holding too many cards opens a list window
 * (CGPCheckTeMax) from which the player picks the card to throw away: left and right
 * move the selection, triangle shows the card large and circle asks "Throw away
 * this card?"; circle there discards it and checks the hand again, cross goes back
 * to the selection. A hand within the limit ends the phase at once. The computer
 * player ends the phase itself (CardEnemyEnd).
 */
void x1_CGPEndFaseProc(s32 side, CardGameWork *work, CardListWindow *window) {
    CardPlaySide *ownSide;
    CardPlaySide *foeSide;
    u16 held;
    u16 repeat;
    s32 count;
    float position[4];
    Matrix4 matrix;

    ownSide = &work->player;
    foeSide = &work->enemy;
    held = work->command.input[0].held;
    repeat = work->command.input[0].repeat;
    if (side != 0) {
        ownSide = &work->enemy;
        foeSide = &work->player;
        held = work->command.input[1].held;
        repeat = work->command.input[1].repeat;
    }
    if (x1_CardPlayCommandCheck(work->command.phase, work->commandQueue[0][0]) +
            x1_CardPlayCommandCheck(work->command.phase, work->commandQueue[1][0]) !=
        0) {
        x1_CardPlayCommandExecute(work->command.phase, work);
        return;
    }
    switch ((s16)work->command.phaseTimer) {
    case CGP_END_STEP_BEGIN:
        work->x1_cursor.selectionMode = 0;
        work->command.phaseTimer++;
        /* fall through */
    case CGP_END_STEP_DRAW:
        work->command.phaseTimer++;
        x1_CGPEndFaseSub(side, ownSide, foeSide, work);
        break;
    case CGP_END_STEP_HAND_CHECK:
        if (x1_CGPCheckTeMax(window, &ownSide->hand) == 0) {
            work->command.phaseTimer = CGP_END_STEP_NEXT_TURN;
            break;
        }
        if (side == 0 ? (work->flags & CGP_FLAG_SIDE0_AUTO) : (work->flags & CGP_FLAG_SIDE1_AUTO)) {
            x1_CardEnemyEnd(side, work);
            break;
        }
        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
        x1_CGPSetInterruptMess(work, CGP_MESS_HAND_FULL);
        x1_CGPRotStageSub(work, side);
        work->command.phaseTimer++;
        Now_23 = 0;
        Timer_24 = CGP_DISCARD_INPUT_DELAY;
        break;
    case CGP_END_STEP_SELECT:
        if (Timer_24 != 0) {
            Timer_24--;
            break;
        }
        {
            s32 flipped = side == 0 ? work->rotStageId != 0 : work->rotStageId == 0;

            x1_CGCPHandDispSub(&ownSide->hand, Now_23, flipped);
        }
        count = x1_CardPlayHandCnt(&ownSide->hand);
        if (repeat & PAD_RIGHT) {
            if (Now_23 < count - 1) {
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                Now_23++;
            }
        } else if (repeat & PAD_LEFT) {
            if (Now_23 > 0) {
                x1_xglSoundEffectNormalID(SE_CURSOR, 0);
                Now_23--;
            }
        }
        if (held & PAD_TRIANGLE) {
            position[0] = 0.0f;
            position[1] = CGP_DISCARD_PREVIEW_Y;
            position[2] = CGP_DISCARD_PREVIEW_Z;
            position[3] = 1.0f;
            x1_xglMatrixUnit(matrix);
            x1_xglMatrixTrans(matrix, matrix, position);
            x1_CardDisp(&matrix, ownSide->hand.cards[Now_23], 1, 5);
        }
        if (repeat & PAD_CIRCLE) {
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            work->command.phaseTimer++;
        }
        break;
    case CGP_END_STEP_CONFIRM: {
        s32 flipped = side == 0 ? work->rotStageId != 0 : work->rotStageId == 0;

        x1_CGPDispErrorMess2(side, CGP_ERR_DISCARD_CONFIRM);
        x1_CGCPHandDispSub(&ownSide->hand, Now_23, flipped);
        if (repeat & PAD_CIRCLE) {
            work->command.phaseTimer = CGP_END_STEP_HAND_CHECK;
            x1_CardPlayDesertCard(ownSide, Now_23);
            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
        } else if (repeat & PAD_CROSS) {
            work->command.phaseTimer = (s16)work->command.phaseTimer - 1;
            x1_xglSoundEffectNormalID(SE_CANCEL, 0);
        }
        break;
    }
    case CGP_END_STEP_NEXT_TURN: x1_CGPNextTurnSub(work); break;
    }
}

/*
 * Per-frame driver of the card game for the current command phase. Mode 0 draws the message
 * panel; the boards are drawn in the other mode. Returns the result of the phase handler.
 */
s32 x1_CardGameProc(s32 mode, CardListWindow *window, CardGameWork *work, s32 round) {
    CardEffectMatrix matrix;
    float offset[4];
    float vec[4];
    CGPBoardArea place;
    CardEffectMatrix cursorMatrix;
    s32 result;
    s32 side;
    u16 pressed;
    u16 cursorPressed;
    s32 faceUp;
    s32 i;
    u16 cpuTurn;
    u16 cpuFoe;

    result = 0;
    switch (work->command.phase) {
    case CARD_PHASE_DRAW:
    case CARD_PHASE_MOVE:
    case CARD_PHASE_EVENT:
    case CARD_PHASE_SET:
    case CARD_PHASE_BATTLE:
    case CARD_PHASE_ADJUST:
    case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
        side = 0;
        pressed = work->command.input[0].pressed;
        break;
    default:
        pressed = work->command.input[1].pressed;
        side = 1;
        break;
    }
    /* On a rotated stage the d-pad bits of both players' input words are flipped. */
    if (work->rotStageId != 0) {
        for (i = 0; i < 2; i++) {
            work->command.input[i].held = CGPPadFlip(work->command.input[i].held);
            work->command.input[i].pressed = CGPPadFlip(work->command.input[i].pressed);
            work->command.input[i].directions = CGPPadFlip(work->command.input[i].directions);
        }
    }
    /* Mode 0 draws the message panel, its interrupt message and the error message. */
    if (mode == 0) {
        offset[0] = 0.0f;
        offset[1] = 1.95f;
        offset[2] = 0.1f;
        offset[3] = 1.0f;
        vec[0] = 1.0f;
        vec[1] = 0.85f;
        vec[2] = 1.0f;
        vec[3] = 1.0f;
        x1_xglMatrixUnit(matrix.m);
        x1_xglMatrixTrans(matrix.m, matrix.m, offset);
        x1_xglMatrixScale(matrix.m, matrix.m, vec);
        x1_nmlModelSetPlace(&matrix.m);
        if (side == 0) {
            x1_nmlModelSetLight(&x1_Player1Color, &x1_asDir);
        } else {
            x1_nmlModelSetLight(&x1_Player2Color, &x1_asDir);
        }
        x1_nmlModelSetTexture(CGP_PANEL_TEXTURE);
        CGPEntryCard(CGP_GAME_MESS_MODEL);
        if (work->errorMessKind != 0) {
            u16 answer = work->command.input[0].pressed;

            if (work->errorMessSide != 0) {
                answer = work->command.input[1].pressed;
            }
            if (answer & CGP_PAD_FACE_BUTTONS) {
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                work->errorMessKind = 0;
                work->flags &= ~CGP_FLAG_ERROR_PLUS;
            }
        } else if (work->command.interruptMessId != 0) {
            if (work->command.interruptMessTimer != 0) {
                work->command.interruptMessTimer--;
            } else {
                work->command.interruptMessId = 0;
                work->command.interruptMessTimer = 0;
                work->interruptMess = 0;
            }
        } else {
            if ((u16)(work->command.flowRequest - CARD_FLOW_ENEMY_DECK_OUT) >
                CARD_FLOW_FINAL_ROUND - CARD_FLOW_ENEMY_DECK_OUT) {
                if (x1_CardPlayYamaCnt(&work->enemy) == 0) {
                    work->command.step = 0;
                    work->command.flowRequest = CARD_FLOW_ENEMY_DECK_OUT;
                } else if (x1_CardPlayYamaCnt(&work->player) == 0) {
                    work->command.step = 0;
                    work->command.flowRequest = CARD_FLOW_PLAYER_DECK_OUT;
                }
            }
            if (work->command.phase != CARD_PHASE_BATTLE &&
                work->command.phase != CARD_PHASE_BATTLE + CARD_PHASES_PER_SIDE) {
                place.area = CGP_AREA_PLAYER_BATTLE;
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    place.slot = i;
                    x1_CGPHPCheckSub(work->definitions, &work->player, &work->player.battle[i].battle, &place);
                }
                place.area = CGP_AREA_PLAYER_DISPOSAL;
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    place.slot = i;
                    x1_CGPHPCheckSub(work->definitions, &work->player, &work->player.disposal[i].battle, &place);
                }
                place.area = CGP_AREA_ENEMY_BATTLE;
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    place.slot = i;
                    x1_CGPHPCheckSub(work->definitions, &work->enemy, &work->enemy.battle[i].battle, &place);
                }
                place.area = CGP_AREA_ENEMY_DISPOSAL;
                for (i = 0; i < CARD_BOARD_SLOTS; i++) {
                    place.slot = i;
                    x1_CGPHPCheckSub(work->definitions, &work->enemy, &work->enemy.disposal[i].battle, &place);
                }
            }
            if (work->command.flowRequest != 0) {
                switch (work->command.flowRequest) {
                case CARD_FLOW_CONFIRM:
                    x1_CGPDispErrorMess(-1, 0);
                    if (pressed & PAD_CIRCLE) {
                        CardPlaySide *turnSide = &work->player;
                        s32 blocked;
                        s32 slot;

                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        switch (work->command.phase) {
                        case CARD_PHASE_MOVE + CARD_PHASES_PER_SIDE:
                            turnSide = &work->enemy;
                            /* fall through */
                        case CARD_PHASE_MOVE:
                            blocked = 0;
                            if (x1_CardPlayCntOpe(&work->player, CARD_ID_COMPULSORY_SORTIE) != 0 ||
                                x1_CardPlayCntOpe(&work->enemy, CARD_ID_COMPULSORY_SORTIE) != 0) {
                                if (x1_CardPlayBattleCnt(turnSide) < CARD_BOARD_SLOTS &&
                                    x1_CardPlayDisposeCnt(turnSide) > 0) {
                                    x1_CGPSetErrorMessPlus(1, work, CGP_ERR_CARDS_TO_PLAY, CARD_ID_COMPULSORY_SORTIE);
                                    x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                                    blocked = 1;
                                }
                            }
                            if (x1_CardPlayCntOpe(&work->player, CARD_ID_DSSS) != 0 ||
                                x1_CardPlayCntOpe(&work->enemy, CARD_ID_DSSS) != 0) {
                                if (x1_CardPlayBattleCnt(turnSide) < CARD_BOARD_SLOTS &&
                                    x1_CardPlayDisposeCnt(turnSide) > 0) {
                                    blocked = 0;
                                    for (slot = 0; slot < CARD_BOARD_SLOTS; slot++) {
                                        if (turnSide->disposal[slot].battle.layers[0].cardId >= 0 &&
                                            (work->definitions[turnSide->disposal[slot].battle.layers[0].cardId].flags &
                                             CARD_ATTR_GNOSIS)) {
                                            x1_CGPSetErrorMessPlus(1, work, CGP_ERR_CARDS_TO_PLAY, CARD_ID_DSSS);
                                            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                                            blocked = 1;
                                            break;
                                        }
                                    }
                                }
                            }
                            if (x1_CardPlayCntOpe(&work->player, CARD_ID_OVERRIDE_CODE) != 0 ||
                                x1_CardPlayCntOpe(&work->enemy, CARD_ID_OVERRIDE_CODE) != 0) {
                                if (x1_CardPlayBattleCnt(turnSide) < CARD_BOARD_SLOTS &&
                                    x1_CardPlayDisposeCnt(turnSide) > 0) {
                                    blocked = 0;
                                    for (slot = 0; slot < CARD_BOARD_SLOTS; slot++) {
                                        if (turnSide->disposal[slot].battle.layers[0].cardId >= 0 &&
                                            (work->definitions[turnSide->disposal[slot].battle.layers[0].cardId].flags &
                                             CARD_ATTR_REALIAN)) {
                                            x1_CGPSetErrorMessPlus(1, work, CGP_ERR_CARDS_TO_PLAY, CARD_ID_OVERRIDE_CODE);
                                            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                                            blocked = 1;
                                            break;
                                        }
                                    }
                                }
                            }
                            work->command.flowRequest = 0;
                            if (!blocked) {
                                x1_CGPNextTurnSub(work);
                            }
                            break;
                        case CARD_PHASE_BLOCK:
                            x1_CGPCommFaseEndSub(0, &work->player, work);
                            work->command.flowRequest = 0;
                            x1_CGPNextTurnSub(work);
                            break;
                        case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
                            x1_CGPCommFaseEndSub(1, &work->enemy, work);
                            work->command.flowRequest = 0;
                            x1_CGPNextTurnSub(work);
                            break;
                        default:
                            work->command.flowRequest = 0;
                            x1_CGPNextTurnSub(work);
                            break;
                        }
                    } else if (pressed & PAD_CROSS) {
                        work->command.flowRequest = 0;
                        x1_xglSoundEffectNormalID(SE_CANCEL, 0);
                    }
                    break;
                case CARD_FLOW_ENEMY_DECK_OUT:
                    if (work->fase == CARD_FASE_BATTLE_2P) {
                        x1_CaedGameWinMode(CARD_WIN_OUTCOME_ENEMY_DECK_OUT_FASE9, work, round);
                    } else {
                        x1_CaedGameWinMode(CARD_WIN_OUTCOME_ENEMY_DECK_OUT, work, round);
                    }
                    result = 1;
                    break;
                case CARD_FLOW_PLAYER_DECK_OUT:
                    if (work->fase == CARD_FASE_BATTLE_2P) {
                        x1_CaedGameWinMode(CARD_WIN_OUTCOME_PLAYER_DECK_OUT_FASE9, work, round);
                    } else {
                        x1_CaedGameWinMode(CARD_WIN_OUTCOME_PLAYER_DECK_OUT, work, round);
                    }
                    result = 2;
                    break;
                case CARD_FLOW_FINAL_ROUND: x1_CaedGameWinMode(CARD_WIN_OUTCOME_FINAL_ROUND, work, round); break;
                case CARD_FLOW_START_MENU: {
                    s32 exitResult = x1_NewCMPGameModeExit(work->menuPlayer, work, round);

                    if (exitResult < 0) {
                        work->command.flowRequest = 0;
                    } else if (exitResult != 0) {
                        if (x1_CGPChkFaseLock(work)) {
                            work->command.flowRequest = CARD_FLOW_CONFIRM;
                            x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                        } else {
                            x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                        }
                    }
                    break;
                }
                }
            } else {
                if (pressed & CGP_PAD_SQUARE) {
                    if (x1_CGPChkFaseLock(work)) {
                        work->command.flowRequest = CARD_FLOW_CONFIRM;
                        x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                    } else {
                        x1_xglSoundEffectNormalID(SE_BUZZER, 0);
                    }
                }
                if (work->command.input[0].pressed & CGP_PAD_START) {
                    work->command.flowRequest = CARD_FLOW_START_MENU;
                    work->menuPlayer = 0;
                    work->command.exitMenuSub = -1;
                    work->command.exitMenuItem = 0;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                } else if (work->command.input[1].pressed & CGP_PAD_START) {
                    work->command.flowRequest = CARD_FLOW_START_MENU;
                    work->menuPlayer = 1;
                    work->command.exitMenuSub = -1;
                    work->command.exitMenuItem = 0;
                    x1_xglSoundEffectNormalID(SE_DECIDE, 0);
                }
                if (work->fadeOutFlag != 0) {
                    work->fadeOutFlag = 0;
                    x1_CGPNextTurnSub(work);
                } else {
                    switch (work->command.phase) {
                    case CARD_PHASE_DRAW: x1_CGPDrawFaseProc(0, work, &work->player, &work->enemy); break;
                    case CARD_PHASE_MOVE:
                        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
                            x1_CardEnemyMove(0, work);
                        } else {
                            x1_CGPMoveFaseProc(0, work, &work->player);
                        }
                        break;
                    case CARD_PHASE_SET:
                        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
                            x1_CardEnemySet(0, work);
                        } else {
                            x1_CGPSetFaseProc(0, work, &work->player);
                        }
                        break;
                    case CARD_PHASE_BLOCK:
                        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
                            cpuFoe = 1;
                        } else {
                            cpuFoe = 0;
                        }
                        if (work->flags & CGP_FLAG_SIDE1_AUTO) {
                            cpuTurn = 1;
                        } else {
                            cpuTurn = 0;
                        }
                        x1_CGPCommFaseSub(1, work, cpuTurn, cpuFoe);
                        break;
                    case CARD_PHASE_BATTLE: x1_CGPBattleFaseProc(0, work); break;
                    case CARD_PHASE_ADJUST: x1_CGPEndFaseProc(0, work, window); break;
                    case CARD_PHASE_DRAW + CARD_PHASES_PER_SIDE:
                        x1_CGPDrawFaseProc(1, work, &work->enemy, &work->player);
                        break;
                    case CARD_PHASE_MOVE + CARD_PHASES_PER_SIDE:
                        if (work->flags & CGP_FLAG_SIDE1_AUTO) {
                            x1_CardEnemyMove(1, work);
                        } else {
                            x1_CGPMoveFaseProc(1, work, &work->enemy);
                        }
                        break;
                    case CARD_PHASE_SET + CARD_PHASES_PER_SIDE:
                        if (work->flags & CGP_FLAG_SIDE1_AUTO) {
                            x1_CardEnemySet(1, work);
                        } else {
                            x1_CGPSetFaseProc(1, work, &work->enemy);
                        }
                        break;
                    case CARD_PHASE_EVENT + CARD_PHASES_PER_SIDE:
                        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
                            cpuFoe = 1;
                        } else {
                            cpuFoe = 0;
                        }
                        if (work->flags & CGP_FLAG_SIDE1_AUTO) {
                            cpuTurn = 1;
                        } else {
                            cpuTurn = 0;
                        }
                        x1_CGPCommFaseSub(1, work, cpuTurn, cpuFoe);
                        break;
                    case CARD_PHASE_EVENT:
                    case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
                        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
                            cpuTurn = 1;
                        } else {
                            cpuTurn = 0;
                        }
                        if (work->flags & CGP_FLAG_SIDE1_AUTO) {
                            cpuFoe = 1;
                        } else {
                            cpuFoe = 0;
                        }
                        x1_CGPCommFaseSub(0, work, cpuTurn, cpuFoe);
                        break;
                    case CARD_PHASE_BATTLE + CARD_PHASES_PER_SIDE: x1_CGPBattleFaseProc(1, work); break;
                    case CARD_PHASE_ADJUST + CARD_PHASES_PER_SIDE: x1_CGPEndFaseProc(1, work, window); break;
                    }
                }
            }
        }
    }
    x1_xglMatrixUnit(matrix.m);
    switch (work->command.phase) {
    case CARD_PHASE_DRAW:
    case CARD_PHASE_MOVE:
    case CARD_PHASE_EVENT:
    case CARD_PHASE_SET:
    case CARD_PHASE_BATTLE:
    case CARD_PHASE_ADJUST:
    case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE: cursorPressed = work->command.input[0].pressed; break;
    default: cursorPressed = work->command.input[1].pressed; break;
    }
    if (work->rotStageFlag != 0) {
        float dy = -2.0f;
        float dx = -0.09f;

        work->rotStageFlag--;
        if (work->rotStageActive == 0) {
            dy = 2.0f;
            dx = 0.09f;
        }
        work->rotStageVector[1] += dy;
        work->rotStageVector[0] += dx;
    }
    if (work->rotStageCooldown == 0) {
        if (cursorPressed & CGP_PAD_ROTATE_STAGE) {
            if (work->command.phase == CARD_PHASE_BATTLE ||
                work->command.phase == CARD_PHASE_BATTLE + CARD_PHASES_PER_SIDE) {
                x1_xglSoundEffectNormalID(SE_BUZZER, 0);
            } else {
                work->rotStageCooldown = CGP_ROT_STAGE_COOLDOWN;
                work->rotStageId = (work->rotStageId + 1) & 1;
                x1_xglSoundEffectNormalID(SE_DECIDE, 0);
            }
        }
    } else {
        work->rotStageCooldown--;
        work->rotStageVector[2] += -9.0f;
    }
    vec[0] = vec[1] = 0.0f;
    vec[2] = work->rotStageVector[0];
    if (!(work->flags & CGP_FLAG_ERROR_PLUS) && work->command.commandIndex == 0) {
        vec[2] = work->rotStageVector[0] - work->command.slideOffset;
    }
    vec[3] = 1.0f;
    x1_xglMatrixTrans(matrix.m, matrix.m, vec);
    x1_xglMatrixRotX(matrix.m, matrix.m, work->rotStageVector[1] / 180.0f * PI_F);
    x1_xglMatrixRotZ(matrix.m, matrix.m, work->rotStageVector[2] / 180.0f * PI_F);
    memcpy(work->models[4].matrix, matrix.m, sizeof(matrix.m));
    memcpy(work->models[5].matrix, matrix.m, sizeof(matrix.m));
    x1_xglMatrixRotZ(work->models[15].matrix, matrix.m, -work->rotStageVector[2] / 180.0f * PI_F);
    cursorMatrix = matrix;
    faceUp = 0;
    if (!(work->flags & CGP_FLAG_HIDE_HANDS)) {
        if (work->flags & CGP_FLAG_SIDE0_AUTO) {
            faceUp = 1;
        } else {
            switch (work->command.phase) {
            case CARD_PHASE_BLOCK:
            case CARD_PHASE_DRAW + CARD_PHASES_PER_SIDE:
            case CARD_PHASE_MOVE + CARD_PHASES_PER_SIDE:
            case CARD_PHASE_EVENT + CARD_PHASES_PER_SIDE:
            case CARD_PHASE_SET + CARD_PHASES_PER_SIDE:
            case CARD_PHASE_BATTLE + CARD_PHASES_PER_SIDE:
            case CARD_PHASE_ADJUST + CARD_PHASES_PER_SIDE: faceUp = 1; break;
            case CARD_PHASE_EVENT:
            case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE:
                if ((s16)work->command.phaseTimer >= 10) {
                    faceUp = 1;
                }
                break;
            }
        }
    }
    if (x1_CardPlayCntOpe(&work->player, CARD_ID_ANALYZE) != 0 || x1_CardPlayCntOpe(&work->enemy, CARD_ID_ANALYZE) != 0) {
        faceUp = 0;
    }
    x1_CardPlayDispHand(0, faceUp, &work->player, matrix.m);
    x1_CardPlayDispBattle(0, work, &work->player, matrix.m);
    x1_CardPlayDispDispose(0, &work->player, matrix.m);
    x1_CardPlayDispOperation(0, &work->player, matrix.m);
    x1_CardPlayDispYama(0, &work->player, matrix.m);
    x1_CardPlayDispSute(0, &work->player, matrix.m);
    x1_CardPlayDispJunk(0, &work->player, matrix.m);
    x1_CardDispEffect(0, work, &matrix);
    x1_xglMatrixRotZ(matrix.m, matrix.m, PI_F);
    memcpy(work->models[6].matrix, matrix.m, sizeof(matrix.m));
    memcpy(work->models[7].matrix, matrix.m, sizeof(matrix.m));
    faceUp = 0;
    if (!(work->flags & CGP_FLAG_HIDE_HANDS)) {
        if (work->flags & CGP_FLAG_SIDE1_AUTO) {
            faceUp = 1;
        } else {
            switch (work->command.phase) {
            case CARD_PHASE_DRAW:
            case CARD_PHASE_MOVE:
            case CARD_PHASE_EVENT:
            case CARD_PHASE_SET:
            case CARD_PHASE_BATTLE:
            case CARD_PHASE_ADJUST:
            case CARD_PHASE_BLOCK + CARD_PHASES_PER_SIDE: faceUp = 1; break;
            case CARD_PHASE_BLOCK:
            case CARD_PHASE_EVENT + CARD_PHASES_PER_SIDE:
                if ((s16)work->command.phaseTimer >= 10) {
                    faceUp = 1;
                }
                break;
            }
        }
    }
    if (x1_CardPlayCntOpe(&work->player, CARD_ID_ANALYZE) != 0 || x1_CardPlayCntOpe(&work->enemy, CARD_ID_ANALYZE) != 0) {
        faceUp = 0;
    }
    x1_CardPlayDispHand(1, faceUp, &work->enemy, matrix.m);
    x1_CardPlayDispBattle(1, work, &work->enemy, matrix.m);
    x1_CardPlayDispDispose(1, &work->enemy, matrix.m);
    x1_CardPlayDispOperation(1, &work->enemy, matrix.m);
    x1_CardPlayDispYama(1, &work->enemy, matrix.m);
    x1_CardPlayDispSute(1, &work->enemy, matrix.m);
    x1_CardPlayDispJunk(1, &work->enemy, matrix.m);
    x1_CardDispEffect(1, work, &matrix);
    x1_CardPlayDispCursor(mode, work, cursorMatrix.m);
    x1_CardPlayDispInfo(work);
    return result;
}

char x1_PermMess000Txt[8] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS000_TXT);

char x1_PermMess001Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS001_TXT);

char x1_PermMess002Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS002_TXT);

char x1_PermMess003Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS003_TXT);

char x1_PermMess004Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS004_TXT);

char x1_PermMess005Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS005_TXT);

char x1_PermMess006Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS006_TXT);

char x1_PermMess007Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS007_TXT);

char x1_PermMess008Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS008_TXT);

char x1_PermMess009Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS009_TXT);

char x1_PermMess010Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS010_TXT);

char x1_PermMess011Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS011_TXT);

char x1_PermMess012Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS012_TXT);

char x1_PermMess013Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS013_TXT);

char x1_PermMess014Txt[64] = X1_TEXT_ARRAY(X1_TEXT_OV10_PERM_MESS014_TXT);

static char OLMess0000Txt[8] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0000_TXT);

static char OLMess0010Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0010_TXT);

static char OLMess0011Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0011_TXT);

static char OLMess0020Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0020_TXT);

static char OLMess0030Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0030_TXT);

static char OLMess0040Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0040_TXT);

static char OLMess0041Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0041_TXT);

static char OLMess0042Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0042_TXT);

static char OLMess0050Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0050_TXT);

static char OLMess0060Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0060_TXT);

static char OLMess0061Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0061_TXT);

static char OLMess0070Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0070_TXT);

static char OLMess0080Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0080_TXT);

static char OLMess0090Txt[56] = X1_TEXT_ARRAY(X1_TEXT_OV10_CGP_OL_MESS0090_TXT);

char x1_EMTitle00Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE00_TXT);

char x1_EMTitle01Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE01_TXT);

char x1_EMTitle02Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE02_TXT);

char x1_EMTitle03Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE03_TXT);

char x1_EMTitle04Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE04_TXT);

char x1_EMTitle90Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE90_TXT);

char x1_EMTitle91Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE91_TXT);

char x1_EMTitle92Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE92_TXT);

char x1_EMTitle93Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE93_TXT);

char x1_EMTitle94Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE94_TXT);

char x1_EMTitle95Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE95_TXT);

char x1_EMTitle99Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_TITLE99_TXT);

char x1_EMMess000Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS000_TXT);

char x1_EMMess001Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS001_TXT);

char x1_EMMess002Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS002_TXT);

char x1_EMMess003Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS003_TXT);

char x1_EMMess010Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS010_TXT);

char x1_EMMess011Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS011_TXT);

char x1_EMMess012Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS012_TXT);

char x1_EMMess013Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS013_TXT);

char x1_EMMess014Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS014_TXT);

char x1_EMMess015Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS015_TXT);

char x1_EMMess016Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS016_TXT);

char x1_EMMess017Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS017_TXT);

char x1_EMMess018Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS018_TXT);

char x1_EMMess019Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS019_TXT);

char x1_EMMess020Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS020_TXT);

char x1_EMMess022Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS022_TXT);

char x1_EMMess030Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS030_TXT);

char x1_EMMess031Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS031_TXT);

char x1_EMMess040Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS040_TXT);

char x1_EMMess041Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS041_TXT);

char x1_EMMess050Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS050_TXT);

char x1_EMMess051Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS051_TXT);

char x1_EMMess052Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS052_TXT);

char x1_EMMess053Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS053_TXT);

char x1_EMMess054Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS054_TXT);

char x1_EMMess055Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS055_TXT);

char x1_EMMess056Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS056_TXT);

char x1_EMMess057Txt[8] = "";

char x1_EMMess060Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS060_TXT);

char x1_EMMess061Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS061_TXT);

char x1_EMMess062Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS062_TXT);

char x1_EMMess063Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS063_TXT);

char x1_EMMess070Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS070_TXT);

char x1_EMMess071Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS071_TXT);

char x1_EMMess072Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS072_TXT);

char x1_EMMess073Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS073_TXT);

char x1_EMMess074Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS074_TXT);

char x1_EMMess075Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS075_TXT);

char x1_EMMess076Txt[8] = "";

char x1_EMMess077Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS077_TXT);

char x1_EMMess078Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS078_TXT);

char x1_EMMess080Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS080_TXT);

char x1_EMMess081Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS081_TXT);

char x1_EMMess082Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS082_TXT);

char x1_EMMess083Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS083_TXT);

char x1_EMMess084Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS084_TXT);

char x1_EMMess090Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS090_TXT);

char x1_EMMess091Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS091_TXT);

char x1_EMMess092Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS092_TXT);

char x1_EMMess093Txt[32] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS093_TXT);

char x1_EMMess094Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS094_TXT);

char x1_EMMess100Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS100_TXT);

char x1_EMMess101Txt[8] = "";

char x1_EMMess102Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS102_TXT);

char x1_EMMess103Txt[8] = "";

char x1_EMMess110Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS110_TXT);

char x1_EMMess111Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS111_TXT);

char x1_EMMess900Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS900_TXT);

char x1_EMMess901Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS901_TXT);

char x1_EMMess902Txt[40] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS902_TXT);

char x1_EMMess903Txt[48] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS903_TXT);

char x1_EMMess910Txt[24] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS910_TXT);

char x1_EMMess990Txt[16] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS990_TXT);

char x1_EMMess991Txt[16] = X1_TEXT_ARRAY(X1_TEXT_OV10_EM_MESS991_TXT);

char *x1_ErrorMessTbl[39][5] = {{x1_EMTitle90Txt, x1_EMMess900Txt, 0, 0, x1_EMMess901Txt},
                             {x1_EMTitle01Txt, x1_EMMess018Txt, x1_EMMess019Txt, 0, x1_EMMess902Txt},
                             {x1_EMTitle04Txt, x1_EMMess040Txt, x1_EMMess041Txt, 0, 0},
                             {x1_EMTitle04Txt, x1_EMMess040Txt, x1_EMMess041Txt, 0, 0},
                             {x1_EMTitle04Txt, x1_EMMess040Txt, x1_EMMess041Txt, 0, 0},
                             {x1_EMTitle01Txt, x1_EMMess060Txt, x1_EMMess061Txt, 0, 0},
                             {x1_EMTitle90Txt, x1_EMMess020Txt, 0, 0, x1_EMMess902Txt},
                             {x1_EMTitle01Txt, 0, 0, 0, 0},
                             {x1_EMTitle01Txt, 0, 0, 0, 0},
                             {x1_EMTitle01Txt, x1_EMMess062Txt, x1_EMMess063Txt, 0, x1_EMMess902Txt},
                             {x1_EMTitle01Txt, x1_EMMess014Txt, x1_EMMess015Txt, x1_EMMess016Txt, x1_EMMess017Txt},
                             {x1_EMTitle00Txt, x1_EMMess000Txt, x1_EMMess001Txt, 0, 0},
                             {x1_EMTitle01Txt, x1_EMMess010Txt, x1_EMMess011Txt, x1_EMMess012Txt, x1_EMMess013Txt},
                             {x1_EMTitle03Txt, x1_EMMess020Txt, 0, 0, 0},
                             {x1_EMTitle02Txt, x1_EMMess030Txt, x1_EMMess031Txt, 0, 0},
                             {x1_EMTitle02Txt, x1_EMMess050Txt, x1_EMMess051Txt, 0, 0},
                             {x1_EMTitle01Txt, x1_EMMess020Txt, 0, 0, 0},
                             {x1_EMTitle03Txt, x1_EMMess052Txt, x1_EMMess051Txt, 0, 0},
                             {x1_EMTitle03Txt, x1_EMMess000Txt, x1_EMMess001Txt, 0, 0},
                             {x1_EMTitle03Txt, x1_EMMess053Txt, x1_EMMess054Txt, x1_EMMess057Txt, 0},
                             {x1_EMTitle90Txt, x1_EMMess055Txt, x1_EMMess056Txt, 0, 0},
                             {x1_EMTitle90Txt, x1_EMMess910Txt, 0, 0, x1_EMMess902Txt},
                             {x1_EMTitle91Txt, x1_EMMess070Txt, x1_EMMess071Txt, 0, x1_EMMess901Txt},
                             {x1_EMTitle92Txt, x1_EMMess072Txt, x1_EMMess076Txt, 0, x1_EMMess901Txt},
                             {x1_EMTitle93Txt, x1_EMMess073Txt, 0, 0, x1_EMMess901Txt},
                             {x1_EMTitle93Txt, x1_EMMess074Txt, 0, 0, x1_EMMess901Txt},
                             {x1_EMTitle93Txt, x1_EMMess075Txt, x1_EMMess076Txt, 0, x1_EMMess901Txt},
                             {x1_EMTitle93Txt, x1_EMMess075Txt, x1_EMMess076Txt, 0, x1_EMMess901Txt},
                             {x1_EMTitle91Txt, x1_EMMess080Txt, x1_EMMess081Txt, x1_EMMess101Txt, x1_EMMess902Txt},
                             {x1_EMTitle91Txt, x1_EMMess082Txt, x1_EMMess083Txt, x1_EMMess084Txt, x1_EMMess902Txt},
                             {x1_EMTitle90Txt, x1_EMMess077Txt, x1_EMMess078Txt, x1_EMMess910Txt, x1_EMMess902Txt},
                             {x1_EMTitle99Txt, x1_EMMess990Txt, 0, 0, 0},
                             {x1_EMTitle99Txt, x1_EMMess991Txt, 0, 0, 0},
                             {x1_EMTitle94Txt, x1_EMMess090Txt, x1_EMMess091Txt, x1_EMMess094Txt, x1_EMMess903Txt},
                             {x1_EMTitle94Txt, x1_EMMess090Txt, x1_EMMess092Txt, x1_EMMess094Txt, x1_EMMess903Txt},
                             {x1_EMTitle94Txt, x1_EMMess090Txt, x1_EMMess093Txt, x1_EMMess094Txt, x1_EMMess903Txt},
                             {x1_EMTitle92Txt, x1_EMMess100Txt, x1_EMMess101Txt, 0, x1_EMMess902Txt},
                             {x1_EMTitle95Txt, x1_EMMess102Txt, x1_EMMess103Txt, 0, x1_EMMess902Txt},
                             {x1_EMTitle04Txt, x1_EMMess110Txt, x1_EMMess111Txt, 0, x1_EMMess902Txt}};

u8 x1_HelpPageList[14] = {CARD_HELP_PAGE_DRAW_PHASE,     CARD_HELP_PAGE_MOVE_PHASE,  CARD_HELP_PAGE_EVENT_PHASE_A,
                       CARD_HELP_PAGE_SET_PHASE_A,    CARD_HELP_PAGE_BLOCK_PHASE, CARD_HELP_PAGE_BATTLE_PHASE_A,
                       CARD_HELP_PAGE_ADJUST_PHASE,   CARD_HELP_PAGE_DRAW_PHASE,  CARD_HELP_PAGE_MOVE_PHASE,
                       CARD_HELP_PAGE_EVENT_PHASE_A,  CARD_HELP_PAGE_SET_PHASE_A, CARD_HELP_PAGE_BLOCK_PHASE,
                       CARD_HELP_PAGE_BATTLE_PHASE_A, CARD_HELP_PAGE_ADJUST_PHASE};

float *x1_CursorTbl[32] = {x1_OperationPos2P[3], x1_BattlePos2P[3],   x1_BattlePos2P[2],    x1_DisposePos2P[3],   x1_OperationPos2P[2],
                        x1_BattlePos2P[3],    x1_BattlePos2P[2],   x1_DisposePos2P[2],   x1_OperationPos2P[1], x1_BattlePos2P[1],
                        x1_BattlePos2P[0],    x1_DisposePos2P[1],  x1_OperationPos2P[0], x1_BattlePos2P[1],    x1_BattlePos2P[0],
                        x1_DisposePos2P[0],   x1_DisposePos1P[0],  x1_BattlePos1P[0],    x1_BattlePos1P[1],    x1_OperationPos1P[0],
                        x1_DisposePos1P[1],   x1_BattlePos1P[0],   x1_BattlePos1P[1],    x1_OperationPos1P[1], x1_DisposePos1P[2],
                        x1_BattlePos1P[2],    x1_BattlePos1P[3],   x1_OperationPos1P[2], x1_DisposePos1P[3],   x1_BattlePos1P[2],
                        x1_BattlePos1P[3],    x1_OperationPos1P[3]};

unsigned char x1_DeckData0[40] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene0[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData1[40] = {0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x01, 0x01, 0x01,
                               0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene1[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData2[40] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene2[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData3[40] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x03, 0x03, 0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene3[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData4[40] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
                               0x01, 0x01, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene4[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData5[40] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
                               0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
                               0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene5[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData6[40] = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02,
                               0x02, 0x02, 0x03, 0x03, 0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene6[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData7[40] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene7[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData8[40] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene8[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char x1_DeckData9[40] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                               0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

unsigned char x1_DeckGene9[6] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x02};

unsigned char *x1_EnemyDebugDeckLst[10] = {x1_SampleDeck0, x1_SampleDeck1, x1_SampleDeck2, x1_SampleDeck3, x1_SampleDeck4,
                                        x1_SampleDeck5, x1_SampleDeck6, x1_SampleDeck7, x1_SampleDeck8, x1_SampleDeck9};

static s32 cnt_0;

static u8 timer_1;

static u8 change_2;

static s8 cardno_3;

static s16 no_4;

static CardCursorPosition mas_5;

static CardCursorPosition mas_6;

static s32 OfferingCnt_7;

static CardCursorPosition mas_15;

static s16 no_16;

static s16 p1no_17;

static s16 p2no_18;

static s32 i_19;

static s32 j_20;

static u8 timer_21;

static u8 firstattack_22;

static s32 Now_23;

static s32 Timer_24;

/* TEXT: cells of the tables of this file that x1_text_mount fills. */
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_ARRAY_CELL(x1_PermMess000Txt, X1_TEXT_OV10_PERM_MESS000_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess001Txt, X1_TEXT_OV10_PERM_MESS001_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess002Txt, X1_TEXT_OV10_PERM_MESS002_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess003Txt, X1_TEXT_OV10_PERM_MESS003_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess004Txt, X1_TEXT_OV10_PERM_MESS004_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess005Txt, X1_TEXT_OV10_PERM_MESS005_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess006Txt, X1_TEXT_OV10_PERM_MESS006_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess007Txt, X1_TEXT_OV10_PERM_MESS007_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess008Txt, X1_TEXT_OV10_PERM_MESS008_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess009Txt, X1_TEXT_OV10_PERM_MESS009_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess010Txt, X1_TEXT_OV10_PERM_MESS010_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess011Txt, X1_TEXT_OV10_PERM_MESS011_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess012Txt, X1_TEXT_OV10_PERM_MESS012_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess013Txt, X1_TEXT_OV10_PERM_MESS013_TXT),
    X1_TEXT_ARRAY_CELL(x1_PermMess014Txt, X1_TEXT_OV10_PERM_MESS014_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0000Txt, X1_TEXT_OV10_CGP_OL_MESS0000_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0010Txt, X1_TEXT_OV10_CGP_OL_MESS0010_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0011Txt, X1_TEXT_OV10_CGP_OL_MESS0011_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0020Txt, X1_TEXT_OV10_CGP_OL_MESS0020_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0030Txt, X1_TEXT_OV10_CGP_OL_MESS0030_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0040Txt, X1_TEXT_OV10_CGP_OL_MESS0040_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0041Txt, X1_TEXT_OV10_CGP_OL_MESS0041_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0042Txt, X1_TEXT_OV10_CGP_OL_MESS0042_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0050Txt, X1_TEXT_OV10_CGP_OL_MESS0050_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0060Txt, X1_TEXT_OV10_CGP_OL_MESS0060_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0061Txt, X1_TEXT_OV10_CGP_OL_MESS0061_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0070Txt, X1_TEXT_OV10_CGP_OL_MESS0070_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0080Txt, X1_TEXT_OV10_CGP_OL_MESS0080_TXT),
    X1_TEXT_ARRAY_CELL(OLMess0090Txt, X1_TEXT_OV10_CGP_OL_MESS0090_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle00Txt, X1_TEXT_OV10_EM_TITLE00_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle01Txt, X1_TEXT_OV10_EM_TITLE01_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle02Txt, X1_TEXT_OV10_EM_TITLE02_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle03Txt, X1_TEXT_OV10_EM_TITLE03_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle04Txt, X1_TEXT_OV10_EM_TITLE04_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle90Txt, X1_TEXT_OV10_EM_TITLE90_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle91Txt, X1_TEXT_OV10_EM_TITLE91_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle92Txt, X1_TEXT_OV10_EM_TITLE92_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle93Txt, X1_TEXT_OV10_EM_TITLE93_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle94Txt, X1_TEXT_OV10_EM_TITLE94_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle95Txt, X1_TEXT_OV10_EM_TITLE95_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMTitle99Txt, X1_TEXT_OV10_EM_TITLE99_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess000Txt, X1_TEXT_OV10_EM_MESS000_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess001Txt, X1_TEXT_OV10_EM_MESS001_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess002Txt, X1_TEXT_OV10_EM_MESS002_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess003Txt, X1_TEXT_OV10_EM_MESS003_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess010Txt, X1_TEXT_OV10_EM_MESS010_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess011Txt, X1_TEXT_OV10_EM_MESS011_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess012Txt, X1_TEXT_OV10_EM_MESS012_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess013Txt, X1_TEXT_OV10_EM_MESS013_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess014Txt, X1_TEXT_OV10_EM_MESS014_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess015Txt, X1_TEXT_OV10_EM_MESS015_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess016Txt, X1_TEXT_OV10_EM_MESS016_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess017Txt, X1_TEXT_OV10_EM_MESS017_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess018Txt, X1_TEXT_OV10_EM_MESS018_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess019Txt, X1_TEXT_OV10_EM_MESS019_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess020Txt, X1_TEXT_OV10_EM_MESS020_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess022Txt, X1_TEXT_OV10_EM_MESS022_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess030Txt, X1_TEXT_OV10_EM_MESS030_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess031Txt, X1_TEXT_OV10_EM_MESS031_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess040Txt, X1_TEXT_OV10_EM_MESS040_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess041Txt, X1_TEXT_OV10_EM_MESS041_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess050Txt, X1_TEXT_OV10_EM_MESS050_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess051Txt, X1_TEXT_OV10_EM_MESS051_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess052Txt, X1_TEXT_OV10_EM_MESS052_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess053Txt, X1_TEXT_OV10_EM_MESS053_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess054Txt, X1_TEXT_OV10_EM_MESS054_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess055Txt, X1_TEXT_OV10_EM_MESS055_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess056Txt, X1_TEXT_OV10_EM_MESS056_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess060Txt, X1_TEXT_OV10_EM_MESS060_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess061Txt, X1_TEXT_OV10_EM_MESS061_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess062Txt, X1_TEXT_OV10_EM_MESS062_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess063Txt, X1_TEXT_OV10_EM_MESS063_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess070Txt, X1_TEXT_OV10_EM_MESS070_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess071Txt, X1_TEXT_OV10_EM_MESS071_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess072Txt, X1_TEXT_OV10_EM_MESS072_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess073Txt, X1_TEXT_OV10_EM_MESS073_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess074Txt, X1_TEXT_OV10_EM_MESS074_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess075Txt, X1_TEXT_OV10_EM_MESS075_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess077Txt, X1_TEXT_OV10_EM_MESS077_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess078Txt, X1_TEXT_OV10_EM_MESS078_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess080Txt, X1_TEXT_OV10_EM_MESS080_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess081Txt, X1_TEXT_OV10_EM_MESS081_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess082Txt, X1_TEXT_OV10_EM_MESS082_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess083Txt, X1_TEXT_OV10_EM_MESS083_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess084Txt, X1_TEXT_OV10_EM_MESS084_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess090Txt, X1_TEXT_OV10_EM_MESS090_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess091Txt, X1_TEXT_OV10_EM_MESS091_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess092Txt, X1_TEXT_OV10_EM_MESS092_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess093Txt, X1_TEXT_OV10_EM_MESS093_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess094Txt, X1_TEXT_OV10_EM_MESS094_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess100Txt, X1_TEXT_OV10_EM_MESS100_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess102Txt, X1_TEXT_OV10_EM_MESS102_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess110Txt, X1_TEXT_OV10_EM_MESS110_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess111Txt, X1_TEXT_OV10_EM_MESS111_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess900Txt, X1_TEXT_OV10_EM_MESS900_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess901Txt, X1_TEXT_OV10_EM_MESS901_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess902Txt, X1_TEXT_OV10_EM_MESS902_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess903Txt, X1_TEXT_OV10_EM_MESS903_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess910Txt, X1_TEXT_OV10_EM_MESS910_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess990Txt, X1_TEXT_OV10_EM_MESS990_TXT),
    X1_TEXT_ARRAY_CELL(x1_EMMess991Txt, X1_TEXT_OV10_EM_MESS991_TXT),
};
X1_TEXT_CELLS(x1_text_cells)
