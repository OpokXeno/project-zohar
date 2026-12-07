#ifndef INCLUDE_MAIN_IORPC_H
#define INCLUDE_MAIN_IORPC_H

/* The stores of the helper service (src/main/ioRpc.c): numbered buffers that keep data for the game. */

/* Reserves a store of queryValue bytes. Returns its number, 0 when none is free. */
int x3_ioRpcQueryValue(int queryValue);
int x3_ioRpcQueryIndexed(int queryIndex);
/* Lets go of every store. */
void x3_ioRpcSendNotify(void);
/* Copies a block into store n, or store n into a block. Return n, or -1 when there is no store n. */
int x3_ioRpcPostRecord(int store, const void *source, int byteCount);
int x3_ioRpcFetchBlock(int store, void *destination, int byteCount);

#endif /* INCLUDE_MAIN_IORPC_H */
