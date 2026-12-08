/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SRS_H
#define INCLUDE_MAIN_SRS_H

/* Declarations owned by main/srs (effect file names, keys and loading into the sv image lists). */

/* Loads the resource for effectNo if needed and returns its asset name (a path for xglCdReadRecordAllocate), or 0
 * when the effect has no name. s8 is signed char. */
signed char *x3_srsEffectPrepare(int effectNo);

/* The name at +0x14 of a loaded effect file, or 0 when it is empty. */
char *x3_srsFileBufferName(char *resource);
/* Registers a loaded effect file (a pointer to its bytes) in a free image list from 4 to 43. */
int x3_srsStartResourceLoad(void *resourceHandle, int argument);
int x3_srsRegisterFileResult(void *effectHandleIndex, int unused_arg1, int effectHandleValue);
void x3_srsRegisterFile(void *effectHandleIndex, int unused_arg1, int effectHandleValue);
/* Releases or counts the image lists 4 to 43 that hold the file resourceHandle (null for all). */
int x3_srsReleaseEffectRecordsByResource(const void *resourceHandle, int shouldRelease);
int x3_srsReleaseEffectRecordsByKey(int effectKey, int shouldRelease);
int x3_srsReleaseFixedFiles(int effectKey, int shouldRelease);
int x3_svFindEffectMapperIndex(int effectNo);
void x3_srsFixedReadComplete(void *request);

#endif
