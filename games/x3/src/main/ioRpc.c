/*
 * The stores of the helper service (IOPSUB): numbered buffers that keep data for the game while its own buffers are
 * used by others. The field keeps its two sound streams there (gameLoopRuntime.c).
 *
 * The original kept the stores in the memory of the console's second processor and reached them with remote calls,
 * one command per call: a query that reserved a store of the size asked and answered with its number, a notify, the
 * post of a block into a store (command 0x400 + n) and the fetch of a store back (0x500 + n). The port keeps the
 * stores in the game's own memory. The commands keep their meaning: what the helper service answered for the store
 * numbers, it answers here.
 */
#include "common.h"
#include "shared.h"
#include "main/ioRpc.h"
#include "zohar/zmem.h"

#include <string.h>

/* The stores a session can hold at once. The game reserves two. */
#define IO_STORE_COUNT 16

typedef struct IoStore {
    unsigned char *data;
    int size;
} IoStore;

static ZmemScope *ioStoreScope;
static IoStore ioStores[IO_STORE_COUNT];

/* The store of number n, or null when there is none. Store numbers start at 1: a reply of 0 means no store. */
static IoStore *ioStoreGet(int number) {
    if (number < 1 || number > IO_STORE_COUNT || ioStores[number - 1].data == 0)
        return 0;
    return &ioStores[number - 1];
}

/* Reserves a store of queryValue bytes and returns its number, 0 when none is free. The game sends as the value the
 * room of the buffer it posts from. */
int x3_ioRpcQueryValue(int queryValue) {
    int i;

    if (queryValue <= 0)
        return 0;
    if (ioStoreScope == 0)
        ioStoreScope = zmem_scope_open(ZMEM_SESSION, "x3 helper stores");
    for (i = 0; i < IO_STORE_COUNT; i++) {
        if (ioStores[i].data == 0) {
            ioStores[i].data = zmem_alloc(ioStoreScope, (size_t)queryValue, 64, "helper store");
            if (ioStores[i].data == 0)
                return 0;
            ioStores[i].size = queryValue;
            return i + 1;
        }
    }
    return 0;
}

/* The indexed query of the original. No file calls it and the helper service's answer is not known: it answers 0. */
int x3_ioRpcQueryIndexed(int queryIndex) {
    (void)queryIndex;
    return 0;
}

/* The notify the game sends before it reserves its stores again (gameLoopResetRpcState): the stores reserved before
 * are let go, so that a reset of the field does not hold more stores each time. */
void x3_ioRpcSendNotify(void) {
    int i;

    for (i = 0; i < IO_STORE_COUNT; i++) {
        if (ioStores[i].data != 0)
            zmem_free(ioStores[i].data);
        ioStores[i].data = 0;
        ioStores[i].size = 0;
    }
}

/* Copies byteCount bytes from source into store n. Returns n, or -1 when there is no store n. A block larger than the
 * store is cut at the store's size. */
int x3_ioRpcPostRecord(int store, const void *source, int byteCount) {
    IoStore *target = ioStoreGet(store);

    if (target == 0)
        return -1;
    if (byteCount > target->size)
        byteCount = target->size;
    if (byteCount > 0)
        memcpy(target->data, source, (size_t)byteCount);
    return store;
}

/* Copies byteCount bytes of store n to destination. Returns n, or -1 when there is no store n. */
int x3_ioRpcFetchBlock(int store, void *destination, int byteCount) {
    IoStore *source = ioStoreGet(store);

    if (source == 0)
        return -1;
    if (byteCount > source->size)
        byteCount = source->size;
    if (byteCount > 0)
        memcpy(destination, source->data, (size_t)byteCount);
    return store;
}
