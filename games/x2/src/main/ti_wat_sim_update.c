#include "common.h"

/* Swaps the two words the arguments address: the places of an item's two height buffers (TiWatSim.h). */
void x2_tiWatSimSwapWords(int *first, int *second) {
    int firstValue;

    firstValue = *first;
    *first = *second;
    *second = firstValue;
}

#include "shared.h"
#include "main/TiWatSim.h"

/* One water step: buffer A drives buffer B over the interior cells, masked cells are scaled, the
 * buffers are swapped, and the normals of the interior are rebuilt from buffer B. The step
 * (tiWaterStepSub passes 1.0) is not read. */
void x2_tiWatSimAdvance(float step, TiWatSimItem *item) {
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
    float *mask = (float *)(TI_WAT_BLOCK(item) + item->mask_offset);
    DoublewordVector4 *normals;

    /* courant is the wave speed scaled to the grid step; the centre cell keeps 2 - 4 * courant^2 of its height. */
    courant = item->wave_speed * 0.111f;
    courant_squared = courant * courant;
    self_weight = 2.0f - courant_squared * 4.0f;
    normals = (DoublewordVector4 *)(TI_WAT_BLOCK(item) + item->normals_offset);
    for (y = 1; y < item->rows - 1; y++) {
        row = y * item->cols;
        for (x = 1; x < item->cols - 1; x++) {
            next_height = courant_squared * (TI_WAT_HEIGHT_A(item)[row - item->cols + x] +
                                             TI_WAT_HEIGHT_A(item)[row + item->cols + x] +
                                             TI_WAT_HEIGHT_A(item)[row + x - 1] + TI_WAT_HEIGHT_A(item)[row + x + 1]) +
                          self_weight * TI_WAT_HEIGHT_A(item)[row + x] - TI_WAT_HEIGHT_B(item)[row + x];
            TI_WAT_HEIGHT_B(item)[row + x] = next_height;
            if (mask[row + x] != 0.0f) {
                TI_WAT_HEIGHT_B(item)[row + x] = next_height * mask[row + x];
            } else {
                TI_WAT_HEIGHT_B(item)[row + x] = 0.0f;
            }
            nx = TI_WAT_HEIGHT_B(item)[row + x - 1] - TI_WAT_HEIGHT_B(item)[row + x + 1];
            normals[row + x].vector.x = nx;
            nz = TI_WAT_HEIGHT_B(item)[row - item->cols + x] - TI_WAT_HEIGHT_B(item)[row + item->cols + x];
            normals[row + x].vector.z = nz;
            dy = item->cell_spacing * 2.25f;
            length_squared = nx * nx + dy * dy + nz * nz;
            inverse = zgs_console_div(1.0f, length_squared);
            normals[row + x].vector.z = nz * inverse;
            normals[row + x].vector.x = nx * inverse;
            dy = dy * inverse;
            normals[row + x].vector.y = dy;
        }
    }
    x2_tiWatSimSwapWords(&item->height_from_item_a, &item->height_from_item_b);
}

/* Runs one water simulation step (tiWatSimAdvance). */
void x2_tiWatSimUpdate(float step, TiWatSimItem *item) {
    x2_tiWatSimAdvance(step, item);
}
