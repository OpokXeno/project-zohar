/* The disc of the newest save, for the title screen's disc picture.
 *
 * The original read the disc in the drive. With both discs converted the port has one disc that holds
 * everything, and the title shows the disc that the newest save of the game's store continues on, or
 * disc 1 when the store holds no save. */
#ifndef X3_LAST_SAVE_H
#define X3_LAST_SAVE_H

/* 1 or 2: the disc of the newest valid save of x3_saves_store() (its numbered slots and the automatic
 * save's slot, the one written last), by the story progress word of its save image as the session's
 * start asks for a disc (synopsisShow in main/game_movie.c: below 0xF0 disc 1, from 0xF0 on disc 2).
 * 1 when there is no store or no valid save. */
int x3_last_save_disc(void);

#endif
