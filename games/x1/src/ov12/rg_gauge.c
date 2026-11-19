/*
 * OV12 original TU 39: 0x00a239d0..0x00a23e48 (11 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_gauge.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/xrg_paint2d.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"

#define RG_GAUGE_DEFAULT_CHANGE_SPEED 100.0f

static void _InitGauge(RgGauge *pGauge);

const char x1_gaugeAssertGaugeNotNil[] = "pGauge != NIL";
const char x1_gaugeSourcePath[] = "../rg_gauge.euc.c";
const char x1_gaugeAssertPaintNotNil[] = "pPaint != NIL";

/* Sets the default change speed and values of a gauge and creates its display. */
static void _InitGauge(RgGauge *pGauge) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 29);
    }
    pGauge->changeSpeed = RG_GAUGE_DEFAULT_CHANGE_SPEED;
    pGauge->currentValue = 1.0f;
    pGauge->maxValue = 1.0f;
    pGauge->targetValue = 1.0f;
    pGauge->initialized = 0;
    pGauge->active = 1;
    pGauge->valueBefore = 1.0f;
    pGauge->shownSerial = 0;
    pGauge->disp = x1_CreateRgGaugeDisp();
}

static void _DestructGauge(RgGauge *pGauge) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 41);
    }
    x1_DisposeRgGaugeDisp(pGauge->disp);
}

RgGauge *x1_CreateRgGauge(void) {
    RgGauge *pGauge;

    pGauge = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgGauge), x1_gaugeSourcePath, 49);
    _InitGauge(pGauge);
    return pGauge;
}

void x1_DisposeRgGauge(RgGauge *pGauge) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 57);
    }
    _DestructGauge(pGauge);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pGauge, x1_gaugeSourcePath, 59);
}

/* Sets the target value; the first call also sets the current and maximum values. */
void x1_RgGaugeSetValue(RgGauge *pGauge, float value) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 69);
    }
    pGauge->targetValue = value;
    if (pGauge->initialized == 0) {
        pGauge->currentValue = pGauge->maxValue = value;
        pGauge->initialized = 1;
    }
}

void x1_RgGaugeSetActivity(RgGauge *pGauge, int active) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 83);
    }
    pGauge->active = active;
}

float x1_RgGaugeGetValue(RgGauge *pGauge) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 94);
    }
    return pGauge->currentValue;
}

float x1_RgGaugeGetMax(RgGauge *pGauge) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 102);
    }
    return pGauge->maxValue;
}

RgGaugeDisp *x1_RgGaugeGetDisp(RgGauge *pGauge) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 110);
    }
    return pGauge->disp;
}

/* Moves the current value toward the target by changeSpeed times deltaTime, without passing the target. Does nothing
 * while inactive. */
void x1_RgGaugePassTime(RgGauge *pGauge, float deltaTime) {
    float diff;
    float direction;
    int sign;

    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 123);
    }
    if (pGauge->active == 0) {
        return;
    }
    if (x1_RgShownTrack && pGauge->shownSerial != x1_RgShownSerial) {
        pGauge->valueBefore = pGauge->currentValue;
        pGauge->shownSerial = x1_RgShownSerial;
    }
    diff = pGauge->targetValue - pGauge->currentValue;
    if (diff > 0.0f) {
        sign = 1;
    } else if (diff < 0.0f) {
        sign = -1;
    } else {
        sign = 0;
    }
    direction = (float)sign;
    pGauge->currentValue += direction * pGauge->changeSpeed * deltaTime;
    if (direction < 0.0f) {
        if (pGauge->currentValue < pGauge->targetValue) {
            pGauge->currentValue = pGauge->targetValue;
        }
    } else if (direction > 0.0f) {
        if (pGauge->targetValue < pGauge->currentValue) {
            pGauge->currentValue = pGauge->targetValue;
        }
    }
}

/* Updates the gauge display with the current and maximum values and draws it, while active. */
void x1_RgGaugeDraw(RgGauge *pGauge, XrgPaint2D *pPaint) {
    if (pGauge == 0) {
        x1_assert_prog(x1_gaugeAssertGaugeNotNil, x1_gaugeSourcePath, 143);
    }
    if (pPaint == 0) {
        x1_assert_prog(x1_gaugeAssertPaintNotNil, x1_gaugeSourcePath, 144);
    }
    if (pGauge->active == 0) {
        return;
    }
    /* A picture between two logic frames shows the value on its way from the one before. */
    if (x1_RgShownReached < 1.0f && pGauge->shownSerial == x1_RgShownSerial) {
        x1_RgGaugeDispSetValue(pGauge->disp, x1_RgShownBetween(pGauge->valueBefore, pGauge->currentValue),
                               pGauge->maxValue);
    } else {
        x1_RgGaugeDispSetValue(pGauge->disp, pGauge->currentValue, pGauge->maxValue);
    }
    x1_RgGaugeDispDraw(pGauge->disp, pPaint);
}
