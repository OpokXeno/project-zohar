/* Forced into every file of an overlay by the build (X3_OVERLAY is its number).
 * All writable data of the overlay, initialised and zero-initialised, file scope and
 * function scope, goes into two sections of its own. Loading an overlay restores the
 * first from a snapshot and clears the second, as loading did on the console.
 *
 * On Windows the data goes to the part "$m" of each section, between the markers of
 * x3_overlay.c in the parts "$a" and "$z", which the linker puts first and last. */
#ifndef X3_OVERLAY_SECTIONS_H
#define X3_OVERLAY_SECTIONS_H

#if X3_OVERLAY == 1
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x3ov01d" bss = "__DATA,x3ov01b"
#elif defined(_WIN32)
#pragma clang section data = "x3ov01d$m" bss = "x3ov01b$m"
#else
#pragma clang section data = "x3ov01d" bss = "x3ov01b"
#endif
#elif X3_OVERLAY == 2
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x3ov02d" bss = "__DATA,x3ov02b"
#elif defined(_WIN32)
#pragma clang section data = "x3ov02d$m" bss = "x3ov02b$m"
#else
#pragma clang section data = "x3ov02d" bss = "x3ov02b"
#endif
#elif X3_OVERLAY == 4
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x3ov04d" bss = "__DATA,x3ov04b"
#elif defined(_WIN32)
#pragma clang section data = "x3ov04d$m" bss = "x3ov04b$m"
#else
#pragma clang section data = "x3ov04d" bss = "x3ov04b"
#endif
#else
#error "X3_OVERLAY must be the number of an overlay"
#endif

#endif
