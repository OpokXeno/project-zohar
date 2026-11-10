#ifndef INCLUDE_MAIN_TSLIDER_CREATE_H
#define INCLUDE_MAIN_TSLIDER_CREATE_H

#include "main/twsys_init.h"
#include "shared.h"

/* Functions and data used by other translation units. */
TComponent *x1_TSLIDER_create(int requestedSlot);
void x1_TSLIDER_init(TComponent *slider);
void x1_TSLIDER_updateDefault(TComponent *slider);
void x1_TSLIDER_drawDefault(TComponent *window);
void x1_TMENU_addQuery2(TMenu *menu, char **texts, int count);
void x1_TWIN_initCF(void *window);
void x1_TWIN_initScene(TComponent *window);
/* Returns the address of the new window's state field. */
void *x1_createItemGetWin(const char *text);

#endif /* INCLUDE_MAIN_TSLIDER_CREATE_H */
