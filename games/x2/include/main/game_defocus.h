#ifndef INCLUDE_MAIN_GAME_DEFOCUS_H
#define INCLUDE_MAIN_GAME_DEFOCUS_H

/* Functions of src/main/game_defocus.c that other files call. */

void x2_GameDefocusCheck(void);
/* Sets up layer index with the given type and settings (a negative index finalizes every layer). */
void x2_GameDefocusSet(int index, int type, const int *settings);
/* PORT: the layers in a picture that shows a part of a logic frame (DefocusMain calls them around its draws):
 * x2_GameDefocusShowPut keeps the logic frame's values once per logic frame and puts in the values of the part of the
 * logic frame that the picture shows, x2_GameDefocusShowTake gives the logic frame's values back. */
void x2_GameDefocusShowPut(void);
void x2_GameDefocusShowTake(void);
/* The final packet pass of the layers (render callback slot 6). */
struct XglPacket;
void x2_DefocusMain(struct XglPacket *packet);

#endif /* INCLUDE_MAIN_GAME_DEFOCUS_H */
