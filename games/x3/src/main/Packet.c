#include "common.h"
#include "shared.h"

#include "main/Packet.h"
#include "x3_picture.h"

/*
 * The frame's packets and the upload of texture sets.
 *
 * The original kept two packets of drawing data for the hardware, one being filled while the other was sent, and
 * every drawing module added to the one being filled. The port's frame takes the draws directly (x3_frame.h), so the
 * packet functions keep only what reaches the game: the upload of a texture set and the send mode that the debug
 * pages switch. Episode II's port did the same (games/x2/src/main/xgl_packet.c).
 */

/* Makes the pictures of a texture set the ones that later draws find at their places in texture memory. The original
 * added, for each entry of the set, the transfer of its pixels into texture memory to the frame's packet. The port
 * holds the set's pictures with the buffer the file was read to (x3_picture.h): the set is noted as the last one
 * uploaded. */
void x3_xglPacketTextureTrans(void *textureSet) {
    x3_picture_set_uploaded(textureSet);
}

/* The packet the renderer was filling. The port draws into the frame being built (x3_frame_current) and has no packet:
 * this is null, and code that still names a packet only passes it on. */
XglPacket *x3_xglPacketGetCurrent(void) {
    return 0;
}

/* The original set up the two halves of the packet buffer at a fixed address here. The frame of the port needs no
 * buffer, so nothing is left to do. */
void x3_xglPacketInitDoubleBuffer(u32 packetBase, u32 packetHalfSize, float reservePercent) {
    (void)packetBase;
    (void)packetHalfSize;
    (void)reservePercent;
}

/* While the send mode is nonzero, the original checked at the end of each frame that the packet had used less than
 * 99 % of its half, and stopped the game with an assertion when it had not. The port's frame has no such limit. */
static s32 xglPacketSendMode;

/* The original closed the frame's packet here and switched to the other half. The render step hands the frame to the
 * render services instead (x3_frame_flip). */
void x3_xglPacketMove(void) {
}

/* The original started the transfer of the packet closed by the last xglPacketMove. Nothing is sent in the port. */
void x3_xglPacketSend(void) {
}

/* Sets the send mode (see xglPacketSendMode). */
void x3_xglPacketSetSendMode(s32 sendMode) {
    xglPacketSendMode = sendMode;
}

/* The culling volumes of the map table of face_point.c (x3_gCullingMapNameTable), records of position, angle and size
 * floats. They are not packet data: the original only placed them here. */
const float x3_gPacketUnreadFloatTable[384] = {
    18.7999992f,    11.6000004f,    -21.8999996f, 0.0f,         -0.645771861f, 0.0f,           7.5999999f,
    10.6000004f,    1.0f,           41.0999985f,  -3.79999995f, -12.0f,        0.0f,           -0.837758124f,
    0.0f,           5.9000001f,     4.69999981f,  1.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         -1.0f,        -1.0f,         -1.0f,          0.0f,
    -0.200000003f,  3.0f,           -13.1999998f, 0.0f,         -0.244346112f, 0.0f,           8.19999981f,
    6.5999999f,     1.0f,           0.0f,         0.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           -1.0f,          -1.0f,        -1.0f,        0.0f,          0.600000024f,   -1.60000002f,
    -0.959931076f,  0.0f,           0.0f,         2.0f,         2.5999999f,    1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          -10.0f,         0.600000024f, 12.1999998f,  0.0f,          0.0f,           0.0f,
    8.5f,           10.6000004f,    1.0f,         10.0f,        0.600000024f,  12.1999998f,    0.0f,
    0.0f,           0.0f,           8.5f,         10.6000004f,  1.0f,          0.0f,           0.0f,
    -10.1999998f,   0.0f,           0.0f,         0.0f,         4.5f,          7.0f,           1.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          0.0f,           -1.0f,
    -1.0f,          -1.0f,          8.19999981f,  0.0f,         6.0999999f,    0.0f,           -0.785398185f,
    0.0f,           15.8000002f,    6.30000019f,  1.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         -1.0f,        -1.0f,         -1.0f,          -19.8999996f,
    0.0f,           17.8999996f,    0.0f,         -1.57079637f, 0.0f,          12.1000004f,    6.80000019f,
    1.0f,           0.0f,           0.0f,         0.0f,         0.0f,          0.0f,           0.0f,
    -1.0f,          -1.0f,          -1.0f,        0.0f,         0.0f,          0.0f,           1.57079637f,
    0.0f,           0.0f,           8.10000038f,  39.0f,        1.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         -1.0f,         -1.0f,          -1.0f,
    5.21999979f,    0.0f,           -42.9799995f, 0.0f,         0.837758124f,  0.0f,           11.1000004f,
    31.5f,          1.0f,           -8.84000015f, 0.0f,         -25.3799992f,  0.0f,           0.0f,
    0.0f,           18.7000008f,    53.0f,        1.0f,         -2.22000003f,  0.0f,           -42.3800011f,
    0.0f,           1.57079637f,    0.0f,         8.0f,         33.9000015f,   1.0f,           -13.4200001f,
    0.0f,           -41.2799988f,   0.0f,         1.57079637f,  0.0f,          8.5f,           33.9000015f,
    1.0f,           0.0f,           0.0f,         0.0f,         0.0f,          0.0f,           0.0f,
    -1.0f,          -1.0f,          -1.0f,        0.0f,         -13.1899996f,  0.0f,           -4.26999998f,
    0.0f,           0.565486729f,   0.0f,         8.05000019f,  23.3799992f,   1.0f,           -6.88000011f,
    0.0f,           -5.23999977f,   0.0f,         1.57079637f,  0.0f,          6.53999996f,    23.3799992f,
    1.0f,           3.49000001f,    0.0f,         -20.9799995f, 0.0f,          0.0f,           0.0f,
    8.05000019f,    23.3799992f,    1.0f,         -11.9300003f, 3.25f,         -0.680000007f,  1.57079637f,
    0.0f,           0.0f,           8.05000019f,  7.63999987f,  1.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         -1.0f,         -1.0f,          -1.0f,
    0.0f,           -3.0f,          0.0f,         21.6599998f,  0.0f,          1.57079637f,    0.0f,
    20.1000004f,    35.0f,          1.0f,         -1.45000005f, 0.0f,          -4.21000004f,   0.0f,
    0.0f,           0.0f,           7.69999981f,  35.0f,        1.0f,          22.8600006f,    0.0f,
    -18.6000004f,   0.0f,           0.0f,         0.0f,         27.0f,         35.0f,          1.0f,
    29.8600006f,    0.0f,           13.0f,        0.0f,         0.0f,          0.0f,           27.0f,
    35.0f,          1.0f,           -17.8299999f, 1.46000004f,  -5.13999987f,  1.57079637f,    0.0f,
    0.0f,           9.69999981f,    12.1999998f,  1.0f,         -8.77999973f,  0.0f,           13.8900003f,
    0.0f,           1.57079637f,    0.0f,         20.1000004f,  35.0f,         1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          0.0f,           0.0f,         0.0f,         0.0f,          1.57079637f,    0.0f,
    0.0f,           2358.0f,        2358.0f,      1.0f,         32.9000015f,   0.0f,           -5.5f,
    0.0f,           0.0f,           0.0f,         30.0f,        54.4000015f,   1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          0.0f,           45.2999992f,  -13.8999996f, 30.3999996f,   -0.0884881988f, 0.0363028497f,
    -0.174532935f,  25.2999992f,    39.9000015f,  1.0f,         45.2000008f,   1.60000002f,    -11.8999996f,
    -0.0418879054f, 0.00191986223f, 0.154810712f, 15.8000002f,  31.7800007f,   1.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         0.0f,         0.0f,          -1.0f,          -1.0f,
    -1.0f,          0.0f,           -6.69999981f, 0.0f,         4.0999999f,    0.0f,           -1.57079637f,
    0.0f,           5.5f,           7.9000001f,   1.0f,         0.0f,          0.0f,           0.0f,
    0.0f,           0.0f,           0.0f,         -1.0f,        -1.0f,         -1.0f};
/* Twelve 0xFFFFFFFF words after the culling volumes, which face_point.c points at from its first map entry. */
const unsigned int x3_gPacketUnreadSentinelWords[12] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                                     0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu,
                                                     0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
