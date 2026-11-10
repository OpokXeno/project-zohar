#ifndef INCLUDE_MAIN_TSLIDER_CREATE_H
#define INCLUDE_MAIN_TSLIDER_CREATE_H

#include "shared.h"

/* Functions and data used by other translation units. */
void *x1_createItemGetWin(const char *text);
void x1_TMENU_addQuery2(MenuNativeQueryView *menu, char **texts, int count);
void x1_TWIN_initScene(TComponent *window);
void x1_TWIN_initCF(void *window);
void x1_TSLIDER_drawDefault(TComponent *window);

#endif /* INCLUDE_MAIN_TSLIDER_CREATE_H */
