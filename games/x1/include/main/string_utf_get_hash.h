#ifndef INCLUDE_MAIN_STRING_UTF_GET_HASH_H
#define INCLUDE_MAIN_STRING_UTF_GET_HASH_H

#include "shared.h"

/* xmalloc categories of the class loader's allocations (xheap_info totals). */
enum {
    VM_HEAP_LOOKUP_TABLE = 2,
    VM_HEAP_FIELDS = 10,
    VM_HEAP_METHODS = 11,
    VM_HEAP_INTERFACES = 12,
    VM_HEAP_OBJECT = 14,
    VM_HEAP_DISPATCH_TABLE = 15,
    VM_HEAP_STRING = 20
};

/* The class and constant-string lookup tables are hash tables of 512 chains. */
#define VM_HASH_BUCKETS 512
#define VM_HASH_MASK (VM_HASH_BUCKETS - 1)
#define VM_HASH_LAST_BUCKET (VM_HASH_BUCKETS - 1)

/* java.lang.String.hashCode: hash = hash * 31 + byte. */
#define JAVA_HASH_MULTIPLIER 31

/*
 * One interned name. The entry is a record of the machine in the script heap, with real
 * pointers: the chain of its bucket and the bytes, which lie in a class image, in the
 * program's constant data or, for loadConstString2, right behind the entry.
 *
 * The rest of the game sees an entry as a SceneString and reads its hash and its bytes
 * through that type, so both layouts have to agree on these two members.
 */
struct ConstString {
    struct ConstString *next;
    unsigned short hash;
    unsigned short length;
    /* Not always NUL-terminated: length counts the bytes. loadConstString2 points this at the
       entry's own trailing storage and writes a NUL behind the copy. */
    char *bytes;
    char data[1];
};

_Static_assert(offsetof(struct ConstString, hash) == offsetof(SceneString, hash),
               "an interned name is read through SceneString");
_Static_assert(offsetof(struct ConstString, bytes) == offsetof(SceneString, bytes),
               "an interned name is read through SceneString");

/* A ConstString without its trailing bytes. */
#define VM_CONST_STRING_HEADER_SIZE offsetof(struct ConstString, data)

extern ConstString **x1_constStringTable;

/*
 * Unlinks the entries that were made after a heap mark. heap_boundary is the payload of the
 * last heap block that stays, or 0 when none stays.
 */
void x1_reloadConstString(void *heap_boundary);

/* Functions and data used by other translation units. */
SceneString *x1_loadConstString(const char *bytes, int length);
SceneString *x1_loadConstString2(const char *bytes, int length);
ConstString *x1_findConstString(const char *bytes, int length);
int x1_StringUtf_getHash(const char *bytes, int length);
void *x1_StringUtf_create(int length);

#endif /* INCLUDE_MAIN_STRING_UTF_GET_HASH_H */
