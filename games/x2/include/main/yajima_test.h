#ifndef INCLUDE_MAIN_YAJIMA_TEST_H
#define INCLUDE_MAIN_YAJIMA_TEST_H

/* The debug test screens of src/main/yajima_test.c. YajimaTest runs the one the menu
 * selected through yajimaTestActions and hands it the 1-based selection. */

void x2_PadTest(int selection);
void x2_FontTest(int selection);
void x2_SoundTest(int selection);
void x2_HddTest(int selection);
void x2_MemcardTest(int selection);
void x2_CdSlotTest(int selection);
void x2_MovieListTest(int selection);
void x2_IpuMovieTest(int selection);
void x2_KanjiCheckTest(int selection);
void x2_EdgeTest(int selection);

void x2_actionSoundSlotLevelSet(int index);
void x2_bgmSlotLevelSet(int index);
void x2_streamKeySlotLevelSet(int index);
int x2_streamSetLevel(int index);

#endif /* INCLUDE_MAIN_YAJIMA_TEST_H */
