/* The game's thread module on the runtime's cooperative threads: the four system
 * threads take turns in the original order through x1_xglSleep. */
#include "main/xgl_thread.h"
#include "zohar/zrt.h"

#include <stdio.h>

#define TURNS 2000
static int sequence[64];
static int sequence_length;
static int turns[4];

static void body(int index) {
    for (;;) {
        if (sequence_length < 64)
            sequence[sequence_length++] = index;
        turns[index]++;
        if (index == 3 && turns[3] == TURNS)
            zrt_coop_request_exit(0);
        x1_xglSleep();
    }
}

void x1_xglRenderEntry(void *argument) {
    (void)argument;
    body(0);
}
void x1_xglCdControlThread(void *argument) {
    (void)argument;
    body(1);
}
void x1_xglStudioEntry(void *argument) {
    (void)argument;
    body(2);
}
void x1_ControlEntry(void *argument) {
    (void)argument;
    body(3);
}

int main(void) {
    int failures = 0;
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    for (int i = 0; i < 64; i++)
        failures += sequence[i] != i % 4;
    for (int i = 0; i < 4; i++)
        failures += turns[i] != TURNS;
    printf("%d turns per thread, %d failures\n", turns[0], failures);
    return failures ? 1 : 0;
}
