#ifndef INCLUDE_MAIN_PLAYERSPAWNER_H
#define INCLUDE_MAIN_PLAYERSPAWNER_H

#include "shared.h"
#include "main/rg_dispmodel.h"

/* The facial motion file face_all.fap of the mot directory (0x8000 bytes, boot resource 0x03100001): the face table of
 * the character models, battle resource 9 points at it. */
extern unsigned char x3_gCharacterFaceTable[];

/* Ground binder of kind 0x40 (breakable objects, bits 0, class 3): resets the collision object and probes once on the
 * spot. */
void x3_breakableObjectBindGround(RgDispModel *spawnActor, s32 groundId);

/* Ground binder of kind 2 (people, bits 0x2112, class 2): resets the collision object of the actor, binds the ground
 * mesh and saves the radius, the second argument is the keep id. */
void x3_personBindGround(RgDispModel *spawnActor, s32 groundId);

/* Ground binder of kind 1 (the player, bits 0x2132, class 1). */
void x3_playerBindGround(RgDispModel *spawnActor, s32 groundId);

#endif /* INCLUDE_MAIN_PLAYERSPAWNER_H */
