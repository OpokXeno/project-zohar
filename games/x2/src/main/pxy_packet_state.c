/*
 * The packet code of the model library, on the render services.
 *
 * The original built the frame's packet here: it sent each model's values to the memory of the
 * vertex program (matrices, lights, the part's style, the joint matrices), uploaded the texture
 * set of the part's layer, wrote register values for the pass and then pointed the vector
 * interface at the part's vertex stream inside the model file. The module keeps the calls and
 * their order. Each one records what it would have sent, and pxyDrawPartData hands one draw
 * item to the scene renderer: the part's block of the model's twin, drawn with the matrices,
 * lights and state recorded for it.
 *
 * Not drawn yet, and recorded as such in the port's notes: the passes into the work buffer
 * (water reflection, glow source), the shadow passes, the screen passes made of sprites, fog,
 * and the material kinds with two layers. The vertex programs of this game are not in the
 * scene renderer yet: the blocks are drawn with the lit and the vertex colour programs it has.
 */
#include "common.h"
#include "shared.h"
#include "main/pxy_packet_state.h"
#include "main/gr_screen.h"
#include "main/nml_model_set.h"
#include "main/xgl_2.h"
#include "main/xgl_camera.h"
#include "main/xgl_light.h"
#include "main/xgl_render.h"
#include "main/xgl_studio.h"
#include "x2_frame.h"
#include "x2_models.h"
#include "x2_nml.h"
#include "zohar/zlog.h"
#include "zohar/zr_scene.h"

/* The reflection matrix and the words packed into its last column and row. */
typedef union PxyBreakMatrix {
    Matrix4 rows;
    int words[4][4];
} PxyBreakMatrix;

/* Static block of the break-up state (.bss 0x9899F0-0x989A50): the colour vector, the break-up matrix,
 * then the cleared vector and the rotation angle. */
typedef struct PxyBreakBlock {
    Vector4 colour; /* +0x00 pxyBreakBlock.colour (colorScale copy) */
    /* +0x10 break-up matrix (xglMatrixStackSave target); pxyUploadViewMatrices fills its last column with the
     * blend, shade and mode words and its last row with the position vector and the flag. */
    PxyBreakMatrix matrix;
    int zeroVec[3]; /* +0x50 cleared by pxyResetReflectionState */
    float angle;    /* +0x5C reflection rotation angle */
} PxyBreakBlock;

static PxyBreakBlock pxyBreakBlock;

int x2_xglStudioSelectedIndex = 0;
int x2_pxyCurrentDrawPass = 0;
XglCamera *x2_xglStudioSelectedCamera = 0;
int x2_xglPacketMode = -1;
int x2_pxyPartStyle = 0;
int x2_pxySubmitCount = 0;
int x2_pxyReflectionType = 0;
int x2_pxyBlackFogFlag = 0;
int x2_pxyFlushDone = 0;
int x2_pxyAlphaRef = 117;
int x2_pxyRotateFreeze = 0;
static int x2_xglPacketMode3Flag;
static int x2_xglPacketMode4Flag;
static int x2_pxyUploadMode;
static PxyPacket *x2_pxyUploadedPacket;
static PxyPacket *x2_pxyBoneCachePacket;
static TxyBlock *x2_pxyTextureTableCache;
static int x2_pxyTextureChannelCache = -1;

PxyDrawWork x2_pxyDrawWork;

/* The original's names for the packet and the part being drawn. */
#define CURRENT_PXY (x2_pxyDrawWork.packet)
#define CURRENT_PART (x2_pxyDrawWork.part)

/* One of the two sets of pass values the original kept: its strips chose one by their tag. */
typedef struct PxyPassValues {
    u32 target;     /* the picture buffer drawn into */
    u32 write_mask; /* bits of a pixel that are not written */
    int depth_masked;
    int alpha_correction;
    int alpha_test, alpha_method, alpha_reference, alpha_fail;
    int dest_test, dest_mode;
    int depth_test, depth_method;
} PxyPassValues;

/* What the calls of one part recorded for its draw item. */
static struct {
    PxyPassValues pass[3]; /* by context, 1 and 2 */
    int view_open;         /* a scene view is open for view_camera */
    int view_camera;
    Matrix4 part_matrix;   /* the part's space to the world */
    ZrLightParams lights;
    const float *bones;    /* entry 0 the part's own, then the joint matrices sent for the part */
    int bone_count;
    float transparency;
    /* The tests and the depth write the vertex program picked for a material of the pass. */
    int material_alpha_method, material_depth_method, material_depth_write;
} draw;

static int log_channel(void) {
    static int channel = -1;
    if (channel < 0)
        channel = zlog_channel("x2.pxy");
    return channel;
}

void x2_pxyResetReflectionState(void) {
    x2_xglMatrixUnit(pxyBreakBlock.matrix.rows);
    memset(pxyBreakBlock.zeroVec, 0, sizeof(pxyBreakBlock.zeroVec));
}

void x2_pxySetRotateFreeze(int freeze) {
    x2_pxyRotateFreeze = freeze;
}

void x2_pxySetAlphaRef(int value) {
    x2_pxyAlphaRef = value;
}

void x2_pxySetFlushDone(void) {
    x2_pxyFlushDone = 1;
}

void x2_pxyClearFlushDone(void) {
    x2_pxyFlushDone = 0;
}

void x2_xglPacketSetMode3Flag(int value) {
    x2_xglPacketMode3Flag = value;
}

void x2_xglPacketSetMode4Flag(int value) {
    x2_xglPacketMode4Flag = value;
}

void x2_pxySetGlobalColor(const Vector4 *colorScale) {
    pxyBreakBlock.colour = *colorScale;
}

void x2_pxyUpdateBreakRotation(int reflect) {
    if (reflect != 0) {
        x2_pxyReflectionType = 1;
    } else {
        x2_pxyReflectionType = 0;
    }
    if (x2_pxyRotateFreeze == 0) {
        pxyBreakBlock.angle += 0.1f;
    }
    if (pxyBreakBlock.angle >= 6.283184f) {
        pxyBreakBlock.angle -= 6.283184f;
    }
    x2_xglMatrixStackUnit();
    x2_xglMatrixStackRotX(sinf(pxyBreakBlock.angle));
    x2_xglMatrixStackRotY(pxyBreakBlock.angle);
    x2_xglMatrixStackSave(pxyBreakBlock.matrix.rows);
}

/* Closes the scene view of the camera that was drawn. */
static void view_close(void) {
    if (draw.view_open) {
        ZrFrame *frame = x2_frame_session() != 0 ? x2_frame_current() : 0;

        if (frame != 0)
            zr_scene_end_view(frame);
        draw.view_open = 0;
    }
}

void x2_xglStudioSelect(int index) {
    view_close();
    x2_xglStudioSelectedIndex = index;
    x2_xglStudioSelectedCamera = x2_xglStudioSelectGetActiveCamera(index);
}

void x2_pxySetDrawPass(int value) {
    x2_pxyCurrentDrawPass = value;
}

void x2_nmlPacketClrTextureCache(void) {
    x2_pxyTextureTableCache = 0;
    x2_pxyTextureChannelCache = -1;
}

void x2_nmlPacketClrMatrixCache(void) {
    x2_pxyBoneCachePacket = 0;
}

void x2_xglPacketModeReset(void) {
    x2_xglPacketMode = -1;
}

void x2_nmlPacketClrModelCache(void) {
    x2_pxyUploadedPacket = 0;
}

void x2_xglPacketInitVuStateArg(int value) {
    (void)value;
    x2_xglPacketInitVuState();
}

/* Sent the constants of the selected camera to the vertex program. The scene view of the
 * camera carries them, and it is opened when the first part is drawn. */
void x2_xglPacketInitVuState(void) {
}

/* Loaded the default vertex program and emptied the register queue. */
void x2_xglPacketSelectDefaultMode(void) {
    x2_xglPacketMode = 0;
}

/* Chose the vertex program of a model: the break-up program, the map program for a model with
 * vertex colours, or the lit program of the field or of the battle. */
void x2_nmlPacketAddTransMicrocode(PxyPacket *model) {
    int mode = 0;

    if (model->renderStatus & 0x8000) {
        mode = 2;
    } else if (model->header->flags & 1) {
        mode = 1;
    } else if (x2_xglPacketMode4Flag) {
        mode = 4;
    } else if (x2_xglPacketMode3Flag) {
        mode = 3;
    }
    x2_xglPacketMode = mode;
}

/* ---- What the draw code states about the pass ---- */

void x2_pxyEmitTarget(int context, u32 frameBase, u32 writeMask) {
    draw.pass[context & 3].target = frameBase;
    draw.pass[context & 3].write_mask = writeMask;
}

void x2_pxyEmitDepthMask(int context, int masked) {
    draw.pass[context & 3].depth_masked = masked;
}

void x2_pxyEmitAlphaCorrection(int context, int on) {
    draw.pass[context & 3].alpha_correction = on;
}

void x2_pxyEmitTest(int context, int alphaTest, int alphaMethod, int alphaReference, int alphaFail, int destTest,
                    int destMode, int depthTest, int depthMethod) {
    PxyPassValues *pass = &draw.pass[context & 3];

    pass->alpha_test = alphaTest;
    pass->alpha_method = alphaMethod;
    pass->alpha_reference = alphaReference;
    pass->alpha_fail = alphaFail;
    pass->dest_test = destTest;
    pass->dest_mode = destMode;
    pass->depth_test = depthTest;
    pass->depth_method = depthMethod;
}

void x2_pxyEmitBlend(int context, int a, int b, int c, int d, int fix) {
    (void)context;
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    (void)fix;
}

void x2_pxyEmitBlendValue(int context, u64 value) {
    (void)context;
    (void)value;
}

void x2_pxyEmitScissor(int context, int left, int right, int top, int bottom) {
    (void)context;
    (void)left;
    (void)right;
    (void)top;
    (void)bottom;
}

/* The sprites of the screen passes (copies of a picture buffer, the glow, the fills): not drawn
 * yet. */
void x2_pxyEmitClamp(u64 value) {
    (void)value;
}

void x2_pxyEmitPictureTexture(u32 block, int withAlpha) {
    (void)block;
    (void)withAlpha;
}

void x2_pxyEmitTextureValue(u64 value) {
    (void)value;
}

void x2_pxyEmitFilter(int linear) {
    (void)linear;
}

void x2_pxyEmitColor(int red, int green, int blue, int alpha) {
    (void)red;
    (void)green;
    (void)blue;
    (void)alpha;
}

void x2_pxyEmitSprite(int textured, int blended) {
    (void)textured;
    (void)blended;
}

void x2_pxyEmitUv(int u, int v) {
    (void)u;
    (void)v;
}

void x2_pxyEmitCorner(int x, int y) {
    (void)x;
    (void)y;
}

void x2_pxyEmitShadowProjection(const Matrix *matrix, const Vector4 *uv) {
    (void)matrix;
    (void)uv;
}

void x2_pxyEmitShadowReceiver(const Matrix *matrix) {
    (void)matrix;
}

/* ---- The values of a model and of a part ---- */

/*
 * The values of a model for the pass: the part style, and the tests and the depth write that
 * the vertex program picked from for each material. The original sent six register values, two
 * of them for a material without special flags: the pixel test with the alpha test of the
 * pass, and the depth write. The opaque pass draws the pixels whose alpha reaches the
 * reference and writes depth. The translucent pass draws the others and writes none.
 */
void x2_pxyUploadPacketState(int mode, PxyPacket *model) {
    x2_pxyUploadMode = mode;
    x2_pxyPartStyle = 0;
    if (model->renderStatus & 0x20000000) {
        x2_pxyPartStyle = 4;
    } else if (model->renderStatus & 0x10000000) {
        x2_pxyPartStyle = 3;
    } else if (model->renderStatus & 0x1000000) {
        x2_pxyPartStyle = 5;
    } else if (mode & 8) {
        x2_pxyPartStyle = 2;
    } else if (mode & 0x1000) {
        x2_pxyPartStyle = 6;
    }
    if (x2_pxyUploadedPacket != model) {
        int depth_method = (model->drawFlags & 0x200) ? ZR_DEPTH_ALWAYS : ZR_DEPTH_GEQUAL;

        CURRENT_PXY = model;
        CURRENT_PART = 0;
        x2_pxyUploadViewMatrices();
        x2_pxyUploadRenderFlags(mode);
        draw.material_depth_method = depth_method;
        if (model->renderStatus & 0x11000000) {
            draw.material_alpha_method = ZR_ATEST_ALWAYS;
            draw.material_depth_write = 0;
            if (model->renderStatus & 0x10000000)
                draw.material_depth_method = ZR_DEPTH_ALWAYS;
        } else if (mode & 8) {
            draw.material_alpha_method = ZR_ATEST_GEQUAL;
            draw.material_depth_write = 1;
        } else if (mode & 4) {
            draw.material_alpha_method = ZR_ATEST_ALWAYS;
            draw.material_depth_write = 0;
        } else if (x2_pxyCurrentDrawPass == 1) {
            draw.material_alpha_method = ZR_ATEST_LESS;
            draw.material_depth_write = 0;
        } else {
            draw.material_alpha_method = ZR_ATEST_GEQUAL;
            draw.material_depth_write = 1;
        }
        x2_pxyUploadedPacket = model;
    }
    x2_pxyAlphaRef = 0x75;
}

/* A direction brought into the part's space by the rows of the inverse world matrix, at
 * length 1. */
static void light_direction(float out[4], const Matrix *inverse, const float direction[4]) {
    float x = direction[0], y = direction[1], z = direction[2];
    float lx = x * inverse->rows[0][0] + y * inverse->rows[1][0] + z * inverse->rows[2][0];
    float ly = x * inverse->rows[0][1] + y * inverse->rows[1][1] + z * inverse->rows[2][1];
    float lz = x * inverse->rows[0][2] + y * inverse->rows[1][2] + z * inverse->rows[2][2];
    float length = sqrtf(lx * lx + ly * ly + lz * lz);

    if (length > 0.0f) {
        lx /= length;
        ly /= length;
        lz /= length;
    }
    out[0] = lx;
    out[1] = ly;
    out[2] = lz;
    out[3] = 0.0f;
}

/*
 * The matrices and the lights of the part. The original sent the light directions and the
 * camera position in the part's space, the light colours, the model matrix and the matrix from
 * the part's space to the clip space. The part's space to the world is the model's draw matrix
 * with the part's own matrix.
 */
void x2_pxyUploadViewMatrices(void) {
    PxyPacket *packet = CURRENT_PXY;
    PxyPart *part = CURRENT_PART;
    Matrix world, inverse;
    Vector4 camera;
    int i;

    if (x2_xglStudioSelectedCamera == 0 || packet == 0)
        return;
    memcpy(draw.part_matrix, packet->localMatrix, sizeof(Matrix4));
    if (part != 0 && packet->boneMatrices != 0)
        x2_xglMatrixMul(draw.part_matrix, draw.part_matrix, packet->boneMatrices[part->matrixIndex].rows);
    memcpy(world.rows, draw.part_matrix, sizeof(Matrix4));
    x2_xglMatrixInverse(&inverse, &world);
    memset(&draw.lights, 0, sizeof(draw.lights));
    if (packet->light != 0) {
        for (i = 0; i < 3; i++) {
            light_direction(draw.lights.direction[i], &inverse, packet->light->directions[i]);
            memcpy(draw.lights.color[i], packet->light->colors[i], 3 * sizeof(float));
        }
        draw.lights.ambient[0] = packet->light->ambientColor.x;
        draw.lights.ambient[1] = packet->light->ambientColor.y;
        draw.lights.ambient[2] = packet->light->ambientColor.z;
        draw.lights.ambient[3] = 1.0f;
    } else {
        draw.lights.ambient[0] = draw.lights.ambient[1] = draw.lights.ambient[2] = draw.lights.ambient[3] = 1.0f;
    }
    camera = x2_xglStudioSelectedCamera->travel.position;
    camera.w = 1.0f;
    x2_xglVectorMulMat(&camera, inverse.rows, &camera);
    draw.lights.camera[0] = camera.x;
    draw.lights.camera[1] = camera.y;
    draw.lights.camera[2] = camera.z;
    draw.lights.camera[3] = 1.0f;
}

/* The style of the part. The original sent it with the side its face test removes. */
void x2_pxyUploadPartState(void) {
}

/* The flags of the model for the pass, and its alpha: the transparency of the model times the
 * transparency of its pieces. */
void x2_pxyUploadRenderFlags(int mode) {
    PxyPacket *packet = CURRENT_PXY;

    (void)mode;
    if (packet == 0)
        return;
    draw.transparency = packet->circleShadowScale * packet->reflectTransparency;
}

/*
 * The joint matrices of the part. The original sent the whole table of a model with up to 0x40
 * joints once, and for a larger model the joints of the part's geometry record before each
 * part. Entry 0 of the list is the part's own place, the identity: the vertices of a batch
 * without joints name it.
 */
void x2_pxyUploadBoneMatrices(void) {
    PxyPacket *packet = CURRENT_PXY;
    PxyPart *part = CURRENT_PART;
    int joints, count = 0, i;
    float *list;

    draw.bones = 0;
    draw.bone_count = 0;
    if (packet == 0 || packet->header->nJointMatrix == 0 || packet->matrixTable == 0)
        return;
    joints = packet->header->nJointMatrix;
    if (joints <= 0x40) {
        list = x2_nml_frame_alloc(((size_t)joints + 1) * sizeof(Matrix4));
        if (list == 0)
            return;
        memcpy(list + 16, packet->matrixTable, (size_t)joints * sizeof(Matrix4));
        count = joints;
    } else {
        const u8 *ids;

        if (part == 0 || packet->channelTable == 0)
            return;
        ids = packet->channelTable + (size_t)part->matrixIndex * 0x70 + 0x30;
        while (count < 0x40 && ids[count] != 0)
            count++;
        list = x2_nml_frame_alloc(((size_t)count + 1) * sizeof(Matrix4));
        if (list == 0)
            return;
        for (i = 0; i < count; i++)
            memcpy(list + 16 * (i + 1), packet->matrixTable + ((size_t)ids[i] - 1) * sizeof(Matrix4), sizeof(Matrix4));
    }
    x2_xglMatrixUnit((float (*)[4])list);
    draw.bones = list;
    draw.bone_count = count + 1;
    x2_pxyBoneCachePacket = packet;
}

/* Uploaded the texture set of the part's layer when it was not the one in texture memory. The
 * scene renderer takes the set's twin with the draw item. */
void x2_nmlPacketAddTexture(void) {
    PxyPacket *packet = CURRENT_PXY;
    PxyPart *part = CURRENT_PART;

    if (packet == 0 || part == 0 || packet->textureTable == 0)
        return;
    if (x2_pxyTextureTableCache != packet->textureTable || x2_pxyTextureChannelCache != part->layer) {
        x2_pxySubmitCount++;
        x2_pxyTextureTableCache = packet->textureTable;
        x2_pxyTextureChannelCache = part->layer;
    }
}

void x2_nmlPacketAddGsFlush(void) {
}

void x2_nmlPacketAddGsFlushWide(void) {
    x2_nmlPacketClrMatrixCache();
}

/* The values a frame of the library starts from: depth is written, no alpha correction, the
 * depth test, the display buffer as the target with nothing masked. */
void x2_pxyResetGsState(void) {
    int context;

    for (context = 1; context <= 2; context++) {
        x2_pxyEmitDepthMask(context, 0);
        x2_pxyEmitAlphaCorrection(context, 0);
        x2_pxyEmitTest(context, 0, 0, 0, 0, 0, 0, 1, 2);
        x2_pxyEmitTarget(context, x2_sRender.display_buffer_base, 0);
    }
    x2_nmlPacketClrMatrixCache();
}

/* The scissor of the selected camera's window: the scene view carries it. */
void x2_xglStudioSetScissor(void) {
}

/* Back to the whole picture: the passes of the camera's window are over. */
void x2_xglSetFullScreenScissor(void) {
    view_close();
}

/* Opens the scene view of the selected camera, once for the parts drawn through it. */
static ZrFrame *view_open(void) {
    ZrFrame *frame = x2_frame_session() != 0 ? x2_frame_current() : 0;
    XglCamera *camera = x2_xglStudioSelectedCamera;
    ZrViewParams view;

    if (frame == 0 || camera == 0)
        return 0;
    if (draw.view_open && draw.view_camera == x2_xglStudioSelectedIndex)
        return frame;
    view_close();
    memset(&view, 0, sizeof(view));
    memcpy(view.clip_matrix, camera->volume[0].viewMatrix, sizeof(view.clip_matrix));
    x2_xglCameraViewParams(camera, 1u + (unsigned int)x2_xglStudioSelectedIndex, &view);
    view.draw_origin[0] = 2048.0f - (float)(x2_sRender.reso.frame_width / 2);
    view.draw_origin[1] = 2048.0f - (float)(x2_sRender.reso.frame_height / 2);
    view.fog_params[0] = view.fog_params[1] = 255.0f;
    zr_scene_begin_view(frame, &view);
    draw.view_open = 1;
    draw.view_camera = x2_xglStudioSelectedIndex;
    return frame;
}

/*
 * Draws the part. The original started the vertex program on the part's vertex stream inside
 * the model file. The module hands the scene renderer the part's block of the model's twin
 * with what the calls before recorded.
 */
void x2_pxyDrawPartData(void) {
    PxyPacket *packet = CURRENT_PXY;
    PxyPart *part = CURRENT_PART;
    const PxyPassValues *pass = &draw.pass[1];
    ZrModel *model;
    ZrTextureSet *textures;
    ZrFrame *frame;
    ZrDrawItem item;
    ZrModelInfo info;
    float *matrix;

    if (packet == 0 || part == 0)
        return;
    /* The passes into the work buffer and the passes of the shadow styles are not drawn yet. */
    if (pass->target != x2_sRender.display_buffer_base || x2_pxyPartStyle != 0)
        return;
    /* A pass that writes no colour at all draws nothing the picture shows. */
    if (pass->write_mask == 0xFFFFFFFFu)
        return;
    model = x2_model_twin(packet->header);
    if (model == 0)
        return;
    zr_model_info(model, &info);
    if ((u32)part->entryIndex >= info.block_count)
        return;
    frame = view_open();
    if (frame == 0)
        return;
    textures = x2_texture_set_twin(packet->textureTable, part->layer);
    matrix = x2_nml_frame_copy(draw.part_matrix, sizeof(Matrix4));
    if (matrix == 0)
        return;
    zr_draw_item_default(&item, model, textures, (u32)part->entryIndex);
    item.key = ((uint64_t)(uintptr_t)packet->header << 16) ^ (uint64_t)(part - packet->parts);
    item.variant = (packet->header->flags & 1) ? ZR_VARIANT_VERTEX_COLOR : ZR_VARIANT_LIGHT;
    item.pass = (uint16_t)x2_pxyCurrentDrawPass;
    zr_state_default(&item.state);
    item.state.depth_test = (uint8_t)draw.material_depth_method;
    item.state.depth_write = (uint8_t)(draw.material_depth_write && !pass->depth_masked);
    item.state.alpha_test = (uint8_t)draw.material_alpha_method;
    item.state.alpha_ref = (uint8_t)x2_pxyAlphaRef;
    item.state.alpha_fail = ZR_AFAIL_KEEP;
    item.state.blend = x2_pxyCurrentDrawPass == 1 ? ZR_BLEND_NORMAL : ZR_BLEND_NONE;
    /* The camera's window, which runs over the picture's own width. */
    item.state.anchor = ZR_ANCHOR_PICTURE;
    if (x2_xglStudioSelectedCamera != 0) {
        const Vector4 *window = &x2_xglStudioSelectedCamera->screen.window;

        if (window->z > window->x && window->w > window->y) {
            item.state.scissor_enable = 1;
            item.state.scissor[0] = (int16_t)window->x;
            item.state.scissor[1] = (int16_t)window->y;
            item.state.scissor[2] = (int16_t)(window->z - window->x);
            item.state.scissor[3] = (int16_t)(window->w - window->y);
        }
    }
    item.part_matrix = matrix;
    item.bone_matrices = draw.bones;
    item.bone_count = draw.bone_count;
    item.lights = x2_nml_frame_copy(&draw.lights, sizeof(draw.lights));
    item.transparency = draw.transparency;
    zr_scene_draw(frame, &item, 1);
}

/* Waited for the vertex program before the next data. */
void x2_nmlPacketAddWaitMicrocodeIrq(void) {
}

/* Clears of a picture buffer between the passes of a camera. The frame of the render services
 * starts with its own clear, and the passes that needed more are not drawn yet. */
void x2_nmlPacketAddScreenClear(u32 frameBase, u32 flags) {
    (void)frameBase;
    (void)flags;
}

void x2_pxyDrawTextureRect(u32 texBase, Vector4 *srcRect, u32 frameBase, Vector4 *dstRect) {
    (void)texBase;
    (void)srcRect;
    (void)frameBase;
    (void)dstRect;
}

void x2_pxyFillFrameAlphaMsbStrip(u16 unused0) {
    (void)unused0;
}

void x2_pxySoftenShadow(u32 frameBase, PxyPacket *packet) {
    (void)frameBase;
    (void)packet;
}

void x2_nmlPacketMakeCircleTexture(PxyPacket *model) {
    (void)model;
}

void x2_nmlPacketSendCircleTexture(const void *indices, void *palette) {
    (void)indices;
    (void)palette;
}

void x2_pxyUploadScreenSampleParams(void) {
}

void x2_pxySetBlackFogFlag(int flag) {
    x2_pxyBlackFogFlag = flag;
}

/* How full the frame's packet was: the draw code stopped adding models above 85 percent. The
 * frame of the render services has no such limit. */
float x2_xglPacketQueuedPercent(void) {
    return 0.0f;
}

float x2_xglPacketBufferUsedPercent(void) {
    return 0.0f;
}

void x2_pxyResetSubmitCount(void) {
    x2_pxySubmitCount = 0;
}

int x2_pxyGetSubmitCount(void) {
    return x2_pxySubmitCount;
}

/* Memory of the frame for a model's records: the original took it from the packet buffer. */
void *x2_nmlPacketSetAttributeData16N(void *matrices, int count) {
    return x2_nml_frame_copy(matrices, (size_t)count * 16);
}

void *x2_nmlPacketSetAttributeAlloc16N(int count) {
    return x2_nml_frame_alloc((size_t)count * 16 + 16);
}

/* Packets that callers of the library queued for a place in its passes. Their callers are not
 * ported yet, and what they queued were packets of the original's own form. */
void x2_xglPacketAddRefOffset(const void *data, int count, int offset) {
    (void)data;
    (void)count;
    (void)offset;
}

void x2_xglDirectQueueAppendFlushWide(XglDirectQueueSourceEntry *source, int count) {
    (void)source;
    (void)count;
}

void x2_xglDirectQueueSubmitRef(void) {
}

void x2_xglDirectQueueDefer(int flag, int key) {
    (void)flag;
    (void)key;
}

void x2_nmlPacketGsInit(void) {
}

void x2_packet_gs_entry64(u64 address, u64 data) {
    (void)address;
    (void)data;
}

int x2_xglRoundUpPow2(int size) {
    size = size;
    if (size < 3) {
        return 2;
    }
    if (size < 5) {
        return 4;
    }
    if (size < 9) {
        return 8;
    }
    if (size < 0x11) {
        return 0x10;
    }
    if (size < 0x21) {
        return 0x20;
    }
    if (size < 0x41) {
        return 0x40;
    }
    if (size < 0x81) {
        return 0x80;
    }
    if (size < 0x101) {
        return 0x100;
    }
    if (size < 0x201) {
        return 0x200;
    }
    if (size < 0x401) {
        return 0x400;
    }
    if (size < 0x801) {
        return 0x800;
    }
    return 1;
}

int x2_xglRoundUpLog2(int size) {
    if (size < 3) {
        return 1;
    }
    if (size < 5) {
        return 2;
    }
    if (size < 9) {
        return 3;
    }
    if (size < 0x11) {
        return 4;
    }
    if (size < 0x21) {
        return 5;
    }
    if (size < 0x41) {
        return 6;
    }
    if (size < 0x81) {
        return 7;
    }
    if (size < 0x101) {
        return 8;
    }
    if (size < 0x201) {
        return 9;
    }
    if (size < 0x401) {
        return 10;
    }
    if (size < 0x801) {
        return 11;
    }
    return 1;
}

int x2_xglPsmBufferWidthEven(int size, int psm) {
    int result;

    result = 1;
    switch (psm) {
    case 20:
        result = size / 128 * 2;
        if ((size & 0x7F) != 0) {
            result += 2;
        }
        break;
    case 19:
        result = size / 128 * 2;
        if ((size & 0x7F) != 0) {
            result += 2;
        }
        break;
    case 0:
        result = size / 128 * 2;
        if ((size & 0x7F) != 0) {
            result += 2;
        }
        break;
    }
    return result;
}

int x2_xglPsmBufferWidth(int width, int psm) {
    int result;

    result = 1;
    switch (psm) {
    case 20: result = width / 256 + 1; break;
    case 19: result = width / 128 + 1; break;
    case 0:
        result = width / 64;
        if ((width & 0x3F) != 0) {
            result += 1;
        }
        break;
    }
    return result;
}
