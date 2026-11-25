#ifndef INCLUDE_MAIN_EXM_1_H
#define INCLUDE_MAIN_EXM_1_H

#include "shared.h"
#include "main/xgl_2.h"
#include "main/jnt.h"

/* The hair code works on the work area of the skeleton code and on the chain links
 * collected there. */
typedef JntChainSlot ExMotionJointState;
typedef struct JntWork ExMotionJointWork;

void x1_EXM_PresetHair(ExMotionJointWork *work);

/* What the hair solver made of an actor's chains on the last two logic frames, relative to the
 * base of each chain, for the pictures between two logic frames. */
#define EX_HAIR_CHAINS 32
#define EX_HAIR_JOINTS 256

typedef struct ExHairRecord {
    int chains;
    struct {
        short first;  /* the matrix of the chain's base */
        short joints; /* the joints that follow it, 0 for a chain that cannot be shown */
    } chain[EX_HAIR_CHAINS];
    unsigned char known[EX_HAIR_JOINTS]; /* the joint was solved on the last logic frame */
    unsigned char fresh[EX_HAIR_JOINTS];
    Matrix before[EX_HAIR_JOINTS];
    Matrix now[EX_HAIR_JOINTS];
} ExHairRecord;

/* Productions solve the hair (the state a program starts in). record, which may be null, notes
 * the chains that they solve. */
void x1_EXM_hairSolve(ExHairRecord *record);
/* Keeps the solved chains from the joint matrices of the production. follows: the record is of
 * the logic frame before, and the joints go on from their places in it. */
void x1_EXM_hairKeep(ExHairRecord *record, const Matrix *matrices, int count, int follows);
/* Productions show the hair of record the part reached of the way to its places of the last
 * logic frame and solve nothing. */
void x1_EXM_hairShow(const ExHairRecord *record, float reached);

#endif /* INCLUDE_MAIN_EXM_1_H */
