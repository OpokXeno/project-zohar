#ifndef INCLUDE_MAIN_TALK_NATIVES_H
#define INCLUDE_MAIN_TALK_NATIVES_H

#include "shared.h"
#include "main/xgl_mc_request.h"
#include "ov01/data_record_get.h"
#include "ov01/unit_cmd.h"
#include "ov01/sb_vm.h"

/* Functions of src/main/talk_natives.c that other files call. */

struct UwamonoRecord;
int x2_talkCheck(void);
int x2_talkReset(void);

/* The active map object and the talk result (.sdata of talk_natives.c). */
extern struct UwamonoRecord *x2_mapActiveObject;
extern int x2_talkResult;

struct SbThread;

/* Script natives of the talk module (native table talkNativeTable). */

int x2_talkSmsg(struct SbThread *thread);
int x2_talkSetSlotFlags(struct SbThread *thread);
int x2_talkMsgDtl(struct SbThread *thread);

int x2_talkWinClose(void);
int x2_talkResume(void);
int x2_talkEnableFlags(void);
int x2_talkDisableFlags(void);
int x2_talkIsDispMsg(void);
int x2_talkWait(struct SbThread *unused_thread, int *out);

/* Script natives of the seg and g2path modules and the menu natives of the talk module: ctx is the script call,
 * error_flag / arg_count_out the status word of the natives that can fail. */

int x2_segAddrOnMessage(SbThread *ctx);
int x2_segAddrOnGetFlag(SbThread *ctx);
int x2_setQuestFlag(SbThread *ctx);
int x2_getQuestFlag(SbThread *ctx);
int x2_setCitizenFlag(SbThread *ctx);
int x2_getCitizenFlag(SbThread *ctx);
int x2_menuAddItem(SbThread *ctx, int *error_flag);
int x2_menuDeptQuest(SbThread *ctx, int *error_flag);
int x2_menuDeptGetResult(SbThread *unused_ctx, int *error_flag);
int x2_menuGetResult(SbThread *ctx, int *arg_count_out);
int x2_slotWinOpen(SbThread *ctx, int *error_flag);

/* The registration of the three modules. The native owner tables it registers
 * are SbNativeMethod arrays (ov01/sb_vm.h). */

void x2_talkStateReset(void);
void x2_scriptRegisterNatives(void);

/* Script native slotWinGetResult (the "talk" table); the second parameter is the status word. */
int x2_slotWinGetResult(SbThread *thread, int *failure_flag);

/* The talk state of the map object a message belongs to (mapActiveObject, talkResult). */
void x2_mapObjectBeginMessage(struct UwamonoRecord *object);
void x2_mapObjectFaceActive(struct UwamonoRecord *object);
void x2_mapObjectSetActive(struct UwamonoRecord *owner, struct UwamonoRecord *value);
int x2_mapObjectClearTalkFlags(struct UwamonoRecord *object);
void x2_talkSetResult(int value);

#endif /* INCLUDE_MAIN_TALK_NATIVES_H */
