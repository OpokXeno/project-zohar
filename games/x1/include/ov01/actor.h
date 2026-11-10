#ifndef INCLUDE_OV01_ACTOR_H
#define INCLUDE_OV01_ACTOR_H

/*
 * The two records behind a battle unit.
 *
 * A unit (BattleUnit in ov01/battle_init.h) is an object task of obj.c. Its work slot is
 * the battle work record, BattleWork below: the object's command queue, the unit's move
 * state, its parameter record and the object transform. Its motion actor, its weapon
 * actors and its face actor are entries of the field's actor array, made by ACT_create:
 * they are the `Actor` of main/act_1.h, which every overlay file shares with the main
 * program.
 *
 * A battle motion actor keeps battle data in the kind-specific block of its actor record
 * (+0xC0, where Chr peers keep their Java arguments): ActorBattleControl below, reached
 * through x1_actorBattle. The other battle names of the motion actor are members of the
 * field record:
 *   moveFlags          animation.slot.flags (bit 0x1000: the motion reached its end)
 *   moveElapsed        animation.slot.frame
 *   moveStepRate       animation.slot.speed
 *   interpTime         animation.blendDuration
 *   floatStepX, Z      rootTranslation.x, z
 *   resource[i]        ACTOR_RESOURCES(actor)[i] (model, texture set, joints, motion packs)
 *   drawEnvFlags       drawEnv.flags
 *   renderLevel        drawEnv.renderLevel
 *   cameraCullDistance drawEnv.cameraCullDistance
 *   weaponLoadInfo     attachmentCount
 */
#include "main/act_1.h"
#include "ov01/battle_init.h"
#include "ov01/obj.h"

#include <stddef.h>

/* A UnitVector is a Vector4 whose 8-byte halves can be copied as a whole: the components
 * are read through `vector`, the whole is copied as `pair`. */
typedef union UnitVector {
    Vector4 vector;
    u64 pair[2];
} UnitVector;

/*
 * The battle work record: the object work slot of a unit (BattleUnit.work). Its head is
 * the object's command queue of obj.c, whose last two words are the unit's run frame
 * counter and move step, so objCmdNext and objCmdClear reset both when the queue
 * advances. The tail is the object transform, whose position is the unit's command target.
 */
struct BattleWork {
    union {
        ObjectCommandQueue queue; /* +0x00..+0x78 */
        struct {
            u32 flags;                         /* +0x00: ACTOR_FLAG_* */
            unsigned char queueEntries[0x6C]; /* +0x04: entries, write and read index */
            int runFrameCounter;               /* +0x70: unitCmdRun spaces its footstep effects with it */
            int moveState;                     /* +0x74: unitCmdMove's own step */
        };
    };
    int movePhase;                  /* +0x78: the phase of a jump or warp move */
    int movePhaseTimer;             /* +0x7C: the frames of a move phase */
    BattleUnit *targetUnit;         /* +0x80: the command target of unitCmdDstSet */
    struct CalcUnitParam *up;       /* +0x84 in the original: calcUPGet */
    union {
        ObjectWorkTransform transform; /* +0x90 */
        UnitVector cmdTarget;          /* +0x90: where the command sends the unit */
    };
};

_Static_assert(offsetof(BattleWork, runFrameCounter) == offsetof(ObjectCommandQueue, word70),
               "the run frame counter is the queue's word70");
_Static_assert(offsetof(BattleWork, moveState) == offsetof(ObjectCommandQueue, word74),
               "the move step is the queue's word74");
_Static_assert(offsetof(BattleWork, transform) == offsetof(ObjectWork, transform), "the transform moved");
_Static_assert(sizeof(BattleWork) <= sizeof(ObjectWork), "the battle work record outgrows its work slot");

/* A unit is an object task node: its work pointer, motion actor and draw callback are the
 * node's members, and the whole unit fits the scheduler's 0x80-byte task slot. */
_Static_assert(offsetof(BattleUnit, work) == offsetof(ObjectTaskNode, base.work), "the unit's work pointer moved");
_Static_assert(offsetof(BattleUnit, x1_actor) == offsetof(ObjectTaskNode, owner), "the unit's motion actor moved");
_Static_assert(offsetof(BattleUnit, exec) == offsetof(ObjectTaskNode, exec), "the unit's draw callback moved");
_Static_assert(sizeof(BattleUnit) <= 0x80, "a unit outgrows its task slot");

/*
 * The kind-specific block (+0xC0) of a battle motion actor. unitCreate clears the motion
 * words and the five pack entries, and unitActdraw draws the actor translucent while
 * transparency is below 1.0.
 */
typedef struct ActorBattleControl {
    float transparency;               /* +0xC0 */
    unsigned char unmodeled_c4[0x0C]; /* +0xC4 */
    float posSnapX;                   /* +0xD0: unitCmdJump's arrival check */
    float hopLength;                  /* +0xD4: unitCmdMoveChaJump2's hop length */
    float posSnapZ;                   /* +0xD8 */
    unsigned char unmodeled_dc[0x04]; /* +0xDC */
    int motionFrame;                  /* +0xE0: unitActupdate advances it before ACT_updateMotion */
    unsigned char unmodeled_e4[0x0C]; /* +0xE4 */
    int motion;                       /* +0xF0: unitMotGet returns it plus one */
    float moveOriginY;                /* +0xF4 */
    float moveOriginZ;                /* +0xF8 */
    unsigned char unmodeled_fc[0x04]; /* +0xFC */
    /* +0x100: the second entry of each motion pack, by motion slot (dataMotAdrSet). The
     * trigger records of dataMtdRead are read from it. */
    void *motionPackEntry[5];
} ActorBattleControl;

_Static_assert(sizeof(ActorBattleControl) <= sizeof(ActorJavaArgs), "the battle block outgrows the kind block");

/* The battle block of a battle motion actor. */
static inline ActorBattleControl *x1_actorBattle(Actor *actor) {
    return (ActorBattleControl *)ACTOR_ARGS(actor);
}

/* The motion pack slots of the resource words (ACTOR_RESOURCES): the model, the texture set
 * and the joints in slots 0 to 2, the base motion pack in slot 3 and one motion pack for
 * each weapon slot from slot 4. */
#define BATTLE_ACTOR_RESOURCE_MODEL 0
#define BATTLE_ACTOR_RESOURCE_MATRIX 1
#define BATTLE_ACTOR_RESOURCE_MOVE 2
#define BATTLE_ACTOR_RESOURCE_ANIM_PACK_TABLE 3

/* Bit of the animation flags (moveFlags): the motion reached its end. */
#define BATTLE_ACTOR_MOTION_END 0x1000

#endif /* INCLUDE_OV01_ACTOR_H */
