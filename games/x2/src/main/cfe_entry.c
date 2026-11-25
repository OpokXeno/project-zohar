#include "common.h"
#include "main/cfe_entry.h"
#include "main/cfeEvaluate.h"

extern int x2_cfeEntryCount;
extern CfeActor x2_cfeActors[];

/* Number of entries in cfeActors; each entry is 0x1B0 bytes. */
int x2_cfeGetEntryCount(void) {
    return x2_cfeEntryCount;
}

/* Entry `index` of cfeActors, or null when index is outside the count. */
void *x2_cfeGetEntry(int index) {
    void *entry = 0;

    if (x2_cfeEntryCount == 0 || (entry = &x2_cfeActors[index], !(index < x2_cfeEntryCount))) {
        entry = 0;
    }
    return entry;
}

/* x + y in double precision, returned as float (the soft-float calls fptodp, dpadd, dptofp). */
float x2_cfeFloatAddDouble(float x, double y) {
    return ZGS_DOUBLE_TO_FLOAT(x + y);
}

extern int x2_cfeRangeMin;
extern int x2_cfeRangeMax;
static int cfeRangeValue;

/* Steps the value cfeRangeValue by delta and wraps it inside [cfeRangeMin, cfeRangeMax]:
   below the minimum it goes to the maximum, above the maximum to the minimum. */
void x2_cfeRangeStepWrap(int delta) {
    int next = cfeRangeValue + delta;

    cfeRangeValue = next;
    if (next < x2_cfeRangeMin) {
        cfeRangeValue = x2_cfeRangeMax;
    }
    if (x2_cfeRangeMax < cfeRangeValue) {
        cfeRangeValue = x2_cfeRangeMin;
    }
}

/* Sets the value cfeRangeValue and clamps it into [cfeRangeMin, cfeRangeMax]. */
void x2_cfeRangeSetValue(int value) {
    cfeRangeValue = value;
    if (value < x2_cfeRangeMin) {
        cfeRangeValue = x2_cfeRangeMin;
    }
    if (x2_cfeRangeMax < cfeRangeValue) {
        cfeRangeValue = x2_cfeRangeMax;
    }
}

/* Sets the minimum cfeRangeMin; the value is raised to it when below. */
void x2_cfeRangeSetMin(int lower) {
    x2_cfeRangeMin = lower;
    if (cfeRangeValue < lower) {
        cfeRangeValue = lower;
    }
}

/* Adds delta to the minimum cfeRangeMin, keeps it at or below the maximum, and raises the value to it. */
void x2_cfeRangeAdjustMin(int delta) {
    int next = x2_cfeRangeMin + delta;

    x2_cfeRangeMin = next;
    if (x2_cfeRangeMax < next) {
        x2_cfeRangeMin = x2_cfeRangeMax;
    }
    if (cfeRangeValue < x2_cfeRangeMin) {
        cfeRangeValue = x2_cfeRangeMin;
    }
}

/* Sets the maximum cfeRangeMax; the value is lowered to it when above. */
void x2_cfeRangeSetMax(int upper) {
    x2_cfeRangeMax = upper;
    if (upper < cfeRangeValue) {
        cfeRangeValue = upper;
    }
}

/* Adds delta to the maximum cfeRangeMax, keeps it at or above the minimum, and lowers the value to it. */
void x2_cfeRangeAdjustMax(int delta) {
    int next = x2_cfeRangeMax + delta;

    x2_cfeRangeMax = next;
    if (next < x2_cfeRangeMin) {
        x2_cfeRangeMax = x2_cfeRangeMin;
    }
    if (x2_cfeRangeMax < cfeRangeValue) {
        cfeRangeValue = x2_cfeRangeMax;
    }
}

int x2_cfeRangeGetValue(void) {
    return cfeRangeValue;
}

int x2_cfeRangeGetMin(void) {
    return x2_cfeRangeMin;
}

int x2_cfeRangeGetMax(void) {
    return x2_cfeRangeMax;
}

/* Range limits (the value is kept inside them) and the entry, command, group and sound-record counts. */
int x2_cfeRangeMin = 0;
int x2_cfeRangeMax = 1000;
int x2_cfeEntryCount = 0;
int x2_cfeCommandCount = 0;
int x2_cfeGroupCount = 0;
int x2_cfeEvalEntryCount = 0;
int x2_cfeSndRecordCount = 0;
