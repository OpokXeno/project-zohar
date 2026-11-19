#ifndef INCLUDE_OV12_RG_GAUGE_H
#define INCLUDE_OV12_RG_GAUGE_H

#include "shared.h"
#include "ov12/rg_gauge_disp.h"

/*
 * A gauge that eases currentValue toward targetValue by changeSpeed units
 * per second (RgGaugePassTime) and hands both values to its RgGaugeDisp when
 * drawn. CreateRgGauge allocates sizeof(RgGauge) (0x1c) bytes.
 */
typedef struct RgGauge {
    int active;         /* +0x00: RgGaugeSetActivity, RgGaugeDraw */
    int initialized;    /* +0x04: one-shot latch set by RgGaugeSetValue */
    float currentValue; /* +0x08 */
    float maxValue;     /* +0x0c */
    float targetValue;  /* +0x10 */
    float changeSpeed;  /* +0x14: set by _InitGauge */
    RgGaugeDisp *disp;  /* +0x18 */
    float valueBefore;  /* the value before the last logic frame moved it, for pictures between two logic frames */
    unsigned int shownSerial; /* the logic frame that last moved the value */
} RgGauge;

/* Functions and data used by other translation units. */
RgGauge *x1_CreateRgGauge(void);
void x1_DisposeRgGauge(RgGauge *pGauge);
void x1_RgGaugeSetValue(RgGauge *pGauge, float value);
void x1_RgGaugeSetActivity(RgGauge *pGauge, int active);
float x1_RgGaugeGetValue(RgGauge *pGauge);
float x1_RgGaugeGetMax(RgGauge *pGauge);
RgGaugeDisp *x1_RgGaugeGetDisp(RgGauge *pGauge);
void x1_RgGaugePassTime(RgGauge *pGauge, float deltaTime);
void x1_RgGaugeDraw(RgGauge *pGauge, XrgPaint2D *pPaint);

#endif /* INCLUDE_OV12_RG_GAUGE_H */
