#ifndef INCLUDE_OV01_SB_NATIVES_H
#define INCLUDE_OV01_SB_NATIVES_H

/* Functions of src/ov01/sb_natives.c that other files call: the argument readers of the script natives
 * (each takes the running thread, see include/ov01/sb_vm.h). */

struct SbThread;

int x2_VM_PLUGIN_CNT_GET(struct SbThread *thread);
int x2_vmArgGet(struct SbThread *thread, int argIndex);
int x2_vmArgGetHigh(struct SbThread *thread, int argIndex);
int x2_vmArgTagIsZero(struct SbThread *thread, int argIndex);
char *x2_vmKeyedEntryGet(struct SbThread *thread, int key);
void *x2_vmEntryGet(struct SbThread *thread, int index);
int *x2_vmSubEntryGet(struct SbThread *thread, int index, int subIndex);
void x2_sbFatalReport(struct SbThread *thread, int pc);

/* The natives of the "bat" owner table (batMethods in sb_natives_unit.c). */
int x2_posDataSet(struct SbThread *thread);
int x2_monsTblSet(struct SbThread *thread);
int x2_monsSetNoGet(void);
int x2_cameraSet(struct SbThread *thread);
int x2_thinkSet(struct SbThread *thread);
int x2_thinkSet2(struct SbThread *thread);
int x2_thinkSetEnd(struct SbThread *thread);
int x2_atkTbl(struct SbThread *thread);
int x2_atkTblGet(struct SbThread *thread);
int x2_actorGet(struct SbThread *thread);
int x2_unitParaGet(struct SbThread *thread);
int x2_unitParaSet(struct SbThread *thread);
int x2_loadEffect(struct SbThread *thread);
int x2_loadWaitEffect(int unused, int *flag);
int x2_createEffect(struct SbThread *thread);
int x2_createEffectPos(struct SbThread *thread);
int x2_tecParaGet(struct SbThread *thread);
int x2_unitStatGet(struct SbThread *thread);
int x2_unitStatSet(struct SbThread *thread);
int x2_counterBoost(struct SbThread *thread);
int x2_boost(struct SbThread *thread);
int x2_VPadEnable(void);
int x2_VPadDisable(void);

void *x2_monsTblGet(void);
struct EffectPosRecord *x2_posDataGet(void);
int x2_cameraSettingGet(void);

#endif /* INCLUDE_OV01_SB_NATIVES_H */
