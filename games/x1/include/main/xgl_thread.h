#ifndef INCLUDE_MAIN_XGL_THREAD_H
#define INCLUDE_MAIN_XGL_THREAD_H

extern void x1_xglSleep(void);

/* Functions and data used by other translation units. */
void x1_xglThreadInitial(void);
void x1_xglThreadRotate(void);
int x1_xglThreadExitReason(void);

#endif /* INCLUDE_MAIN_XGL_THREAD_H */
