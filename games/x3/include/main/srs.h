/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SRS_H
#define INCLUDE_MAIN_SRS_H

/* Declarations owned by main/srs (effect file names, keys and loading into the sv image lists). */

/* Loads the resource for effectNo if needed and returns its asset name (a path for xglCdReadRecordAllocate), or 0
 * when the effect has no name. s8 is signed char. */
signed char *x3_srsEffectPrepare(int effectNo);

#endif
