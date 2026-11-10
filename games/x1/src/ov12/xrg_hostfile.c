/*
 * OV12 original TU 91: 0x00a4e340..0x00a4e488 (7 functions)
 * Host file stubs that report the unsupported-function error.
 */
#include "common.h"
#include "shared.h"
#include "xrg_hostfile.h"

int x1_XrgHostCreateOpen(const char *filename) {
    x1_RgError(x1_xrg_host_unsupported_message, x1_xrg_host_source_file, 46);
    return 0;
}

int x1_XrgHostReadOpen(const char *filename) {
    x1_RgError(x1_xrg_host_unsupported_message, x1_xrg_host_source_file, 52);
    return 0;
}

int x1_XrgHostSeekTop(int handle) {
    x1_RgError(x1_xrg_host_unsupported_message, x1_xrg_host_source_file, 58);
    return 0;
}

int x1_XrgHostSeekLast(int handle) {
    x1_RgError(x1_xrg_host_unsupported_message, x1_xrg_host_source_file, 64);
    return 0;
}

void x1_XrgHostClose(int handle) {
    x1_RgError(x1_xrg_host_unsupported_message, x1_xrg_host_source_file, 70);
}

int x1_XrgHostRead(int handle, void *buffer, int size) {
    x1_RgError(x1_xrg_host_unsupported_message, x1_xrg_host_source_file, 75);
    return 0;
}

int x1_XrgHostWrite(int handle, const void *buffer, int size) {
    x1_RgError(x1_xrg_host_unsupported_message, x1_xrg_host_source_file, 81);
    return 0;
}

const char x1_xrg_host_unsupported_message[24] = "use host function";
const char x1_xrg_host_source_file[24] = "../xrg_hostfile.euc.c";
