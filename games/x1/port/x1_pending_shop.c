/* Stand-ins the shop (main/menu_shop.c) needs for game functions whose files are not ported
 * yet. Each one is a weak definition as in x1_pending.c: the real function replaces it at link
 * time when its file joins the build, and the stand-in is then deleted from this file. */
#include "x1_port.h"
#include "x1_run_report.h"

#define X1_PENDING __attribute__((weak))

/* ---- Menu helpers (main/menu_1.c) ---- */

X1_PENDING int x1_MenuBoxInc(unsigned int index) {
    X1_PENDING_CALLED();
    (void)index;
    return 0;
}
X1_PENDING int x1_MenuBoxMoneyGet(int index, int priceMode) {
    X1_PENDING_CALLED();
    (void)index;
    (void)priceMode;
    return 0;
}
X1_PENDING int x1_MenuWeaponEquipCheck(int charId, int weaponId) {
    X1_PENDING_CALLED();
    (void)charId;
    (void)weaponId;
    return 0;
}
X1_PENDING int x1_MenuFrameEquipCheck(int charId, int frameId) {
    X1_PENDING_CALLED();
    (void)charId;
    (void)frameId;
    return 0;
}
X1_PENDING int x1_MenuEngineEquipCheck(int charId, int engineId) {
    X1_PENDING_CALLED();
    (void)charId;
    (void)engineId;
    return 0;
}
X1_PENDING char *x1_MenuNumberTextGet(long long number, int digitsBeforeUnits, int leadingZeroes) {
    static char empty[1];

    X1_PENDING_CALLED();
    (void)number;
    (void)digitsBeforeUnits;
    (void)leadingZeroes;
    return empty;
}
