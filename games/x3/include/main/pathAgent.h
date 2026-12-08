/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_PATHAGENT_H
#define INCLUDE_MAIN_PATHAGENT_H

/*
 * Path agents (pathAgent.c): the 32 agents that walk the map's walk mesh toward a goal, and the obstacles they keep
 * away from. The records hold real pointers, so they are larger than the console's 0xB0 and 0x40 bytes. The tables
 * are static, the area the caller sets aside for them in its buffer stays reserved so its layout does not change.
 */

#include <stdint.h>

#include "shared.h"
#include "main/undulate.h"

typedef struct XenoActor XenoActor;

/* Number of path agents and the largest number of obstacles. */
#define PATH_AGENT_COUNT 32
#define PATH_OBSTACLE_LIMIT 128

/* Agent kinds: the bits 0xF0 of agentBits, how the goal is read. */
#define PATH_KIND_POINT 0x10
#define PATH_KIND_ACTOR 0x20
#define PATH_KIND_POINT_PAIR 0x30
#define PATH_KIND_AGENT 0x40
#define PATH_KIND_OBSTACLE 0x50

/* Obstacle kinds (the bits 0xF0 of the flags): 0x60 a circle, 0x70 an oriented box. Flag 0x100 reads a link, flag 0x200
 * (circle) an actor. */
#define PATH_OBSTACLE_CIRCLE 0x60
#define PATH_OBSTACLE_BOX 0x70

/* The avoidance work block of an agent, in the buffer the agent was allocated with (the path buffer, anchorIndex 128
 * bytes of points before it). The sidestep reads the same block under other names: target is its origin, contact its
 * anchor, direction.w the mode, offset.x and offset.z its direction, offset.w the sign and normal its current point
 * (normal.w is the step timer). */
typedef struct PathContact {
    Vector4 target;
    Vector4 contact;
    Vector4 direction;
    Vector4 offset;
    Vector4 normal;
} PathContact;

/* What the steering hands the actor: the direction to walk, the point it aims at and the flag word. The original was
 * the 0x14 bytes at +0x90 of the agent. */
typedef struct PathSteerOutput {
    DoublewordAlignedVector4 direction; /* x and z */
    Vector4 *selected;                  /* the point the direction aims at */
    unsigned int flags;                 /* 0x200 reached, 0x1000 stuck, 0x2000 turned, 0x4000 waiting */
} PathSteerOutput;

/* An obstacle: a circle (or a box) in the XZ plane that the agents steer around. position.w is the radius and
 * direction.w its square. positionRef and directionRef point at the live vectors (the actor's own position and
 * rotation, or this entry's). */
typedef struct ObstacleEntry {
    Vector4 position;
    Vector4 direction;
    MapRecord *record; /* the triangle of the map the obstacle stands on */
    Vector4 *positionRef;
    Vector4 *directionRef;
    unsigned int active; /* the flags it was claimed with, 0 for a free entry */
    XenoActor *owner;
} ObstacleEntry;

/* The agent's goal reads of kind 0x30: a point and its triangle. */
typedef struct PathGoalPair {
    Vector4 *point;
    MapRecord *triangle;
} PathGoalPair;

/* The source of an obstacle of kind 0x70 without a link: the position and the extent vector. */
typedef struct PathObstacleVectors {
    Vector4 position;
    Vector4 direction;
} PathObstacleVectors;

/* The source of an obstacle claimed with flag 0x100: the references and the triangle it follows. */
typedef struct PathObstacleLink {
    Vector4 *positionRef;
    Vector4 *directionRef;
    MapRecord *value;
    Vector4 *target; /* box: the extent vector, circle: the vector whose w is the radius */
} PathObstacleLink;

/* A path agent. Fields keep the console's offsets in comments. */
typedef struct PathAgent {
    Vector4 origin;  /* +0x00: the goal offset, the pending vector while bit 0x400 is set */
    Vector4 point;   /* +0x10: the goal point of the lookup, y receives the height found */
    Vector4 heading; /* +0x20: the last direction (x and z) */
    XenoActor *owner; /* +0x30 */
    union {           /* +0x34: what the goal follows, by kind */
        XenoActor *actor;
        struct PathAgent *agent;
        ObstacleEntry *obstacle;
        void *any;
    } link;
    MapRecord *walkerTriangle; /* +0x38 */
    MapRecord *goalTriangle;   /* +0x3C */
    Vector4 *fromPoint;        /* +0x40 */
    Vector4 *toPoint;          /* +0x44 */
    Vector4 *pendingToPoint;   /* +0x48 */
    Vector4 *pathPoints;       /* +0x4C: the path buffer, the way points */
    unsigned short *keyIndices; /* +0x50: the triangle of each way point */
    PathContact *avoidBlock;    /* +0x54 */
    short *detourTriangles;     /* +0x58: the goal triangle and the contact triangle of the avoidance */
    f32 rangeSquared;           /* +0x5C */
    f32 radius;                 /* +0x60 */
    f32 radiusSquared;          /* +0x64 */
    short limit;                /* +0x68 */
    short steerFrames;          /* +0x6A */
    short pointCapacityLess20;  /* +0x6C */
    short pointsAhead;          /* +0x6E */
    short nextWaypoint;         /* +0x70 */
    short lastWaypoint;         /* +0x72 */
    short framesSinceSearch;    /* +0x74 */
    short sideSign;             /* +0x76 */
    unsigned int avoidWord;     /* +0x78 */
    f32 scale;                  /* +0x7C */
    unsigned int agentBits;     /* +0x80 */
    short forwardCheckIndex;    /* +0x84 */
    short backwardCheckIndex;   /* +0x86 */
    PathSteerOutput steerOutput; /* +0x90 */
} PathAgent;

/* Buffer variant of pathAgentSystemInit: 32 path agents, 128 obstacle entries, and the path collision block for 128
 * obstacles. Returns the end of the area the tables take in the caller's buffer. */
ObstacleEntry *x3_pathAgentSystemInitBuffer(u8 *auxBuffer);
void x3_pathAgentSystemInit(void);

/* The mesh the agents walk (the original kept it in the first word of the system handle, which is the block of the
 * path collision object). */
void x3_pathSystemSetBlock(MapRecordGroup *group);
MapRecordGroup *x3_pathSystemBlock(void);

/* Allocates the first free path agent (agent bits == 0), links it to the path buffer linkedSegment and sets its path
 * pointers from anchorIndex. Returns the slot, or -1. */
s32 x3_pathAgentAllocate(void *linkedSegment, s32 anchorIndex);

/* Fills path agent index from owner. The bits 0xF0 of kind select how the goal is read from linkArg: 0x10 a Vector4
 * copied to the origin, 0x20 an optional actor, 0x30 a PathGoalPair, 0x40 and 0x50 an s32 index of an agent or an
 * obstacle. */
void x3_pathAgentSetGoal(s32 index, XenoActor *owner, void *linkArg, u32 kind, f32 radius);

void x3_pathAgentSetOffsetTurns(s32 pointSegmentIndex, s32 isEnabled);

/* Claims an obstacle. source is by flags: 0x60 with 0x200 an actor, 0x60 or 0x70 with 0x100 a PathObstacleLink, 0x60 a
 * Vector4 (w is the radius), 0x70 a PathObstacleVectors. */
s32 x3_obstacleClaim(void *source, s32 flags);
void x3_obstacleRelease(s32 channelIndex);
PathSteerOutput *x3_pathAgentSteerOutput(s32 pointSegmentIndex);
void x3_pathAgentReset(s32 pointSegmentIndex);
void x3_pathAgentRelease(s32 pointSegmentIndex);
void x3_pathAgentsTick(void);
void x3_pathAgentQueueOffset(s32 pointSegmentIndex, Vector4 *newVector);
void x3_pathAgentEndOffset(s32 pointSegmentIndex);
void x3_pathAgentStoreOffset(s32 pointSegmentIndex, Vector4 *newVector);
void x3_pathAgentSetLimit(s32 pointSegmentIndex, s16 limit);
void x3_pathAgentRequestReplan(s32 pointSegmentIndex);
void x3_pathAgentSetScale(s32 pointSegmentIndex, f32 scale);
Vector4 *x3_pointSegmentGetLinkedSegment(s32 pointSegmentIndex);
f32 x3_pathAgentRemainingLength(s32 pointSegmentIndex);
f32 x3_pathAgentGoalDistance(s32 pointSegmentIndex);

#endif /* INCLUDE_MAIN_PATHAGENT_H */
