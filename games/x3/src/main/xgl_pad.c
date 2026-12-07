#include "common.h"
#include "shared.h"
#include "main/xgl_pad.h"

extern PadRecord x3_PadData[2];
static unsigned char gPadDmaBuffer[512];
int scePadInit(int mode);
void scePadPortOpen(int port, int slot, unsigned char *dma_buffer);
void x3_xglPadSetDefaults(void);
void x3_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval);

/* Initial pad setup: opens both ports, clears both PadData records, maps bit i of buttonMap to 1 << i, and sets the
 * d-pad pressure dead zones (64) and the four axis dead zones (32). */
void x3_xglPadInitial(void) {
    unsigned int clearedByteCount;
    unsigned char *portZeroRecordBytes;
    unsigned char *portOneRecordBytes;
    int buttonBit;
    int buttonIndex;
    int deadZoneIndex;

    scePadInit(0);
    scePadPortOpen(0, 0, gPadDmaBuffer);
    scePadPortOpen(1, 0, gPadDmaBuffer + 256);

    portZeroRecordBytes = (unsigned char *)&x3_PadData[0];
    portOneRecordBytes = (unsigned char *)&x3_PadData[1];
    for (clearedByteCount = 0; clearedByteCount < sizeof(PadRecord); ++clearedByteCount) {
        *portZeroRecordBytes++ = 0;
        *portOneRecordBytes++ = 0;
    }

    x3_xglPadSetDefaults();

    buttonBit = 1;
    for (buttonIndex = 0; buttonIndex < 8; ++buttonIndex) {
        x3_PadData[0].buttonMap[buttonIndex] = buttonBit;
        x3_PadData[1].buttonMap[buttonIndex] = buttonBit;
        buttonBit <<= 1;
    }

    x3_PadData[0].horizontalDeadZone = 64;
    x3_PadData[0].verticalDeadZone = 64;
    x3_PadData[1].horizontalDeadZone = 64;
    x3_PadData[1].verticalDeadZone = 64;
    for (deadZoneIndex = 0; deadZoneIndex < 4; ++deadZoneIndex) {
        x3_PadData[0].axisDeadZone[deadZoneIndex] = 32;
        x3_PadData[1].axisDeadZone[deadZoneIndex] = 32;
    }
}

/* Sets the auto-repeat of one port (both ports for -1): mask, interval (capped at 127) and delay (capped at 128), with
 * the repeat counter at -delay. */
void x3_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval) {
    PadRecord *pad;

    if (port == -1) {
        x3_xglPadSetRepeat(0, mask, delay, interval);
        x3_xglPadSetRepeat(1, mask, delay, interval);
        return;
    }
    pad = &x3_PadData[port];
    if (delay > 128) {
        delay = 128;
    }
    if (interval >= 128) {
        interval = 127;
    }
    pad->repeatMask = mask;
    pad->repeatInterval = interval;
    pad->repeatDelay = delay;
    pad->repeatCounter = -delay;
}

/* Sets the repeat mask of the button group at +0x68 of a pad, or of both pads for port -1. */
void x3_xglPadSetGroupRepeat(int port, unsigned short mask) {
    if (port == -1) {
        x3_xglPadSetGroupRepeat(0, mask);
        x3_xglPadSetGroupRepeat(1, mask);
        return;
    }
    x3_PadData[port].groupRepeatMask = mask;
}

typedef int s32;

void x3_xglPadSetGroupRepeat(int port, unsigned short mask);

/* Sets the default repeat (mask 0xF000, delay 5, interval 1) and the group repeat mask (0xF0F0) on both ports. */
void x3_xglPadSetDefaults(void) {
    x3_xglPadSetRepeat(-1, 0xF000U, 5, 1);
    x3_xglPadSetGroupRepeat(-1, 0xF0F0);
}

/* Controller setup state machine (PadRecord.setupState). */
#define PAD_SETUP_PROBE 0
#define PAD_TYPE_DIGITAL 0x40

#define PAD_SETUP_SET_MAIN_MODE 0x41
#define PAD_SETUP_WAIT_MAIN_MODE 0x42
#define PAD_TYPE_DUALSHOCK 0x70

#define PAD_SETUP_WAIT_ALIGN 0x71
#define PAD_SETUP_PRESSURE_INFO 0x80
#define PAD_SETUP_PRESSURE_ENTER 0x81
#define PAD_SETUP_WAIT_PRESSURE 0x82
#define PAD_SETUP_READY 0xff
/* scePadGetState results. */
#define PAD_STATE_ERROR 7
#define PAD_STATE_STABLE 6
#define PAD_PORT_COUNT 2 /* the two controller ports; the loop of xglPadRead */

#define PAD_STATE_EXECCMD 5
#define PAD_ID_DIGITAL 4      /* scePadInfoMode current id of a digital pad */
#define PAD_ID_ANALOG 7       /* current id of an analog (DualShock) pad */
#define PAD_INFO_MODE_TABLE 4 /* scePadInfoMode term: the mode table of the pad */
#define PAD_STATE_FINDCTP1 2  /* scePadGetState: the controller is being searched */

#define PAD_TYPE_MASK 0xf0
#define PAD_TYPE_MOUSE 0x10
#define PAD_TYPE_NEGCON 0x20

#define PAD_TYPE_ANALOG_JOYSTICK 0x50

#define PAD_PACKET_ID_PRESSURE 0x79

#define PAD_ANALOG_CENTER 128
#define PAD_FULL_PRESSURE 255

int xglPadQueryState(int port, int slot);
int scePadInfoMode(int port, int slot, int term, int offset);
int scePadSetMainMode(int port, int slot, int mode, int lock);
int scePadGetReqState(int port, int slot);
int scePadInfoAct(int port, int slot, int actuator, int term);
int scePadSetActAlign(int port, int slot, unsigned char *alignment);
int scePadInfoPressMode(int port, int slot);
int scePadEnterPressMode(int port, int slot);
int scePadRead(int port, int slot, unsigned char *packet);
void scePadSetActDirect(int port, int slot, unsigned char *actuator);
extern unsigned char x3_gPadActAlign[];

/* Reads both controller ports once per frame: runs the port setup state machine (probe, digital or analog mode,
 * pressure, actuator alignment), decodes the raw packet into PadData, and updates the pressed, released, held and
 * repeat words of each port. */
void x3_xglPadRead(void) {
    int port;
    unsigned char button_bits;
    int button_index;

    for (port = 0; port < PAD_PORT_COUNT; ++port) {
        PadRecord *pad;
        int buttons;
        int directions;
        unsigned short stick;
        unsigned short axisZeroDeadZone;
        int connection;

        pad = &x3_PadData[port];
        buttons = 0;
        connection = xglPadQueryState(port, 0);
        pad->connectionState = connection;
        if (pad->connectionState == 0 || pad->connectionState == PAD_STATE_ERROR ||
            (pad->setupState == PAD_SETUP_READY && pad->connectionState != PAD_STATE_STABLE &&
             pad->connectionState != PAD_STATE_EXECCMD && pad->connectionState != PAD_STATE_FINDCTP1)) {
            pad->setupState = PAD_SETUP_PROBE;
        }

        switch (pad->setupState) {
        case PAD_SETUP_PROBE:
        probe:
            pad->modeState = 0;
            pad->analogState = 0;
            pad->heldAndPressed = 0;
            pad->pressureState = 0;
            pad->actuatorLow = 0;
            pad->actuatorHigh = 0;
            pad->axisState = 0;
            if (pad->connectionState == PAD_STATE_STABLE || pad->connectionState == PAD_STATE_FINDCTP1) {
                int modeReply = scePadInfoMode(port, 0, 1, 0);

                if (modeReply) {
                    pad->modeId = scePadInfoMode(port, 0, 2, 0);
                    if (modeReply == PAD_ID_DIGITAL) {
                        pad->setupState = PAD_TYPE_DIGITAL;
                    } else if (modeReply == PAD_ID_ANALOG) {
                        pad->setupState = PAD_TYPE_DUALSHOCK;
                        goto actuator_align;
                    } else {
                        pad->setupState = PAD_SETUP_READY;
                        break;
                    }
                } else {
                    break;
                }
            } else {
                break;
            }
        case PAD_TYPE_DIGITAL:
            if (scePadInfoMode(port, 0, PAD_INFO_MODE_TABLE, -1)) {
                pad->setupState = PAD_SETUP_SET_MAIN_MODE;
            } else {
                pad->setupState = PAD_SETUP_READY;
                break;
            }
        case PAD_SETUP_SET_MAIN_MODE:
            if (scePadSetMainMode(port, 0, 1, 3) != 1) {
                break;
            }
            pad->setupState = PAD_SETUP_WAIT_MAIN_MODE;
        case PAD_SETUP_WAIT_MAIN_MODE:
            switch (scePadGetReqState(port, 0)) {
            case 1: pad->setupState = PAD_SETUP_SET_MAIN_MODE; break;
            case 0: pad->setupState = PAD_SETUP_PROBE; goto probe;
            }
            break;
        case PAD_TYPE_DUALSHOCK:
        actuator_align:
            pad->actuatorCount = scePadInfoAct(port, 0, -1, 0);
            if (pad->actuatorCount) {
                if (!scePadSetActAlign(port, 0, x3_gPadActAlign)) {
                    break;
                }
                pad->setupState = PAD_SETUP_WAIT_ALIGN;
            } else {
                pad->setupState = PAD_SETUP_READY;
            }
        case PAD_SETUP_WAIT_ALIGN:
            if (pad->connectionState == PAD_STATE_EXECCMD) {
                break;
            }
            pad->setupState = PAD_SETUP_PRESSURE_INFO;
        case PAD_SETUP_PRESSURE_INFO:
            if (scePadInfoPressMode(port, 0) != 1) {
                pad->setupState = PAD_SETUP_READY;
                break;
            }
            pad->setupState = PAD_SETUP_PRESSURE_ENTER;
        case PAD_SETUP_PRESSURE_ENTER:
            if (scePadEnterPressMode(port, 0) != 1) {
                break;
            }
            pad->setupState = PAD_SETUP_WAIT_PRESSURE;
        case PAD_SETUP_WAIT_PRESSURE:
            switch (scePadGetReqState(port, 0)) {
            case 1: pad->setupState = PAD_SETUP_PRESSURE_ENTER; break;
            case 0: pad->setupState = PAD_SETUP_READY; break;
            }
            if (pad->setupState != PAD_SETUP_READY) {
                break;
            }
        case PAD_SETUP_READY:
            scePadRead(port, 0, pad->packet);
            pad->mode = pad->packet[1];
            if (pad->actuatorCount) {
                if (pad->actuatorMode) {
                    pad->actuator[0] = 0;
                    pad->actuator[1] = 0;
                    pad->actuator[2] = 0;
                    pad->actuator[3] = 0;
                    pad->actuator[4] = 0;
                    pad->actuator[5] = 0;
                }
                scePadSetActDirect(port, 0, pad->actuator);
                pad->actuator[0] = 0;
                pad->actuator[1] = 0;
                pad->actuator[2] = 0;
                pad->actuator[3] = 0;
                pad->actuator[4] = 0;
                pad->actuator[5] = 0;
            }
            if (pad->packet[0] == 0) {
                switch (pad->packet[1] & PAD_TYPE_MASK) {
                case PAD_TYPE_MOUSE:
                    pad->position[2] = pad->packet[4];
                    pad->position[3] = pad->packet[5];
                    pad->position[0] = pad->position[0] + pad->packet[4];
                    pad->position[1] = pad->position[1] + pad->packet[5];
                    buttons = ((pad->packet[3] & 0x0c) ^ 0x0c) << 3;
                    break;
                case PAD_TYPE_NEGCON:
                    buttons = ~(pad->packet[3] + (pad->packet[2] << 8)) & 0xffff;
                    pad->position[0] = pad->packet[4];
                    pad->position[1] = pad->packet[5];
                    pad->position[2] = pad->packet[6];
                    pad->position[3] = pad->packet[7];
                    break;
                case 0x60:
                    buttons = (unsigned short)~(pad->packet[3] + (pad->packet[2] << 8));
                    pad->position[0] = pad->packet[4] + pad->position[2];
                    pad->position[1] = pad->packet[6] + pad->position[3];
                    if ((buttons & 0x6008) == 0x6008) {
                        pad->position[2] = -96 - pad->position[0];
                        pad->position[3] = 120 - pad->position[1];
                    }
                    break;
                case 0xe0:
                    pad->position[0] = pad->packet[4];
                    pad->position[1] = pad->packet[6];
                    buttons = ~(pad->packet[3] + (pad->packet[2] << 8)) & 0xffff;
                    break;
                case 0x30:
                case PAD_TYPE_DIGITAL: buttons = ~(pad->packet[3] + (pad->packet[2] << 8)) & 0xffff; break;
                case PAD_TYPE_ANALOG_JOYSTICK:
                case PAD_TYPE_DUALSHOCK: {
                    int axis;

                    axisZeroDeadZone = pad->axisDeadZone[0];
                    axis = pad->packet[4] + PAD_ANALOG_CENTER;
                    pad->position[1] = pad->packet[5] + PAD_ANALOG_CENTER;
                    pad->position[2] = pad->packet[6] + PAD_ANALOG_CENTER;
                    pad->position[3] = pad->packet[7] + PAD_ANALOG_CENTER;
                    pad->horizontalPressure = pad->packet[8] - pad->packet[9];
                    pad->verticalPressure = pad->packet[11] - pad->packet[10];
                    pad->pressure[0] = pad->packet[12];
                    pad->pressure[1] = pad->packet[13];
                    pad->pressure[2] = pad->packet[14];
                    pad->pressure[3] = pad->packet[15];
                    pad->pressure[4] = pad->packet[16];
                    pad->pressure[5] = pad->packet[17];
                    pad->pressure[6] = pad->packet[18];
                    pad->pressure[7] = pad->packet[19];
                    pad->position[0] = axis;
                    pad->axis[0] = axis;
                    if (-axisZeroDeadZone < (signed char)axis && (signed char)axis < axisZeroDeadZone) {
                        pad->axis[0] = 0;
                    }
                    pad->axis[1] = pad->position[1];
                    if (-(int)pad->axisDeadZone[1] < pad->position[1] && pad->position[1] < pad->axisDeadZone[1]) {
                        pad->axis[1] = 0;
                    }
                    pad->axis[2] = pad->position[2];
                    if (-(int)pad->axisDeadZone[2] < pad->position[2] && pad->position[2] < pad->axisDeadZone[2]) {
                        pad->axis[2] = 0;
                    }
                    pad->axis[3] = pad->position[3];
                    if (-(int)pad->axisDeadZone[3] < pad->position[3] && pad->position[3] < pad->axisDeadZone[3]) {
                        pad->axis[3] = 0;
                    }
                    buttons = ~(pad->packet[3] + (pad->packet[2] << 8)) & 0xffff;
                    break;
                }
                case 0x80: continue;
                }
            }
            break;
        }
        if (pad->packet[1] != PAD_PACKET_ID_PRESSURE) {
            int digital_horizontal;
            int digital_vertical;
            int triangle_released;
            int circle_released;
            int cross_released;
            int square_released;
            int l1_released;
            int r1_released;
            int l2_released;
            int r2_released;
            int first_buttons;
            int up_released;
            int right_released;
            int down_released;
            int left_released;
            int second_buttons;

            first_buttons = pad->packet[2];
            second_buttons = pad->packet[3];
            right_released = first_buttons & 0x20;
            down_released = first_buttons & 0x40;
            left_released = first_buttons & 0x80;
            up_released = first_buttons & 0x10;
            digital_horizontal = right_released ? 0 : PAD_FULL_PRESSURE;
            digital_vertical = down_released ? 0 : PAD_FULL_PRESSURE;
            if (!left_released) {
                digital_horizontal -= PAD_FULL_PRESSURE;
            }
            r2_released = second_buttons & 2;
            triangle_released = second_buttons & 0x10;
            circle_released = second_buttons & 0x20;
            cross_released = second_buttons & 0x40;
            square_released = second_buttons & 0x80;
            l1_released = second_buttons & 4;
            r1_released = second_buttons & 8;
            l2_released = second_buttons & 1;
            triangle_released = triangle_released != 0;
            circle_released = circle_released != 0;
            cross_released = cross_released != 0;
            square_released = square_released != 0;
            l1_released = l1_released != 0;
            r1_released = r1_released != 0;
            r2_released = r2_released != 0;
            if (!up_released) {
                digital_vertical -= PAD_FULL_PRESSURE;
            }
            pad->horizontalPressure = digital_horizontal;
            pad->verticalPressure = digital_vertical;
            pad->pressure[0] = triangle_released - 1;
            pad->pressure[1] = circle_released - 1;
            pad->pressure[2] = cross_released - 1;
            pad->pressure[3] = square_released - 1;
            pad->pressure[4] = l1_released - 1;
            pad->pressure[5] = r1_released - 1;
            pad->pressure[6] = l2_released - 1;
            pad->pressure[7] = r2_released - 1;
        }

        stick = (pad->position[2] < -pad->horizontalDeadZone) ? PAD_LEFT : 0;
        if (pad->position[2] > pad->horizontalDeadZone) {
            stick |= PAD_RIGHT;
        }
        if (pad->position[3] < -pad->verticalDeadZone) {
            stick |= PAD_UP;
        }
        if (pad->position[3] > pad->verticalDeadZone) {
            stick |= PAD_DOWN;
        }
        if (pad->position[0] < -pad->horizontalDeadZone) {
            stick |= 0x80;
        }
        if (pad->horizontalDeadZone < pad->position[0]) {
            stick |= 0x20;
        }
        if (pad->position[1] < -pad->verticalDeadZone) {
            stick |= 0x10;
        }
        if (pad->verticalDeadZone < pad->position[1]) {
            stick |= 0x40;
        }

        directions = buttons | (stick & 0xf000);
        button_bits = buttons & 0xff;
        buttons &= 0xff00;
        directions &= 0xff00;
        {
            unsigned char mapped = 0;

            for (button_index = 0; button_index < (int)sizeof(pad->buttonMap); ++button_index) {
                if (button_bits & 1) {
                    mapped |= pad->buttonMap[button_index];
                }
                button_bits >>= 1;
            }
            buttons |= mapped;
            directions |= mapped;
        }
        {
            int changed = buttons ^ pad->held;
            int direction_changed = directions ^ pad->directionHeld;
            unsigned short group_held = pad->groupHeld;
            int group_changed = stick ^ group_held;
            int pressed = buttons & changed;
            int direction_pressed = directions & direction_changed;
            int group_pressed = stick & group_changed;

            pad->released = changed & ~buttons;
            pad->repeated = pad->pressed = pressed;
            pad->held = buttons;
            pad->directionReleased = direction_changed & ~directions;
            pad->directionRepeated = pad->directionPressed = direction_pressed;
            pad->directionHeld = directions;
            pad->groupReleased = group_changed & ~stick;
            pad->groupRepeated = pad->groupPressed = group_pressed;
            pad->groupHeld = stick;
        }
        {
            int repeat_mask = pad->repeatMask;
            int repeat = directions & repeat_mask;

            if (repeat != 0 || (pad->groupRepeatMask & stick) != 0) {
                unsigned char repeat_count = pad->repeatCounter;

                if (pad->repeatCounter >= 0 && pad->repeatInterval < pad->repeatCounter) {
                    pad->repeated = buttons & repeat_mask;
                    pad->directionRepeated = repeat;
                    pad->groupRepeated = stick & pad->groupRepeatMask;
                    repeat_count = 0;
                    pad->repeatCounter = 0;
                }
                pad->repeatCounter = repeat_count + 1;
            } else {
                pad->repeatCounter = -pad->repeatDelay;
            }
        }
    }
}

/* .data, autolit: the port probe command bytes read by xglPadRead (scePadSetActAlign). */
unsigned char x3_gPadActAlign[16] = {
    0x00, 0x01, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

/* .data: the two pad records (port 0 and 1), zero until xglPadInitial fills them. */
PadRecord x3_PadData[2] = {0};

/* .bss, autobss: the uninitialized data of this file, in address order. */
static unsigned char gPadDmaBuffer[512];