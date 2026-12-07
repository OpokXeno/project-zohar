/* Overlays in the port: see x3_overlay.h. Episode III has three: 1 the logo and the title, 2 the battle, 4 the
 * minigame. */
#include "x3_overlay.h"
#include "x3_port.h"

#include "zohar/zlog.h"

/* The build puts each overlay's writable data into two sections of its own
 * (x3_overlay_sections.h). The linker gives their bounds. An overlay with no file in
 * the build has no sections, so the bounds are weak and may be absent. */
#if defined(__APPLE__)
#define X3_BOUNDS(number)                                                                                              \
    extern char x3_start_d##number[] __asm("section$start$__DATA$x3ov" #number "d");                                   \
    extern char x3_stop_d##number[] __asm("section$end$__DATA$x3ov" #number "d");                                      \
    extern char x3_start_b##number[] __asm("section$start$__DATA$x3ov" #number "b");                                   \
    extern char x3_stop_b##number[] __asm("section$end$__DATA$x3ov" #number "b");
#elif defined(_WIN32)
/* The object format has no section bounds of its own. The linker orders the parts of a section
 * whose names differ after a dollar sign by those names, and the overlay's data lies in the part
 * "$m" (x3_overlay_sections.h), so markers in "$a" and "$z" give the bounds. The linker also
 * keeps initialised and zero-initialised data in separate sections of the same name: each marker
 * is of the kind of the data it bounds. A data marker has a value, and a zero marker is placed
 * through the pragma for zero-initialised data, as the overlay's own zero-initialised data is. */
#define X3_PRAGMA(text) _Pragma(#text)
#define X3_BOUNDS_IN(number, zero_first, zero_last)                                                                    \
    __attribute__((section("x3ov" #number "d$a"))) char x3_start_d##number[1] = {1};                                   \
    __attribute__((section("x3ov" #number "d$z"))) char x3_stop_d##number[1] = {1};                                    \
    X3_PRAGMA(clang section bss = zero_first) char x3_start_b##number[1] = {0};                                        \
    X3_PRAGMA(clang section bss = zero_last) char x3_stop_b##number[1] = {0};                                          \
    X3_PRAGMA(clang section bss = "")
#define X3_BOUNDS(number) X3_BOUNDS_IN(number, X3_ZERO_FIRST_##number, X3_ZERO_LAST_##number)
#define X3_ZERO_FIRST_01 "x3ov01b$a"
#define X3_ZERO_LAST_01 "x3ov01b$z"
#define X3_ZERO_FIRST_02 "x3ov02b$a"
#define X3_ZERO_LAST_02 "x3ov02b$z"
#define X3_ZERO_FIRST_04 "x3ov04b$a"
#define X3_ZERO_LAST_04 "x3ov04b$z"
#else
#define X3_BOUNDS(number)                                                                                              \
    extern char x3_start_d##number[] __asm("__start_x3ov" #number "d") __attribute__((weak));                          \
    extern char x3_stop_d##number[] __asm("__stop_x3ov" #number "d") __attribute__((weak));                            \
    extern char x3_start_b##number[] __asm("__start_x3ov" #number "b") __attribute__((weak));                          \
    extern char x3_stop_b##number[] __asm("__stop_x3ov" #number "b") __attribute__((weak));
#endif

X3_BOUNDS(01)
X3_BOUNDS(02)
X3_BOUNDS(04)

typedef struct OverlayData {
    int number;
    char *data_start, *data_stop;
    char *zero_start, *zero_stop;
    char *snapshot;
    char *loaded; /* the data as the last tracked load left it, initialised then zero-initialised */
    unsigned long loads;
    ZmemScope *scope; /* x3_overlay_scope */
} OverlayData;

#define X3_ENTRY(number, id) {number, x3_start_d##id, x3_stop_d##id, x3_start_b##id, x3_stop_b##id, 0, 0, 0, 0}

static OverlayData overlays[] = {
    X3_ENTRY(1, 01),
    X3_ENTRY(2, 02),
    X3_ENTRY(4, 04),
};
#define OVERLAY_COUNT ((int)(sizeof(overlays) / sizeof(overlays[0])))

/* Overlay 1 (the logo and the title) is part of the program from the start, as on the console. */
static int current_overlay = 1;
static int initialised;
static int tracking;

static OverlayData *find(int overlay) {
    for (int i = 0; i < OVERLAY_COUNT; i++) {
        if (overlays[i].number == overlay)
            return &overlays[i];
    }
    return 0;
}

static size_t span(const char *start, const char *stop) {
    return (start && stop && stop > start) ? (size_t)(stop - start) : 0;
}

/* A section holds many objects, and under the address sanitizer poisoned guards lie between
 * them. The snapshot, the restore and the comparison work on the whole section and are meant
 * to cross the guards, so these three copies are not checked by the sanitizer. Without it
 * they are the plain library calls. */
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define X3_OVERLAY_ASAN 1
#endif
#endif

#ifdef X3_OVERLAY_ASAN
__attribute__((no_sanitize("address"))) static void section_copy(char *dst, const char *src, size_t size) {
    volatile char *d = dst;
    const volatile char *s = src;
    for (size_t i = 0; i < size; i++)
        d[i] = s[i];
}

__attribute__((no_sanitize("address"))) static void section_clear(char *dst, size_t size) {
    volatile char *d = dst;
    for (size_t i = 0; i < size; i++)
        d[i] = 0;
}

__attribute__((no_sanitize("address"))) static char section_byte(const char *p) {
    return *(const volatile char *)p;
}
#else
static void section_copy(char *dst, const char *src, size_t size) {
    memcpy(dst, src, size);
}

static void section_clear(char *dst, size_t size) {
    memset(dst, 0, size);
}

static char section_byte(const char *p) {
    return *p;
}
#endif

void x3_overlay_init(void) {
    if (initialised)
        return;
    for (int i = 0; i < OVERLAY_COUNT; i++) {
        OverlayData *o = &overlays[i];
        size_t size = span(o->data_start, o->data_stop);
        if (size != 0) {
            o->snapshot = malloc(size);
            section_copy(o->snapshot, o->data_start, size);
        }
    }
    current_overlay = 1;
    initialised = 1;
}

void x3_overlay_load(int overlay) {
    OverlayData *o = find(overlay);
    if (!o) {
        zdbg_assert_fail(ZDBG_KIND_INVARIANT, __FILE__, __LINE__, "load of an overlay that does not exist");
        return;
    }
    if (!initialised)
        x3_overlay_init();
    if (overlay == current_overlay)
        return;
    /* The overlay that was current is gone from the slot, and with it the memory it took. */
    OverlayData *left = find(current_overlay);
    if (left && left->scope) {
        zmem_scope_close(left->scope);
        left->scope = 0;
    }
    size_t data_size = span(o->data_start, o->data_stop);
    if (data_size != 0)
        section_copy(o->data_start, o->snapshot, data_size);
    size_t zero_size = span(o->zero_start, o->zero_stop);
    if (zero_size != 0)
        section_clear(o->zero_start, zero_size);
    o->loads++;
    if (tracking) {
        if (!o->loaded && data_size + zero_size != 0)
            o->loaded = malloc(data_size + zero_size);
        if (o->loaded) {
            if (data_size != 0)
                section_copy(o->loaded, o->data_start, data_size);
            if (zero_size != 0)
                section_copy(o->loaded + data_size, o->zero_start, zero_size);
        }
    }
    current_overlay = overlay;
}

void x3_overlay_track_loads(int on) {
    tracking = on != 0;
}

long x3_overlay_changed_bytes(int overlay, unsigned long *first_offset) {
    OverlayData *o = find(overlay);
    long changed = 0;
    size_t data_size, zero_size, i;

    if (first_offset)
        *first_offset = 0;
    if (!o || !o->loaded)
        return -1;
    data_size = span(o->data_start, o->data_stop);
    zero_size = span(o->zero_start, o->zero_stop);
    for (i = 0; i < data_size + zero_size; i++) {
        char now = section_byte(i < data_size ? o->data_start + i : o->zero_start + (i - data_size));

        if (now != o->loaded[i]) {
            if (changed == 0 && first_offset)
                *first_offset = (unsigned long)i;
            changed++;
        }
    }
    return changed;
}

unsigned long x3_overlay_load_count(int overlay) {
    OverlayData *o = find(overlay);

    return o ? o->loads : 0;
}

int x3_overlay_current(void) {
    return current_overlay;
}

ZmemScope *x3_overlay_scope(int overlay) {
    static const char *const names[] = {"x3 overlay 1", "x3 overlay 2", "x3 overlay 4"};
    OverlayData *o = find(overlay);

    if (!o)
        return 0;
    if (!o->scope)
        o->scope = zmem_scope_open(ZMEM_OVERLAY, names[o - overlays]);
    return o->scope;
}

void x3_overlay_sizes(int overlay, unsigned long *data_bytes, unsigned long *zero_bytes) {
    OverlayData *o = find(overlay);
    *data_bytes = o ? (unsigned long)span(o->data_start, o->data_stop) : 0;
    *zero_bytes = o ? (unsigned long)span(o->zero_start, o->zero_stop) : 0;
}
