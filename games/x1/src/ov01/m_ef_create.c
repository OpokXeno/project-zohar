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

const float x1_McEfSTQtbl[4][4] = {
    {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 1.0f, 0.0f}, {1.0f, 1.0f, 1.0f, 0.0f}};
