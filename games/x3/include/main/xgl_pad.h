/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_XGL_PAD_H
#define INCLUDE_MAIN_XGL_PAD_H

/* Types owned by main/tu007 and shared with other TUs. */

#include "shared.h"

/* A port record of PadData (0x80 bytes: xglPadRead scales the port index by 128; PadData is defined in
 * src/main/xgl_pad.c). Defined below. */
typedef struct PadRecord PadRecord;

/* A 128-bit store of the +0x30 analog group. */
typedef unsigned int PadQuadword __attribute__((mode(TI)));

/* A port record of PadData (0x80 bytes: xglPadRead scales the port index by 128; PadData is defined in
 * src/main/xgl_pad.c). xglPadRead's probe state clears each state group with one store of its width:
 * mode/actuatorCount, the button halfwords, the analog group, the pressures, the actuators and the axes. */
struct PadRecord {
    unsigned char packet[0x20]; /* +0x00: raw controller packet */
    union {
        struct {
            unsigned char mode;          /* +0x20 */
            unsigned char actuatorCount; /* +0x21 */
        };
        unsigned short modeState;
    };
    unsigned short modeId; /* +0x22 */
    unsigned char unmodeled_24[2];
    unsigned char connectionState; /* +0x26 */
    unsigned char setupState;      /* +0x27: PAD_SETUP_* of xgl_pad.c */
    union {
        struct {
            unsigned short held;     /* +0x28 */
            unsigned short pressed;  /* +0x2A */
            unsigned short repeated; /* +0x2C */
            unsigned short released; /* +0x2E */
        };
        /* The union gives every access to these halfwords alias set 0 (gcc 2.96); code whose accesses are not alias
           set 0 needs a union-free view (PadRecordUnaligned below). */
        unsigned long long heldAndPressed; /* +0x28: the button halfwords read as one doubleword (held and pressed
                                              are its low two halfwords) */
    };
    union {
        struct {
            unsigned short directionHeld;     /* +0x30 */
            unsigned short directionPressed;  /* +0x32 */
            unsigned short directionRepeated; /* +0x34 */
            unsigned short directionReleased; /* +0x36 */
            signed char position[4];          /* +0x38 */
            /* +0x3C/+0x3E: d-pad pressure (packet bytes 8-11, right minus left and
               down minus up; xglPadRead). */
            short horizontalPressure; /* +0x3C */
            short verticalPressure;   /* +0x3E */
        };
        unsigned long long directionState; /* +0x30: the four direction halfwords as one doubleword */
        PadQuadword analogState;           /* +0x30: the whole analog group */
    };
    union {
        unsigned char pressure[8]; /* +0x40 */
        unsigned long long pressureState;
    };
    signed char repeatDelay;        /* +0x48 */
    signed char repeatInterval;     /* +0x49 */
    unsigned short repeatMask;      /* +0x4A */
    unsigned short groupRepeatMask; /* +0x4C: repeat mask of the button group at +0x68 (xglPadSetGroupRepeat,
                                       xglPadRead reads it as a halfword) */
    signed char repeatCounter;  /* +0x4E: the repeat counter, set to -repeatDelay by xglPadSetRepeat and counted up by
                                   xglPadRead */
    unsigned char actuatorMode; /* +0x4F */
    union {
        struct {
            unsigned char actuator[6];        /* +0x50: the vibration motors (small, large) the pad vibration drives */
            unsigned char horizontalDeadZone; /* +0x56: initialised to 64 by xglPadInitial */
            unsigned char verticalDeadZone;   /* +0x57: initialised to 64 by xglPadInitial */
        };
        struct {
            unsigned int actuatorLow;    /* actuator[0..3] */
            unsigned short actuatorHigh; /* actuator[4..5] */
        };
    };
    unsigned char buttonMap[8];    /* +0x58 */
    unsigned char axisDeadZone[4]; /* +0x60 */
    union {
        signed char axis[4]; /* +0x64 */
        struct {
            signed char rightX; /* +0x64 */
            signed char rightY; /* +0x65 */
            signed char leftX;  /* +0x66 */
            signed char leftY;  /* +0x67 */
        };
        unsigned int axisState;
    };
    unsigned short groupHeld;     /* +0x68 */
    unsigned short groupPressed;  /* +0x6A */
    unsigned short groupRepeated; /* +0x6C: the debug menu ORs it into the repeated buttons */
    unsigned short groupReleased; /* +0x6E */
    unsigned char unmodeled_70[0x10];
};

/* Button bits of the PadRecord button halfwords. */
#define PAD_L2 0x0001
#define PAD_R2 0x0002
#define PAD_L1 0x0004
#define PAD_R1 0x0008
#define PAD_TRIANGLE 0x0010
#define PAD_CIRCLE 0x0020
#define PAD_CROSS 0x0040
#define PAD_SQUARE 0x0080
#define PAD_SELECT 0x0100
#define PAD_L3 0x0200
#define PAD_R3 0x0400
#define PAD_START 0x0800
#define PAD_UP 0x1000
#define PAD_RIGHT 0x2000
#define PAD_DOWN 0x4000
#define PAD_LEFT 0x8000

#define PAD_SOFT_RESET_HELD (PAD_L1 | PAD_R1 | PAD_SELECT)
/* PadRecord.heldAndPressed: PAD_SOFT_RESET_HELD held with START pressed (pressed is the next halfword). */
#define PAD_SOFT_RESET (PAD_SOFT_RESET_HELD | (PAD_START << 16))

/* The 0x80-byte port record without PadRecord's unions, for a private copy of a record. Copying a PadRecord
 * (8-aligned) in debugCameraUpdate was compiled and gives only the aligned ld/sd loop (62 words differ); the
 * original tests the source alignment, and its pad accesses are not alias set 0, which the unions of PadRecord above
 * would give them. */
typedef struct PadRecordUnaligned {
    unsigned char unmodeled_00[0x28];
    unsigned short held;     /* +0x28 */
    unsigned short pressed;  /* +0x2A */
    unsigned short repeated; /* +0x2C */
    unsigned char unmodeled_2E[0x36];
    signed char rightX; /* +0x64 */
    signed char rightY;
    signed char leftX;
    signed char leftY;
    unsigned char unmodeled_68[0x18];
} PadRecordUnaligned;

/* The PadData record of the port. Code that read a halfword of port 0's record by its own name reads the member
 * through it: the held buttons (x3_padGetPortData(0)->held, the original's gPad0HeldButtons at +0x28) and the
 * buttons pressed this frame (x3_padGetPortData(0)->pressed, gPadDataPressed at +0x2A). */
PadRecord *x3_padGetPortData(u32 port);

/* Constants of ov04/minigame_main.c. */
#define PAD_AXIS_COUNT 4 /* axisDeadZone of each pad */
#define PAD_AXIS_DEAD_ZONE 24

void x3_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval);

void x3_xglPadInitial(void);

void x3_xglPadSetDefaults(void);
void x3_xglPadSetGroupRepeat(int port, unsigned short mask);
/* Reads both ports once per logic frame (the render step, main/xgl_render.c). */
void x3_xglPadRead(void);
/* PORT: polls raw buttons on rendered frames between logic ticks and latches newly pressed edges for the next tick. */
void x3_xglPadPollBetween(void);
/* PORT: the pad of a port as it is now, without changing the records the logic frame read. */
void x3_xglPadReadNow(int port, PadRecord *out);

#endif
