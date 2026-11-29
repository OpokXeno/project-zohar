/* Forced into every file of an overlay by the build (X2_OVERLAY is its number).
 * All writable data of the overlay, initialised and zero-initialised, file scope and
 * function scope, goes into two sections of its own. Loading an overlay restores the
 * first from a snapshot and clears the second, as loading did on the console.
 *
 * On Windows the data goes to the part "$m" of each section, between the markers of
 * x2_overlay.c in the parts "$a" and "$z", which the linker puts first and last. */
#ifndef X2_OVERLAY_SECTIONS_H
#define X2_OVERLAY_SECTIONS_H

#if X2_OVERLAY == 1
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x2ov01d" bss = "__DATA,x2ov01b"
#elif defined(_WIN32)
#pragma clang section data = "x2ov01d$m" bss = "x2ov01b$m"
#else
#pragma clang section data = "x2ov01d" bss = "x2ov01b"
#endif
#elif X2_OVERLAY == 2
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x2ov02d" bss = "__DATA,x2ov02b"
#elif defined(_WIN32)
#pragma clang section data = "x2ov02d$m" bss = "x2ov02b$m"
#else
#pragma clang section data = "x2ov02d" bss = "x2ov02b"
#endif
#else
#error "X2_OVERLAY must be the number of an overlay"
#endif

#endif
