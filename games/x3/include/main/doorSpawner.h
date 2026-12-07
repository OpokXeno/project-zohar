#ifndef INCLUDE_MAIN_DOORSPAWNER_H
#define INCLUDE_MAIN_DOORSPAWNER_H

typedef int s32;

/* Cuts every running stun of a cast character with at most 300 frames left down to 2 frames (called when the field
 * resumes after a battle); returns how many were cut. */
s32 x3_castCharacterStunsCut(void);

#endif /* INCLUDE_MAIN_DOORSPAWNER_H */
