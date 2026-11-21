#ifndef INCLUDE_MAIN_RECORD_RENDER_H
#define INCLUDE_MAIN_RECORD_RENDER_H

#include "main/gs_queue.h"

/* The draw record of src/main/record_render.c and the functions other files call. */

void x2_recordPauseUpdates(void);
void x2_recordClearBanks(void);
int x2_recordGridCellCount(void);
void x2_recordSetPreset(int bankIndex, int preset, int depth, int *params);
/* PORT: keeps the records of a bank as a request of the logic frame left them, and tells whether
 * they still hold that in the picture being drawn (the event scene's slots between two logic frames,
 * cfePlugIn.c). */
void x2_recordShowKeepBank(int bankIndex);
int x2_recordShowBankIntact(int bankIndex);

/* The draw handlers recordDrawHandlers (record_render.c) points at, one per record type (1..21; the type 15 and 21
   slots take the record and packet and ignore them). */
void x2_screenBlurDraw(GsQueueContext *record, XglPacket *unused);
void x2_screenTextureDraw(GsQueueContext *record, XglPacket *packet);
void x2_tunnelFanDraw(GsQueueContext *record, XglPacket *unused);
void x2_randomCellsDraw(GsQueueContext *record, XglPacket *packet);
void x2_screenSpreadFanDraw(GsQueueContext *record, XglPacket *unused);
void x2_screenWarpDraw(GsQueueContext *record, XglPacket *unused);
void x2_ringStripDraw(GsQueueContext *unusedRecord, XglPacket *unused);
void x2_recordDrawStrip(GsQueueContext *record, XglPacket *packet);
void x2_recordDrawTurnColumns(GsQueueContext *record, XglPacket *packet);
void x2_orbitDrawRing(GsQueueContext *record, XglPacket *packet);
void x2_quadDrawPreset(GsQueueContext *record, XglPacket *packet);
void x2_quadDrawPresetUv(GsQueueContext *record, XglPacket *packet);
void x2_circleDrawSegments(GsQueueContext *record, XglPacket *packet);
void x2_gridDrawCells(GsQueueContext *record, XglPacket *packet);
void x2_recordSetAlphaFlags(GsQueueContext *record, XglPacket *unused);
void x2_quadDrawRotating(GsQueueContext *record, XglPacket *packet);
void x2_pointGridDraw(GsQueueContext *record, XglPacket *packet);
void x2_quadOrbitGridDraw(GsQueueContext *record, XglPacket *packet);
void x2_ringWaveGridDraw(GsQueueContext *record, XglPacket *packet);
void x2_spriteBatchDraw(GsQueueContext *record, XglPacket *packet);
void x2_recordDrawNone(GsQueueContext *unusedRecord, XglPacket *unused);

/* Helpers the handlers share across files. */
int x2_recordTurnAngleAt(Vector4 *angles, GsQueueContext *record, f32 x);
f32 x2_recordLerp(f32 from, f32 to, f32 fraction);
void x2_recordOffsetCorners(Vector4 *points, f32 dx, f32 dy);
void x2_recordProjectQuad(Vector4 *corners, GsQueueContext *record, const Vector4 *angles);
void x2_recordRotateCorner(Vector4 *corner, const Vector4 *angles, int depth, int x, int y);
void x2_recordDrawBatchQuad(XglPacket *packet, Vector4 *corners, GsQueueContext *record);
void x2_recordDrawFlatColumn(XglPacket *packet, Vector4 *corners, GsQueueContext *record);
int x2_setPointFromRecord(Vector4 *destination, int x, int y, const GsQueueContext *record);
void x2_circleSpriteCorners(Vector4 *points, int x, int y, const GsQueueContext *record);
void x2_quadDrawTransformed(XglPacket *packet, Vector4 *corners, GsQueueContext *transform, const Vector4 *rotation);
void x2_quadDrawRepeated(XglPacket *packet, Vector4 *corners, GsQueueContext *batch);
int x2_pointRadialAngles(Vector4 *out, f32 x, f32 y, const GsQueueContext *record);
f32 x2_angleLerp(f32 from, f32 to, f32 fraction);
void x2_quadRotateCorner(Vector4 *destination, Vector4 *source, const Vector4 *rotation, int value, int x, int y);
void x2_quadRotateAroundCenter(Vector4 *vectors, f32 angle, f32 centerX, f32 centerY);
void x2_pointRandomDisplace(Vector4 *position, Vector4 *uv, int x, int y, GsQueueContext *rect);
int x2_randomSeededIndexX(f32 *values, int limit);
int x2_randomSeededIndexY(f32 *values, int limit);
void x2_randomRefreshSeed(void);
f32 x2_quadOrbitPoint(Vector4 *position, Vector4 *center, int centerX, int centerY, GsQueueContext *orbit);
f32 x2_angleWrap360(f32 angle);
f32 x2_angleWrap360Copy(int sum, f32 angle);
int x2_angleAdvance(int angle, int delta);
f32 x2_ringWavePoint(Vector4 *wave, Vector4 *flat, int x, int y, GsQueueContext *ring);
void x2_gsQueueFadeToColorPhases(XglPacket *packet, int colorB, GsQueueContext *context, f32 t);
void x2_gsQueueFadeToColor(XglPacket *packet, int colorB, GsQueueContext *context, f32 t);

#endif /* INCLUDE_MAIN_RECORD_RENDER_H */
