/* A stand-in for a file of overlay 1: initialised data, zero-initialised data and a function-scope static. */
int fixture1_counter = 100;
int fixture1_zero;
static int fixture1_private = 7;
char fixture1_text[16] = "original";

int fixture1_bump(void) {
    static int calls;
    static int started = 55;
    calls++;
    started++;
    fixture1_private++;
    return calls * 1000000 + started * 1000 + fixture1_private;
}
