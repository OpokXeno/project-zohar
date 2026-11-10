/*
 * Declarations of src/main/toolkit.c: the natives of xeno/util/Toolkit.
 */

#ifndef SRC_MAIN_TOOLKIT_H
#define SRC_MAIN_TOOLKIT_H

#include "shared.h"
#include "main/act_1.h"
#include "main/exm_2.h"
#include "main/find_native_method.h"
#include "main/jni.h"
#include "main/near_dir.h"
#include "main/sef.h"
#include "main/stage_1.h"
#include "main/string_utf_get_hash.h"
#include "main/toolkit.h"
#include "x1_script_mem.h"

extern const char x1_unit_field_id[];
extern const char x1_unit_field_algorithm[];
extern const char x1_unit_field_px[];
extern const char x1_unit_field_py[];
extern const char x1_unit_field_pz[];
extern const char x1_unit_field_rx[];
extern const char x1_unit_field_ry[];
extern const char x1_unit_field_rz[];
extern const char x1_unit_field_peer[];
extern const char x1_lightPeerClassName[];

/*
 * getPeer_Uwamono (main VA 0x002f93f8): reads the unit id field, creates the Uwamono
 * peer, gives it a script thread, copies the position and rotation fields into the peer,
 * converts the rotations from degrees to radians, and stores the peer in the object's peer
 * field.
 */
void *x1_getPeer_Uwamono(SceneObject java_unit);
void *x1_getPeer_Enepc(SceneObject java_character);

/* Defined in src/main/jni.c: kind, call frames and stack slots of the new thread. */
extern JThread *x1_JNI_createThread(int kind, int frame_count, int slot_count);

/* The engine functions behind the peers. Each is declared as its own file defines it, apart
 * from the record types, which are the shared ones of main/act_1.h and main/exm_2.h. */
extern Actor *x1_ACT_createChr(int identifier, int character_id);
extern Actor *x1_ACT_createEnemy(int identifier, int enemy_id);
extern void x1_ACT_initMotion(Actor *peer);
extern void x1_ACT_updateNPC(Actor *peer);
extern void x1_ACT_loadResource(Actor *peer, int id);
extern void x1_ACT_loadMotion(Actor *peer, int id, int category);
extern MapUnitRecord *x1_MAP_createUnitPeer(int identifier, int unit_id);
extern MapUnitRecord *x1_Unit_CreateUwamono(int identifier, int unit_id);
extern int x1_MAP_loadUnitResource(MapUnitRecord *peer, int id);

/* Defined in src/main/script.c: the current resource id, and the data of a file of the
 * current script volume as a reference (0 when the volume has no such file). */
extern int x1_XTK_getResourceID(void);
extern int x1_XTK_findFile(const char *path);

/* Defined in src/main/res_get_path.c: block, type, resource id and flags. */
extern void *x1_RES_loadFile(int command, int callback, int resource_id, int flags);

extern UnitSequenceEntry x1_unitSequence[MAP_UNIT_COUNT];

#endif /* SRC_MAIN_TOOLKIT_H */
