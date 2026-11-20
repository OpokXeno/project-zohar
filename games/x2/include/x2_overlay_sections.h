/* Forced into every file of an overlay by the build (X2_OVERLAY is its number).
 * All writable data of the overlay, initialised and zero-initialised, file scope and
 * function scope, goes into two sections of its own. Loading an overlay restores the
 * first from a snapshot and clears the second, as loading did on the console. */
#ifndef X2_OVERLAY_SECTIONS_H
#define X2_OVERLAY_SECTIONS_H

#if X2_OVERLAY == 1
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x2ov01d" bss = "__DATA,x2ov01b"
#else
#pragma clang section data = "x2ov01d" bss = "x2ov01b"
#endif
#elif X2_OVERLAY == 2
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x2ov02d" bss = "__DATA,x2ov02b"
#else
#pragma clang section data = "x2ov02d" bss = "x2ov02b"
#endif
#else
#error "X2_OVERLAY must be the number of an overlay"
#endif

#endif
