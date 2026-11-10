/*
 * Declarations local to src/main/xgl_hdd.c.
 */

#ifndef SRC_MAIN_XGL_HDD_H
#define SRC_MAIN_XGL_HDD_H

#include "shared.h"
#include "main/xgl_hdd.h"

int x1_xglHddCheck2(void);
int x1_xglHddMcLoad(void *save);
int x1_xglHddUninstall(void);
int x1_xglHddMcCheck(struct HddCheckState *state);
int x1_xglHddInstall(int (*callback)(int stage, int value, void *param), void *param);

#endif /* SRC_MAIN_XGL_HDD_H */
