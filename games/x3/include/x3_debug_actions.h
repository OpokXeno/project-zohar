/* The tester actions of Episode III's debug overlay (zohar/zdbg_content.h) that change the play's records, and the
 * field gate they run at.
 *
 * Every action that touches the game's records runs at the field gate: one place in the field's step
 * (gameMainPlayStep, after its checks of an abort and of a scripted battle and before its checks of the place's load
 * and of the player), while the player is in control. The gate's conditions are the ones of the automatic save
 * (x3_autosave_wait_reason): a field place, no change of place or battle on the way, no menu, no fade, the player
 * unit in the hands of the pad. The program's turn, which runs between two frames, runs the actions that touch no
 * game record (ZDBG_AT_ANY_FRAME).
 *
 *   travel       placeChangeRequest, the place change of the scripts' jump natives and of the exits: the place and
 *                its entry marker, the field leaves at once
 *   travel_back  the place the last travel left, at the spot the player stood (placeChangeToPosition, the change of
 *                place by a position that the save's placement uses)
 *   map          the place that runs loads again with another map model in place of the one its list names
 *   minigame     place 5010 (HaKox), returning to the place and spot the player left when the minigame ends
 *   flag         the script flags of the save image: the bit area (the natives getFlag and setFlag), the flag bytes
 *                (the same natives with the index bit 0x1000), the beaten-enemy bits of the two halves of the word
 *                table and the treasure bits (bitmapSecondSetBit)
 *   story        the scenario number (storyProgressSet, the natives getSceneFlag and setSceneFlag)
 *   flags_copy   a copy of every flag area and the scenario number, kept and put back
 *   money        itemCountSet of the money category, as the debug menu's GOLD row writes it
 *   item         itemCountSet of an inventory category, the call of the shops and the rewards
 *   recover      battleEntriesResetToMax, the heal of a save point
 *   debug_text   the font's debug print of the debug option (x3_debug_tools.h), between two frames */
#ifndef X3_DEBUG_ACTIONS_H
#define X3_DEBUG_ACTIONS_H

#include "zohar/zdbg.h"

/* Declares the actions. */
void x3_debug_actions_register(void);

/* The field gate: runs the game's own debug chords of the debug option and the queued actions of
 * ZDBG_AT_GAME_GATE when the field takes them. A single call, made by the field's step. Returns 1 when an action
 * changed the field's course (a travel, a battle, a screen): the step returns at once, as it does after its own
 * requests. */
int x3_debug_gate(void);
/* A zstr key of why the field takes no request now, or null when it does. */
const char *x3_debug_gate_wait_reason(void);
/* The condition of an action that runs at the gate (the unavailable callback), and the claim of the frame by an
 * action that changes the field's course. */
const char *x3_debug_action_at_gate(void *user);
void x3_debug_action_take_frame(void);
/* The state of the gate as the first line of a panel that changes the game. */
void x3_debug_gate_line(void);

/* The place the last travel left and the entry marker it had been entered by (-1 for a stored position). Returns 0
 * when no travel has left a place yet. */
int x3_debug_travel_origin(int *place, int *entry);
/* Whether a copy of the flags is kept (x3.flags_copy keep=1), for the panels' Restore button. */
int x3_debug_flags_copy_kept(void);
/* Called by the load of a place right after its resource list is committed (gameWaitSceneLoad): the map key that
 * x3.map asked for, once, in place of key, the map the list names; key itself when none is asked for. */
int x3_debug_map_swap(int key);
/* Called by the script native minigame right after x3_minigameRun returns: when x3.minigame started it, returns
 * to the place the player left (or prevents 5010.sb's jump from overriding a soft-reset abort). Returns 1 when a
 * return was armed, 0 otherwise. */
int x3_debug_minigame_return(void);

/* The kinds of the flag action, as its choices name them. */
typedef enum X3DebugFlagKind {
    X3_DEBUG_FLAG_BIT,      /* the bit area, 1024 bits */
    X3_DEBUG_FLAG_BYTE,     /* the flag bytes, 32 bytes */
    X3_DEBUG_FLAG_ENEMY,    /* the beaten-enemy bits, first half of the word table, 2048 bits */
    X3_DEBUG_FLAG_ENEMY2,   /* the second half, 2048 bits */
    X3_DEBUG_FLAG_TREASURE, /* the treasure bits, 1024 bits */
    X3_DEBUG_FLAG_KINDS
} X3DebugFlagKind;
/* The name of a kind and how many flags it has. */
const char *x3_debug_flag_kind_name(int kind);
int x3_debug_flag_count(int kind);
/* A flag of a kind as the game reads it: 0 or 1 for a bit, 0 to 255 for a byte. */
int x3_debug_flag_get(int kind, int index);

#endif
