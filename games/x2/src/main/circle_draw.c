#include "common.h"

#include "shared.h"
#include "main/gs_make_tex0.h"
#include "main/record_render.h"
#include "main/oLib.h"

/*
 * Type 10 record of record_render.h (GsQueueContext, arm u.ring) as orbitDrawRing reads it. Through GsQueueContext.u
 * every read of the record gets alias set 0 (an access through a union), which conflicts with the stack spill slots:
 * sched2 then moves the mflo of 365 / segments and its spill ahead of the record loads (fd.sh orbitDrawRing 161/172,
 * 27 bytes; the same reads through a pointer to the arm, &record->u.ring, cost a second base register, 112/172).
 * With this non-union view of the same words the reads keep the int alias set (172/172).
 */
typedef struct GsQueueRingView {
    unsigned char type;
    unsigned char unmodeled_01[3];
    int frame;       /* +0x04 */
    int tex0;        /* +0x08 */
    int color;       /* +0x0C */
    int z;           /* +0x10 */
    int count;       /* +0x14 */
    int textured;    /* +0x18 */
    int blend_kind;  /* +0x1C */
    int endColor;    /* +0x20 */
    int centerX;     /* +0x24 */
    int centerY;     /* +0x28 */
    int radius;      /* +0x2C */
    int innerRadius; /* +0x30 */
    int phaseSpeed;  /* +0x34 */
    int segments;    /* +0x38 */
    int amplitude;   /* +0x3C */
} GsQueueRingView;

extern int x2_orbitRingPhase;  /* wave phase in degrees, advanced by phaseSpeed on every orbitDrawRing call */
extern float x2_orbitDegToRad; /* degrees to radians */


/* Draws a ring as a triangle strip, count times: the outer edge waves with sin(phase) by amplitude around radius,
   the inner edge stays at innerRadius. When endColor is set, the outer vertices get color and the inner ones
   endColor. setPointFromRecord takes z from the record's depth. */
void x2_orbitDrawRing(GsQueueContext *record, XglPacket *packet) {
    GsQueueRingView *ring = (GsQueueRingView *)record;
    Vector4 points[2];
    int pass;
    int color;
    int count;
    int angleStep;
    int endColor;
    int centerX;
    int centerY;
    int radius;
    int innerRadius;
    int amplitude;
    int phaseSpeed;
    int phase;
    int angle;
    float ringRadius;
    int wrappedAngle;
    float radians;

    phaseSpeed = ring->phaseSpeed;
    count = ring->count;
    color = ring->color;
    endColor = ring->endColor;
    centerX = ring->centerX;
    centerY = ring->centerY;
    radius = ring->radius;
    innerRadius = ring->innerRadius;
    amplitude = ring->amplitude;
    angleStep = 365 / ring->segments;
    x2_orbitRingPhase += phaseSpeed;
    x2_gsQueueBeginTriStrip(record);
    for (pass = 0; pass < count; pass++) {
        phase = x2_orbitRingPhase;
        for (angle = 0; angle < 369; angle += angleStep) {
            wrappedAngle = (angle < 360) ? angle : 0;
            radians = wrappedAngle * x2_orbitDegToRad;
            ringRadius = (int)(radius + amplitude * sinf(phase * x2_orbitDegToRad));
            phase += 40;
            x2_setPointFromRecord(&points[0], ringRadius * cosf(radians) + centerX, ringRadius * sinf(radians) + centerY,
                               record);
            x2_setPointFromRecord(&points[1], innerRadius * cosf(radians) + centerX, innerRadius * sinf(radians) + centerY,
                               record);
            if (endColor != 0) {
                x2_gsQueueAddColor(packet, color, record);
            }
            x2_gsQueueAddKickVertex(packet, &points[0], record);
            if (endColor != 0) {
                x2_gsQueueAddColor(packet, endColor, record);
            }
            x2_gsQueueAddKickVertex(packet, &points[1], record);
        }
    }
    x2_gsQueueFlush(packet);
}

/* Stores a point: x and y from the arguments, z from the record's depth; returns that depth. */
int x2_setPointFromRecord(Vector4 *destination, int x, int y, const GsQueueContext *record) {
    int depth;

    depth = record->u.queue.z;
    destination->x = (float)x;
    destination->y = (float)y;
    destination->z = (float)depth;
    return depth;
}

/* Draws one textured quad count times as a triangle strip: the positions are the preset quad of gsQuadHalfScreenFill,
   the UVs come from the record's texture rectangle. */
void x2_quadDrawPreset(GsQueueContext *record, XglPacket *packet) {
    Vector4 uvs[4];
    Vector4 positions[4];
    int z;
    int top;
    int left;
    int right;
    int bottom;
    int count;
    int i;

    z = record->u.queue.z;
    top = record->u.presetQuad.texture.top;
    left = record->u.presetQuad.texture.left;
    right = record->u.presetQuad.texture.right;
    bottom = record->u.presetQuad.texture.bottom;
    count = record->u.queue.count;
    x2_gsQuadHalfScreenFill(record->u.presetQuad.positionPreset, positions);
    uvs[0].y = (float)top;
    uvs[0].x = (float)left;
    uvs[0].z = (float)z;
    uvs[1].x = (float)right;
    uvs[1].y = (float)top;
    uvs[1].z = (float)z;
    uvs[2].x = (float)left;
    uvs[2].y = (float)bottom;
    uvs[2].z = (float)z;
    uvs[3].x = (float)right;
    uvs[3].y = (float)bottom;
    uvs[3].z = (float)z;
    x2_gsQueueBeginTriStrip(record);
    for (i = 0; i < count; i++) {
        x2_gsQueueAddTexturedVertex(packet, &positions[0], &uvs[0], record);
        x2_gsQueueAddTexturedVertex(packet, &positions[1], &uvs[1], record);
        x2_gsQueueAddTexturedKickVertex(packet, &positions[2], &uvs[2], record);
        x2_gsQueueAddTexturedKickVertex(packet, &positions[3], &uvs[3], record);
    }
    x2_gsQueueFlush(packet);
}

/* As quadDrawPreset with the roles swapped: the positions come from the record's rectangle, the UVs are the preset
   quad of gsQuadHalfScreenFill. */
void x2_quadDrawPresetUv(GsQueueContext *record, XglPacket *packet) {
    Vector4 uvs[4];
    Vector4 positions[4];
    int z;
    int top;
    int left;
    int right;
    int bottom;
    int count;
    int i;

    z = record->u.queue.z;
    top = record->u.presetUvQuad.screen.top;
    left = record->u.presetUvQuad.screen.left;
    right = record->u.presetUvQuad.screen.right;
    bottom = record->u.presetUvQuad.screen.bottom;
    count = record->u.queue.count;
    x2_gsQuadHalfScreenFill(record->u.presetUvQuad.texturePreset, uvs);
    positions[0].y = (float)top;
    positions[0].x = (float)left;
    positions[0].z = (float)z;
    positions[1].x = (float)right;
    positions[1].y = (float)top;
    positions[1].z = (float)z;
    positions[2].x = (float)left;
    positions[2].y = (float)bottom;
    positions[2].z = (float)z;
    positions[3].x = (float)right;
    positions[3].y = (float)bottom;
    positions[3].z = (float)z;
    x2_gsQueueBeginTriStrip(record);
    for (i = 0; i < count; i++) {
        x2_gsQueueAddTexturedVertex(packet, &positions[0], &uvs[0], record);
        x2_gsQueueAddTexturedVertex(packet, &positions[1], &uvs[1], record);
        x2_gsQueueAddTexturedKickVertex(packet, &positions[2], &uvs[2], record);
        x2_gsQueueAddTexturedKickVertex(packet, &positions[3], &uvs[3], record);
    }
    x2_gsQueueFlush(packet);
}

/* Draws rings of sprites around the record rectangle, count times: segments sprites per ring, ring (ring + 1) *
   radiusStep away from the centre along directions spaced 360 / segments degrees from startAngle, each ring coloured
   from color towards endColor when endColor is set; a centre sprite comes first unless centerDisabled. Nothing is drawn
   with 15 segments or more (the direction table holds 15). */
void x2_circleDrawSegments(GsQueueContext *record, XglPacket *packet) {
    float directions[15][2];
    Vector4 positions[2];
    Vector4 uvs[2];
    int color;
    int segments;
    int count;
    int uvTop;
    int uvLeft;
    int uvRight;
    int uvBottom;
    int radiusStep;
    int ringCount;
    int endColor;
    int startAngle;
    int centerDisabled;
    int angleStep;
    int i;
    int ring;
    int segment;
    float radius;

    angleStep = 0;
    color = record->u.queue.color;
    segments = record->u.circle.segments;
    count = record->u.queue.count;
    uvTop = record->u.circle.texture.top;
    uvLeft = record->u.circle.texture.left;
    uvRight = record->u.circle.texture.right;
    uvBottom = record->u.circle.texture.bottom;
    radiusStep = record->u.circle.radiusStep;
    ringCount = record->u.circle.ringCount;
    endColor = record->u.circle.endColor;
    startAngle = record->u.circle.startAngle;
    centerDisabled = record->u.circle.centerDisabled;
    if (segments < 15) {
        uvs[0].x = (float)uvLeft;
        uvs[0].y = (float)uvTop;
        uvs[1].x = (float)uvRight;
        uvs[1].y = (float)uvBottom;
        if (segments != 0) {
            angleStep = 360 / segments;
        }
        for (i = 0; i < segments; i++) {
            directions[i][0] = x2_xglCosDeg(startAngle + i * angleStep);
            directions[i][1] = x2_xglSinDeg(startAngle + i * angleStep);
        }
        x2_gsQueueBeginSprites(record);
        for (i = 0; i < count; i++) {
            if (centerDisabled == 0) {
                x2_circleSpriteCorners(positions, 0, 0, record);
                x2_gsQueueAddTexturedVertex(packet, &positions[0], &uvs[0], record);
                x2_gsQueueAddTexturedKickVertex(packet, &positions[1], &uvs[1], record);
            }
            for (ring = 0; ring < ringCount; ring++) {
                if (endColor != 0) {
                    x2_gsQueueAddColor(packet,
                                       x2_xglColorLerp(color, endColor, zgs_console_div((float)ring, (float)ringCount)),
                                       record);
                }
                for (segment = 0; segment < segments; segment++) {
                    radius = (float)(radiusStep * (ring + 1));
                    x2_circleSpriteCorners(positions, (int)(radius * directions[segment][0]),
                                        (int)(radius * directions[segment][1]), record);
                    x2_gsQueueAddTexturedVertex(packet, &positions[0], &uvs[0], record);
                    x2_gsQueueAddTexturedKickVertex(packet, &positions[1], &uvs[1], record);
                }
            }
        }
        x2_gsQueueFlush(packet);
    }
}

/* Sets the two corner points of a sprite: the record rectangle shifted by (x, y), z from the record. */
void x2_circleSpriteCorners(Vector4 *points, int x, int y, const GsQueueContext *record) {
    int top;
    int left;
    int right;
    int bottom;
    int z;

    bottom = record->u.circle.screen.bottom;
    top = record->u.circle.screen.top;
    left = record->u.circle.screen.left;
    right = record->u.circle.screen.right;
    z = record->u.queue.z;
    points[0].x = (float)(left + x);
    points[0].y = (float)(top + y);
    points[1].x = (float)(right + x);
    points[1].y = (float)(bottom + y);
    points[0].z = (float)z;
    points[1].z = (float)z;
}

/* Results of pointRadialAngles for one grid cell. */
enum { GRID_CELL_FLAT, GRID_CELL_TRANSFORMED, GRID_CELL_HIDDEN };

/* Draws the record rectangle as rows x columns cells. Once per cell, from the cell's first corner, pointRadialAngles
   (quad_draw.c) gives the cell's angles; the cell is then drawn flat, drawn turned (quadDrawTransformed) or skipped.
   endColor, when set, colours the cells (lerped by angle / (maxAngle - minAngle) for turned ones). */
void x2_gridDrawCells(GsQueueContext *record, XglPacket *packet) {
    Vector4 quad[4];
    Vector4 transform;
    int color;
    int columns;
    int endColor;
    int top;
    int left;
    int right;
    int bottom;
    int rows;
    int minAngle;
    int maxAngle;
    int cellWidth;
    int cellHeight;
    int row;
    int column;
    int clip;

    color = record->u.queue.color;
    columns = record->u.grid.columns;
    endColor = record->u.grid.endColor;
    top = record->u.grid.screen.top;
    left = record->u.grid.screen.left;
    right = record->u.grid.screen.right;
    bottom = record->u.grid.screen.bottom;
    rows = record->u.grid.rows;
    minAngle = record->u.grid.minAngle;
    maxAngle = record->u.grid.maxAngle;
    if (columns > 0 && rows > 0) {
        cellWidth = (right - left) / columns;
        cellHeight = (bottom - top) / rows;
        x2_gsQueueBeginTriStrip(record);
        for (row = 0; row < rows; row++) {
            for (column = 0; column < columns; column++) {
                quad[0].x = (float)(column * cellWidth + left);
                quad[0].y = (float)(row * cellHeight + top);
                quad[0].z = 0.0f;
                quad[1].x = (float)((column + 1) * cellWidth + left);
                quad[1].y = (float)(row * cellHeight + top);
                quad[1].z = 0.0f;
                quad[2].x = (float)(column * cellWidth + left);
                quad[2].y = (float)((row + 1) * cellHeight + top);
                quad[2].z = 0.0f;
                quad[3].x = (float)((column + 1) * cellWidth + left);
                quad[3].y = (float)((row + 1) * cellHeight + top);
                quad[3].z = 0.0f;
                clip = x2_pointRadialAngles(&transform, quad[0].x, quad[0].y, record);
                if (clip == GRID_CELL_HIDDEN) {
                    continue;
                }
                switch (clip) {
                case GRID_CELL_FLAT:
                    if (endColor != 0) {
                        x2_gsQueueAddColor(packet, color, record);
                    }
                    x2_quadDrawRepeated(packet, quad, record);
                    break;
                case GRID_CELL_TRANSFORMED:
                    if (endColor != 0) {
                        x2_gsQueueAddColor(packet,
                                           x2_xglColorLerp(color, endColor,
                                                           zgs_console_div(transform.x, (float)(maxAngle - minAngle))),
                                           record);
                    }
                    x2_quadDrawTransformed(packet, quad, record, &transform);
                    break;
                }
            }
        }
        x2_gsQueueFlush(packet);
    }
}

int x2_orbitRingPhase = 0;
float x2_orbitDegToRad = 0.017453289f;
