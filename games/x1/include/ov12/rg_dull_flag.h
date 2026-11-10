#ifndef INCLUDE_OV12_RG_DULL_FLAG_H
#define INCLUDE_OV12_RG_DULL_FLAG_H

/*
 * A suppression countdown: `time` is the active remaining time, `dullTime`
 * the duration RgDullFlagSetFlag reloads it with.
 */
typedef struct RgDullFlag {
    float time;     /* +0x00 */
    float dullTime; /* +0x04 */
} RgDullFlag;

/* Functions and data used by other translation units. */
void x1_InitRgDullFlag(RgDullFlag *pDull);
void x1_RgDullFlagSetDullTime(RgDullFlag *pDull, float fTime);
void x1_RgDullFlagSetFlag(RgDullFlag *pDull);
void x1_RgDullFlagResetFlag(RgDullFlag *pDull);
int x1_RgDullFlagGet(RgDullFlag *pDull);
void x1_RgDullFlagPassTime(RgDullFlag *pDull, float fTime);

#endif /* INCLUDE_OV12_RG_DULL_FLAG_H */
