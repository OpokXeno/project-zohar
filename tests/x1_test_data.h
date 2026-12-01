/* Where the game tests find the user's converted data and where they write their pictures.
 *
 * The build passes ZOHAR_X1_DATA_DIR (the CMake cache variable of the same name, the folder
 * that holds main.zpk and render.zpk) and ZOHAR_TEST_OUTPUT_DIR (a folder of the build tree).
 * A test built by hand without them reads out/x1 below the folder it runs from and writes
 * below test-output there.
 *
 * A test that needs the data exits with X1_TEST_SKIP when the pack is absent, and its CMake
 * block sets SKIP_RETURN_CODE 77 so that ctest reports it as skipped. */
#ifndef ZOHAR_X1_TEST_DATA_H
#define ZOHAR_X1_TEST_DATA_H

#include "ztest_posix.h"

#ifndef ZOHAR_X1_DATA_DIR
#define ZOHAR_X1_DATA_DIR "out/x1"
#endif
#ifndef ZOHAR_TEST_OUTPUT_DIR
#define ZOHAR_TEST_OUTPUT_DIR "test-output"
#endif

#define X1_TEST_MAIN_PACK ZOHAR_X1_DATA_DIR "/main.zpk"
#define X1_TEST_RENDER_PACK ZOHAR_X1_DATA_DIR "/render.zpk"

/* A folder for one test's pictures or sound files, below the output folder. */
#define X1_TEST_OUTPUT(name) ZOHAR_TEST_OUTPUT_DIR "/" name

#define X1_TEST_SKIP 77

/* Creates the output folder and the given folder below it. Existing folders are kept. */
static inline void x1_test_make_output(const char *folder)
{
    ztest_mkdir(ZOHAR_TEST_OUTPUT_DIR);
    ztest_mkdir(folder);
}

#endif
