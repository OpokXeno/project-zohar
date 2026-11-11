/*
 * TU-local declarations of main/tu132 (src/main/yajima_test.c).
 */

#ifndef SRC_MAIN_YAJIMA_TEST_H
#define SRC_MAIN_YAJIMA_TEST_H

#include "shared.h"
#include "main/xgl_menu.h"

/* One action of the hard disk test menu. */
typedef struct HddTestMenuEntry {
    const char *label;
    void (*action)(void);
} HddTestMenuEntry;

/* Four bytes of a BMP header field, lowest byte first. */
typedef unsigned char LittleEndianWord[4];

void x1_YajimaTest(void);

#endif /* SRC_MAIN_YAJIMA_TEST_H */
