/* Forced into every file of an overlay by the build (X1_OVERLAY is its number).
 * All writable data of the overlay, initialised and zero-initialised, file scope and
 * function scope, goes into two sections of its own. Loading an overlay restores the
 * first from a snapshot and clears the second, as loading did on the console.
 *
 * On Windows the data goes to the part "$m" of each section, between the markers of
 * x1_overlay.c in the parts "$a" and "$z", which the linker puts first and last. */
#ifndef X1_OVERLAY_SECTIONS_H
#define X1_OVERLAY_SECTIONS_H

#if X1_OVERLAY == 1
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x1ov01d" bss = "__DATA,x1ov01b"
#elif defined(_WIN32)
#pragma clang section data = "x1ov01d$m" bss = "x1ov01b$m"
#else
#pragma clang section data = "x1ov01d" bss = "x1ov01b"
#endif
#elif X1_OVERLAY == 2
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x1ov02d" bss = "__DATA,x1ov02b"
#elif defined(_WIN32)
#pragma clang section data = "x1ov02d$m" bss = "x1ov02b$m"
#else
#pragma clang section data = "x1ov02d" bss = "x1ov02b"
#endif
#elif X1_OVERLAY == 10
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x1ov10d" bss = "__DATA,x1ov10b"
#elif defined(_WIN32)
#pragma clang section data = "x1ov10d$m" bss = "x1ov10b$m"
#else
#pragma clang section data = "x1ov10d" bss = "x1ov10b"
#endif
#elif X1_OVERLAY == 11
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x1ov11d" bss = "__DATA,x1ov11b"
#elif defined(_WIN32)
#pragma clang section data = "x1ov11d$m" bss = "x1ov11b$m"
#else
#pragma clang section data = "x1ov11d" bss = "x1ov11b"
#endif
#elif X1_OVERLAY == 12
#if defined(__APPLE__)
#pragma clang section data = "__DATA,x1ov12d" bss = "__DATA,x1ov12b"
#elif defined(_WIN32)
#pragma clang section data = "x1ov12d$m" bss = "x1ov12b$m"
#else
#pragma clang section data = "x1ov12d" bss = "x1ov12b"
#endif
#else
#error "X1_OVERLAY must be the number of an overlay"
#endif

#endif
