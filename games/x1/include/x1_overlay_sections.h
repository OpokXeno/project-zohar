/* Forced into every file of an overlay by the build (X1_OVERLAY is its number).
 * All writable data of the overlay, initialised and zero-initialised, file scope and
 * function scope, goes into two sections of its own. Loading an overlay restores the
 * first from a snapshot and clears the second, as loading did on the console. */
#ifndef X1_OVERLAY_SECTIONS_H
#define X1_OVERLAY_SECTIONS_H

#define X1_SECTION_NAME_2(prefix, number, kind) prefix "x1ov" #number kind
#define X1_SECTION_NAME(prefix, number, kind) X1_SECTION_NAME_2(prefix, number, kind)

#if defined(__APPLE__)
#define X1_SECTION_PREFIX "__DATA,"
#else
#define X1_SECTION_PREFIX ""
#endif

#if X1_OVERLAY == 1
#pragma clang section data = X1_SECTION_PREFIX "x1ov01d" bss = X1_SECTION_PREFIX "x1ov01b"
#elif X1_OVERLAY == 2
#pragma clang section data = X1_SECTION_PREFIX "x1ov02d" bss = X1_SECTION_PREFIX "x1ov02b"
#elif X1_OVERLAY == 10
#pragma clang section data = X1_SECTION_PREFIX "x1ov10d" bss = X1_SECTION_PREFIX "x1ov10b"
#elif X1_OVERLAY == 11
#pragma clang section data = X1_SECTION_PREFIX "x1ov11d" bss = X1_SECTION_PREFIX "x1ov11b"
#elif X1_OVERLAY == 12
#pragma clang section data = X1_SECTION_PREFIX "x1ov12d" bss = X1_SECTION_PREFIX "x1ov12b"
#else
#error "X1_OVERLAY must be the number of an overlay"
#endif

#endif
