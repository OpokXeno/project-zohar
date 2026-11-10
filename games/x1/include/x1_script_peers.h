/* The engine records behind the script classes xeno/Chr, xeno/Unit and xeno/Camera.
 *
 * Actors, map units and event cameras are records of the engine that hold real pointers.
 * They stay where the engine keeps them, outside the range that script references can
 * name. A script reaches them in two ways:
 *
 *   - The "peer" field of a Chr or a Unit object holds a peer handle (x1_script_mem.h) of
 *     the actor or of the map unit. The functions below make the handle of a record and
 *     turn a handle back into the record. A reference that is not the handle of a record
 *     of the right array is reported and gives null, so that the native that asked does
 *     nothing.
 *
 *   - A xeno/Camera object is a small record in the range that carries the class word and
 *     the number of the event camera. The class has no fields, so bytecode only passes the
 *     reference back to the natives, which take the camera's number from it.
 *
 * The file also keeps the small records that natives hand to bytecode as objects with
 * fields (the shared vectors), which have to lie in the range.
 */
#ifndef X1_SCRIPT_PEERS_H
#define X1_SCRIPT_PEERS_H

#include "shared.h"

#include <stddef.h>

struct Actor;
struct MapUnitRecord;

/* The handle of an element of the actor array for a peer field or a result slot. 0 for
 * null, and 0 after a report for a pointer that is not an element of the array. */
zref x1_script_actor_ref(struct Actor *actor);
/* The actor behind a peer reference. Null for a null reference without a report. Null
 * after a report for a handle that was forgotten, for a reference that is no handle and for
 * the handle of another kind of record. */
struct Actor *x1_script_actor(zref reference);

/* The same pair for the elements of the map unit array. */
zref x1_script_unit_ref(struct MapUnitRecord *unit);
struct MapUnitRecord *x1_script_unit(zref reference);

/* Reports a native that was called on an object whose peer field is null. The original
 * followed the null pointer. Only the first calls are reported. */
void x1_script_peer_missing(const char *class_name);

/* Number of event cameras. */
#define X1_SCRIPT_CAMERA_COUNT 8

/* The xeno/Camera object of an event camera: the same object for the same number. The class
 * word is written at each call. 0 after a report for a number outside the cameras. */
zref x1_script_camera_ref(int camera_id, JavaClass *camera_class);
/* The number of the event camera of a xeno/Camera object, or -1 after a report when the
 * reference is not one of the objects that x1_script_camera_ref gave. */
int x1_script_camera_id(zref reference);

/* A record of size bytes in the range that one native keeps and hands to bytecode again and
 * again, as the original kept a static record. The holder is the native's own static
 * pointer. The record is allocated again after the script memory was closed. */
void *x1_script_shared_record(void **holder, size_t size, const char *tag);

/* The script object of a reference with its class checked. Null for a null reference, and
 * null after a report for a bad reference or an object of another class. */
SceneObject x1_script_instance(zref reference, JavaClass *clazz);

#endif
