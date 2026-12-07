#include "common.h"
#include "main/sce_sif.h"

typedef int s32;

extern sceSifClientData x3_gIoRpcCallBlock;
extern s32 x3_gIoRpcInputBlock[];
extern s32 x3_gIoRpcReplyBlock[];
/* The reply word of the rpc block at gIoRpcReplyBlock. */
#define ioRpcReply (x3_gIoRpcReplyBlock[0])

/* IOPSUB command numbers: the value query, the indexed query (base + index), the notify, and
 * the post and fetch bases (base + command; the post and fetch commands are the IOPSUB store numbers). */
#define IO_RPC_QUERY_VALUE 0x100
#define IO_RPC_QUERY_INDEXED_BASE 0x200
#define IO_RPC_NOTIFY 0x2FF
#define IO_RPC_POST_BASE 0x400
#define IO_RPC_FETCH_BASE 0x500

/* Sends one rpc with the given command to the IOP; the input block goes out and the reply lands in
 * gIoRpcReplyBlock. Returns the sceSifCallRpc result. */
s32 x3_ioRpcCall(s32 command) {
    return sceSifCallRpc(&x3_gIoRpcCallBlock, command, 0, x3_gIoRpcInputBlock, 0x40, x3_gIoRpcReplyBlock, 0x40, 0, 0);
}

/* Queries the IOP for one value: queryValue goes in the input block; returns the reply word. */
s32 x3_ioRpcQueryValue(s32 queryValue) {
    x3_gIoRpcInputBlock[0] = queryValue;
    x3_ioRpcCall(IO_RPC_QUERY_VALUE);
    return ioRpcReply;
}

/* Queries the IOP for the entry queryIndex (command IO_RPC_QUERY_INDEXED_BASE + index); returns the reply word. */
s32 x3_ioRpcQueryIndexed(s32 queryIndex) {
    x3_gIoRpcInputBlock[0] = queryIndex;
    x3_ioRpcCall(queryIndex + IO_RPC_QUERY_INDEXED_BASE);
    return ioRpcReply;
}

/* Sends the notify command to the IOP; the reply is not read. */
void x3_ioRpcSendNotify(void) {
    x3_ioRpcCall(IO_RPC_NOTIFY);
}

s32 ioRpcSendPostedRecord();

/* One DMA transfer to IOP memory (the layout of sceSifDmaData). */
typedef struct IoRpcPostedRecord {
    s32 sourceAddress; /* +0x00, EE address */
    s32 iopAddress;    /* +0x04, the reply of the IOP */
    s32 byteCount;     /* +0x08 */
    s32 mode;          /* +0x0C, always 0 */
} IoRpcPostedRecord;

/* Asks the IOP for a parking address with command IO_RPC_POST_BASE + command, then DMAs byteCount bytes from eeAddress
 * to it. Returns the IOP address, or -1 when the IOP replied 0. */
s32 x3_ioRpcPostRecord(s32 command, s32 eeAddress, s32 byteCount) {
    IoRpcPostedRecord postedRecord;
    s32 postResult;

    x3_ioRpcCall(command + IO_RPC_POST_BASE);
    postResult = -1;
    if (ioRpcReply != 0) {
        postedRecord.sourceAddress = eeAddress;
        postedRecord.iopAddress = ioRpcReply;
        postedRecord.byteCount = byteCount;
        postedRecord.mode = 0;
        ioRpcSendPostedRecord(&postedRecord.sourceAddress, 1);
        postResult = ioRpcReply;
    }
    return postResult;
}

s32 ioRpcReplyBlockDecode();

/* Asks the IOP for a parked block with command IO_RPC_FETCH_BASE + command, then copies byteCount bytes from that IOP
 * address to eeAddress (ioRpcReplyBlockDecode). Returns the IOP address, or -1 when the IOP replied 0. */
s32 x3_ioRpcFetchBlock(s32 command, s32 eeAddress, s32 byteCount) {
    s32 replyBlock[8];

    x3_ioRpcCall(command + IO_RPC_FETCH_BASE);
    if (ioRpcReply == 0) {
        return -1;
    }
    ioRpcReplyBlockDecode(&replyBlock[0], ioRpcReply, eeAddress, byteCount, 0);
    return ioRpcReply;
}

/* The input words of the rpc calls (query operands). */
s32 x3_gIoRpcInputBlock[16];

/* The reply words of the rpc calls; ioRpcReply reads word 0. */
s32 x3_gIoRpcReplyBlock[16];