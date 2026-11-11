/* Weak stand-ins for functions of files outside the ov02 group that the U.M.N. terminal calls
 * and that are not in the build yet. The real function replaces its stand-in at link time,
 * and the stand-in is then deleted here. Each one starts with X1_PENDING_CALLED, which counts
 * its calls for the report of an automated run. */
#include "x1_port.h"
#include "x1_run_report.h"

#include "main/menu_model.h"

#define X1_PENDING __attribute__((weak))

/* The program asks for this symbol (app/CMakeLists.txt) so that the linker takes this object:
 * nothing else refers to it before overlay 2, which is linked whole, is read. */
const int x1_pending_ov02_anchor = 1;

/* ---- Models of the menus (main/menu_model.c) ---- */

X1_PENDING void x1_MenuModelSubWindowBreak(MenuModelUnit *unit) {
    X1_PENDING_CALLED();
    (void)unit;
}
X1_PENDING void x1_MenuModelSubWindowSet(MenuModelUnit *unit, int studioId, int mode) {
    X1_PENDING_CALLED();
    (void)unit;
    (void)studioId;
    (void)mode;
}
X1_PENDING void x1_MenuModelControl(MenuModelUnit *unit) {
    X1_PENDING_CALLED();
    (void)unit;
}
/* The original takes the unit as its motion target view. */
X1_PENDING void x1_MenuModelMotionSet(void *target, unsigned int dataId) {
    X1_PENDING_CALLED();
    (void)target;
    (void)dataId;
}

/* ---- Menu text helpers (main/menu_1.c) ---- */

/* The number as text. The stand-in gives an empty text. */
X1_PENDING char *x1_MenuNumberTextGet(long long number, int digitsBeforeUnits, int leadingZeroes) {
    static char empty[1];

    X1_PENDING_CALLED();
    (void)number;
    (void)digitsBeforeUnits;
    (void)leadingZeroes;
    return empty;
}
