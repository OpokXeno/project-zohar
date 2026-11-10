/*
 * Declarations local to src/main/sef.c.
 */

#ifndef SRC_MAIN_SEF_H
#define SRC_MAIN_SEF_H
#include "main/sef.h"

struct SrsBattlePrm;

/*
 * Functions of files that are not ported yet, declared with the types the port gives
 * them. The originals passed places inside the script table as integers.
 */

/* sdv.c: the timelines of a scheduler. table is the effect script table, cameraTable the
 * camera table inside it or null. */
int x1_sdvSelectCamera(SefCameraWork *choice, short *table, const unsigned short *cameraTable);
void x1_sdvExecAmbient(void);
void x1_sdvInitAmbient(void);
void x1_sdvInitSpecialWork(void);
void x1_sdvScheduleSound(SefTimeline *sound);
void x1_sdvScheduleCamera(SefCameraWork *camera);
/* The special timeline of a scheduler and its work area. */
void x1_sdvExecSpecial(SefTimeline *special, SefSpecialWork *work);
void x1_sdvDrawSpecial(SefTimeline *special, SefSpecialWork *work);
void x1_sdvScheduleAlter(SefTimeline *alter, SefEffectRequest *request);

/* sv_get_image_item.c: the image mapper and the three draw passes. */
void x1_svInitImageMapper(void);
int x1_svFileLoadScript(int cfId, int effectNo);
void x1_svDrawScheduler(void);
void x1_svDrawScheduler3D(void);
void x1_svDrawScheduler2D(void);

/* The battle overlay. */
int x1_MMvIsPlaying(void);
int x1_nusumeGet(void);
void x1_mapDispOn(int value);
void x1_mapDispOff(int value);

/* srs.c */
short x1_srsGetBossWaitEftNo(int effectNo);
void x1_sresLoadBattleData(struct SrsBattlePrm *battlePrm);

#endif /* SRC_MAIN_SEF_H */
