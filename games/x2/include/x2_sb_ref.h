#ifndef X2_SB_REF_H
#define X2_SB_REF_H

#include <stddef.h>

/*
 * Script values that name an object of the program.
 *
 * A script of the session's script machine holds only 32-bit values. Where a native method hands
 * a script an object (a unit, an actor) to be given back to another method later, the original
 * handed it the object's address. Here the script gets a reference number instead: the same
 * object always gets the same number, and 0 stands for no object.
 */

/* The reference number of object, a new one the first time; 0 for a null pointer. */
int x2_sb_ref(void *object);
/* The object of a reference number; null for 0 or for a number that was never handed out. */
void *x2_sb_deref(int reference);
/* Forgets references whose address lies in [start, start + size): memory overwritten or freed. */
void x2_sb_ref_release_range(const void *start, size_t size);
/* Forgets every reference: the scripts that held them are gone. */
void x2_sb_ref_reset(void);

#endif
