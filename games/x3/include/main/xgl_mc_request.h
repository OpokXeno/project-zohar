#ifndef INCLUDE_MAIN_XGL_MC_REQUEST_H
#define INCLUDE_MAIN_XGL_MC_REQUEST_H

/* One request of the xglMc queue: the save number (file, the folder suffix 00..99; -1 for the list and EXIST
 * requests), its buffer and size, and
 * a callback the list and old-data scans call per entry (with the result,
 * and the entry bytes for the old-data check).  The callback is unprototyped
 * because the callers in yajima_test.c differ: DebugCallbackLog takes the result
 * only, McOldDataCheckCallback the result and the entry. */
typedef struct McFileRequest {
    int saveNumber;
    void *bufferAddress;
    int contentsSize;
    int (*callback)();
} McFileRequest;

int x3_xglMcMain(void);

int x3_xglMcRequest(int port, int command, McFileRequest *fileRequest, int *callerResult);

#endif /* INCLUDE_MAIN_XGL_MC_REQUEST_H */
