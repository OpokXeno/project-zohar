/* Loading an overlay restores its data: initialised values come back, zero-initialised
 * data is cleared, function-scope statics included. Other overlays and the main unit keep theirs. */
#include "x1_overlay.h"
#include "x1_port.h"

extern int fixture1_counter, fixture1_zero;
extern char fixture1_text[16];
int fixture1_bump(void);
extern int fixture12_value, fixture12_table[4];

static int main_unit_value = 5;
static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

#undef printf

int main(void) {
    unsigned long data = 0, zero = 0;
    x1_overlay_init();
    CHECK(x1_overlay_current() == 2);
    x1_overlay_sizes(1, &data, &zero);
    CHECK(data >= sizeof(int) * 3 + 16 && zero >= sizeof(int) * 2);
    x1_overlay_sizes(11, &data, &zero);
    CHECK(data == 0 && zero == 0); /* no file of overlay 11 in this program */

    x1_overlay_load(1);
    CHECK(x1_overlay_current() == 1);
    CHECK(fixture1_bump() == 1 * 1000000 + 56 * 1000 + 8);
    CHECK(fixture1_bump() == 2 * 1000000 + 57 * 1000 + 9);
    fixture1_counter = 999;
    fixture1_zero = 42;
    strcpy(fixture1_text, "changed");
    main_unit_value = 6;

    /* Loading the current overlay again changes nothing. */
    x1_overlay_load(1);
    CHECK(fixture1_counter == 999 && fixture1_zero == 42);

    /* Another overlay becomes current: overlay 1 keeps its bytes until it is loaded again. */
    x1_overlay_load(12);
    fixture12_value = 1;
    fixture12_table[2] = 9;
    CHECK(fixture1_counter == 999);

    x1_overlay_load(1);
    CHECK(fixture1_counter == 100);
    CHECK(fixture1_zero == 0);
    CHECK(strcmp(fixture1_text, "original") == 0);
    CHECK(fixture1_bump() == 1 * 1000000 + 56 * 1000 + 8); /* the function's statics started over */
    CHECK(main_unit_value == 6);
    CHECK(fixture12_value == 1 && fixture12_table[2] == 9); /* overlay 12 is untouched until its own load */

    x1_overlay_load(12);
    CHECK(fixture12_value == 1200 && fixture12_table[2] == 0);

    printf("overlay data restore: %d failures\n", failures);
    return failures ? 1 : 0;
}
