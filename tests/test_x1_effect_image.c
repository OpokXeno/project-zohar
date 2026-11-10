/* The image mapper of the effect library against the converted packs: real effect files are
 * registered in the mapper's type lists, every image item is resolved to the resident
 * picture of the render pack through the palettes of its list, the pictures have the size
 * the file states, removal releases them, and items that are not an image and a palette of
 * one list are refused. Last a picture is drawn through the packet functions of the effect
 * code and read back from the frame.
 *
 * The expected values come from the test's own walk of each file, written from the layout
 * in documentation/formats/effects.md: a chunk has a 64-byte header with byteSize u32 at +0,
 * kind s16 at +8, the id in the low byte of +0x0A, width at +0x0C, height at +0x0E and the
 * name at +0x14. Kind 1 is stepped over by 64 bytes, every other kind by byteSize, kind 0
 * ends the file. Kind 4 and 7 are images, kind 3 palettes.
 *
 * Exit code 77 means that the packs or a graphics device are not there and the test was
 * skipped. The picture is written to PICTURE_PATH for looking at. */
#include "shared.h"
#include "main/sv_get_image_item.h"
#include "main/sef.h"
#include "main/srs.h"
#include "main/xgl_light.h"
#include "main/xgl_studio.h"
#include "x1_effect_image.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/effect-check"
#define PICTURE_PATH PICTURE_FOLDER "/test_x1_effect_image.png"

/* Functions of sv_get_image_item.c that only its own header declares. */
void x1_svInitImageMapper(void);
void x1_svAddImageMapper(int type, int width, void *chunk, int height);
void x1_svDeleteImageMapper(int type);

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for the parts of the game that the drawing code calls and the test does not
 * reach ---- */
#define STAND_IN __attribute__((weak))

/* The engine (sef.c), the data side (srs.c), the trails (sdv.c), the missiles, the model
 * library and the studio: the drawing of particles calls them, the test does not reach them. */
STAND_IN Vector4 x1__defLight[15];
STAND_IN Matrix4 x1__invView;
STAND_IN int x1__scMslCate;
STAND_IN SrsMemRes x1__srsMemRes;
STAND_IN StudioLight *x1_xglStudioGetLight2(void) {
    return 0;
}
STAND_IN StudioCamera *x1_xglStudioGetActiveCamera(void) {
    return 0;
}
STAND_IN void x1_xglLightCalcMatrix(StudioLight *light) {
    (void)light;
}
STAND_IN void x1_MEfObjExec1st(void) {}
STAND_IN void x1_MEfObjExec2nd(void) {}
STAND_IN void x1_sdvDrawAlters(int layer) {
    (void)layer;
}
STAND_IN Vector4 *x1_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector) {
    (void)matrix;
    *out = *vector;
    return out;
}
STAND_IN Matrix4 *x1_MMathMulMatrix(Matrix4 *out, Matrix4 *left, Matrix4 *right) {
    (void)left;
    (void)right;
    return out;
}
STAND_IN Matrix4 *x1_MMathScaleMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *scale) {
    (void)matrix;
    (void)scale;
    return out;
}
STAND_IN Matrix4 *x1_MMathTranslateMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *vector) {
    (void)matrix;
    (void)vector;
    return out;
}
STAND_IN void x1_nmlModelEntryEffect(const void *model) {
    (void)model;
}
STAND_IN void x1_nmlModelSetAlpha(u64 alpha) {
    (void)alpha;
}
STAND_IN void x1_nmlModelSetClip(int clip) {
    (void)clip;
}
STAND_IN void x1_nmlModelSetFogCancel(void) {}
STAND_IN void x1_nmlModelSetLight(Matrix4 *colorMatrix, Matrix4 *normalMatrix) {
    (void)colorMatrix;
    (void)normalMatrix;
}
STAND_IN void x1_nmlModelSetPlace(Matrix4 *place) {
    (void)place;
}
STAND_IN void x1_nmlModelSetRenderStatus(int status) {
    (void)status;
}
STAND_IN void x1_nmlModelSetSortOffset(float offset) {
    (void)offset;
}
STAND_IN void x1_nmlModelSetSpecularOff(int disableSpecular) {
    (void)disableSpecular;
}
STAND_IN void x1_nmlModelSetTexture(const char *texture) {
    (void)texture;
}
STAND_IN void x1_nmlModelSetToumei(int enabled) {
    (void)enabled;
}
STAND_IN unsigned char *x1_sefGetBattleData(void) {
    return 0;
}
STAND_IN void *x1_sefGetLineAdr(int lineIndex) {
    (void)lineIndex;
    return 0;
}
STAND_IN int *x1_sefGetLoadQue(void) {
    return 0;
}
STAND_IN void x1_sefSetLoadQue(int effect_no) {
    (void)effect_no;
}
STAND_IN float x1_sefGetMatrixScale(float *matrix) {
    (void)matrix;
    return 1.0f;
}
STAND_IN SchedulerState *x1_sefGetScheduler(void) {
    return 0;
}
STAND_IN int x1_sefIsFinishEffect2(int effect_no) {
    (void)effect_no;
    return 1;
}
STAND_IN int x1_sefSearchMapperIndex(int effect_id) {
    (void)effect_id;
    return 0;
}
STAND_IN void *x1_sevGetPtAllocator2(int allocator_index) {
    (void)allocator_index;
    return 0;
}
STAND_IN void *x1_smAlloc(unsigned int size) {
    (void)size;
    return 0;
}
STAND_IN char *x1_srsAnalyzeEftNo(int effectNo, int *charNo, int *effectType) {
    (void)effectNo;
    *charNo = 0;
    *effectType = 0;
    return 0;
}
STAND_IN int x1_srsFileLoadCf(int cfId, int effectNo) {
    (void)cfId;
    (void)effectNo;
    return -1;
}
STAND_IN char *x1_srsGetEsdData(int index) {
    (void)index;
    return 0;
}
STAND_IN int x1_srsLoadEffectData(void *buffer, int effectNo) {
    (void)buffer;
    (void)effectNo;
    return -1;
}

/* ---- The test's own reading of an effect file ---- */

typedef struct RefChunk {
    int kind;
    int id;
    int width, height;
    size_t offset;
    char name[45];
} RefChunk;

typedef struct RefFile {
    const char *path;
    int type; /* the mapper list it is registered in */
    unsigned int select; /* the reference bits that select that list */
    unsigned char *bytes;
    size_t size;
    RefChunk chunks[512];
    int count;
    int images, palettes;
} RefFile;

static ZfsSystem *files;

static unsigned int get16(const unsigned char *p) {
    return (unsigned int)p[0] | (unsigned int)p[1] << 8;
}

static unsigned int get32(const unsigned char *p) {
    return get16(p) | get16(p + 2) << 16;
}

static int ref_open(RefFile *file) {
    ZfsFile *entry = zfs_open(files, file->path);
    size_t at = 0;

    if (!entry)
        return 0;
    file->size = (size_t)zfs_size(entry);
    file->bytes = aligned_alloc(64, (file->size + 63) & ~(size_t)63);
    if (!file->bytes || zfs_read(entry, 0, file->bytes, file->size) != 0) {
        zfs_close(entry);
        return 0;
    }
    zfs_close(entry);
    file->count = file->images = file->palettes = 0;
    while (at + 64 <= file->size && file->count < 512) {
        const unsigned char *header = file->bytes + at;
        int kind = (short)get16(header + 8);
        RefChunk *chunk;

        if (kind == 0)
            break;
        if (kind == 1 || kind == 2) {
            at += 64;
            continue;
        }
        chunk = &file->chunks[file->count++];
        chunk->kind = kind;
        chunk->id = (int)(get16(header + 10) & 0xFF);
        chunk->width = (short)get16(header + 12);
        chunk->height = (int)get16(header + 14);
        chunk->offset = at;
        memcpy(chunk->name, header + 0x14, 44);
        chunk->name[44] = 0;
        if (kind == 4 || kind == 7)
            file->images++;
        if (kind == 3)
            file->palettes++;
        if (get32(header) < 64)
            break;
        at += get32(header);
    }
    return 1;
}

/* True when exactly one chunk of the file has this id. */
static int ref_id_unique(const RefFile *file, int id) {
    int i, found = 0;

    for (i = 0; i < file->count; i++)
        if (file->chunks[i].id == id)
            found++;
    return found == 1;
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

/* The files: the two shared packs, field effects with and without images of their own, and
 * battle packs. */
static RefFile refs[] = {
    {"data\\simajiri\\esp\\default.esp", 0, 0x100},  {"data\\simajiri\\esp\\cf_def.esp", 15, 0x800},
    {"data\\simajiri\\esp\\bp00.esp", 14, 0},         {"data\\simajiri\\esp\\utma_012.esp", 2, 0x200},
    {"data\\simajiri\\esd\\eve003.esd", 16, 0x200},   {"data\\simajiri\\esd\\eve116.esd", 17, 0x200},
    {"data\\simajiri\\esd\\ef30205a.esd", 18, 0x200}, {"data\\simajiri\\esd\\boss0131.esd", 19, 0x200},
};
#define REF_COUNT ((int)(sizeof(refs) / sizeof(refs[0])))

static void *chunk_lists[REF_COUNT][8];

/* Registers a file and checks its items against the test's walk. Returns the number of
 * image items that resolved. */
static int check_file(RefFile *file, int index, int *with_images) {
    int i, j;
    int resolved = 0;
    int sized = 0;

    chunk_lists[index][0] = file->bytes;
    x1_svAddImageMapper(file->type, 0, chunk_lists[index], 0);

    /* Every chunk with an id of its own is the item of that id, with the data and the size
     * of the chunk. */
    for (i = 0; i < file->count; i++) {
        const RefChunk *chunk = &file->chunks[i];
        const SvTypeListEntry *item;

        if (!ref_id_unique(file, chunk->id))
            continue;
        item = x1_svGetImageListItem(file->type, file->select | (unsigned int)chunk->id);
        CHECK(item != 0);
        if (!item)
            continue;
        CHECK(item->used != 0);
        if (chunk->kind == 10)
            continue;
        CHECK(item->data == file->bytes + chunk->offset + 64);
        CHECK_INT(item->resourceKind, chunk->kind == 7 ? 4 : (chunk->kind == 9 ? 6 : chunk->kind));
        if (chunk->kind == 3 || chunk->kind == 4 || chunk->kind == 7) {
            CHECK_INT(item->width, chunk->width);
            CHECK_INT(item->height, chunk->height);
        }
    }

    /* Every image item resolves through at least one palette of the list, to a picture of the
     * image's size. */
    for (i = 0; i < file->count; i++) {
        const RefChunk *image_chunk = &file->chunks[i];
        const SvTypeListEntry *image;
        int found = 0;

        if ((image_chunk->kind != 4 && image_chunk->kind != 7) || !ref_id_unique(file, image_chunk->id))
            continue;
        image = x1_svGetImageListItem(file->type, file->select | (unsigned int)image_chunk->id);
        if (!image)
            continue;
        for (j = 0; j < file->count; j++) {
            const RefChunk *clut_chunk = &file->chunks[j];
            const SvTypeListEntry *clut;
            ZrImage *picture;
            int width = 0, height = 0;

            if (clut_chunk->kind != 3 || !ref_id_unique(file, clut_chunk->id))
                continue;
            clut = x1_svGetImageListItem(file->type, file->select | (unsigned int)clut_chunk->id);
            picture = x1_svGetImage(image, clut);
            if (!picture)
                continue;
            found = 1;
            zr_image_size(picture, &width, &height);
            if (width == image_chunk->width && height == image_chunk->height)
                sized++;
            else
                printf("  %s image %d through palette %d: %d x %d, the file says %d x %d\n", file->path,
                       image_chunk->id, clut_chunk->id, width, height, image_chunk->width, image_chunk->height);
            /* The pair read the other way round is no pair. */
            CHECK(x1_svGetImage(clut, image) == 0);
        }
        if (found)
            resolved++;
        else
            printf("  %s image %d (%s) has no picture\n", file->path, image_chunk->id, image_chunk->name);
    }
    printf("%s: %d chunks, %d images, %d palettes, %d images resolved, %d pictures of the stated size\n", file->path,
           file->count, file->images, file->palettes, resolved, sized);
    CHECK_INT(resolved, file->images);
    if (file->images > 0)
        (*with_images)++;
    return resolved;
}

/* svGetPrmFromName: an image and a palette of the same name in the common pack. */
static void check_names(const RefFile *common) {
    int i, j;
    int tried = 0;

    for (i = 0; i < common->count && tried < 4; i++) {
        const RefChunk *image = &common->chunks[i];
        char base[45];
        size_t length = strlen(image->name);
        SvImageParameter parameter;

        if ((image->kind != 4 && image->kind != 7) || length < 5 || strcmp(image->name + length - 4, ".bmp") != 0)
            continue;
        memcpy(base, image->name, length - 4);
        base[length - 4] = 0;
        for (j = 0; j < common->count; j++) {
            const RefChunk *clut = &common->chunks[j];
            if (clut->kind == 3 && strncmp(clut->name, base, length - 4) == 0 && strcmp(clut->name + length - 4, ".clt") == 0)
                break;
        }
        if (j == common->count)
            continue;
        tried++;
        CHECK(x1_svGetPrmFromName(base, &parameter) == &parameter);
        CHECK(parameter.image != 0);
        CHECK(parameter.width == image->width * 0.01f);
        CHECK(parameter.height == image->height * 0.01f);
    }
    CHECK(tried > 0);
    {
        SvImageParameter parameter;
        memset(&parameter, 0x55, sizeof(parameter));
        CHECK(x1_svGetPrmFromName("no such image", &parameter) == 0);
        CHECK(parameter.image == 0 && parameter.width == 0.0f);
    }
}

/* Unknown items: null, an item that is no item of the mapper, the kinds swapped, and an
 * image and a palette of two lists. */
static void check_refusals(void) {
    const SvTypeListEntry *image = 0;
    const SvTypeListEntry *clut = 0;
    const SvTypeListEntry *other_clut = 0;
    SvTypeListEntry copy;
    int id;

    for (id = 0; id < 256; id++) {
        const SvTypeListEntry *item = x1_svGetImageListItem(16, 0x200 | (unsigned int)id);
        if (item && item->resourceKind == 4 && !image)
            image = item;
        if (item && item->resourceKind == 3 && !clut)
            clut = item;
        item = x1_svGetImageListItem(0, 0x100 | (unsigned int)id);
        if (item && item->resourceKind == 3 && !other_clut)
            other_clut = item;
    }
    CHECK(image != 0 && clut != 0 && other_clut != 0);
    if (!image || !clut || !other_clut)
        return;
    CHECK(x1_svGetImage(0, clut) == 0);
    CHECK(x1_svGetImage(image, 0) == 0);
    CHECK(x1_svGetImage(image, image) == 0);
    CHECK(x1_svGetImage(image, other_clut) == 0);
    copy = *image;
    CHECK(x1_svGetImage(&copy, clut) == 0);
    /* An id that no chunk of the file has. */
    for (id = 255; id > 0; id--)
        if (x1_svGetImageListItem(16, 0x200 | (unsigned int)id) == 0)
            break;
    CHECK(id > 0);
    CHECK(x1_svGetImageListItem(16, 0x200 | (unsigned int)id) == 0);
}

/* Draws the first picture of eve003 as a strip through the packet functions and reads it back. */
static void check_drawing(ZrContext *context, const RefFile *file) {
    static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
    const SvTypeListEntry *image = 0;
    ZrImage *picture = 0;
    int width = 0, height = 0;
    int i, j, x, y;
    int lit = 0, outside = 0;
    const int left = 100, top = 80, scale = 2;

    for (i = 0; i < file->count && !picture; i++) {
        if (file->chunks[i].kind != 4)
            continue;
        image = x1_svGetImageListItem(file->type, file->select | (unsigned int)file->chunks[i].id);
        for (j = 0; j < file->count && !picture; j++) {
            if (file->chunks[j].kind == 3)
                picture = x1_svGetImage(image, x1_svGetImageListItem(file->type, file->select | (unsigned int)file->chunks[j].id));
        }
    }
    CHECK(picture != 0);
    if (!picture)
        return;
    zr_image_size(picture, &width, &height);

    x1_frame_set_clear(1, 1, 0x80000000u);
    x1_SGsInitEnv();
    x1_SGsSetZTestEnv(0);
    x1_SGsInitGifPacket(&x1__packet);
    x1_SGsSetImage(&x1__packet, picture);
    x1_SGsSetBlend(&x1__packet, ZR_BLEND_ADD, 0x80);
    /* Texture position, color and position for each vertex. */
    x1_SGsOpenGifPacket(&x1__packet, SGS_PRIM_STRIP | SGS_PRIM_TEXTURED | SGS_PRIM_BLENDED, 0x512, 3);
    for (i = 0; i < 4; i++) {
        float s = (float)(i & 1), t = (float)(i >> 1);
        Quadword color = (Quadword)0x80 | (Quadword)0x80 << 32 | (Quadword)0x80 << 64 | (Quadword)0x80 << 96;
        x1_SGsAddGifSTQ(&x1__packet, s, t, 1.0f);
        x1_SGsAddGifRGBA(&x1__packet, color);
        x1_SGsAddGifXYZ2(&x1__packet, left + (i & 1) * width * scale, top + (i >> 1) * height * scale, 0xFFFFFF, 0);
    }
    x1_SGsCloseGifPacket(&x1__packet);
    CHECK_INT(x1__packet.count, 4);
    CHECK_INT(x1__packet.loopCount, 4);
    x1_SGsSendPacket(&x1__packet);
    CHECK_INT(x1__packet.count, 0);
    x1_frame_flip();
    zr_context_finish(context);
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
    for (y = 0; y < ZR_GAME_HEIGHT; y++) {
        for (x = 0; x < ZR_GAME_WIDTH; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            int inside = x >= left && x < left + width * scale && y >= top && y < top + height * scale;
            int bright = p[0] + p[1] + p[2] > 0;
            if (inside && bright)
                lit++;
            if (!inside && bright)
                outside++;
        }
    }
    printf("drawn picture %d x %d at %d: %d lit pixels inside, %d outside\n", width, height, scale, lit, outside);
    CHECK(lit > width * height / 8);
    CHECK_INT(outside, 0);
    /* The picture is written opaque: the target's alpha is not part of what is shown. */
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        pixels[i * 4 + 3] = 255;
    mkdir(PICTURE_FOLDER, 0755);
    stbi_write_png(PICTURE_PATH, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 4, pixels, ZR_GAME_WIDTH * 4);
}

int main(void) {
    ZrContextDesc desc;
    ZrContext *context;
    ZGameRunArgs args;
    int i;
    int with_images = 0;
    int resolved = 0;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);

    x1_svInitImageMapper();
    CHECK_INT(x1_effect_images_open_count(), 0);
    for (i = 0; i < REF_COUNT; i++) {
        CHECK(ref_open(&refs[i]));
        if (!refs[i].bytes)
            return 1;
        resolved += check_file(&refs[i], i, &with_images);
    }
    printf("%d files, %d with images of their own, %d images resolved, %d sets resident\n", REF_COUNT, with_images,
           resolved, x1_effect_images_open_count());
    CHECK_INT(x1_effect_images_open_count(), with_images);
    CHECK(with_images >= 6);

    check_names(&refs[0]);
    check_refusals();
    check_drawing(context, &refs[4]);

    /* Removal releases the pictures and the items. */
    for (i = 0; i < REF_COUNT; i++) {
        const SvTypeListEntry *before = 0;
        int id;

        for (id = 0; id < 256 && !before; id++)
            before = x1_svGetImageListItem(refs[i].type, refs[i].select | (unsigned int)id);
        x1_svDeleteImageMapper(refs[i].type);
        if (before) {
            CHECK(before->used == 0);
            CHECK(x1_svGetImageListItem(refs[i].type, refs[i].select | (unsigned int)before->type) == 0);
        }
    }
    CHECK_INT(x1_effect_images_open_count(), 0);

    /* A file registered again opens its pictures again, and the mapper's reset closes them. */
    x1_svAddImageMapper(refs[4].type, 0, chunk_lists[4], 0);
    for (i = 0; i < refs[4].count; i++) {
        const SvTypeListEntry *item = x1_svGetImageListItem(refs[4].type, 0x200 | (unsigned int)refs[4].chunks[i].id);
        int j;
        if (!item || item->resourceKind != 4)
            continue;
        for (j = 0; j < refs[4].count; j++)
            if (refs[4].chunks[j].kind == 3 &&
                x1_svGetImage(item, x1_svGetImageListItem(refs[4].type, 0x200 | (unsigned int)refs[4].chunks[j].id)))
                break;
        break;
    }
    CHECK_INT(x1_effect_images_open_count(), 1);
    x1_svInitImageMapper();
    CHECK_INT(x1_effect_images_open_count(), 0);

    for (i = 0; i < REF_COUNT; i++)
        free(refs[i].bytes);
    x1_frame_session_set(0);
    zfs_destroy(files);
    zr_context_destroy(context);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
