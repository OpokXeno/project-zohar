/* Which release's program the Episode III module is running.
 *
 * The module's code follows the North American program (SLUS-21389). A few differences of the
 * Japanese program (SLPS-25640) -- the default language folder ("jp" in place of "us"), the font's
 * EUC-JP character classification and proportional glyph limit, and the memory card save prefix --
 * are switched on x3_release_is_japanese(). Set once by the module's entry point from the main
 * pack's program label before the game starts. */
#ifndef ZOHAR_X3_RELEASE_H
#define ZOHAR_X3_RELEASE_H

#define X3_PROGRAM_NORTH_AMERICA "SLUS-21389"
#define X3_PROGRAM_JAPAN "SLPS-25640"

#ifdef __cplusplus
extern "C" {
#endif

void x3_release_set(const char *program);
int x3_release_is_japanese(void);

#ifdef __cplusplus
}
#endif

#endif
