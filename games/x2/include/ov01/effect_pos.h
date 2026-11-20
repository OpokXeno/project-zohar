#ifndef INCLUDE_OV01_EFFECT_POS_H
#define INCLUDE_OV01_EFFECT_POS_H

/* Functions of src/ov01/effect_pos.c that other files call. */

struct EffectPosRecord;

void x2_effectPosTableSet(struct EffectPosRecord *table);
int *x2_effectPosGet(int index);
int x2_unitFileIdGet(int key);
int x2_effectPosGetCount(void);

/* The name batUnitNameGet gives unit 0 ("NULL"). */
extern char *x2_batUnitNullName;

#endif /* INCLUDE_OV01_EFFECT_POS_H */
