/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_MAIN_MESSAGERUNTIME_H
#define INCLUDE_MAIN_MESSAGERUNTIME_H

#include "main/selectBox.h"
#include "main/textStep.h"
#include "shared.h"

/* Boot mode of the game: 0 new game, 1 load from the title, 2 replay from the Data mode of the title; it decides how
 * gameRuntimeFullReset starts the scene loop. Every reader loads a halfword. */
extern short x3_gGameBootMode;

#define TALK_BALLOON_COUNT 24

/* One balloon over a person (slot of the message block, started by extalk.Msg): the active word, its text step, and the
 * speaker with the hearing range, the size factor and the side angle of the balloon. Each slot was 0xD0 bytes with the
 * text step at +0x10. */
typedef struct TalkBalloon {
    s32 active; /* 1 while the slot is live */
    u8 unk_04[0x0C];
    TextStep step;
    s32 speaker;    /* actor id of the speaker */
    f32 hearRange;  /* hearing range, 5.0 by default */
    f32 scale;      /* size factor, 1.0 by default */
    f32 sideAngle;  /* side angle of the balloon, 1000.0f until chosen on the first frame */
} TalkBalloon;

/* A face picture of an event window: the original's 0x14-byte entry with its texture references made real. A texture
 * reference points at the cell of the face cache that holds the loaded picture. */
typedef struct EventFace {
    u8 sideA;          /* corner of the picture that is shown */
    u8 sideB;          /* corner of the picture before */
    s8 colorMode;      /* 0 bright, 1 dimmed */
    s8 shown;          /* enable flag */
    void **textureRefA;
    void **textureRefB;
    f32 tailLevel;     /* cross-fade from the previous face, 1.0 down to 0 */
    f32 fadeLevel;     /* 1.0 hidden, 0 shown */
} EventFace;

/* The face picture of an event window (facePicture.c). */
void x3_facePictureSet(EventFace *face, u8 sideA, void **textureRef);
void x3_facePictureStep(EventFace *facePicture);
void x3_facePictureDraw(EventFace *facePicture);

/* The fade of the full-screen event picture. Enabling sets level to 0 and disabling sets it to 1, as the original does
 * (the two switch words shared the level word). fadeObject points at the cell that holds the loaded picture. */
typedef struct EventPictureFade {
    s16 enabled;
    s16 level;
    void **fadeObject;
} EventPictureFade;

/* Everything the message system keeps in one place. The original laid these objects one after the other in memory and
 * reached from one to another with fixed offsets. The members are named and the code uses them. stateFlags: bit 0 the
 * talk window was started, bit 1 and bit 2 the voice of event window 1 and 0 is started, bit 3 the debug text selector
 * was started. */
typedef struct MessageBlock {
    TalkBalloon slots[TALK_BALLOON_COUNT];
    s8 slotParam[TALK_BALLOON_COUNT]; /* one signed flag per slot, set by extalk.Msg */
    s8 playFlag;                      /* 0 talk, 1 thought, 2 system */
    s8 playChannel;                   /* 0 lets the dark frame fade in */
    s8 fadeStep;                      /* the frame alpha is fadeStep / 10 */
    TextStep talkWindow;
    struct SelectBox selectBox;
    TextStep debugSelector;
    u8 stateFlags;
    s8 soundState;                    /* event voice: 0 idle, 1 started, 2 paused */
    s16 modeFadeTimer;                /* armed by the pad toggle, counted down per frame */
    TextStep eventWindow[2];
    EventFace face[2];
    EventPictureFade pictureFade;
    TextStep noticeWindow;
} MessageBlock;

extern MessageBlock x3_gMessageBlock;

void x3_messageNativesRegister(void);
void x3_messageUpdateAll(void);
void x3_messageBlockReset(void);
void x3_messageBlockShutdown(void);
s32 x3_talkWindowStart(char *path, s32 playMode, s32 channel, s32 playParam);
s32 x3_eventMessagesEnd(void);

/* PORT: draw-time re-projection of NPC balloons using the interpolated camera and speaker position. */
void x3_npcBalloonShowBegin(TextStep *step, f32 r);
void x3_npcBalloonShowEnd(void);

#endif /* INCLUDE_MAIN_MESSAGERUNTIME_H */
