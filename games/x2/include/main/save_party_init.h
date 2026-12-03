#ifndef INCLUDE_MAIN_SAVE_PARTY_INIT_H
#define INCLUDE_MAIN_SAVE_PARTY_INIT_H

#include "main/pt_member.h"

/* Functions of src/main/save_party_init.c that other files call. */

void x2_uwamonoDetachCurrent(void);

void x2_saveDataSetDefaults(void);
void x2_saveDataApplyOptions(void);
void x2_saveDataStoreOptions(void);
void x2_menuRequestLoad(void);
void x2_menuLoadTxds(void);
void x2_ptReset(void);
PartyMember *x2_ptMemberRecordAt(int index);
PartyMember *x2_ptMemberRecordFindById(int id);
void x2_uwamonoAttachCurrent(unsigned int kind, int runSplit);

#endif /* INCLUDE_MAIN_SAVE_PARTY_INIT_H */
