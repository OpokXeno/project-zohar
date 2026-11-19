#ifndef INCLUDE_OV12_RG_GET_FRAME_TIME_H
#define INCLUDE_OV12_RG_GET_FRAME_TIME_H

/* One NTSC field at 30 Hz (1.0f / 30.0f), the engine's fixed frame time. */
#define RG_FRAME_TIME 0.033333335f

/* Functions and data used by other translation units. */
float x1_RgGetFrameTime(void);

/*
 * What the display code of the robot game knows about the frame it draws. The game's logic runs
 * at RG_FRAME_TIME per logic frame whatever the rate of the picture. A frame can be shorter than
 * a logic frame, and the loops of rg_main.c then set these before they draw. At the original
 * rate every frame is a logic frame whose picture is the state after it, and the values below
 * are the ones that they start with.
 */
/* The part of the logic frame since its start that the picture shows, 0 to 1. */
extern float x1_RgShownReached;
/* 1 while the display code runs in a frame that starts a logic frame, where it advances what it
 * advanced once per picture in the original. 0 in the frames between: they draw the state again
 * and change none of it. */
extern int x1_RgShownTick;
/* The count of logic frames that the loops have begun: what tells a value of the logic frame
 * before from an older one. */
extern unsigned int x1_RgShownSerial;
/* 1 while the loops draw frames shorter than a logic frame: the things that move between two
 * logic frames keep the value they had before the frame. */
extern int x1_RgShownTrack;
/* 1 while the pose of an actor is made again for a picture between two logic frames: the
 * effectors then apply their last result and advance none of their own state. */
extern int x1_RgShownReplay;

/* A value drawn between from (before the logic frame) and to (after it): to itself once the
 * picture has reached the end of the logic frame. */
float x1_RgShownBetween(float from, float to);
/* The same for an angle in radians: the way between runs through the smaller difference. */
float x1_RgShownBetweenAngle(float from, float to);

#endif /* INCLUDE_OV12_RG_GET_FRAME_TIME_H */
