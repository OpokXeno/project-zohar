#ifndef INCLUDE_MAIN_PAUSE_MENU_PAGE_ENEMY_H
#define INCLUDE_MAIN_PAUSE_MENU_PAGE_ENEMY_H

#include "shared.h"
#include "main/enemy_1.h"
#include "main/xgl_2.h"
#include "main/xgl_studio.h"

/* Draws the marker model `model` (one of the models Enemy_SystemInit loads) one unit above position. */
void x1_Debug_Mark(const Vector4 *position, void *model);

/* Functions and data used by other translation units. */
extern short x1_DebugActor;

#endif /* INCLUDE_MAIN_PAUSE_MENU_PAGE_ENEMY_H */
