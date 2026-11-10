/*
 * The record of the field game loop (GameLoopState), owned by main/game.c.
 *
 * It holds the state of a play session: the mode, the game flags, the current scene, the
 * draw callbacks, the map, the camera, the copies Game_Data_Push keeps of the actors, the
 * encounter record, the ladder tables and the vibration state. Every file reads and writes
 * it through this one definition.
 *
 * It is a runtime structure: it holds real pointers and its size is sizeof(GameLoopState).
 * The offsets in the comments are those of the original record (0x2A030 bytes, pointers of
 * four bytes) and serve as a reference only. No code may assume them. The members keep the
 * order of the original.
 *
 * Names the files of the original gave to the same bytes, where they differ from the name
 * used here, are listed beside the member so that a reader of another file finds it.
 */
#ifndef INCLUDE_MAIN_GAME_LOOP_STATE_H
#define INCLUDE_MAIN_GAME_LOOP_STATE_H

#include "shared.h"
#include "main/act_1.h"
#include "main/res_get_path.h"
#include "main/xgl_light.h"

/* A fade: the colour, each channel 0.0 to 1.0, and the length in frames. */
typedef struct GameFade {
    float color[3];
    float frames;
} GameFade;

/*
 * The debug menu's 16 bytes at +0x29F50. Leaving a debug or pause mode clears them as one
 * quadword. The first byte is the page of the debug menu and the pause_mode of the pause
 * screen (main/game_pause_disp.c).
 */
typedef union GameDebugMenuStorage {
    Quadword storage;
    struct {
        u8 page; /* pause_mode */
        u8 page_initialized;
        u8 unmodeled_02[14];
    } fields;
} GameDebugMenuStorage;

/*
 * The work bytes of the debug menu pages and the pause screen's snapshot mode, +0x29F70 to
 * +0x29F90. The pause screen and the debug menu use the first bytes differently.
 */
typedef struct GameDebugWork {
    union {
        struct {
            u16 snapshot_flags; /* +0x29F70 */
            u16 scanline_value; /* +0x29F72 */
        } pause;
        struct {
            u8 unmodeled_00;
            signed char cursor; /* +0x29F71 */
            union {
                u16 model_number_check;
                s16 map_change_id;
            } target;                /* +0x29F72 */
            u16 leader_battle_id;    /* +0x29F74 */
            u8 unmodeled_06[0x10 - 0x06];
            union {
                u32 actor_flag8_clear[2];
                struct {
                    u16 cf_id;
                    u16 event_id;
                } script_jump;
            } scratch; /* +0x29F80 */
            u8 unmodeled_18[0x20 - 0x18];
        } menu;
    };
} GameDebugWork;

/* The encounter record (+0x29F90) that carries a battle request from the field to the
 * battle overlay (EncountRecord of main/set_motion.c). */
typedef struct GameEncountRecord {
    short monster_set_number; /* +0x00, OV01 monsSetNoGet */
    short map_number;         /* +0x02, the battle stage, OV01 mapNoGet */
    short encounter_side;     /* +0x04, front, side or back */
    u8 trigger_flags;         /* +0x06, OV01 cfEncountGet */
    u8 event_flags;           /* +0x07, OV01 cfEventGet, battle_flags in game.c */
    short entry_value;        /* +0x08 */
    u8 unmodeled_0a[2];
    Actor *enemy; /* +0x0C, the field enemy that started the battle */
} GameEncountRecord;

/* The motor state of main/vibration.c (+0x2A000). */
typedef struct GameVibration {
    u8 strong_start; /* +0x00, level of the large motor at the start of a ramp */
    u8 strong_end;   /* +0x01, level at its end */
    u8 unmodeled_02[2];
    u32 weak_duration;         /* +0x04, frames left on the small motor */
    int strong_duration;       /* +0x08, frames left on the large motor */
    int strong_total_duration; /* +0x0C, length of the ramp */
    u8 unmodeled_10[4];
} GameVibration;

#define GAME_LADDER_COUNT 16
#define GAME_SAVED_ACTOR_COUNT 64
#define GAME_SHOOT_UNIT_COUNT 64
#define GAME_HIDDEN_PART_WORD_COUNT 32
#define GAME_SCRIPT_PARAM_COUNT 8
#define GAME_ATTRIBUTE_HEIGHT_COUNT 32

typedef struct GameLoopState {
    u8 *saved_work_end;          /* +0x00, WorkEnd when Game() started */
    Actor *controlled_actor;     /* +0x04, the player (player, main_actor, player_actor) */
    XglTaskScheduler *scheduler; /* +0x08, the frame's tasks (task_scheduler) */
    u16 kind;                    /* +0x0C, the game mode, GAME_MODE_* (mode, scene_kind) */
    u16 kindDetail;              /* +0x0E, non-zero for a loaded game (play_mode) */
    union {
        struct {
            u32 flags;      /* +0x10, GAME_FLAG_* (runtime_flags, render_flags) */
            u32 base_flags; /* +0x14, flags as GameModeCfMain saw them in the last frame */
        };
        u64 flags_wide; /* both words, as the original read them in one load */
    };
    int current_event_id; /* +0x18, the scene id, ev scenes have 0x10000000 set (scene_id) */
    u32 event_sub_id;     /* +0x1C, non-zero asks for a battle */
    u32 shoot_control;    /* +0x20, bit 0 enables shooting at map units */
    u8 unmodeled_24[4];
    void (*camera_callback)(void);      /* +0x28, the field camera (GameCamera) */
    void (*clear_callback)(void);       /* +0x2C, replaces the screen clear (background_draw) */
    void (*map_draw_callback)(void);    /* +0x30, replaces MapDraw (background_sync) */
    void (*actor_draw_callback)(void);  /* +0x34, replaces ACT_draw */
    void (*shadow_draw_callback)(void); /* +0x38, replaces GameDrawShadow */
    void (*unit_draw_callback)(void);   /* +0x3C, replaces MAP_drawUnit */
    void (*frame_hook)(int stage);      /* +0x40, called with GAME_HOOK_* */
    u8 unmodeled_44[0x50 - 0x44];
    short map_number;     /* +0x50, the current map, -1 for none (map_no) */
    short entrance;       /* +0x52, the entrance or the map's event index (entrance_no) */
    SubMapLoadState *map; /* +0x54, the map block of the current map (model, map_resource) */
    int fade_mode;        /* +0x58, the mode of the fade Stage.setFade stored */
    /*
     * From +0x5C on, the floor height query of main/Undulate.c reads the record as a table
     * of floats indexed by the slot of a floor attribute. The slots that the discs use are
     * the eight script parameters, which the elevator task writes (slot = elevator slot + 1).
     * The members after them are covered by the table only in the original's arithmetic.
     */
    union {
        float attribute_heights[GAME_ATTRIBUTE_HEIGHT_COUNT]; /* +0x5C */
        struct {
            int previous_fade_mode;                  /* +0x5C */
            float params[GAME_SCRIPT_PARAM_COUNT];   /* +0x60, saved with the game */
            Vector4 map_color;                       /* +0x80, the map's colour (render_color) */
            GameFade fade_out;                       /* +0x90, the fade at a scene change (fade) */
            GameFade fade_in;                        /* +0xA0, the fade after it (previous_fade) */
            int render_level;                        /* +0xB0 (render_command) */
            int bg_clip;                             /* +0xB4 (clip_mode) */
            int frame_countdown;                     /* +0xB8 (frame_lock_wait, fade_countdown) */
            u8 unmodeled_bc[4];
            u8 camera_mode;           /* +0xC0 */
            u8 camera_flags;          /* +0xC1, CAMERA_FLAG_* (move_mode, hokanFlags, map_flags) */
            u8 unmodeled_c2[2];
            u16 camera_id;            /* +0xC4 */
            u16 camera_index;         /* +0xC6 */
            short active_camera;      /* +0xC8, the studio camera made active by the scripts */
            u8 unmodeled_ca[6];
            signed char snapshot_slot; /* +0xD0, the snapshot quality of the debug menu */
            u8 unmodeled_d1[0xDC - 0xD1];
        };
    };
    u8 unmodeled_dc[4];
    u16 restoreKind;                            /* +0xE0, kind saved by GameStateSave */
    u16 restoreKindDetail;                      /* +0xE2 */
    short shoot_units[GAME_SHOOT_UNIT_COUNT];   /* +0xE4, map units that can be shot (shootUnit) */
    u32 hidden_parts[GAME_HIDDEN_PART_WORD_COUNT]; /* +0x164, bit mask of the hidden map parts */
    u8 unmodeled_1e4[0x1F0 - 0x1E4];
    u32 saved_actor_flags;                       /* +0x1F0 */
    short saved_actor_state84;                   /* +0x1F4 */
    short saved_actor_in_use_id;                 /* +0x1F6 */
    void (*saved_actor_update)(Actor *actor);    /* +0x1F8 */
    Vector4 saved_actor_position;                /* +0x200 */
    Vector4 saved_actor_rotation;                /* +0x210 */
    u16 saved_map_number;                        /* +0x220 */
    u8 unmodeled_222[0x230 - 0x222];
    void (*saved_camera_callback)(void);         /* +0x230 */
    u8 unmodeled_234[0x240 - 0x234];
    float saved_camera_angles[4];                /* +0x240 */
    Actor saved_actors[GAME_SAVED_ACTOR_COUNT];  /* +0x250, copies of the actors */
    StudioLight saved_light;                     /* +0x29E50 */
    u8 status;                    /* +0x29F40, frames the pause and menu buttons stay ignored (input_delay) */
    signed char aim_unit_index;   /* +0x29F41, the map unit aimed at (aimMapUnitIndex, look_at_target) */
    u8 unmodeled_29f42[2];
    float shoot_range;            /* +0x29F44 */
    u8 unmodeled_29f48[8];
    GameDebugMenuStorage debug_menu; /* +0x29F50 */
    u16 saved_kind;                  /* +0x29F60, the mode the pause returns to */
    u8 unmodeled_29f62[0x29F70 - 0x29F62];
    GameDebugWork debug_work;                       /* +0x29F70 */
    GameEncountRecord encount;                      /* +0x29F90 */
    signed char ladder_direction[GAME_LADDER_COUNT]; /* +0x29FA0 */
    u8 ladder_bottom_exit[GAME_LADDER_COUNT];       /* +0x29FB0 */
    float ladder_height[GAME_LADDER_COUNT];         /* +0x29FC0 */
    GameVibration vibration;                        /* +0x2A000 */
    SchedulerState *found_effect;                   /* +0x2A014, the shared "enemy found" effect */
    int user_word;                                  /* +0x2A018, the scene saved before a jump to a minigame */
    u8 unmodeled_2a01c[4];
    union {
        u64 user_longs[2];     /* +0x2A020, the player position saved with it */
        Vector4 user_position;
    };
} GameLoopState;

/* The floor height table covers the members from +0x5C on in the original's arithmetic. */
_Static_assert(__builtin_offsetof(GameLoopState, params) - __builtin_offsetof(GameLoopState, attribute_heights) == 4,
               "slot 1 of the height table is the first script parameter");
_Static_assert(__builtin_offsetof(GameLoopState, snapshot_slot) - __builtin_offsetof(GameLoopState, attribute_heights) ==
                   0xD0 - 0x5C,
               "the members of the height table keep the original's spacing");

extern GameLoopState x1_GameLoopState;

#endif /* INCLUDE_MAIN_GAME_LOOP_STATE_H */
