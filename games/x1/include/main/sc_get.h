#ifndef INCLUDE_MAIN_SC_GET_H
#define INCLUDE_MAIN_SC_GET_H

#include "shared.h"

/* Script VM layout: SCRIPT_COUNT script records of SCRIPT_TASK_COUNT task
 * slots. A script has SCRIPT_REGISTER_COUNT
 * registers and each task a SCRIPT_BRANCH_STACK_SIZE-entry branch stack. */
#define SCRIPT_COUNT 16
#define SCRIPT_TASK_COUNT 8
#define SCRIPT_REGISTER_COUNT 16
#define SCRIPT_BRANCH_STACK_SIZE 6

/* ScriptTask.flags */
#define SCRIPT_TASK_ACTIVE 0x1
#define SCRIPT_TASK_PAUSED 0x4
#define SCRIPT_TASK_WAITING 0x10
#define SCRIPT_TASK_MISSILE 0x20
#define SCRIPT_TASK_FADE_ON 0x100

/* ScriptTask.wait_mode: why the task yielded (0 is not waiting). */
enum ScriptWaitMode {
    SCRIPT_WAIT_NONE = 0,
    SCRIPT_WAIT_FRAMES = 1,
    SCRIPT_WAIT_EVENT = 2,
    SCRIPT_WAIT_EFFECT = 3,
    SCRIPT_WAIT_MOVIE = 4,
    SCRIPT_WAIT_MISSILE = 5,
    SCRIPT_WAIT_MODE_COUNT = 6
};

/*
 * The request a task was started with. It is the effect request of the engine
 * (SefEffectRequest in main/sef.h) seen from the script machine, member for member, so
 * that either type can be copied to the other. A runtime record: its first three members
 * are real pointers to the source actor, the target actor and the parent unit, which this
 * file only stores and hands on.
 */
typedef struct ScriptTaskParameters {
    void *source;
    void *target; /* cleared around the first scheduler of an EFFECT3 command */
    void *parent;
    short missile_subtype; /* selects the 527/528 command kind */
    short size_copy;
    short character_id;
    unsigned short character_id_copy;
    short effect_no;          /* the effect number, also the ambient effect index */
    short scheduler_halfword; /* cleared around the first scheduler of an EFFECT3 command */
    unsigned char reaction_mask;
    unsigned char reaction_mask_high;
    unsigned short flags;
    unsigned short reaction_gate;
    unsigned short init_flags;
    int param;
} ScriptTaskParameters;

struct MissileCommandData;

/*
 * One task: one running instance of a script. A script has at most SCRIPT_TASK_COUNT
 * tasks. A runtime record that holds real pointers, so it is larger than the original's
 * 0x80 bytes and no code may rely on member offsets.
 *
 * flags: SCRIPT_TASK_ACTIVE is set when the slot is taken, and the whole value is cleared
 * when the task is deleted. A wait sets SCRIPT_TASK_WAITING and its handler clears it,
 * MISSILE sets SCRIPT_TASK_MISSILE, FADEON sets SCRIPT_TASK_FADE_ON.
 *
 * script_pc is the branch stack and branch_depth its index. Entry 0 starts at the entry
 * word of the script, GOSUB pushes, RETURN pops, and a deleted task has -1 in entry 0.
 * Each entry is a word index into the script table, where 0 stands for no place.
 *
 * effect_scheduler is the scheduler the task started last, which WAITEFT waits for.
 *
 * wait_mode says why the task yielded (enum ScriptWaitMode). wait_frames is the count of
 * WAITCNT, wait_operand the task index of WAITEVE or the scheduler of WAITEFT.
 *
 * Missile state: MISSILE sets missile_active (the same member as move_kind, the selector
 * of the move handlers) and missile_data, and clears missile_wait_frames, the frame
 * counter of the block, and missile_record_index, its next entry.
 */
typedef struct ScriptTask ScriptTask;
struct ScriptTask {
    unsigned short flags;
    unsigned char unmodeled_02[2];
    short task_no;
    short script_no;
    int script_pc[SCRIPT_BRANCH_STACK_SIZE]; /* word indexes into the script table */
    DoublewordAlignedVector4 initial_position;
    ScriptTaskParameters parameters; /* copied as one block */
    short branch_depth;
    unsigned short effect_scheduler;
    short slot_no; /* scCreateTask stores its slot index */
    unsigned short wait_mode;
    union {
        short missile_active;
        unsigned short move_kind;
    };
    short wait_frames;
    short wait_operand;
    unsigned char unmodeled_62[4];
    short missile_wait_frames;
    short missile_record_index;
    unsigned char unmodeled_6A[6];
    /* The missile block inside the script table, set by MISSILE and MISSILE3. */
    struct MissileCommandData *missile_data;
    unsigned char unmodeled_74[0x0C];
};

/*
 * One script: the tasks that run the script of one effect number, its table and its
 * registers. A runtime record. dataTable points at the first word of the effect script
 * table inside the loaded effect file. The engine counts its schedulers in activeTasks
 * as well, so a record lives until its tasks and its schedulers are gone.
 */
typedef struct ScriptRecord ScriptRecord;
struct ScriptRecord {
    ScriptTask tasks[SCRIPT_TASK_COUNT];
    short *dataTable;
    int registers[SCRIPT_REGISTER_COUNT]; /* register selectors 0..15 */
    short dataIndex;                      /* scCreateScript's mapper result */
    short eventValue;                     /* returned by REVE */
    short activeTasks;                    /* number of active task slots and schedulers */
    short event;                          /* effect number matched by scCreateScript */
};
extern ScriptRecord x1__scriptWork[SCRIPT_COUNT];

/* Script records and tasks. */
void x1_scInitScript(void);
int x1_scCreateScript(ScriptTaskParameters *info);
void x1_scDestroyScript(int script_index);
void x1_scDestroyScript2(int script_index, int task_index);
void x1_scDestroyScriptAll(void);
void x1_scExecEffect(void);
ScriptTask *x1_scGetTaskAdr(int script_index, int task_index);
/* The script table of an effect and the word index of its first scheduler record. */
short *x1_scAnalyzeScriptCf(int effectNo, int *offset);

/* Registers of the current script. */
int x1_scGetReg(int reg);
void x1_scSetReg(int reg, int value);
void *x1_scGetRegAdr(unsigned int reg);

/* Operands of the current command of a task. */
int x1_scGetCmdScript(ScriptTask *task);
int x1_scGetNumScript(ScriptTask *task);
int x1_scGetRegScript(ScriptTask *task);
int x1_scGetAdrScript(ScriptTask *task);
unsigned short x1_scGetAdrIdx(ScriptTask *task, int index);

/*
 * Places inside a script table. Every reference in a table is a word index from its
 * start, and 0 or 0xFFFF stands for none. The functions with Imm in their name turn an
 * index into a pointer, null for none. The original returned these addresses as
 * integers. The table is never written.
 */
unsigned short x1_scGetTableAdrIdx(int base, int index);
unsigned short *x1_scGetTableAdrImmIdx(int base, int index);
unsigned short *x1_scGetImmAdrImmIdx(const unsigned short *table, int index);
short x1_scGetTableNumIdx(int base, int index);
short x1_scGetImmNumIdx(short *table, int index);
unsigned short *x1_scGetAdrImmScript(ScriptTask *task);
int x1_scOfsToAdr(int offset);
unsigned short *x1_scAdrToImm(int index);
unsigned short *x1_scGetCmdAdrScript(ScriptTask *task);
/*
 * Entry index of table as a place in the script table that starts at base: base plus
 * twice the entry in bytes, null for an entry of none. This is the original's
 * scGetImmAdrImmIdx2, which took the base and returned the place as integers. An address
 * does not fit an integer, so the function has a new name and pointer types.
 */
void *x1_scGetImmPtrImmIdx2(void *base, const unsigned short *table, int index);

/* Functions and data used by other translation units. */
extern int x1__nowScript;
extern int x1__nowEvent;
extern int x1__nowDataIdx;
extern int x1__scMslCate;
/*
 * An item of the image mapper's lists, as svGetImageListItem returns it. A runtime record
 * of sv_get_image_item.c, repeated here member for member (SvTypeListEntry of
 * main/sv_get_image_item.h). data is the address of the chunk's data inside the loaded
 * effect file.
 */
typedef struct MissileImage {
    const void *data;
    unsigned char unmodeled_04[4];
    int used;
    short resource_kind;
    unsigned short type_flags;
    unsigned char unmodeled_10[2];
    unsigned short base_pointer;
    unsigned short format; /* bits per pixel */
    unsigned short buffer_width;
    unsigned short width;
    unsigned short height;
    unsigned short width_log2;
    unsigned short height_log2;
    const char *name;
} MissileImage;

/*
 * The request passed to the battle overlay's missile creation (MEfCreate). A runtime
 * record: the three contexts are the pointers of the task's effect request (source actor,
 * target actor, parent unit), and target is a position. The battle overlay's effect objects
 * receive it as their creation request (MEfCreateParam of ov01/m_ef_create.h).
 */
typedef struct MissileSpawn {
    int command_value; /* the kind of missile object, MEfCreate's type */
    void *spawn_context0;
    void *spawn_context2;
    int command_flag;
    float position[4];
    unsigned short spawn_parameter;
    unsigned char unmodeled_22[2];
    void *spawn_context1;
    int command_type;
    unsigned char unmodeled_2c[4];
    float target[4];
    const void *primary_image_data;   /* the data of the block's first image or model */
    const void *secondary_image_data; /* the data of its second one */
    /*
     * The three image pairs of the block: the item of the image and the item of its
     * colour table, both null unless both exist. The original packed each pair into the
     * value of a texture selection register of the graphics chip. The missile objects
     * select their texture from the items instead.
     */
    const MissileImage *pair_images[3][2];
    unsigned char unmodeled_60[8];
    unsigned short tail_parameters[2];
    unsigned char unmodeled_6c[4];
} MissileSpawn;

#endif /* INCLUDE_MAIN_SC_GET_H */
