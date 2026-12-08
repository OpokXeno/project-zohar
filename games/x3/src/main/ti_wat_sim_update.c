#include "common.h"
#include "shared.h"

void x3_tiWatSimSwapWords(int *heightBufferA, int *heightBufferB);

/* Row-major 4x4 float matrix. */

#include "main/TiWatSim.h"
#include "main/xgl_2.h"

void x3_tiWatSimUpdate(float timeStep, TiWatSimItem *waterSimItem);

/* Exchanges the two words the arguments address: the places of an item's two height buffers (TiWatSim.h), so buffer B
 * becomes the input of the next step. */
void x3_tiWatSimSwapWords(int *heightBufferA, int *heightBufferB) {
    int savedHeightBuffer;

    savedHeightBuffer = *heightBufferA;
    *heightBufferA = *heightBufferB;
    *heightBufferB = savedHeightBuffer;
}

/* One water step: buffer A drives buffer B over the interior cells, masked cells are scaled, the
 * buffers are swapped, and the normals of the interior are rebuilt from buffer B. The step
 * (tiWaterStepSub passes 1.0) is not read. */
void x3_tiWatSimAdvance(float timeStep, TiWatSimItem *waterSimItem) {
    float courant;
    float courant_squared;
    float self_weight;
    unsigned int x;
    unsigned int y;
    unsigned int row;
    float next_height;
    float nx;
    float nz;
    float dy;
    float length_squared;
    float inverse;
    float *mask = (float *)(TI_WAT_BLOCK(waterSimItem) + waterSimItem->mask_offset);
    Vector4 *normals; /* in the item's block, which a file places at any multiple of four */

    /* courant is the wave speed scaled to the grid step; the centre cell keeps 2 - 4 * courant^2 of its height. */
    courant = waterSimItem->wave_speed * 0.111f;
    courant_squared = courant * courant;
    self_weight = 2.0f - courant_squared * 4.0f;
    normals = (Vector4 *)(TI_WAT_BLOCK(waterSimItem) + waterSimItem->normals_offset);
    for (y = 1; y < waterSimItem->rows - 1; y++) {
        row = y * waterSimItem->cols;
        for (x = 1; x < waterSimItem->cols - 1; x++) {
            next_height = courant_squared * (TI_WAT_HEIGHT_A(waterSimItem)[row - waterSimItem->cols + x] +
                                             TI_WAT_HEIGHT_A(waterSimItem)[row + waterSimItem->cols + x] +
                                             TI_WAT_HEIGHT_A(waterSimItem)[row + x - 1] +
                                             TI_WAT_HEIGHT_A(waterSimItem)[row + x + 1]) +
                          self_weight * TI_WAT_HEIGHT_A(waterSimItem)[row + x] - TI_WAT_HEIGHT_B(waterSimItem)[row + x];
            TI_WAT_HEIGHT_B(waterSimItem)[row + x] = next_height;
            if (mask[row + x] != 0.0f) {
                TI_WAT_HEIGHT_B(waterSimItem)[row + x] = next_height * mask[row + x];
            } else {
                TI_WAT_HEIGHT_B(waterSimItem)[row + x] = 0.0f;
            }
            nx = TI_WAT_HEIGHT_B(waterSimItem)[row + x - 1] - TI_WAT_HEIGHT_B(waterSimItem)[row + x + 1];
            normals[row + x].x = nx;
            nz = TI_WAT_HEIGHT_B(waterSimItem)[row - waterSimItem->cols + x] -
                 TI_WAT_HEIGHT_B(waterSimItem)[row + waterSimItem->cols + x];
            normals[row + x].z = nz;
            dy = waterSimItem->cell_spacing * 2.25f;
            length_squared = nx * nx + dy * dy + nz * nz;
            inverse = zgs_console_div(1.0f, length_squared);
            normals[row + x].z = nz * inverse;
            normals[row + x].x = nx * inverse;
            dy = dy * inverse;
            normals[row + x].y = dy;
        }
    }
    x3_tiWatSimSwapWords(&waterSimItem->height_from_item_a, &waterSimItem->height_from_item_b);
}

/* Runs one water simulation step (tiWatSimAdvance). */
void x3_tiWatSimUpdate(float timeStep, TiWatSimItem *waterSimItem) {
    x3_tiWatSimAdvance(timeStep, waterSimItem);
}
