#include "common.h"
#include "debug_break.h"
#include "main/xgl_debug_file.h"


void x2_xglDebFileEmpty(void) {}

/* Debug stubs: each passes a fixed "Don't use ..." message to printf. */
int x2_xglDebFileSize(const char *name) {
    printf("Don't use xglDebFileSize()\n");
    DEBUG_BREAK();
    return -1;
}

int x2_xglDebFileRead(const char *name, void *buffer) {
    printf("Don't use xglDebFileRead()\n");
    DEBUG_BREAK();
    return -1;
}

int x2_xglDebFileWrite(const char *name, const void *buffer, int size) {
    printf("Don't use xglDebFileWrite()\n");
    DEBUG_BREAK();
    return -1;
}
