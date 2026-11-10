#ifndef INCLUDE_MAIN_RSRC_H
#define INCLUDE_MAIN_RSRC_H

#include "shared.h"

/*
 * Resource arena records of src/main/rsrc.c.
 *
 * The arena is one block of the caller's memory: general heap allocations
 * grow upward from `memory`, the fixed-size item table (item_capacity
 * RsrcItem slots) sits directly below the manager, and the manager struct
 * itself occupies the last sizeof(RsrcManager) bytes of the block, at an
 * address that suits its pointers. `heap_bound` is the number of bytes
 * between the start of the block and the item table, the heap's usable limit.
 * act_1.c sets up its matrix heap by hand with its own item table.
 *
 * The records live in memory only. They hold real pointers, and every size
 * that the arena computes comes from sizeof.
 */

/*
 * An item's key: the name of a file item, the number an anonymous allocation
 * is filed under, or the owner of such an allocation. The original kept all
 * three in one 32-bit word, an owner as its address. RsrcItem.key_type says
 * which member is in use.
 */
typedef union RsrcKey {
    u32 value;
    char *name;
    const void *owner;
} RsrcKey;

enum RsrcKeyType { RSRC_KEY_VALUE = 0, RSRC_KEY_NAME = 1, RSRC_KEY_OWNER = 2 };

typedef struct RsrcItem {
    u32 size;
    u8 kind;
    u8 item_id;
    u16 flags;
    char *data;
    RsrcKey key;
    u8 key_type;
} RsrcItem;

typedef struct RsrcManager {
    char *heap_origin;
    char *heap_cursor;
    u32 heap_bound;
    RsrcItem *items;
    u16 item_count;
    u16 item_capacity;
    u8 unmodeled_14[12];
} RsrcManager;

void x1_RSRC_inactiveSource(RsrcManager *manager, int source);
RsrcManager *x1_RSRC_create(void *memory, u32 memory_size, int item_capacity);
void x1_RSRC_setPrintParam(int index, int length);
int x1_RSRC_info(RsrcManager *manager, int mode);
char *x1_RSRC_getDefaultPath(void);
char *x1_RSRC_setDefaultPath(char *path);
void x1_RSRC_init(RsrcManager *manager);
int x1_RSRC_check(RsrcManager *manager, int size);
void *x1_RSRC_alloc(RsrcManager *manager, u32 size, int key);
/* The same with the owner of the allocation as its key, and the release of everything an
 * owner has. The original passed the owner's address to RSRC_alloc and RSRC_inactiveSource
 * as a number. */
void *x1_RSRC_allocOwner(RsrcManager *manager, u32 size, const void *owner);
void x1_RSRC_inactiveOwner(RsrcManager *manager, const void *owner);
void *x1_RSRC_searchFile(RsrcManager *manager, char *name);
void x1_RSRC_dispose(RsrcManager *manager, int mode);
RsrcItem *x1_RSRC_getItemID(RsrcManager *manager, int id);
RsrcItem *x1_RSRC_getItem2(RsrcManager *manager, u32 key);
RsrcItem *x1_RSRC_getItem(RsrcManager *manager, void *data);
void *x1_RSRC_loadFileSub(RsrcManager *manager, char *path, char *file_name);
void *x1_RSRC_loadFile2(RsrcManager *manager, char *path, char *file_name);
void *x1_RSRC_loadFile(RsrcManager *manager, char *file_name);
RsrcItem *x1_RSRC_getDirtyItem(RsrcManager *manager, u32 size);

#endif /* INCLUDE_MAIN_RSRC_H */
