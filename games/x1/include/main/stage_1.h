#ifndef INCLUDE_MAIN_STAGE_1_H
#define INCLUDE_MAIN_STAGE_1_H

#include "shared.h"

/*
 * The peer record of the stage, which STAGE_create returns: twenty-four halfwords in the
 * original. Toolkit.getPeer stores it in the "peer" field of the Stage object and gives it
 * a script thread, and the thread's hook JTHREAD_defaultStage reads the stage object back
 * from the word at +0x2c. Nothing else of it is recovered.
 *
 * Scripts hold the record's reference, so it lies in the game's range
 * (x1_script_record_alloc) and its object word is a reference.
 */
#define STAGE_PEER_HALFWORDS 24
#define STAGE_PEER_ID_INDEX 2

typedef struct StagePeerRecord {
    u16 words[STAGE_PEER_HALFWORDS - 2]; /* +0x00: the stage id is words[STAGE_PEER_ID_INDEX] */
    zref stage;                          /* +0x2c: the Stage script object */
} StagePeerRecord;

_Static_assert(sizeof(StagePeerRecord) == STAGE_PEER_HALFWORDS * 2, "the original record");
_Static_assert(offsetof(StagePeerRecord, stage) == 0x2c, "the original record");

/* Functions and data used by other translation units. */
void *x1_STAGE_create(u16 stage_id);
void x1_STAGE_instance(SceneVm *vm, SceneObject stage_object);

#endif /* INCLUDE_MAIN_STAGE_1_H */
