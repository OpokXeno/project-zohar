/*
 * Declarations of src/main/xgl_mc.c that the public header does not carry.
 */

#ifndef SRC_MAIN_XGL_MC_H
#define SRC_MAIN_XGL_MC_H
#include "main/xgl_mc.h"

/* The caller's request parameters: save slot, file name, data and size. */
typedef struct McRequestArguments {
    int slot;
    const unsigned char *path;
    void *buffer;
    int size;
} McRequestArguments;

int x1_xglMcRequest(int card, int operation, const McRequestArguments *arguments, int *result);
int x1_xglMcGetState(void);
void x1_xglMcReset(void);
int x1_xglMcEasyLoad(const char *path, void *buffer, int size);
int x1_xglMcEasySave(const char *path, const void *buffer, int size);

#endif /* SRC_MAIN_XGL_MC_H */
