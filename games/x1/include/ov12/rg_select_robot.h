#ifndef INCLUDE_OV12_RG_SELECT_ROBOT_H
#define INCLUDE_OV12_RG_SELECT_ROBOT_H

#include "shared.h"

#include "ov12/rg_dispmodel.h"
#include "ov12/rg_select_subcon.h"

struct Actor;
struct RgDrawStudio;

/* Number of resource files one preview actor loads. */
#define RG_SELECT_ROBOT_FILE_MAX 4

/* Longest resource file name, with its terminator. */
#define RG_SELECT_ROBOT_NAME_SIZE 64

/* Weapons shown on one robot. */
#define RG_SELECT_ROBOT_WEAPON_NUM RG_SELECT_WEAPON_SLOTS

/* Values of RgSelectRobot.state. */
enum {
    RG_SELECT_ROBOT_STATE_IDLE,
    RG_SELECT_ROBOT_STATE_LOADING,
    RG_SELECT_ROBOT_STATE_ACTIVE,
    RG_SELECT_ROBOT_STATE_DISPOSING
};

/* What RgSelectRobotSet takes: the character and its three weapons, and
 * whether each weapon is shown. */
struct RgSelectRobotChoice {
    int actorID;
    RgWeaponEssence *weapons[RG_SELECT_ROBOT_WEAPON_NUM];
    int weaponActive[RG_SELECT_ROBOT_WEAPON_NUM];
};

/* The preview of a robot: its actor (or the weapon child of one), the files
 * it loads and the display model of its weapon. */
struct RgSelectRobot {
    int state;
    struct Actor *x1_actor;
    int disposeCounter;
    char names[RG_SELECT_ROBOT_FILE_MAX][RG_SELECT_ROBOT_NAME_SIZE];
    unsigned int nameCount;
    void *buffers[RG_SELECT_ROBOT_FILE_MAX];
    int actorID;
    struct RgSelectRobot *parent;
    int hasWeapons;
    struct RgSelectRobot *weapons[RG_SELECT_ROBOT_WEAPON_NUM];
    float screenPos;
    RgFileSysData *fileData;
    RgDispModel *displayModel;
    int weaponActive[RG_SELECT_ROBOT_WEAPON_NUM];
    unsigned int drawCount;
    float displayYaw;
    float displayPosition;
    RgWeaponEssence *weapon;
    int weaponSlot;
    void *heapBuffer;
    /* What the last logic frame moved, for pictures between two logic frames: the values before it
     * and the logic frame that moved them. */
    float screenPosBefore;
    unsigned int screenPosSerial;
    float displayYawBefore;
    unsigned int shownSerial;
    float actorFrom[4]; /* position and turn of the actor in the picture before */
    float actorTo[4];   /* and of the actor in the picture of the last logic frame */
    int actorKnown;
    /* The fade-in of the actor: its transparency before and after the last logic frame. */
    struct Actor *fadeActor;
    unsigned int fadeSerial;
    float fadeFrom;
    float fadeTo;
    int fadePlaced; /* the picture wrote a transparency that the logic has to get back */
};

typedef struct RgSelectRobot RgSelectRobot;

/* Functions and data used by other translation units. */
extern RgSelectRobot *x1_CreateRgSelectRobot(struct RgDrawStudio *pStudio);
extern void x1_DisposeRgSelectRobot(RgSelectRobot *pCont);
extern void x1_RgSelectRobotScreenPos(RgSelectRobot *pCont, float screenPos);
extern void x1_RgSelectRobotSetMode(RgSelectRobot *pCont, int mode);
extern void x1_RgSelectRobotSet(RgSelectRobot *pCont, struct RgSelectRobotChoice *selection);
extern void x1_RgSelectRobotPassTime(RgSelectRobot *pCont, float deltaTime);
extern void x1_RgSelectRobotDisp(RgSelectRobot *pCont);

#endif /* INCLUDE_OV12_RG_SELECT_ROBOT_H */
