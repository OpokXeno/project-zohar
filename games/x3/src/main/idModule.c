#include "common.h"
#include "main/undulateFlags.h"
#include "main/find_native_method.h"

typedef int s32;

/* Native with an empty body: the script call has no effect. */
void x3_sbNativeIgnoredCall(void) {}

s32 x3_VM_PLUGIN_CNT_GET();
s32 x3_vmArgGet(s32 vm, s32 argIndex);
s32 x3_sbSlotJumpRequest(s32 vm, s32 jumpCode);
void x3_elevatorSetActive(s32 elevatorIndex, s32 bitIsSet);
s32 x3_elevatorFindById();

/* Native "elvActive": sets bit 0 (active) of the flags of the elevator of argument 1 to argument 2; needs exactly 2
 * arguments. Returns 1, or 0 after a jump request for a bad argument count or elevatorIndex. */
s32 x3_elevatorActiveSetNative(s32 vm) {
    s32 elevatorIndex;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 2) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    elevatorIndex = x3_elevatorFindById(x3_vmArgGet(vm, 1));
    if (elevatorIndex == -1) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    x3_elevatorSetActive(elevatorIndex, x3_vmArgGet(vm, 2));
    return 1;
}

void x3_elevatorSetExitOpen(s32 elevatorIndex, s32 bitIsSet);

/* Native "elvNoOut": sets bit 1 (no exit) of the flags of the elevator of argument 1 to argument 2; needs exactly 2
 * arguments. Returns 1, or 0 after a jump request for a bad argument count or elevatorIndex. */
s32 x3_elevatorNoExitSetNative(s32 vm) {
    s32 elevatorIndex;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 2) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    elevatorIndex = x3_elevatorFindById(x3_vmArgGet(vm, 1));
    if (elevatorIndex == -1) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    x3_elevatorSetExitOpen(elevatorIndex, x3_vmArgGet(vm, 2));
    return 1;
}

s32 x3_elevatorStartMove();
s32 x3_vmArgTagGet();

/* Argument block of elevatorMoveStartNative, passed to elevatorStartMove as a whole. */
struct VmArgRecord {
    /* 0x00 */ s32 hasVmArgSecond;
    /* 0x04 */ s32 vmArgSecond;
    /* 0x08 */ s32 hasVmArgThird;
    /* 0x0C */ s32 vmArgThird;
    /* 0x10 */ s32 hasVmArgFourth;
    /* 0x14 */ s32 vmArgFourth;
    /* 0x18 */ s32 vmArgFifth;
    /* 0x1C */ s32 slotId;
};

/* Native "elvMove": starts a move of the elevator (argument 1 is its id) to x, y, z (arguments 2-4, hundredths,
   each optional: an omitted one keeps the present coordinate, present only when its tag (vmArgTagGet) is set) in
   argument 5 frames. Needs exactly 5 arguments. */
s32 x3_elevatorMoveStartNative(s32 vm) {
    struct VmArgRecord startCallArgs;
    s32 slotId;
    s32 slotNumber;

    /* kept: the comma form orders the elevatorIndex lookup inside the guard; the split form is NOTSTRICT. */
    if ((x3_VM_PLUGIN_CNT_GET(vm) != 5) ||
        (slotId = x3_vmArgGet(vm, 1), slotNumber = x3_elevatorFindById(slotId), (slotNumber == -1))) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    if (x3_vmArgTagGet(vm, 2) != 0) {
        startCallArgs.hasVmArgSecond = 1;
        startCallArgs.vmArgSecond = x3_vmArgGet(vm, 2);
    } else {
        startCallArgs.hasVmArgSecond = 0;
        startCallArgs.vmArgSecond = 0;
    }
    if (x3_vmArgTagGet(vm, 3) != 0) {
        startCallArgs.hasVmArgThird = 1;
        startCallArgs.vmArgThird = x3_vmArgGet(vm, 3);
    } else {
        startCallArgs.hasVmArgThird = 0;
        startCallArgs.vmArgThird = 0;
    }
    if (x3_vmArgTagGet(vm, 4) != 0) {
        startCallArgs.hasVmArgFourth = 1;
        startCallArgs.vmArgFourth = x3_vmArgGet(vm, 4);
    } else {
        startCallArgs.hasVmArgFourth = 0;
        startCallArgs.vmArgFourth = 0;
    }
    startCallArgs.vmArgFifth = x3_vmArgGet(vm, 5);
    startCallArgs.slotId = slotId;
    x3_elevatorStartMove(slotNumber, &startCallArgs.hasVmArgSecond);
    return 1;
}

void x3_elevatorSetBox(s32 elevatorIndex, s32 *boxWords);

/* Native "elvSetBox": passes arguments 2 and 3 as boxWords to elevatorSetBox for the elevator of argument 1; needs
 * exactly 3 arguments. */
s32 x3_elevatorBoxSetNative(s32 vm) {
    s32 elevatorIndex;
    s32 boxWords[2];

    if (x3_VM_PLUGIN_CNT_GET(vm) != 3) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    elevatorIndex = x3_elevatorFindById(x3_vmArgGet(vm, 1));
    if (elevatorIndex == -1) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    boxWords[0] = x3_vmArgGet(vm, 2);
    boxWords[1] = x3_vmArgGet(vm, 3);
    x3_elevatorSetBox(elevatorIndex, boxWords);
    return 1;
}

void x3_slopeSetSpeedMode(s32 vectorIndex, s32 *callArgs);

/* Native "slopeSet": sets undulate point (argument 1, 1-based) from three arguments through slopeSetSpeedMode; needs
 * exactly 4 arguments. */
s32 x3_undulateVectorSetInScaleNative(s32 vm) {
    s32 vectorIndex;
    s32 scriptVectorNumber;
    s32 callArgs[3];

    if (x3_VM_PLUGIN_CNT_GET(vm) != 4) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    scriptVectorNumber = x3_vmArgGet(vm, 1);
    if ((unsigned int)(scriptVectorNumber - 1) >= 16) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    vectorIndex = scriptVectorNumber - 1;
    /* kept: this copy decides the argument register of the call below */
    scriptVectorNumber = vectorIndex;
    callArgs[0] = x3_vmArgGet(vm, 2);
    callArgs[1] = x3_vmArgGet(vm, 3);
    callArgs[2] = x3_vmArgGet(vm, 4);
    x3_slopeSetSpeedMode(scriptVectorNumber, callArgs);
    return 1;
}

void x3_slopeSetConstantMode(s32 vectorIndex, s32 *callArgs);

/* Native "slopeSpeed": sets undulate point (argument 1, 1-based) from three arguments through slopeSetConstantMode;
 * needs exactly 4 arguments. */
s32 x3_undulateVectorSetPointScaleNative(s32 vm) {
    s32 vectorIndex;
    s32 scriptVectorNumber;
    s32 callArgs[3];

    if (x3_VM_PLUGIN_CNT_GET(vm) != 4) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    scriptVectorNumber = x3_vmArgGet(vm, 1);
    if ((unsigned int)(scriptVectorNumber - 1) >= 16) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    vectorIndex = scriptVectorNumber - 1;
    /* kept: this copy decides the argument register of the call below */
    scriptVectorNumber = vectorIndex;
    callArgs[0] = x3_vmArgGet(vm, 2);
    callArgs[1] = x3_vmArgGet(vm, 3);
    callArgs[2] = x3_vmArgGet(vm, 4);
    x3_slopeSetConstantMode(scriptVectorNumber, callArgs);
    return 1;
}

void x3_slopeSetStreamActors(s32 vectorIndex, s32 enabled);

/* Native "slopeoff": enables or disables undulate point (argument 1, 1-based) with argument 2; needs exactly 2
 * arguments. */
s32 x3_undulateVectorEnableNative(s32 vm) {
    s32 vectorIndex;
    s32 scriptVectorNumber;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 2) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    scriptVectorNumber = x3_vmArgGet(vm, 1);
    if ((unsigned int)(scriptVectorNumber - 1) >= 16) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    vectorIndex = scriptVectorNumber - 1;
    /* kept: this copy decides the argument register of the call below */
    scriptVectorNumber = vectorIndex;
    x3_slopeSetStreamActors(scriptVectorNumber, x3_vmArgGet(vm, 2));
    return 1;
}

void x3_keepOffSet(s32 flagNumber, s32 flagBits);

/* Native "keepoff": sets undulate flag (argument 1, 1-based, up to 32) to the low byte of argument 2; needs exactly 2
 * arguments. */
s32 x3_undulateFlagSetNative(s32 vm) {
    s32 flagNumber;
    s32 flagBits;
    s32 scriptFlagNumber;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 2) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    scriptFlagNumber = x3_vmArgGet(vm, 1);
    flagBits = (unsigned char)x3_vmArgGet(vm, 2);
    flagNumber = scriptFlagNumber - 1;
    if ((unsigned int)flagNumber >= 32) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    x3_keepOffSet(flagNumber, flagBits);
    return 1;
}

/* Native "camxid": sets or clears bit argument 1 - 1 of the 32-bit flag mask (cameraAreaMaskSetBit) according to the
   low byte of argument 2; needs exactly 2 arguments. */
s32 x3_undulateMaskBitSetNative(s32 vm) {
    s32 flagNumber;
    s32 flagBits;
    s32 scriptFlagNumber;

    if (x3_VM_PLUGIN_CNT_GET(vm) != 2) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    scriptFlagNumber = x3_vmArgGet(vm, 1);
    flagBits = (unsigned char)x3_vmArgGet(vm, 2);
    flagNumber = scriptFlagNumber - 1;
    if ((unsigned int)flagNumber >= 32) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    x3_cameraAreaMaskSetBit(flagNumber, flagBits);
    return 1;
}

s32 x3_mapSoundAreaSelect(s32);

/* Native "seid": binds the static collision object to the record of group 0x700 with the keep id of argument 1
   (mapSoundAreaSelect); needs exactly 1 argument. */
s32 x3_staticCollisionBindNative(s32 vm) {
    s32 mapGroupId;

    if (x3_VM_PLUGIN_CNT_GET() != 1) {
        x3_sbSlotJumpRequest(vm, 2);
        return 0;
    }
    mapGroupId = x3_vmArgGet(vm, 1);
    x3_mapSoundAreaSelect(mapGroupId);
    return 1;
}



typedef unsigned char u8;

extern SbNativeMethod x3_idNativeTable[];
extern char x3_gIdModuleName[];
s32 x3_sbNativeOwnerAdd(const char *name, void *methods);

/* Registers the id module native table idNativeTable (elevators and undulate data of the collision mesh) under the
   module name gIdModuleName with sbNativeOwnerAdd. */
void x3_sbRegisterIdNatives(void) {
    x3_sbNativeOwnerAdd(x3_gIdModuleName, x3_idNativeTable);
}

s32 x3_storyProgressGet(void);

/* Story progress tier (not part of the id module): from the story progress number 0 below 116, 1 from 116, 2 from 347
   up to 375, 3 from 376. */
s32 x3_storyProgressTierGet(void) {
    s32 storyProgress = x3_storyProgressGet();
    s32 progressTier = 0;

    if (storyProgress >= 116) {
        progressTier = 1;
        if (storyProgress >= 347) {
            progressTier = storyProgress < 376 ? 2 : 3;
        }
    }
    return progressTier;
}

void x3_battleBenchMainLoop(void);

/* Debug helper (not part of the id module): prints the "KomatsuTest" banner, then runs the test hook
 * battleBenchMainLoop. */
void x3_debugPrintTestBanner(void) {
    printf("KomatsuTest\n");
    x3_battleBenchMainLoop();
}

extern char x3_gDebugNewline[];

/* Debug helper (not part of the id module): formats a message with vsprintf into a 256-byte buffer, prints it, then
   prints the newline gDebugNewline. */
void x3_debugPrintf(const char *format, ...) {
    va_list formatArgs;
    u8 messageBuffer[0x100];
    va_start(formatArgs, format);

    vsprintf(messageBuffer, format, formatArgs);
    printf(messageBuffer);
    printf(x3_gDebugNewline);
}

s32 x3_elevatorActiveSetNative();
s32 x3_elevatorNoExitSetNative();
s32 x3_elevatorMoveStartNative(s32 vm);
s32 x3_elevatorBoxSetNative();
s32 x3_undulateVectorSetInScaleNative();
s32 x3_undulateVectorSetPointScaleNative();
s32 x3_undulateVectorEnableNative();
s32 x3_undulateFlagSetNative();
s32 x3_undulateMaskBitSetNative();
s32 x3_staticCollisionBindNative(s32 vm);
extern char x3_gNameElvActiveText[];
extern char x3_gNameElvNoOutText[];
extern char x3_gNameElvMoveText[];
extern char x3_gNameElvSetBoxText[];
extern char x3_gNameSlopeSetText[];
extern char x3_gNameSlopeSpeedText[];
extern char x3_gNameSlopeoffText[];
extern char x3_gNameKeepoffText[];
extern char x3_gNameCamxidText[];
extern char x3_gNameSeidText[];

SbNativeMethod x3_idNativeTable[11] = {
    {x3_gNameElvActiveText, x3_elevatorActiveSetNative, 0},
    {x3_gNameElvNoOutText, x3_elevatorNoExitSetNative, 0},
    {x3_gNameElvMoveText, x3_elevatorMoveStartNative, 0},
    {x3_gNameElvSetBoxText, x3_elevatorBoxSetNative, 0},
    {x3_gNameSlopeSetText, x3_undulateVectorSetInScaleNative, 0},
    {x3_gNameSlopeSpeedText, x3_undulateVectorSetPointScaleNative, 0},
    {x3_gNameSlopeoffText, x3_undulateVectorEnableNative, 0},
    {x3_gNameKeepoffText, x3_undulateFlagSetNative, 0},
    {x3_gNameCamxidText, x3_undulateMaskBitSetNative, 0},
    {x3_gNameSeidText, x3_staticCollisionBindNative, 0},
    {0, 0, 0},
};

char x3_gDebugNewline[4] = "\n";
