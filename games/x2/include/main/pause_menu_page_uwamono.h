#ifndef INCLUDE_MAIN_PAUSE_MENU_PAGE_UWAMONO_H
#define INCLUDE_MAIN_PAUSE_MENU_PAGE_UWAMONO_H

#include "shared.h"

/* Functions of src/main/pause_menu_page_uwamono.c that other files call: the uwamono debug outline drawers.
 * Their bodies only build the outline and draw nothing; the colour or mode argument is not read. */

void x2_DispCollUwamono(void);
void x2_DispPillar(Vector4 *source, float radius, float lift, int color);
void x2_uwamonoDrawPointPath(int slotIndex);
void x2_uwamonoDrawStateLinks(int slotIndex);
void x2_uwamonoDrawPursuitDebug(int slotIndex);
void x2_uwamonoDrawLine(const Vector4 *first, const Vector4 *second, int mode);
void x2_uwamonoDrawFanEdge(const Vector4 *from, float angle, float radius, int mode);
void x2_uwamonoDrawSegmentBox(const Vector4 *from, const Vector4 *to, const int color[4]);
void x2_uwamonoDrawPointAxes(const Vector4 *position);

#endif /* INCLUDE_MAIN_PAUSE_MENU_PAGE_UWAMONO_H */
