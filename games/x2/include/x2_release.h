/* The release of the game whose data the session runs. One game code plays the releases whose
 * programs it follows: the North American program SLUS-20892 and the Japanese program SLPS-25368.
 * Where the Japanese program does something else (its fonts, script string storage, battle data
 * and save icon files, cut-scene and movie captions), the code asks x2_release_is_japanese() and
 * takes that path. The release is set once, when the session starts, from the program the data
 * were converted from (ZGameRunArgs.program), and does not change while the session runs. */
#ifndef X2_RELEASE_H
#define X2_RELEASE_H

#ifdef __cplusplus
extern "C" {
#endif

/* The label of the program whose behaviour the code takes: "SLUS-20892" or "SLPS-25368". */
#define X2_PROGRAM_NORTH_AMERICA "SLUS-20892"
#define X2_PROGRAM_JAPAN "SLPS-25368"

/* Sets the release from the label of the program of the data. Null, "" and any other label give
 * the North American behaviour. */
void x2_release_set(const char *program);
/* True when the data are those of the Japanese program SLPS-25368. */
int x2_release_is_japanese(void);

#ifdef __cplusplus
}
#endif

#endif
