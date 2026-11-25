#include "common.h"
#include "shared.h"
#include "main/game_camera.h"
#include "main/get_ladder.h"
#include "main/runtime_camera.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"
#include "main/game_data.h"

#include "main/xgl_2.h"

/* gameWork.camera.flags bits that the camera commands set. */
enum CameraFlagBits { CAMERA_FLAG_POS_RESET = 0x20, CAMERA_FLAG_BATTLE = 0x200 };

/* cameraMoveMode bits: a move command selects the reference block or the camera block. */
enum CameraMoveBits { CAMERA_MOVE_REF = 1, CAMERA_MOVE_CAM = 2 };

/* gameWork.camera.shakeFlags bits: one per shake channel (shakeA, shakeB, shakeC). */
enum CameraShakeChannel { CAMERA_SHAKE_CHANNEL_A = 1, CAMERA_SHAKE_CHANNEL_B = 2, CAMERA_SHAKE_CHANNEL_C = 4 };

/* refAnchorIndex value when the reference is not tied to an anchor. */
enum { CAMERA_ANCHOR_NONE = -1 };

extern const f32 x2_cameraCentiScale;

f32 x2_cameraCentiToFloat(int value) {
    return x2_I2F(value) * x2_cameraCentiScale;
}

int x2_cameraFloatToCenti(f32 value) {
    return x2_F2I(value * 100.0f);
}

extern const f32 x2_cameraRadPerCentiDeg;

f32 x2_cameraCentiDegToRad(int value) {
    return x2_I2F(value) * x2_cameraRadPerCentiDeg;
}

extern const f32 x2_cameraRadPerCentiDegDiv;

int x2_cameraRadToCentiDeg(f32 value) {
    return x2_F2I(value / x2_cameraRadPerCentiDegDiv);
}

/* A shake record (cameraShake): a float pair then four halfwords. */
struct CameraShakeRecord {
    float amplitude;
    float step;
    short paramA;
    short paramB;
    short paramC;
    short frames;
};

/* gameWork.camera.range.anchorIndex and anchorSubIndex as union members (alias set 0). Lever: cameraSetRefCamActR
   stores them after the vectors; plain members let the scheduler move the stores. */
typedef struct {
    unsigned char unmodeled_000[0x180];
    union {
        int anchorIndex;
    };
    union {
        short anchorSubIndex;
    };
} CameraAnchorAlias0;

static u8 cameraRefMoveFlag;
static u8 cameraCamMoveFlag;
static u8 cameraMoveMode;
/* Script argument count of the camera command now running; cameraCheckArgCount compares it with argc. */
static u8 cameraArgCount;
/* The camera state block: every command below reads or writes its fields. */

int x2_cameraCheckArgCount(SbThread *handle) {
    if (x2_VM_PLUGIN_CNT_GET(handle) != cameraArgCount) {
        x2_sbSlotJumpRequest(handle, 2);
        return 0;
    }
    return 1;
}

int x2_cameraReset(void) {
    x2_GameCameraReset();
    return 1;
}

int x2_cameraMode(SbThread *scriptHandle) {
    int modeA;
    int modeB;

    cameraArgCount = 2;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    modeA = x2_vmArgGet(scriptHandle, 1);
    modeB = x2_vmArgGet(scriptHandle, 2);
    x2_gameWork.camera.cameraType = modeA;
    x2_gameWork.camera.cameraSubType = modeB;
    return 1;
}

int x2_cameraAngleMode(void) {
    return 1;
}

int x2_cameraPosReset(SbThread *scriptHandle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    x2_gameWork.camera.flags |= CAMERA_FLAG_POS_RESET;
    return 1;
}

/* One camera record of cameraCfSlots (208 bytes): cameraCfSet and cameraCfChange copy the reference block into it. */
struct CameraRefBlock {
    int words[28];
};

struct CameraStopBlock {
    int words[4];
};

struct CameraSlotRecord {
    unsigned char modeA; /* +0x00: copy of gameWork.camera.cameraType */
    unsigned char unmodeled_01;
    unsigned char slotIndex; /* +0x02: copy of gameWork.camera.surfaceGroup */
    unsigned char unmodeled_03[0xD];
    struct CameraStopBlock stopBlock; /* +0x10: copy of gameWork.camera.slot[0] */
    struct CameraRefBlock refBlock;   /* +0x20: copy of gameWork.camera.range from anchorIndex */
    unsigned char unmodeled_90[0x40];
};

extern struct CameraSlotRecord x2_cameraCfSlots[];

int x2_cameraCfSet(SbThread *scriptHandle) {
    struct CameraSlotRecord *slot;
    int recordIndex;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    recordIndex = x2_vmArgGet(scriptHandle, 1);
    slot = &x2_cameraCfSlots[recordIndex];
    slot->modeA = x2_gameWork.camera.cameraType;
    slot->slotIndex = x2_gameWork.camera.surfaceGroup;
    *(struct CameraStopBlock *)&slot->stopBlock = *(struct CameraStopBlock *)&x2_gameWork.camera.slot[0];
    *(struct CameraRefBlock *)&slot->refBlock = *(struct CameraRefBlock *)&x2_gameWork.camera.range.anchorIndex;
    return 1;
}

int x2_cameraCfChange(SbThread *scriptHandle) {
    struct CameraSlotRecord *slot;
    int recordIndex;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    recordIndex = x2_vmArgGet(scriptHandle, 1);
    slot = &x2_cameraCfSlots[recordIndex];
    slot->modeA = x2_gameWork.camera.cameraType;
    slot->slotIndex = x2_gameWork.camera.surfaceGroup;
    *(struct CameraRefBlock *)&slot->refBlock = *(struct CameraRefBlock *)&x2_gameWork.camera.range.anchorIndex;
    return 1;
}

int x2_cameraCfRotRange(SbThread *scriptHandle) {
    f32 radX;
    f32 radY;
    f32 radZ;
    f32 radW;
    int centiDeg;

    cameraArgCount = 4;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    centiDeg = x2_vmArgGet(scriptHandle, 1);
    if (centiDeg == -9000) {
        centiDeg = -8999;
    }
    radX = x2_cameraCentiDegToRad(centiDeg);
    radY = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 2));
    radZ = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 3));
    radW = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 4));
    x2_gameWork.camera.range.angleLimits.x = radX;
    x2_gameWork.camera.range.angleLimits.y = radY;
    x2_gameWork.camera.range.angleLimits.z = radZ;
    x2_gameWork.camera.range.angleLimits.w = radW;
    return 1;
}

int x2_cameraCfCamId(SbThread *handle) {
    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    x2_GameCameraChangeID(x2_vmArgGet(handle, 1), 0, 0);
    return 1;
}

int x2_cameraCfLock(SbThread *scriptHandle) {
    int lockFlags;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    lockFlags = x2_vmArgGet(scriptHandle, 1);
    x2_gameWork.camera.range.probeMode = lockFlags & 0x21;
    x2_gameWork.camera.range.lockX = lockFlags & 0x2;
    x2_gameWork.camera.range.lockY = lockFlags & 0x4;
    x2_gameWork.camera.range.lockZ = lockFlags & 0x8;
    return 1;
}

int x2_cameraCfRangeMode(SbThread *handle) {
    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    x2_gameWork.camera.range.rangeMode = x2_vmArgGet(handle, 1);
    return 1;
}

int x2_cameraCfSelectChg(SbThread *handle) {
    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    x2_cameraSetIndex(x2_vmArgGet(handle, 1));
    return 1;
}

int x2_cameraCfHokan(SbThread *scriptHandle) {
    int key;
    int subKey;
    struct CameraKeyEntry *entry;

    cameraArgCount = 2;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    key = x2_vmArgGet(scriptHandle, 1);
    subKey = x2_vmArgGet(scriptHandle, 2);
    entry = x2_cameraSlotFind(-1, -1);
    if (entry == 0) {
        x2_sbSlotJumpRequest(scriptHandle, 2);
        return 0;
    }
    entry->key = key;
    entry->sub = subKey;
    entry->anchorReady = x2_gameWork.camera.range.rangeMode;
    entry->slot = x2_gameWork.camera.slot[0];
    return 1;
}

int x2_cameraCfBattleCam(SbThread *scriptHandle) {
    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    x2_gameWork.camera.flags &= 0xFDFF;
    if (x2_vmArgGet(scriptHandle, 1) != 0) {
        x2_gameWork.camera.flags |= CAMERA_FLAG_BATTLE;
    }
    x2_gameWork.camera.slot[0].duration = 0;
    x2_gameWork.camera.slot[1].duration = 0;
    x2_gameWork.camera.slot[2].duration = 0;
    x2_gameWork.camera.slot[3].duration = 0;
    x2_gameWork.camera.flags = (x2_gameWork.camera.flags & 0xFFEF) | 0x80;
    return 1;
}

int x2_cameraCfNorth(SbThread *handle) {
    int looked_up;
    int out_of_range;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    looked_up = x2_vmArgGet(handle, 1);
    out_of_range = (u32)looked_up + 0x8CA0U > 0x11940U;
    x2_gameWork.camera.range.rangeFlag = out_of_range;
    x2_gameWork.camera.range.northAngle = x2_cameraCentiDegToRad(looked_up);
    return 1;
}

int x2_cameraSetRefPos(SbThread *scriptHandle) {
    f32 posX;
    f32 posY;
    f32 posZ;

    cameraArgCount = 3;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    posX = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 1));
    posY = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 2));
    posZ = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 3));
    if (cameraRefMoveFlag == 0) {
        x2_gameWork.camera.range.lookAt.x = posX;
        x2_gameWork.camera.range.lookAt.y = posY;
        x2_gameWork.camera.range.lookAt.z = posZ;
        x2_gameWork.camera.range.anchorIndex = CAMERA_ANCHOR_NONE;
        x2_gameWork.camera.range.anchorSubIndex = 0;
        x2_gameWork.camera.range.offset.x = 0;
        x2_gameWork.camera.range.offset.y = 0;
        x2_gameWork.camera.range.offset.z = 0;
    } else {
        x2_gameWork.camera.to.lookAt.x = posX;
        x2_gameWork.camera.to.lookAt.y = posY;
        x2_gameWork.camera.to.lookAt.z = posZ;
    }
    cameraRefMoveFlag = 0;
    return 1;
}

int x2_cameraSetRefAct(SbThread *scriptHandle) {
    Vector4 position;
    Vector4 offset;
    int anchorIndex;
    int anchorSubIndex;
    int centiX;
    int centiY;
    int centiZ;

    cameraArgCount = 5;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    anchorIndex = x2_vmArgGet(scriptHandle, 1);
    anchorSubIndex = x2_vmArgGet(scriptHandle, 2);
    centiX = x2_vmArgGet(scriptHandle, 3);
    offset.x = x2_cameraCentiToFloat(centiX);
    centiY = x2_vmArgGet(scriptHandle, 4);
    offset.y = x2_cameraCentiToFloat(centiY);
    centiZ = x2_vmArgGet(scriptHandle, 5);
    offset.z = x2_cameraCentiToFloat(centiZ);
    offset.w = 0.0f;
    x2_cameraApplyAnchorOffset(&position, anchorIndex, anchorSubIndex, &offset);
    if (cameraRefMoveFlag == 0) {
        x2_gameWork.camera.range.lookAt.x = position.x;
        x2_gameWork.camera.range.lookAt.y = position.y;
        x2_gameWork.camera.range.lookAt.z = position.z;
        x2_gameWork.camera.range.offset.x = offset.x;
        x2_gameWork.camera.range.offset.y = offset.y;
        x2_gameWork.camera.range.offset.z = offset.z;
        x2_gameWork.camera.range.anchorIndex = anchorIndex;
        x2_gameWork.camera.range.anchorSubIndex = anchorSubIndex;
        x2_gameWork.camera.range.offset.w = offset.w;
    } else {
        x2_gameWork.camera.to.lookAt.x = position.x;
        x2_gameWork.camera.to.lookAt.y = position.y;
        x2_gameWork.camera.to.lookAt.z = position.z;
    }
    cameraRefMoveFlag = 0;
    return 1;
}

int x2_cameraSetRefActR(SbThread *act) {
    Vector4 transformed;
    Vector4 input;
    int anchor_index;
    int anchor_sub_index;
    int raw_x;
    int raw_y;
    int raw_z;
    int ok;

    cameraArgCount = 5;
    ok = x2_cameraCheckArgCount(act);
    if (ok != 0) {
        anchor_index = x2_vmArgGet(act, 1);
        anchor_sub_index = x2_vmArgGet(act, 2);
        raw_x = x2_vmArgGet(act, 3);
        input.x = x2_cameraCentiToFloat(raw_x);
        raw_y = x2_vmArgGet(act, 4);
        input.y = x2_cameraCentiToFloat(raw_y);
        raw_z = x2_vmArgGet(act, 5);
        input.z = x2_cameraCentiToFloat(raw_z);
        input.w = 1.0f;
        x2_cameraApplyAnchorOffset(&transformed, anchor_index, anchor_sub_index, &input);
        if (cameraRefMoveFlag == 0) {
            float transformed_x = transformed.x;
            float transformed_y = transformed.y;
            float transformed_z = transformed.z;
            float input_x = input.x;
            float input_y = input.y;
            float input_z = input.z;
            float input_w = input.w;

            x2_gameWork.camera.range.anchorSubIndex = anchor_sub_index;
            x2_gameWork.camera.range.offset.w = input_w;
            x2_gameWork.camera.range.lookAt.x = transformed_x;
            x2_gameWork.camera.range.lookAt.y = transformed_y;
            x2_gameWork.camera.range.lookAt.z = transformed_z;
            x2_gameWork.camera.range.offset.x = input_x;
            x2_gameWork.camera.range.offset.y = input_y;
            x2_gameWork.camera.range.offset.z = input_z;
            x2_gameWork.camera.range.anchorIndex = anchor_index;
        } else {
            x2_gameWork.camera.to.lookAt.x = transformed.x;
            x2_gameWork.camera.to.lookAt.y = transformed.y;
            x2_gameWork.camera.to.lookAt.z = transformed.z;
        }
        cameraRefMoveFlag = 0;
        ok = 1;
    }
    return ok;
}

extern Vector4 x2_cameraRefAngOffset;

int x2_cameraSetRefAng(SbThread *scriptHandle) {
    Matrix4 matrix;
    Vector4 offset;
    f32 rotX;
    f32 rotY;

    cameraArgCount = 2;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    rotX = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 1));
    rotY = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 2));
    offset.x = x2_gameWork.camera.range.cameraPosition.x;
    offset.y = x2_gameWork.camera.range.cameraPosition.y;
    offset.z = x2_gameWork.camera.range.cameraPosition.z;
    offset.w = 1.0f;
    x2_xglMatrixStackUnit();
    x2_xglMatrixStackTrans(&offset);
    x2_xglMatrixStackRotY(rotY);
    x2_xglMatrixStackRotX(rotX);
    x2_xglMatrixStackTrans(&x2_cameraRefAngOffset);
    x2_xglMatrixStackSave(matrix);
    if (cameraRefMoveFlag == 0) {
        x2_gameWork.camera.range.lookAt.x = matrix[3][0];
        x2_gameWork.camera.range.lookAt.y = matrix[3][1];
        x2_gameWork.camera.range.lookAt.z = matrix[3][2];
        x2_gameWork.camera.range.anchorIndex = CAMERA_ANCHOR_NONE;
        x2_gameWork.camera.range.anchorSubIndex = 0;
        x2_gameWork.camera.range.offset.x = 0;
        x2_gameWork.camera.range.offset.y = 0;
        x2_gameWork.camera.range.offset.z = 0;
    } else {
        x2_gameWork.camera.to.lookAt.x = matrix[3][0];
        x2_gameWork.camera.to.lookAt.y = matrix[3][1];
        x2_gameWork.camera.to.lookAt.z = matrix[3][2];
    }
    cameraRefMoveFlag = 0;
    return 1;
}

int x2_cameraRefLock(SbThread *scriptHandle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    x2_gameWork.camera.slot[0].duration = 0;
    x2_gameWork.camera.range.anchorSubIndex = 0;
    x2_gameWork.camera.range.anchorIndex = CAMERA_ANCHOR_NONE;
    return 1;
}

int x2_cameraSetRefCamActR(SbThread *scriptHandle) {
    Vector4 position;
    Vector4 orbitPos;
    Vector4 offset;
    Vector4 orbitAngles;
    struct XenoActor *anchorRecord;
    int anchorIndex;
    int anchorSubIndex;

    cameraArgCount = 8;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    anchorIndex = x2_vmArgGet(scriptHandle, 1);
    anchorSubIndex = x2_vmArgGet(scriptHandle, 2);
    offset.x = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 3));
    offset.y = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 4));
    offset.z = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 5));
    offset.w = 1.0f;
    orbitAngles.x = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 6));
    orbitAngles.y = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 7));
    orbitAngles.z = 0.0f;
    orbitAngles.w = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 8));
    anchorRecord = x2_cameraApplyAnchorOffset(&position, anchorIndex, anchorSubIndex, &offset);
    orbitAngles.x = orbitAngles.x + anchorRecord->rotation.x;
    orbitAngles.y = orbitAngles.y + anchorRecord->rotation.y;
    x2_GetCameraPos(&orbitPos, &position, &orbitAngles);
    if (cameraRefMoveFlag == 0) {
        x2_gameWork.camera.range.offset.w = 1.0f;
        x2_gameWork.camera.range.lookAt.x = position.x;
        x2_gameWork.camera.range.lookAt.y = position.y;
        x2_gameWork.camera.range.lookAt.z = position.z;
        ((CameraAnchorAlias0 *)&x2_gameWork)->anchorIndex = CAMERA_ANCHOR_NONE;
        x2_gameWork.camera.range.offset.x = offset.x;
        x2_gameWork.camera.range.offset.y = offset.y;
        x2_gameWork.camera.range.offset.z = offset.z;
        ((CameraAnchorAlias0 *)&x2_gameWork)->anchorSubIndex = 0;
    } else {
        x2_gameWork.camera.to.lookAt.x = position.x;
        x2_gameWork.camera.to.lookAt.y = position.y;
        x2_gameWork.camera.to.lookAt.z = position.z;
    }
    cameraRefMoveFlag = 0;
    if (cameraCamMoveFlag == 0) {
        x2_gameWork.camera.range.cameraPosition.x = orbitPos.x;
        x2_gameWork.camera.range.cameraPosition.y = orbitPos.y;
        x2_gameWork.camera.range.cameraPosition.z = orbitPos.z;
        x2_gameWork.camera.range.angles.x = orbitAngles.x;
        x2_gameWork.camera.range.angles.y = orbitAngles.y;
        x2_gameWork.camera.range.angles.w = orbitAngles.w;
    } else {
        x2_gameWork.camera.to.position.x = orbitPos.x;
        x2_gameWork.camera.to.position.y = orbitPos.y;
        x2_gameWork.camera.to.position.z = orbitPos.z;
        x2_gameWork.camera.to.angles.x = orbitAngles.x;
        x2_gameWork.camera.to.angles.y = orbitAngles.y;
        x2_gameWork.camera.to.angles.w = orbitAngles.w;
    }
    cameraCamMoveFlag = 0;
    return 1;
}

int x2_cameraSetRefCamAct3R(SbThread *scriptHandle) {
    Vector4 position;
    Vector4 orbitPos;
    Vector4 anchorPos;
    Vector4 offset;
    Vector4 orbitAngles;
    Matrix4 matrix;
    Vector4 betweenAngles;
    int startIndex;
    int startSubIndex;
    int endIndex;
    int endSubIndex;
    float blend;

    cameraArgCount = 11;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    startIndex = x2_vmArgGet(scriptHandle, 1);
    startSubIndex = x2_vmArgGet(scriptHandle, 2);
    endIndex = x2_vmArgGet(scriptHandle, 3);
    endSubIndex = x2_vmArgGet(scriptHandle, 4);
    blend = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 5));
    offset.x = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 6));
    offset.y = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 7));
    offset.z = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 8));
    offset.w = 1.0f;
    orbitAngles.x = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 9));
    orbitAngles.y = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 10));
    orbitAngles.z = 0.0f;
    orbitAngles.w = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 11));
    x2_cameraAnchorGet(&orbitPos, startIndex, startSubIndex);
    x2_cameraAnchorGet(&anchorPos, endIndex, endSubIndex);
    position.x = (anchorPos.x - orbitPos.x) * blend + orbitPos.x;
    position.y = (anchorPos.y - orbitPos.y) * blend + orbitPos.y;
    position.z = (anchorPos.z - orbitPos.z) * blend + orbitPos.z;
    x2_cameraAnglesBetween(&betweenAngles, &orbitPos, &anchorPos);
    x2_xglMatrixStackUnit();
    x2_xglMatrixStackRotY(betweenAngles.y);
    x2_xglMatrixStackRotX(betweenAngles.x);
    x2_xglMatrixStackTrans(&offset);
    x2_xglMatrixStackSave(matrix);
    position.x = position.x + matrix[3][0];
    position.y = position.y + matrix[3][1];
    position.z = position.z + matrix[3][2];
    orbitAngles.x = orbitAngles.x + betweenAngles.x;
    orbitAngles.y = orbitAngles.y + betweenAngles.y;
    x2_GetCameraPos(&orbitPos, &position, &orbitAngles);
    if (cameraRefMoveFlag == 0) {
        x2_gameWork.camera.range.offset.w = 1.0f;
        x2_gameWork.camera.range.lookAt.x = position.x;
        x2_gameWork.camera.range.lookAt.y = position.y;
        x2_gameWork.camera.range.lookAt.z = position.z;
        x2_gameWork.camera.range.offset.x = 0.0f;
        x2_gameWork.camera.range.offset.y = 0.0f;
        x2_gameWork.camera.range.offset.z = 0.0f;
        x2_gameWork.camera.range.anchorIndex = CAMERA_ANCHOR_NONE;
        x2_gameWork.camera.range.anchorSubIndex = 0;
    } else {
        x2_gameWork.camera.to.lookAt.x = position.x;
        x2_gameWork.camera.to.lookAt.y = position.y;
        x2_gameWork.camera.to.lookAt.z = position.z;
    }
    cameraRefMoveFlag = 0;
    if (cameraCamMoveFlag == 0) {
        x2_gameWork.camera.range.cameraPosition.x = orbitPos.x;
        x2_gameWork.camera.range.cameraPosition.y = orbitPos.y;
        x2_gameWork.camera.range.cameraPosition.z = orbitPos.z;
        x2_gameWork.camera.range.angles.x = orbitAngles.x;
        x2_gameWork.camera.range.angles.y = orbitAngles.y;
        x2_gameWork.camera.range.angles.w = orbitAngles.w;
    } else {
        x2_gameWork.camera.to.position.x = orbitPos.x;
        x2_gameWork.camera.to.position.y = orbitPos.y;
        x2_gameWork.camera.to.position.z = orbitPos.z;
        x2_gameWork.camera.to.angles.x = orbitAngles.x;
        x2_gameWork.camera.to.angles.y = orbitAngles.y;
        x2_gameWork.camera.to.angles.w = orbitAngles.w;
    }
    cameraCamMoveFlag = 0;
    return 1;
}

int x2_cameraSetCamPos(SbThread *scriptHandle) {
    float posX;
    float posY;
    float posZ;

    cameraArgCount = 3;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    posX = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 1));
    posY = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 2));
    posZ = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 3));
    if (cameraCamMoveFlag == 0) {
        x2_gameWork.camera.range.cameraPosition.x = posX;
        x2_gameWork.camera.range.cameraPosition.y = posY;
        x2_gameWork.camera.range.cameraPosition.z = posZ;
    } else {
        x2_gameWork.camera.to.position.x = posX;
        x2_gameWork.camera.to.position.y = posY;
        x2_gameWork.camera.to.position.z = posZ;
    }
    cameraCamMoveFlag = 0;
    return 1;
}

int x2_cameraSetCamAng(SbThread *act) {
    Vector4 input;
    int raw_x;
    int raw_y;
    int raw_w;
    int ok;

    cameraArgCount = 3;
    ok = x2_cameraCheckArgCount(act);
    if (ok != 0) {
        raw_x = x2_vmArgGet(act, 1);
        input.x = x2_cameraCentiDegToRad(raw_x);
        raw_y = x2_vmArgGet(act, 2);
        input.y = x2_cameraCentiDegToRad(raw_y);
        input.z = 0.0f;
        raw_w = x2_vmArgGet(act, 3);
        input.w = x2_cameraCentiToFloat(raw_w);
        if (cameraCamMoveFlag == 0) {
            x2_gameWork.camera.range.angles.w = input.w;
            x2_gameWork.camera.range.angles.x = input.x;
            x2_gameWork.camera.range.angles.y = input.y;
            x2_GetCameraPos(&x2_gameWork.camera.range.cameraPosition, &x2_gameWork.camera.range.lookAt, &input);
        } else {
            x2_gameWork.camera.to.angles.w = input.w;
            x2_gameWork.camera.to.angles.x = input.x;
            x2_gameWork.camera.to.angles.y = input.y;
            x2_GetCameraPos(&x2_gameWork.camera.to.position, &x2_gameWork.camera.to.lookAt, &input);
        }
        cameraCamMoveFlag = 0;
        ok = 1;
    }
    return ok;
}

int x2_cameraSetCamAct(SbThread *act) {
    Vector4 transformed;
    Vector4 input;
    int anchor_index;
    int anchor_sub_index;
    int raw_x;
    int raw_y;
    int raw_z;
    int ok;

    cameraArgCount = 5;
    ok = x2_cameraCheckArgCount(act);
    if (ok != 0) {
        anchor_index = x2_vmArgGet(act, 1);
        anchor_sub_index = x2_vmArgGet(act, 2);
        raw_x = x2_vmArgGet(act, 3);
        input.x = x2_cameraCentiToFloat(raw_x);
        raw_y = x2_vmArgGet(act, 4);
        input.y = x2_cameraCentiToFloat(raw_y);
        raw_z = x2_vmArgGet(act, 5);
        input.z = x2_cameraCentiToFloat(raw_z);
        input.w = 0.0f;
        x2_cameraApplyAnchorOffset(&transformed, anchor_index, anchor_sub_index, &input);
        if (cameraCamMoveFlag == 0) {
            x2_gameWork.camera.range.cameraPosition.x = transformed.x;
            x2_gameWork.camera.range.cameraPosition.y = transformed.y;
            x2_gameWork.camera.range.cameraPosition.z = transformed.z;
        } else {
            x2_gameWork.camera.to.position.x = transformed.x;
            x2_gameWork.camera.to.position.y = transformed.y;
            x2_gameWork.camera.to.position.z = transformed.z;
        }
        cameraCamMoveFlag = 0;
        ok = 1;
    }
    return ok;
}

int x2_cameraSetCamActR(SbThread *act) {
    Vector4 transformed;
    Vector4 input;
    int anchor_index;
    int anchor_sub_index;
    int raw_x;
    int raw_y;
    int raw_z;
    int ok;

    cameraArgCount = 5;
    ok = x2_cameraCheckArgCount(act);
    if (ok != 0) {
        anchor_index = x2_vmArgGet(act, 1);
        anchor_sub_index = x2_vmArgGet(act, 2);
        raw_x = x2_vmArgGet(act, 3);
        input.x = x2_cameraCentiToFloat(raw_x);
        raw_y = x2_vmArgGet(act, 4);
        input.y = x2_cameraCentiToFloat(raw_y);
        raw_z = x2_vmArgGet(act, 5);
        input.z = x2_cameraCentiToFloat(raw_z);
        input.w = 1.0f;
        x2_cameraApplyAnchorOffset(&transformed, anchor_index, anchor_sub_index, &input);
        if (cameraCamMoveFlag == 0) {
            x2_gameWork.camera.range.cameraPosition.x = transformed.x;
            x2_gameWork.camera.range.cameraPosition.y = transformed.y;
            x2_gameWork.camera.range.cameraPosition.z = transformed.z;
        } else {
            x2_gameWork.camera.to.position.x = transformed.x;
            x2_gameWork.camera.to.position.y = transformed.y;
            x2_gameWork.camera.to.position.z = transformed.z;
        }
        cameraCamMoveFlag = 0;
        ok = 1;
    }
    return ok;
}

int x2_cameraSetCamAct2(SbThread *scriptHandle) {
    Vector4 anchorPos;
    Vector4 angles;
    Vector4 orbitPos;
    int anchorIndex;
    int anchorSubIndex;

    cameraArgCount = 5;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    anchorIndex = x2_vmArgGet(scriptHandle, 1);
    anchorSubIndex = x2_vmArgGet(scriptHandle, 2);
    angles.x = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 3));
    angles.y = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 4));
    angles.z = 0.0f;
    angles.w = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 5));
    x2_cameraAnchorGet(&anchorPos, anchorIndex, anchorSubIndex);
    x2_GetCameraPos(&orbitPos, &anchorPos, &angles);
    if (cameraCamMoveFlag == 0) {
        x2_gameWork.camera.range.cameraPosition.x = orbitPos.x;
        x2_gameWork.camera.range.cameraPosition.y = orbitPos.y;
        x2_gameWork.camera.range.cameraPosition.z = orbitPos.z;
        x2_gameWork.camera.range.angles.x = angles.x;
        x2_gameWork.camera.range.angles.y = angles.y;
        x2_gameWork.camera.range.angles.w = angles.w;
    } else {
        x2_gameWork.camera.to.position.x = orbitPos.x;
        x2_gameWork.camera.to.position.y = orbitPos.y;
        x2_gameWork.camera.to.position.z = orbitPos.z;
        x2_gameWork.camera.to.angles.x = angles.x;
        x2_gameWork.camera.to.angles.y = angles.y;
        x2_gameWork.camera.to.angles.w = angles.w;
    }
    cameraCamMoveFlag = 0;
    return 1;
}

int x2_cameraSetCamAct2R(SbThread *act) {
    Vector4 scratch;
    Vector4 input;
    Vector4 transformed;
    struct XenoActor *offset_record;
    int anchor_index;
    int anchor_sub_index;
    int raw_x;
    int raw_y;
    int raw_w;
    int ok;

    cameraArgCount = 5;
    ok = x2_cameraCheckArgCount(act);
    if (ok != 0) {
        anchor_index = x2_vmArgGet(act, 1);
        anchor_sub_index = x2_vmArgGet(act, 2);
        raw_x = x2_vmArgGet(act, 3);
        input.x = x2_cameraCentiDegToRad(raw_x);
        raw_y = x2_vmArgGet(act, 4);
        input.y = x2_cameraCentiDegToRad(raw_y);
        input.z = 0.0f;
        raw_w = x2_vmArgGet(act, 5);
        input.w = x2_cameraCentiToFloat(raw_w);
        offset_record = x2_cameraAnchorGet(&scratch, anchor_index, anchor_sub_index);
        input.x += offset_record->rotation.x;
        input.y += offset_record->rotation.y;
        x2_GetCameraPos(&transformed, &scratch, &input);
        if (cameraCamMoveFlag == 0) {
            float transformed_x = transformed.x;
            float transformed_y = transformed.y;
            float transformed_z = transformed.z;
            float input_x = input.x;
            float input_y = input.y;
            float input_w = input.w;

            x2_gameWork.camera.range.angles.w = input_w;
            x2_gameWork.camera.range.cameraPosition.y = transformed_y;
            x2_gameWork.camera.range.cameraPosition.z = transformed_z;
            x2_gameWork.camera.range.angles.x = input_x;
            x2_gameWork.camera.range.angles.y = input_y;
            x2_gameWork.camera.range.cameraPosition.x = transformed_x;
        } else {
            float transformed_x = transformed.x;
            float transformed_y = transformed.y;
            float transformed_z = transformed.z;
            float input_x = input.x;
            float input_y = input.y;
            float input_w = input.w;

            x2_gameWork.camera.to.angles.w = input_w;
            x2_gameWork.camera.to.position.y = transformed_y;
            x2_gameWork.camera.to.position.z = transformed_z;
            x2_gameWork.camera.to.angles.x = input_x;
            x2_gameWork.camera.to.angles.y = input_y;
            x2_gameWork.camera.to.position.x = transformed_x;
        }
        cameraCamMoveFlag = 0;
        ok = 1;
    }
    return ok;
}

int x2_cameraSetCamAct3(SbThread *scriptHandle) {
    Vector4 startAnchor;
    Vector4 endAnchor;
    float blend;
    float offsetX;
    float offsetY;
    float offsetZ;
    float posX;
    float posY;
    float posZ;
    int startIndex;
    int startSubIndex;
    int endIndex;
    int endSubIndex;
    int centiOffsetX;
    int centiOffsetY;
    int centiOffsetZ;
    int blendRaw;

    cameraArgCount = 8;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    startIndex = x2_vmArgGet(scriptHandle, 1);
    startSubIndex = x2_vmArgGet(scriptHandle, 2);
    endIndex = x2_vmArgGet(scriptHandle, 3);
    endSubIndex = x2_vmArgGet(scriptHandle, 4);
    centiOffsetX = x2_vmArgGet(scriptHandle, 5);
    centiOffsetY = x2_vmArgGet(scriptHandle, 6);
    centiOffsetZ = x2_vmArgGet(scriptHandle, 7);
    blendRaw = x2_vmArgGet(scriptHandle, 8);
    x2_cameraAnchorGet(&startAnchor, startIndex, startSubIndex);
    blend = blendRaw;
    x2_cameraAnchorGet(&endAnchor, endIndex, endSubIndex);
    offsetX = x2_cameraCentiToFloat(centiOffsetX);
    posX = (endAnchor.x - startAnchor.x) * blend + startAnchor.x + offsetX;
    offsetY = x2_cameraCentiToFloat(centiOffsetY);
    posY = (endAnchor.y - startAnchor.y) * blend + startAnchor.y + offsetY;
    offsetZ = x2_cameraCentiToFloat(centiOffsetZ);
    posZ = (endAnchor.z - startAnchor.z) * blend + startAnchor.z + offsetZ;
    if (cameraCamMoveFlag == 0) {
        x2_gameWork.camera.range.cameraPosition.x = posX;
        x2_gameWork.camera.range.cameraPosition.y = posY;
        x2_gameWork.camera.range.cameraPosition.z = posZ;
    } else {
        x2_gameWork.camera.to.position.x = posX;
        x2_gameWork.camera.to.position.y = posY;
        x2_gameWork.camera.to.position.z = posZ;
    }
    cameraCamMoveFlag = 0;
    return 1;
}

int x2_cameraOffsCamPos(SbThread *scriptHandle) {
    float posX;
    float posY;
    float posZ;

    cameraArgCount = 3;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    posX = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 1));
    posY = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 2));
    posZ = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 3));
    posX += x2_gameWork.camera.range.cameraPosition.x;
    posY += x2_gameWork.camera.range.cameraPosition.y;
    posZ += x2_gameWork.camera.range.cameraPosition.z;
    if (cameraCamMoveFlag == 0) {
        x2_gameWork.camera.range.cameraPosition.x = posX;
        x2_gameWork.camera.range.cameraPosition.y = posY;
        x2_gameWork.camera.range.cameraPosition.z = posZ;
    } else {
        x2_gameWork.camera.to.position.x = posX;
        x2_gameWork.camera.to.position.y = posY;
        x2_gameWork.camera.to.position.z = posZ;
    }
    cameraCamMoveFlag = 0;
    return 1;
}

int x2_cameraOffsCamAng(SbThread *scriptHandle) {
    Vector4 angles;

    cameraArgCount = 3;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    angles.x = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 1));
    angles.y = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 2));
    angles.z = 0.0f;
    angles.w = x2_cameraCentiToFloat(x2_vmArgGet(scriptHandle, 3));
    angles.x += x2_gameWork.camera.range.angles.x;
    angles.y += x2_gameWork.camera.range.angles.y;
    angles.w += x2_gameWork.camera.range.angles.w;
    if (cameraCamMoveFlag == 0) {
        x2_gameWork.camera.range.angles.x = angles.x;
        x2_gameWork.camera.range.angles.y = angles.y;
        x2_gameWork.camera.range.angles.w = angles.w;
        x2_GetCameraPos(&x2_gameWork.camera.range.cameraPosition, &x2_gameWork.camera.range.lookAt, &angles);
    } else {
        x2_gameWork.camera.to.angles.x = angles.x;
        x2_gameWork.camera.to.angles.y = angles.y;
        x2_gameWork.camera.to.angles.w = angles.w;
        x2_GetCameraPos(&x2_gameWork.camera.to.position, &x2_gameWork.camera.to.lookAt, &angles);
    }
    cameraCamMoveFlag = 0;
    return 1;
}

int x2_cameraCamLock(SbThread *value) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(value) != 0) {
        x2_gameWork.camera.slot[1].duration = 0;
        return 1;
    }
    return 0;
}

int x2_cameraMoveRefMode(SbThread *scriptHandle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    cameraRefMoveFlag = 1;
    cameraMoveMode |= CAMERA_MOVE_REF;
    return 1;
}

int x2_cameraMoveCamMode(SbThread *scriptHandle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    cameraCamMoveFlag = 1;
    cameraMoveMode |= CAMERA_MOVE_CAM;
    return 1;
}

int x2_cameraMove(SbThread *act) {
    int ok;
    int blend_mode;
    int ease_mode;
    int frames;

    cameraArgCount = 3;
    ok = x2_cameraCheckArgCount(act);
    if (ok != 0) {
        blend_mode = x2_vmArgGet(act, 1);
        ease_mode = x2_vmArgGet(act, 2);
        frames = x2_vmArgGet(act, 3);
        if (cameraMoveMode == 0) {
            cameraMoveMode = 3;
        }
        x2_cameraApplySlots(cameraMoveMode, blend_mode, ease_mode, frames);
        cameraMoveMode = 0;
        ok = 1;
    }
    return ok;
}

int x2_cameraWaitMoveRef(SbThread *scriptHandle, int *waitFlag) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    if (x2_gameWork.camera.slot[0].fraction < 1.0f) {
        *waitFlag = 1;
    }
    return 1;
}

int x2_cameraWaitMoveCam(SbThread *handle, int *flag) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    if (x2_gameWork.camera.slot[1].fraction < 1.0f) {
        *flag = 1;
    }
    return 1;
}

int x2_cameraMoveRefStop(SbThread *handle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    x2_gameWork.camera.slot[0].progress = 0;
    x2_gameWork.camera.slot[0].duration = 0;
    return 1;
}

int x2_cameraMoveCamStop(SbThread *handle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    x2_gameWork.camera.slot[1].progress = 0;
    x2_gameWork.camera.slot[1].duration = 0;
    return 1;
}

int x2_cameraMovePersStop(SbThread *scriptHandle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    x2_gameWork.camera.slot[2].progress = 0;
    x2_gameWork.camera.slot[2].duration = 0;
    return 1;
}

int x2_cameraMoveBankStop(SbThread *scriptHandle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    x2_gameWork.camera.slot[3].progress = 0;
    x2_gameWork.camera.slot[3].duration = 0.0f;
    return 1;
}

int x2_cameraShake(SbThread *scriptHandle) {
    float amplitude;
    float step;
    int shakeMode;
    int paramA;
    int paramC;
    int frames;

    cameraArgCount = 5;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    shakeMode = x2_vmArgGet(scriptHandle, 1);
    amplitude = x2_cameraCentiDegToRad(x2_vmArgGet(scriptHandle, 2));
    paramA = x2_vmArgGet(scriptHandle, 3);
    paramC = x2_vmArgGet(scriptHandle, 4);
    frames = x2_vmArgGet(scriptHandle, 5);
    step = zgs_console_div(amplitude, x2_I2F(frames));
    x2_gameWork.camera.shakeFlags = shakeMode;
    if (shakeMode & CAMERA_SHAKE_CHANNEL_A) {
        x2_gameWork.camera.waves[0].value = amplitude;
        x2_gameWork.camera.waves[0].step = step;
        x2_gameWork.camera.waves[0].period = paramA;
        x2_gameWork.camera.waves[0].phase = 0;
        x2_gameWork.camera.waves[0].hold = paramC;
        x2_gameWork.camera.waves[0].remaining = frames;
    }
    if (shakeMode & CAMERA_SHAKE_CHANNEL_B) {
        x2_gameWork.camera.waves[1].value = amplitude;
        x2_gameWork.camera.waves[1].step = step;
        x2_gameWork.camera.waves[1].period = paramA;
        x2_gameWork.camera.waves[1].hold = paramC;
        x2_gameWork.camera.waves[1].remaining = frames;
    }
    if (shakeMode & CAMERA_SHAKE_CHANNEL_C) {
        x2_gameWork.camera.waves[2].value = amplitude;
        x2_gameWork.camera.waves[2].step = step;
        x2_gameWork.camera.waves[2].period = paramA;
        x2_gameWork.camera.waves[2].hold = paramC;
        x2_gameWork.camera.waves[2].remaining = frames;
    }
    return 1;
}

int x2_cameraHandShake(SbThread *scriptHandle) {
    cameraArgCount = 0;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    x2_gameWork.camera.sway[2] = 0;
    x2_gameWork.camera.shakeFlags ^= 8;
    x2_gameWork.camera.sway[3] = 0;
    x2_gameWork.camera.sway[0] = 0;
    x2_gameWork.camera.sway[1] = 0;
    return 1;
}

int x2_cameraSetBank(SbThread *handle) {
    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    x2_gameWork.camera.range.lookAt.w = x2_cameraCentiDegToRad(x2_vmArgGet(handle, 1));
    return 1;
}

int x2_cameraSetPers(SbThread *handle) {
    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(handle) == 0) {
        return 0;
    }
    x2_gameWork.camera.range.cameraPosition.w = x2_cameraCentiDegToRad(x2_vmArgGet(handle, 1));
    return 1;
}

int x2_cameraMoveBank(SbThread *act) {
    int angle_raw;
    int bank_byte;
    int bank_raw;
    int ok;

    cameraArgCount = 3;
    ok = x2_cameraCheckArgCount(act);
    if (ok != 0) {
        angle_raw = x2_vmArgGet(act, 1);
        bank_byte = x2_vmArgGet(act, 2);
        bank_raw = x2_vmArgGet(act, 3);
        x2_gameWork.camera.to.lookAt.w = x2_cameraCentiDegToRad(angle_raw);
        x2_gameWork.camera.slot[3].easeMode = bank_byte;
        x2_gameWork.camera.slot[3].blendMode = 0;
        x2_gameWork.camera.slot[3].fraction = 0;
        x2_gameWork.camera.slot[3].progress = 0;
        x2_gameWork.camera.slot[3].duration = x2_I2F(bank_raw);
        ok = 1;
    }
    return ok;
}

int x2_cameraMovePers(SbThread *scriptHandle) {
    int angleCenti;
    int persByte;
    int persRaw;
    int ok;

    cameraArgCount = 3;
    ok = x2_cameraCheckArgCount(scriptHandle);
    if (ok != 0) {
        angleCenti = x2_vmArgGet(scriptHandle, 1);
        persByte = x2_vmArgGet(scriptHandle, 2);
        persRaw = x2_vmArgGet(scriptHandle, 3);
        x2_gameWork.camera.to.position.w = x2_cameraCentiDegToRad(angleCenti);
        x2_gameWork.camera.slot[2].easeMode = persByte;
        x2_gameWork.camera.slot[2].blendMode = 0;
        x2_gameWork.camera.slot[2].fraction = 0;
        x2_gameWork.camera.slot[2].progress = 0;
        x2_gameWork.camera.slot[2].duration = x2_I2F(persRaw);
        ok = 1;
    }
    return ok;
}

int x2_cameraGetRefPos(SbThread *scriptHandle) {
    int *outWords;
    float refPosY;
    float refPosZ;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    outWords = x2_vmEntryGet(scriptHandle, x2_vmArgGet(scriptHandle, 1));
    refPosY = x2_gameWork.camera.range.lookAt.y;
    refPosZ = x2_gameWork.camera.range.lookAt.z;
    outWords[0] = x2_cameraFloatToCenti(x2_gameWork.camera.range.lookAt.x);
    outWords[1] = x2_cameraFloatToCenti(refPosY);
    outWords[2] = x2_cameraFloatToCenti(refPosZ);
    return 1;
}

int x2_cameraGetRefAng(SbThread *scriptHandle) {
    int *outWords;
    float angleY;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    outWords = x2_vmEntryGet(scriptHandle, x2_vmArgGet(scriptHandle, 1));
    angleY = x2_gameWork.camera.range.angles.y;
    outWords[0] = x2_cameraRadToCentiDeg(x2_gameWork.camera.range.angles.x);
    outWords[1] = x2_cameraRadToCentiDeg(angleY);
    return 1;
}

int x2_cameraGetCamPos(SbThread *scriptHandle) {
    int *outWords;
    float camPosY;
    float camPosZ;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    outWords = x2_vmEntryGet(scriptHandle, x2_vmArgGet(scriptHandle, 1));
    camPosY = x2_gameWork.camera.range.cameraPosition.y;
    camPosZ = x2_gameWork.camera.range.cameraPosition.z;
    outWords[0] = x2_cameraFloatToCenti(x2_gameWork.camera.range.cameraPosition.x);
    outWords[1] = x2_cameraFloatToCenti(camPosY);
    outWords[2] = x2_cameraFloatToCenti(camPosZ);
    return 1;
}

int x2_cameraGetCamAng(SbThread *scriptHandle) {
    int *outWords;
    float camAngleY;
    float camAngleW;

    cameraArgCount = 1;
    if (x2_cameraCheckArgCount(scriptHandle) == 0) {
        return 0;
    }
    outWords = x2_vmEntryGet(scriptHandle, x2_vmArgGet(scriptHandle, 1));
    camAngleY = x2_gameWork.camera.range.angles.y;
    camAngleW = x2_gameWork.camera.range.angles.w;
    outWords[0] = x2_cameraRadToCentiDeg(x2_gameWork.camera.range.angles.x);
    outWords[1] = x2_cameraRadToCentiDeg(camAngleY);
    outWords[2] = x2_cameraFloatToCenti(camAngleW);
    return 1;
}

extern SbNativeMethod x2_cameraNatives[];
extern char x2_cameraModuleName[];

void x2_cameraRegisterNatives(void) {
    x2_sbNativeOwnerAdd(x2_cameraModuleName, x2_cameraNatives);
    cameraRefMoveFlag = 0;
    cameraCamMoveFlag = 0;
    cameraMoveMode = 0;
}
unsigned char x2_cameraNativeSetPersName[8] = "SetPers";
unsigned char x2_cameraNativeSetBankName[8] = "SetBank";
unsigned char x2_cameraNativeShakeName[8] = "Shake";
unsigned char x2_cameraNativeMoveName[8] = "Move";
unsigned char x2_cameraNativeCamLockName[8] = "CamLock";
unsigned char x2_cameraNativeRefLockName[8] = "RefLock";
unsigned char x2_cameraNativeCfNorthName[8] = "cfNorth";
unsigned char x2_cameraNativeCfHokanName[8] = "cfHokan";
unsigned char x2_cameraNativeCfLockName[8] = "cfLock";
unsigned char x2_cameraNativeCfCamIDName[8] = "cfCamID";
unsigned char x2_cameraNativeCfSetName[8] = "cfSet";
unsigned char x2_cameraNativeModeName[8] = "mode";
unsigned char x2_cameraNativeResetName[8] = "reset";
char x2_cameraModuleName[8] = "camera";

const f32 x2_cameraCentiScale = 0.00999999978f;
const f32 x2_cameraRadPerCentiDeg = 0.000174532935f;
const f32 x2_cameraRadPerCentiDegDiv = 0.000174532935f;

/* .data of this file (0x3E7040-0x3E71E8): the camera script natives. */

/* Camera reference position: x = 0, y = 0, z = -10, w = 1. */
Vector4 x2_cameraRefAngOffset = {0.0f, 0.0f, -10.0f, 1.0f};

/* Native table of the camera module. */
SbNativeMethod x2_cameraNatives[51] = {{x2_cameraNativeResetName, x2_cameraReset},
                                    {x2_cameraNativeModeName, x2_cameraMode},
                                    {"AngleMode", x2_cameraAngleMode},
                                    {"PosReset", x2_cameraPosReset},
                                    {x2_cameraNativeCfSetName, x2_cameraCfSet},
                                    {"cfChange", x2_cameraCfChange},
                                    {"cfRotRange", x2_cameraCfRotRange},
                                    {"cfRangeMode", x2_cameraCfRangeMode},
                                    {x2_cameraNativeCfCamIDName, x2_cameraCfCamId},
                                    {x2_cameraNativeCfLockName, x2_cameraCfLock},
                                    {"cfSelectCHG", x2_cameraCfSelectChg},
                                    {x2_cameraNativeCfHokanName, x2_cameraCfHokan},
                                    {"cfBattleCam", x2_cameraCfBattleCam},
                                    {x2_cameraNativeCfNorthName, x2_cameraCfNorth},
                                    {"SetRefPos", x2_cameraSetRefPos},
                                    {"SetRefAct", x2_cameraSetRefAct},
                                    {"SetRefActR", x2_cameraSetRefActR},
                                    {"SetRefAng", x2_cameraSetRefAng},
                                    {x2_cameraNativeRefLockName, x2_cameraRefLock},
                                    {"SetRefCamActR", x2_cameraSetRefCamActR},
                                    {"SetRefCamAct3R", x2_cameraSetRefCamAct3R},
                                    {"SetCamPos", x2_cameraSetCamPos},
                                    {"SetCamAng", x2_cameraSetCamAng},
                                    {"SetCamAct", x2_cameraSetCamAct},
                                    {"SetCamActR", x2_cameraSetCamActR},
                                    {"SetCamAct2", x2_cameraSetCamAct2},
                                    {"SetCamAct2R", x2_cameraSetCamAct2R},
                                    {"SetCamAct3", x2_cameraSetCamAct3},
                                    {"OffsCamPos", x2_cameraOffsCamPos},
                                    {"OffsCamAng", x2_cameraOffsCamAng},
                                    {x2_cameraNativeCamLockName, x2_cameraCamLock},
                                    {"MoveRefMode", x2_cameraMoveRefMode},
                                    {"MoveCamMode", x2_cameraMoveCamMode},
                                    {x2_cameraNativeMoveName, x2_cameraMove},
                                    {"WaitMoveRef", x2_cameraWaitMoveRef},
                                    {"WaitMoveCam", x2_cameraWaitMoveCam},
                                    {"MoveRefStop", x2_cameraMoveRefStop},
                                    {"MoveCamStop", x2_cameraMoveCamStop},
                                    {"MovePersStop", x2_cameraMovePersStop},
                                    {"MoveBankStop", x2_cameraMoveBankStop},
                                    {x2_cameraNativeShakeName, x2_cameraShake},
                                    {"HandShake", x2_cameraHandShake},
                                    {x2_cameraNativeSetBankName, x2_cameraSetBank},
                                    {x2_cameraNativeSetPersName, x2_cameraSetPers},
                                    {"MoveBank", x2_cameraMoveBank},
                                    {"MovePers", x2_cameraMovePers},
                                    {"GetRefPos", x2_cameraGetRefPos},
                                    {"GetRefAng", x2_cameraGetRefAng},
                                    {"GetCamPos", x2_cameraGetCamPos},
                                    {"GetCamAng", x2_cameraGetCamAng},
                                    {0, 0}};
