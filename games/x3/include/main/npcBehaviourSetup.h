#ifndef INCLUDE_MAIN_NPCBEHAVIOURSETUP_H
#define INCLUDE_MAIN_NPCBEHAVIOURSETUP_H

typedef int s32;

/* The six values of one enepc.setParams group (unk_00 to unk_14). */
typedef struct BehaviourParamValues {
    s32 unk_00;
    s32 unk_04;
    s32 unk_08;
    s32 unk_0C;
    s32 unk_10;
    s32 unk_14;
} BehaviourParamValues;

/* enepc.setParams: stores one group of behaviour parameters (kind 1 to 12) in the slot. givenParams says which values
   were given; kind 1 does nothing. */
s32 x3_slotSetBehaviourParams(s32 slotNumber, s32 kind, BehaviourParamValues *setupParams,
                           BehaviourParamValues *givenParams);

/* Returns the number of arguments enepc.setParams needs for each kind (4, 5, 6 or 8); 0 for an unknown kind. */
s32 x3_slotBehaviourParamsArgCount(s32 reserved, s32 kind);

#endif /* INCLUDE_MAIN_NPCBEHAVIOURSETUP_H */
