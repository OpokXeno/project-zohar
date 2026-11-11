/*
 * OV12 original TU 81: 0x00a48548..0x00a487c0 (2 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_bxx.h"
#include "ov12/rg_error.h"
#include "ov12/xrg_bxx_pic.h"
#include "x1_bxx_pictures.h"

const char x1_bxxPicLog2ErrorFormat[16] = "log2 error %d";

const char x1_bxxPicSourcePath[24] = "../xrg_bxx_pic.euc.c";

/* Returns ceil(log2(bucket_count)), at least 1; reports an error for counts above 4096. */
static int _Log2(u32 bucket_count) {
    if (bucket_count < 3U) {
        return 1;
    }
    if (bucket_count < 5U) {
        return 2;
    }
    if (bucket_count < 9U) {
        return 3;
    }
    if (bucket_count < 17U) {
        return 4;
    }
    if (bucket_count < 33U) {
        return 5;
    }
    if (bucket_count < 65U) {
        return 6;
    }
    if (bucket_count < 129U) {
        return 7;
    }
    if (bucket_count < 257U) {
        return 8;
    }
    if (bucket_count < 513U) {
        return 9;
    }
    if (bucket_count < 1025U) {
        return 10;
    }
    if (bucket_count < 2049U) {
        return 11;
    }
    if (bucket_count < 4097U) {
        return 12;
    }

    x1_RgError(x1_bxxPicLog2ErrorFormat, x1_bxxPicSourcePath, 50, bucket_count);
    return 0;
}

const char x1_bxxPicAssertPicNotNil[16] = "pPic != NIL";

const char x1_bxxPicAssertHeadNotNil[16] = "pHead != NIL";

const char x1_bxxPicImpossibleText[8] = "muri";

const char x1_bxxPicUnknownBppFormat[32] = "unknown BPP type %d";

/*
 * The image of the picture's rectangle. The picture is a rectangle of the archive's texture,
 * read as 4-bit or 8-bit indices (or as 16, 24 or 32-bit pixels) through the palette that
 * lies in the same texture. The archive's header gives the width of the texture in each
 * pixel format and the picture's record gives the rectangle and the palette's place. The
 * texture is found by its bytes (x1_bxx_pictures.h).
 */
ZrImage *x1_XrgBxxPicImage(RgBxxPic *texture) {
    RgBxxHeader *header;
    unsigned int pixelFormat = X1_BXX_FORMAT_32;
    unsigned int bufferWidth = 0;
    unsigned int paletteBlock = X1_BXX_NO_PALETTE;

    if (texture == 0) {
        x1_assert_prog(x1_bxxPicAssertPicNotNil, x1_bxxPicSourcePath, 69);
    }
    header = x1_RgBxxGetHeader(x1_RgBxxPicOwner(texture));
    if (header == 0) {
        x1_assert_prog(x1_bxxPicAssertHeadNotNil, x1_bxxPicSourcePath, 71);
    }
    switch (texture->bpp) {
    case 4:
        pixelFormat = X1_BXX_FORMAT_INDEX_4;
        bufferWidth = header->width4;
        paletteBlock = texture->paletteBase;
        break;
    case 8:
        pixelFormat = X1_BXX_FORMAT_INDEX_8;
        bufferWidth = header->width8;
        paletteBlock = texture->paletteBase;
        break;
    case 16:
    case 24:
        /* No archive of the game has pictures of these depths. */
        return 0;
    case 32: bufferWidth = header->width24; break;
    case -8: x1_RgError(x1_bxxPicImpossibleText, x1_bxxPicSourcePath, 95, texture->bpp); return 0;
    default: x1_RgError(x1_bxxPicUnknownBppFormat, x1_bxxPicSourcePath, 98, texture->bpp); return 0;
    }
    /* The original checked the size of the texture's rows and lines for the sampler. */
    (void)_Log2(bufferWidth << 6);
    (void)_Log2(header->height);
    return x1_bxx_picture_image(x1_RgBxxGetXtx(x1_RgBxxPicOwner(texture)), pixelFormat, bufferWidth, (unsigned int)texture->x,
                                (unsigned int)texture->y, (unsigned int)texture->width, (unsigned int)texture->height,
                                paletteBlock);
}

/* Frees the images of the archives. */
void x1_XrgBxxPicturesRelease(void) {
    x1_bxx_pictures_release();
}
