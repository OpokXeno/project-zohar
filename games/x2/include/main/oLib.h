#ifndef INCLUDE_MAIN_OLIB_H
#define INCLUDE_MAIN_OLIB_H

/* Functions of src/main/oLib.c that other files call. */

/* Cosine and sine of an angle in degrees, from 10-degree tables built on first use. */
float x2_xglCosDeg(int degrees);
float x2_xglSinDeg(int degrees);

/* Nonzero while the per-frame record updates are suspended (record_render.c reads it through a one-member view). */
extern int x2_recordUpdatePaused;

#endif /* INCLUDE_MAIN_OLIB_H */
