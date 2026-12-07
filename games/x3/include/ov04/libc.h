/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_LIBC_H
#define INCLUDE_OV04_LIBC_H

#include "shared.h"
#include "main/runtime.h"

/* The C library functions OV04 calls. */
void exit(int status) __attribute__((noreturn));

#endif
