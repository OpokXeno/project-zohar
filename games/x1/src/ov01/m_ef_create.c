/*
 * OV01 original TU 21: 0x00a33648..0x00a337a0 (1 functions)
 */
#include "common.h"
#include "shared.h"
#include "m_ef_create.h"
#include "ov01/m_ef_create_bp_00.h"
#include "ov01/m_ef_create_eac_00.h"
#include "ov01/m_ef_create_amp_02.h"
#include "ov01/m_ef_create_ecm_01.h"
#include "ov01/m_ef_create_ecm_02.h"
#include "ov01/m_ef_create_ead_00.h"
#include "ov01/m_ef_create_so_14.h"
#include "ov01/m_ef_create_kosbw_02.h"
#include "m_ef_create_solb.h"
#include "main/xgl_thread.h"
#include "zohar/zstep.h"

/* Constructor callbacks and instance counts for each effect type. */
static MEfObjCtor func_0[MEF_TYPE_COUNT] = {
    x1_MEfCreate_MSP00, x1_MEfCreate_BP00, x1_MEfCreate_SMP01, x1_MEfCreate_EAC00,   x1_MEfCreate_AMP02,
    x1_MEfCreate_MSP02, x1_MEfCreate_SOLB, x1_MEfCreate_ECM01, x1_MEfCreate_ECM02,   x1_MEfCreate_GAMERA,
    x1_MEfCreate_EAD00, x1_MEfCreate_SO14, x1_MEfCreate_DORA,  x1_MEfCreate_KOSBW02,
};

static short ntbl_1[MEF_TYPE_COUNT] = {1, 2, 1, 1, 1, 1, 1, 1, 4, 6, 1, 1, 6, 1};

/* Creates the objects of an effect type, destroying any whose constructor fails. Returns 0 for an invalid type or when
 * allocation fails. */
int x1_MEfCreate(MEfCreateParam *param) {
    int i;
    MEfObjRecord *object;

    if ((u32)param->command_value >= MEF_TYPE_COUNT) {
        x1_MOutputDebugStringWarn("MEfCreate: Invalid type (%d)", param->command_value);
        return 0;
    }

    for (i = 0; i < ntbl_1[param->command_value]; i++) {
        object = x1_MEfObjCreate();
        if (object == 0) {
            x1_MOutputDebugStringWarn("MEfCreate: Couldn't create an Object");
            return 0;
        }

        object->work = *param;

        if (!func_0[param->command_value](object)) {
            x1_MEfObjDestroy(object);
        }
    }

    return 1;
}

/* The image and palette items of a request's pair are records of the image mapper
 * (MissileImage repeats SvTypeListEntry member for member). */
ZrImage *x1_MEfCreateImage(const MEfCreateParam *request, int pair) {
    if (pair < 0 || pair >= 3 || request->pair_images[pair][0] == 0 || request->pair_images[pair][1] == 0) {
        return 0;
    }
    return x1_svGetImage((const SvTypeListEntry *)request->pair_images[pair][0],
                         (const SvTypeListEntry *)request->pair_images[pair][1]);
}

const float x1_McEfSTQtbl[4][4] = {
    {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.0f}};

/* A picture that reaches the end of a logic frame, or a loop of whole logic frames, shows the
 * logic's values exactly. */
float x1_MEfShownReached(void) {
    float reached = x1_StepPhase;

    if (!zstep_active() || !(reached > 0.0f && reached < 1.0f)) {
        return 1.0f;
    }
    return reached;
}

int x1_MEfStepFrame(int frame) {
    return x1_StepDrawTick ? frame : frame - 1;
}

float x1_MEfShownBlend(float from, float to, float reached) {
    if (reached >= 1.0f) {
        return to;
    }
    return from + (to - from) * reached;
}

void x1_MEfShownPoint(Vector4 *out, const Vector4 *from, const Vector4 *to, float reached) {
    *out = *to;
    if (reached < 1.0f) {
        out->x = from->x + (to->x - from->x) * reached;
        out->y = from->y + (to->y - from->y) * reached;
        out->z = from->z + (to->z - from->z) * reached;
    }
}

void x1_MEfShownSlide(Vector4 *out, const Vector4 *point, const Vector4 *from, const Vector4 *to, float reached) {
    *out = *point;
    if (reached < 1.0f) {
        float back = 1.0f - reached;

        out->x = point->x - (to->x - from->x) * back;
        out->y = point->y - (to->y - from->y) * back;
        out->z = point->z - (to->z - from->z) * back;
    }
}

void x1_MEfShownTrailColor(unsigned int out[4], const unsigned int (*table)[4], int slot, float reached) {
    int i;

    for (i = 0; i < 4; i++) {
        out[i] = table[slot][i];
    }
    if (reached < 1.0f) {
        for (i = 0; i < 4; i++) {
            float before = slot > 0 ? (float)table[slot - 1][i] : (i == 3 ? 0.0f : (float)table[slot][i]);

            out[i] = (unsigned int)zgs_console_to_uint(before + ((float)table[slot][i] - before) * reached);
        }
    }
}

float x1_MEfShownTrailSize(const float *table, int slot, float reached) {
    if (reached >= 1.0f || slot == 0) {
        return table[slot];
    }
    return table[slot - 1] + (table[slot] - table[slot - 1]) * reached;
}

/* The colour of a trail slot that the last logic step took out of the trail: the slot's own colour
 * with its alpha faded out by `reached`, so a picture between two logic frames lets it fade away
 * instead of vanishing. */
void x1_MEfShownTailColor(unsigned int out[4], const unsigned int (*table)[4], int slot, float reached) {
    int i;

    for (i = 0; i < 4; i++) {
        out[i] = table[slot][i];
    }
    out[3] = (unsigned int)zgs_console_to_uint((float)table[slot][3] * (1.0f - reached));
}
