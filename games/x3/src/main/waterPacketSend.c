#include "common.h"
#include "shared.h"

#include "main/Packet.h"
#include "main/xgl_2.h"

/* The EE scratchpad (16 KB), where the GS queue and talk packets are built before they are sent. */
#define SCRATCHPAD_BASE 0x70000000

void x3_xglVectorNormal(Vector4 *destination, const Vector4 *source);
void x3_xglVectorMulMat(Vector4 *destination, Matrix4 matrix, const Vector4 *vector);
void x3_xglMatrixStackMul(Matrix4 matrix);
void x3_xglMatrixStackSave(Matrix4 matrix);
void x3_xglMatrixStackLoad(Matrix4 matrix);
void x3_xglMatrixFromAxes(Matrix4 matrix, const Vector4 *axis0, const Vector4 *axis1, const Vector4 *axis2);

XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddCode(XglPacket *packet, unsigned int tag);
void sceVif1PkRef(XglPacket *packet, const void *data, unsigned int qwc, unsigned int a3, unsigned int a4,
                  unsigned int a5);
void sceVif1PkOpenUpkCode(XglPacket *packet, unsigned int address, unsigned int format, unsigned int a3,
                          unsigned int a4);
void sceVif1PkCloseUpkCode(XglPacket *packet);
void sceVif1PkAddUpkData128N(XglPacket *packet, const void *data, unsigned int count);
void x3_tiWaterSendFrame(XglCamera *camera, Matrix4 data);
void x3_tiWaterSendDirection(XglCamera *camera, Matrix4 transform);
void x3_tiWaterSendItemPair(float x, float y);

/* VIF command words: UNPACK (V4-32), MSCNT (0x17) that starts the VU1 micro-program, and FLUSH. */
#define VIF_CODE_UNPACK_V4_32 0x6C
#define VIF_CODE_MSCNT 0x17000000
#define VIF_CODE_FLUSH 0x11000000
/* Scratchpad addresses: the GIF tag, and the quadword rows that follow it. */
#define SCRATCH_GIF_TAG SCRATCHPAD_BASE
#define SCRATCH_QUAD_ROWS (SCRATCHPAD_BASE + 0x10)
/* GIF tag EOP bit (bit 15 of the tag's low halfword), kept when the tag's loop count is set. */
#define GIF_TAG_EOP 0x8000
/* VU1 addresses of the water sends (the vuAddress argument of xglPacketBeginUnpack). */
#define TIWATER_VU_SCREEN_SCALE 0x3C0
#define TIWATER_VU_SCREEN_OFFSET 0x3C1
#define TIWATER_VU_TRANSFORMED 0x3C2
#define TIWATER_VU_MATRIX 0x3C6
#define TIWATER_VU_ORIENTED 0x3CA
#define TIWATER_VU_FIXED 0x3CE
#define TIWATER_VU_POSITION 0x3D2
#define TIWATER_VU_DIRECTION 0x3D6
#define TIWATER_VU_ITEM_PAIR 0x3DA
#define TIWATER_VU_FRAME_PAIR 0x3DE

/* Caches the packet every send in this TU writes to (xglPacketCaptureCurrent stores it). */
extern XglPacket *x3_xglCurrentPacket;
/* Declarations of the reference table data added by xglPacketRefTable (the same objects as gXglPacketRefCount and
 * gXglPacketRefEntries). */
extern int xglPacketRefCount;
extern u8 xglPacketRefEntries[];
/* Adds a REF to the table gXglPacketRefEntries (the first block of .vudata, gXglPacketRefCount[0] quadwords). */
void x3_xglPacketRefTable(void);

#include "quadword.h"

/* The three axis rows that tiWaterSendOrientedMatrix passes to xglMatrixFromAxes. */
extern Vector4 x3_tiWaterAxes[3];
/* The four rows of the fixed matrix sent by tiWaterSendFixedMatrix. */
extern Matrix4 x3_tiWaterFixedMatrix;

typedef struct WaterStripGrid {
    u8 unmodeled_00[0x08];
    int rowStride;
    int rowCount;
    u8 unmodeled_10[0x30];
    Vector4 origin;
    float cell;
    u8 unmodeled_54[0x28];
    u32 vertexOffset;
    u8 unmodeled_80[0x04];
    u32 vertexBase;
    u8 unmodeled_88[0x48];
    Matrix4 transform;
} WaterStripGrid;

/* Strip count and column step of the grid (the strip width in columns). */
extern int x3_tiWaterStripColumns;
/* Same objects as tiWatSimSourcePos and tiWatSimSourcePosTransformed (TiWatSim.h): the original addresses the pair off
 * one symbol (the transformed one at +0x10), and two separate symbols change the relocations (.text DIFF). */
extern Vector4 x3_tiWatSimSourcePos[2];

/* Fills the four rows of matrix from firstSourceRow..fourthSourceRow (matrix[r][i] = row r [i]). */
void x3_xglMatrixFromRows(float matrix[4][4], const float *firstSourceRow, const float *secondSourceRow,
                       const float *thirdSourceRow, const float *fourthSourceRow) {
    unsigned int i;

    for (i = 0; i < 4; i++) {
        float *matrixElement = &matrix[0][i];
        const float *rowElement = &firstSourceRow[i];
        *matrixElement = *rowElement;
    }
    for (i = 0; i < 4; i++) {
        float *matrixElement = &matrix[1][i];
        const float *rowElement = &secondSourceRow[i];
        *matrixElement = *rowElement;
    }
    for (i = 0; i < 4; i++) {
        float *matrixElement = &matrix[2][i];
        const float *rowElement = &thirdSourceRow[i];
        *matrixElement = *rowElement;
    }
    for (i = 0; i < 4; i++) {
        float *matrixElement = &matrix[3][i];
        const float *rowElement = &fourthSourceRow[i];
        *matrixElement = *rowElement;
    }
}

/* Caches the current packet for the sends below. */
void x3_nmlPacketSetCurrent(void) {
    x3_xglCurrentPacket = x3_xglPacketGetCurrent();
}

/* Opens a VIF UNPACK (V4-32, code 0x6C) of the next data to VU1 address vuAddress. */
void x3_xglPacketBeginUnpack(int vuAddress) {
    sceVif1PkCnt(x3_xglCurrentPacket, 0);
    sceVif1PkOpenUpkCode(x3_xglCurrentPacket, vuAddress & 0xFFFF, VIF_CODE_UNPACK_V4_32, 1, 1);
}

/* Ends the unpack opened by xglPacketBeginUnpack. */
void x3_xglPacketEndUnpack(void) {
    sceVif1PkCloseUpkCode(x3_xglCurrentPacket);
}

/* Table data read by xglPacketRefTable: the entry count at gXglPacketRefCount[0] and the entries at
 * gXglPacketRefEntries. */
extern int gXglPacketRefCount[];
extern u8 gXglPacketRefEntries[];

/* Adds a REF to the table gXglPacketRefEntries (the first block of .vudata, gXglPacketRefCount[0] quadwords). */
void x3_xglPacketRefTable(void) {
    sceVif1PkRef(x3_xglCurrentPacket, gXglPacketRefEntries, gXglPacketRefCount[0], 0, 0, 0);
}

/* Resets the count and emits one VIF FLUSH (0x11000000). */
void x3_xglPacketFlush(void) {
    sceVif1PkCnt(x3_xglCurrentPacket, 0);
    sceVif1PkAddCode(x3_xglCurrentPacket, VIF_CODE_FLUSH);
}

/* Sends the view matrix of the camera (the camera tiWaterDrawItem passes) multiplied by the
 * object matrix at VU address 0x3C2; tiWaterSendMatrix sends the object matrix alone at 0x3C6. */
void x3_tiWaterSendTransformed(XglCamera *camera, Matrix4 matrix) {
    Matrix4 savedMatrix;

    x3_xglMatrixStackLoad(camera->volume[0].viewMatrix);
    x3_xglMatrixStackMul(matrix);
    x3_xglMatrixStackSave(savedMatrix);
    x3_xglPacketBeginUnpack(TIWATER_VU_TRANSFORMED);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, savedMatrix, 4);
    x3_xglPacketEndUnpack();
}

/* Sends the object matrix (four quadwords) at VU address 0x3C6. */
void x3_tiWaterSendMatrix(Matrix4 objectMatrix) {
    x3_xglPacketBeginUnpack(TIWATER_VU_MATRIX);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, objectMatrix, 4);
    x3_xglPacketEndUnpack();
}

/* Builds the matrix from the axes, copies the object matrix into rotationScale with its row 3 xyz cleared, and sends
 * the stack product at VU address 0x3CA. */
void x3_tiWaterSendOrientedMatrix(Matrix4 objectMatrix) {
    Matrix4 rotationScale;
    Matrix4 stack;

    x3_xglMatrixFromAxes(stack, &x3_tiWaterAxes[0], &x3_tiWaterAxes[1], &x3_tiWaterAxes[2]);
    QuadwordCopyMatrix(rotationScale, objectMatrix);
    rotationScale[3][0] = rotationScale[3][1] = rotationScale[3][2] = 0.0f;
    x3_xglMatrixStackLoad(stack);
    x3_xglMatrixStackMul(rotationScale);
    x3_xglMatrixStackSave(stack);
    x3_xglPacketBeginUnpack(TIWATER_VU_ORIENTED);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, stack, 4);
    x3_xglPacketEndUnpack();
}

/* Sends the fixed matrix built from the rows of tiWaterFixedMatrix (last row 128, 128, 128, 1) at VU address 0x3CE. */
void x3_tiWaterSendFixedMatrix(void) {
    Matrix4 matrix;

    x3_xglMatrixFromRows(matrix, x3_tiWaterFixedMatrix[0], x3_tiWaterFixedMatrix[1], x3_tiWaterFixedMatrix[2],
                      x3_tiWaterFixedMatrix[3]);
    x3_xglPacketBeginUnpack(TIWATER_VU_FIXED);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, matrix, 4);
    x3_xglPacketEndUnpack();
}

/* Sets w of the camera screen scale to 1/512 and w of the screen offset to 7/16, then sends the screen scale at 0x3C0
 * and the screen offset at 0x3C1. */
void x3_tiWaterSendParamRows(XglCamera *camera) {
    camera->screen.screenScale.w = 0.001953125f;
    camera->screen.screenOffset.w = 0.4375f;
    x3_xglPacketBeginUnpack(TIWATER_VU_SCREEN_SCALE);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, &camera->screen.screenScale, 1);
    x3_xglPacketEndUnpack();
    x3_xglPacketBeginUnpack(TIWATER_VU_SCREEN_OFFSET);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, &camera->screen.screenOffset, 1);
    x3_xglPacketEndUnpack();
}

/* Sends the camera travel position (TIWATER_VU_POSITION), then the normalised direction from it to the translation of
 * transform (TIWATER_VU_DIRECTION). */
void x3_tiWaterSendDirection(XglCamera *camera, Matrix4 transform) {
    Vector4 dir;

    x3_xglPacketBeginUnpack(TIWATER_VU_POSITION);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, &camera->travel.position, 1);
    x3_xglPacketEndUnpack();
    dir.x = transform[3][0] - camera->travel.position.x;
    dir.y = transform[3][1] - camera->travel.position.y;
    dir.z = transform[3][2] - camera->travel.position.z;
    dir.w = 1.0f;
    x3_xglVectorNormal(&dir, &dir);
    x3_xglPacketBeginUnpack(TIWATER_VU_DIRECTION);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, &dir, 1);
    x3_xglPacketEndUnpack();
}

/* Sends the pair (x, y) at VU address TIWATER_VU_ITEM_PAIR (0x3DA). */
void x3_tiWaterSendItemPair(f32 x, f32 y) {
    f32 xy[2];

    xy[0] = x;
    xy[1] = y;
    x3_xglPacketBeginUnpack(TIWATER_VU_ITEM_PAIR);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, xy, 1);
    x3_xglPacketEndUnpack();
}

/* Sends the pair (x, y) at VU address TIWATER_VU_FRAME_PAIR (0x3DE). */
void x3_tiWaterSendFramePair(f32 x, f32 y) {
    f32 xy[2];

    xy[0] = x;
    xy[1] = y;
    x3_xglPacketBeginUnpack(TIWATER_VU_FRAME_PAIR);
    sceVif1PkAddUpkData128N(x3_xglCurrentPacket, xy, 1);
    x3_xglPacketEndUnpack();
}

/* Sends the constants of one water frame to VU1: packet cache, reference table, view times object matrix, object
 * matrix, oriented matrix, fixed matrix, screen scale and offset, then the pair (0.7, 0.05). */
void x3_tiWaterSendFrame(XglCamera *camera, Matrix4 objectMatrix) {
    x3_nmlPacketSetCurrent();
    x3_xglPacketRefTable();
    x3_tiWaterSendTransformed(camera, objectMatrix);
    x3_tiWaterSendMatrix(objectMatrix);
    x3_tiWaterSendOrientedMatrix(objectMatrix);
    x3_tiWaterSendFixedMatrix();
    x3_tiWaterSendParamRows(camera);
    x3_tiWaterSendFramePair(0.7f, 0.05f);
}

/* Writes the strip of columns firstColumn..lastColumn between grid rows row and row + 1 into the scratchpad and sends
 * it. */
void x3_tiWaterSendStrip(int firstColumn, unsigned int lastColumn, int row, WaterStripGrid *grid) {
    u32 *gifTag = (u32 *)SCRATCH_GIF_TAG;
    DoublewordVector4 *quadCursor = (DoublewordVector4 *)SCRATCH_QUAD_ROWS;
    unsigned int stripQuadCount;
    DoublewordVector4 *vertexCopy;
    Vector4 *gridVertices;
    unsigned int rowStart;
    unsigned int gridColumn;
    float cellX;
    float cellZ;
    XglPacket *packet;

    stripQuadCount = 2 * (lastColumn - firstColumn) + 2;
    gridVertices = (Vector4 *)(grid->vertexBase + grid->vertexOffset);
    *gifTag = (*gifTag & GIF_TAG_EOP) | (2 * (lastColumn - firstColumn) + 2);
    cellX = firstColumn * grid->cell + grid->origin.x;
    cellZ = row * -grid->cell + grid->origin.z;
    rowStart = row * grid->rowStride;
    packet = x3_xglCurrentPacket;
    vertexCopy = quadCursor + stripQuadCount;
    for (gridColumn = firstColumn; gridColumn <= lastColumn; gridColumn++) {
        quadCursor->vector.x = cellX;
        quadCursor->vector.y = 0.0f;
        quadCursor->vector.z = cellZ;
        quadCursor->vector.w = 1.0f;
        quadCursor++;
        vertexCopy->vector.x = gridVertices[rowStart + gridColumn].x;
        vertexCopy->vector.y = gridVertices[rowStart + gridColumn].y;
        vertexCopy->vector.z = gridVertices[rowStart + gridColumn].z;
        vertexCopy++;
        quadCursor->vector.x = cellX;
        quadCursor->vector.y = 0.0f;
        quadCursor->vector.z = cellZ - grid->cell;
        quadCursor->vector.w = 1.0f;
        quadCursor++;
        vertexCopy->vector.x = gridVertices[rowStart + grid->rowStride + gridColumn].x;
        vertexCopy->vector.y = gridVertices[rowStart + grid->rowStride + gridColumn].y;
        vertexCopy->vector.z = gridVertices[rowStart + grid->rowStride + gridColumn].z;
        vertexCopy++;
        cellX += grid->cell;
    }
    sceVif1PkOpenUpkCode(packet, 0x8000, VIF_CODE_UNPACK_V4_32, 1, 1);
    sceVif1PkAddUpkData128N(packet, gifTag, 2 * stripQuadCount + 1);
    sceVif1PkCloseUpkCode(packet);
}

/* Sends the grid: copies the block into the GIF tag, sends the transformed origin, then one strip per row pair and
 * column group. */
void x3_tiWaterSendGrid(WaterStripGrid *grid, const void *gifTagBlock) {
    unsigned int strips;
    unsigned int row;
    unsigned int strip;
    int firstColumn;
    int column;
    XglPacket *packet;

    strips = (grid->rowStride - 1) / x3_tiWaterStripColumns;
    packet = x3_xglCurrentPacket;
    if (grid->rowStride >= 2 && grid->rowCount >= 2) {
        __builtin_memcpy((void *)SCRATCH_GIF_TAG, gifTagBlock, 16);
        x3_xglVectorMulMat(&x3_tiWatSimSourcePos[1], grid->transform, &x3_tiWatSimSourcePos[0]);
        for (row = 0; row < grid->rowCount - 1; row++) {
            sceVif1PkCnt(packet, 0);
            firstColumn = 0;
            column = 0;
            for (strip = 0; strip < strips; strip++) {
                column += x3_tiWaterStripColumns;
                x3_tiWaterSendStrip(firstColumn, column, row, grid);
                firstColumn = column;
                sceVif1PkAddCode(packet, VIF_CODE_MSCNT);
            }
            column = column + (grid->rowStride - x3_tiWaterStripColumns * strips) - 1;
            if (firstColumn < column) {
                x3_tiWaterSendStrip(firstColumn, column, row, grid);
                sceVif1PkAddCode(packet, VIF_CODE_MSCNT);
                x3_xglPacketFlush();
            }
        }
    }
}

/* The three axis rows of tiWaterSendOrientedMatrix and the fixed matrix of tiWaterSendFixedMatrix. */
Vector4 x3_tiWaterAxes[3] = {
    {-0.5f, -0.100000001f, 0.0f, 1.0f},
    {0.5f, 0.100000001f, 0.5f, 1.0f},
    {0.0f, 1.0f, 0.0f, 1.0f},
};
Matrix4 x3_tiWaterFixedMatrix = {
    {0.0f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
    {0.0f, 0.0f, 0.0f, 1.0f},
    {128.0f, 128.0f, 128.0f, 1.0f},
};

int x3_tiWaterStripColumns = 29;
XglPacket *x3_xglCurrentPacket = 0;
