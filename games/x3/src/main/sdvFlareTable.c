/*
 * The lens flare table of the sdv effect player: allocation and release of flare heads and image records, the update
 * of a flare owner along its keys, and the texture words of the flare pictures.
 *
 * PORT: the table has one definition in main/sdvFlare.h for the three flare files. A head keeps a real pointer to its
 * key run, so the clear of the motion block runs from position up to the image ids by offsetof. The key run header
 * (the five halfwords in front of the first key) is read from the script bytes as they were loaded. The script base
 * is a pointer. sefPacketFlush ended the particle program's packet with a FLUSH code; the effects are drawn as they
 * are sent, so it does nothing.
 */
#include <stddef.h>
#include <string.h>

#include "common.h"
#include "x3_original_defect.h"
#include "shared.h"
#include "main/sdvFlare.h"
#include "main/seft.h"
#include "main/sefGeometry.h"
#include "main/sv_get_image_item.h"
#include "quadword.h"
#include "vu0_macro.h"

/* The key run's header sits in front of its first key: the part table, the matrix kind and the three flags at these
 * byte offsets. */
#define SDV_FLARE_KEY_PARTS (-10)
#define SDV_FLARE_KEY_KIND_VALUE (-8)
#define SDV_FLARE_KEY_FLAG_A (-6)
#define SDV_FLARE_KEY_FLAG_B (-4)
#define SDV_FLARE_KEY_FLAG_C (-2)

/* One halfword of the key run's header. */
static short sdvFlareKeyField(const SdvFlareKey *keys, int byteOffset) {
    short value;

    memcpy(&value, (const unsigned char *)keys + byteOffset, sizeof(value));
    return value;
}

void *x3_scGetImmAdrImmIdx2(const void *base, unsigned short *table, int index);
void x3_sefGetSourceMatrix(void *matrix, int kindBits);
Vector4 *x3_MMathLerpKeyPoint(Vector4 *outVector, const Vector4 *lhs, const Vector4 *rhs, float scale);

extern SefEffectRecord *x3_sefCurrentEffectRecord;
extern Matrix4 x3_MMathUnitMatrix;

/* The original appended the VIF code FLUSH to the frame packet here, after resetting the packet's count: the next
 * state waited for the particle program. The effects are drawn in order as they are sent, so nothing is needed. */
void x3_sefPacketFlush(void) {}

/* Claims the next free flare head of the 16-entry head table; returns its index, or -1 when all are claimed. */
int x3_sdvFlareAllocHead(void) {
    int cursor;
    int i;

    cursor = x3_gSdvFlareTable.headCursor;
    for (i = 0; i < SDV_FLARE_HEAD_COUNT; i++) {
        if (x3_gSdvFlareTable.headFlags[cursor] == 0) {
            x3_gSdvFlareTable.headFlags[cursor] = 1;
            x3_gSdvFlareTable.headCursor = (cursor + 1) % SDV_FLARE_HEAD_COUNT;
            return cursor;
        }
        cursor = (cursor + 1) % SDV_FLARE_HEAD_COUNT;
    }
    return -1;
}

/* Releases the flare head at headIndex: releases every image record it lists, clears its motion block and image ids,
   frees the head. */
void x3_sdvFlareHeadRelease(int headIndex) {
    SdvFlareHead *head;
    int i;

    head = x3_sdvFlareHeadGet(headIndex);
    if (head != 0) {
        for (i = 0; i < SDV_FLARE_HEAD_IMAGES; i++) {
            x3_sdvFlareImageRelease(head->imageIds[i]);
        }
        memset(&head->position, 0, offsetof(SdvFlareHead, imageIds) - offsetof(SdvFlareHead, position));
        memset(head->imageIds, -1, sizeof(head->imageIds));
        x3_gSdvFlareTable.headFlags[headIndex] = 0;
        x3_gSdvFlareTable.headCursor = headIndex;
    }
}

/* Claims the next free image record of the 64-entry image table; returns its index, or -1 when all are claimed. */
int x3_sdvFlareAllocImage(void) {
    int cursor;
    int i;

    cursor = x3_gSdvFlareTable.imageCursor;
    for (i = 0; i < SDV_FLARE_IMAGE_COUNT; i++) {
        if (x3_gSdvFlareTable.imageFlags[cursor] == 0) {
            x3_gSdvFlareTable.imageFlags[cursor] = 1;
            x3_gSdvFlareTable.imageCursor = (cursor + 1) % SDV_FLARE_IMAGE_COUNT;
            return cursor;
        }
        cursor = (cursor + 1) % SDV_FLARE_IMAGE_COUNT;
    }
    return -1;
}

/* Releases image record imageIndex: clears it, clears its claim flag and moves the image cursor to it. Returns the
   address of its claim flag (callers ignore it), or 0 when that record is not in use. */
void *x3_sdvFlareImageRelease(int imageIndex) {
    SdvFlareImage *image;

    image = x3_sdvFlareImageGet(imageIndex);
    if (image == 0) {
        return 0;
    }
    memset(image, 0, sizeof(*image));
    x3_gSdvFlareTable.imageFlags[imageIndex] = 0;
    x3_gSdvFlareTable.imageCursor = imageIndex;
    return &x3_gSdvFlareTable.imageFlags[imageIndex];
}

/* Clears the whole flare table, then sets the image ids of every flare head to -1 (no image record). */
void x3_sdvFlareInitTable(void) {
    int i;

    memset(&x3_gSdvFlareTable, 0, sizeof(x3_gSdvFlareTable));
    for (i = 0; i < SDV_FLARE_HEAD_COUNT; i++) {
        memset(x3_gSdvFlareTable.heads[i].imageIds, -1, sizeof(x3_gSdvFlareTable.heads[i].imageIds));
    }
}

/* Builds the texture word of an image and palette pair into *tex0Out; the image's size goes to outWidth and
   outHeight. Index bit 0x100 selects list 0 for the image. Sets *tex0Out to 0 when either index is missing. */
void x3_sdvFlareEncodeImagePair(u64 *tex0Out, unsigned char *outWidth, unsigned char *outHeight, int listType,
                                unsigned int imageIndex, unsigned int paletteIndex) {
    SvTypeListEntry *image;
    SvTypeListEntry *palette;
    int pixelFormat;

    if (imageIndex != 0 && paletteIndex != 0) {
        if (imageIndex & 0x100) {
            image = x3_svGetImageListItem(0, imageIndex);
            palette = x3_svGetImageListItem(0, paletteIndex);
        } else {
            image = x3_svGetImageListItem(listType, imageIndex);
            palette = x3_svGetImageListItem(listType, paletteIndex);
        }
    } else {
        *tex0Out = 0;
        return;
    }
    /* B30: an image or palette index that its list does not hold gives no entry, and the original read
       the entry at address 0. The texture word is 0 then (no picture). */
    if (image == 0 || palette == 0) {
        X3_ORIGINAL_DEFECT(B30, "a flare names an image or a palette its list does not hold");
        *tex0Out = 0;
        return;
    }
    /* 19 and 20 are the 8-bit and 4-bit indexed formats. */
    pixelFormat = image->bitsPerPixel == 8 ? 19 : 20;
    *tex0Out =
        svTextureWord(image->basePointer, image->bufferWidthPixels >> 6, pixelFormat, image->textureWidthExponent,
                      image->textureHeightExponent, 1, 0, palette->basePointer, 0, 0, 0, 1);
    if (outWidth != 0) {
        *outWidth = image->width;
    }
    if (outHeight != 0) {
        *outHeight = image->height;
    }
}

/* Per-frame update of one flare owner. When its next row is due, claims a flare head and image records for the row's
   parts and installs the keys; then advances every flare head of the owner along its keys. */
void x3_sdvFlareUpdateOwner(SdvFlareOwner *owner, const void *scriptBase, int elapsed) {
    SdvFlareHead *head;
    const SdvFlareKey *keyTable;
    const SdvFlareKey *key;
    const SdvFlarePart *rowParts;
    const SdvFlarePart *imagePart;
    SdvFlareImage *image;
    int flareIndex;
    unsigned short *row;
    float progress;
    int headIndex;
    int imageRecordIndex;
    int imageCount;

    if (((unsigned short *)owner->sequence.keys) == 0) {
        return;
    }
    if (owner->sequence.position < SDV_FLARE_OWNER_HEADS) {
        row = ((unsigned short *)owner->sequence.keys) + owner->sequence.position * 2;
        if (elapsed >= (short)row[0] && (short)row[0] < 0x1000) {
            float unitW = 1.0f;
            do {
                keyTable = x3_scGetImmAdrImmIdx2(scriptBase, row, 1);
                if (keyTable != 0) {
                    headIndex = x3_sdvFlareAllocHead();
                    head = x3_sdvFlareHeadGet(headIndex);
                    if (head != 0) {
                        rowParts = x3_scGetImmAdrImmIdx2(
                            scriptBase, (unsigned short *)((unsigned char *)keyTable + SDV_FLARE_KEY_PARTS), 0);
                        if (rowParts != 0) {
                            imageCount = 0;
                            if (rowParts->kind < 0x1000) {
                                imagePart = rowParts;
                                while (imageCount < SDV_FLARE_HEAD_IMAGES && imagePart->kind < 0x1000) {
                                    int entryId;

                                    imageRecordIndex = x3_sdvFlareAllocImage();
                                    image = x3_sdvFlareImageGet(imageRecordIndex);
                                    if (image == 0) {
                                        break;
                                    }
                                    entryId = x3_sefCurrentEffectRecord->mapper;
                                    image->kind = (signed char)imagePart->kind;
                                    image->blend = imagePart->blend;
                                    image->weight = imagePart->weight;
                                    x3_sdvFlareEncodeImagePair(&image->pictureTex0, &image->width, &image->height,
                                                               entryId, imagePart->image0, imagePart->palette0);
                                    x3_sdvFlareEncodeImagePair(&image->maskTex0, 0, 0, entryId, imagePart->image1,
                                                               imagePart->palette1);
                                    head->imageIds[imageCount] = imageRecordIndex;
                                    imagePart++;
                                    imageCount++;
                                }
                            }
                            head->time = 0;
                            head->tag = 0;
                            head->keys = keyTable;
                            if (keyTable[1].time >= 0x1000) {
                                head->keyIndex = -1;
                                QuadwordCopyT0(&head->position, &keyTable[0].start);
                                QuadwordCopyT0(&head->heading, &keyTable[0].end);
                                head->previousScale = head->position.w;
                                head->position.w = unitW;
                            }
                            /* Key flags: bit 0 = flagA != 0, bit 1 = flagB != 0, bit 2 = flagC == 0x2000. */
                            head->keyFlags &= ~0xFFull;
                            {
                                u64 flagA = 0;
                                if (sdvFlareKeyField(keyTable, SDV_FLARE_KEY_FLAG_A) != 0) {
                                    flagA = 1;
                                }
                                head->keyFlags = (head->keyFlags & ~1ull) | flagA;
                            }
                            {
                                u64 flagB = 1;
                                if (sdvFlareKeyField(keyTable, SDV_FLARE_KEY_FLAG_B) == 0) {
                                    flagB = 0;
                                }
                                head->keyFlags = (head->keyFlags & ~2ull) | (flagB << 1);
                            }
                            {
                                u64 flagC = 1;
                                if (sdvFlareKeyField(keyTable, SDV_FLARE_KEY_FLAG_C) != 0x2000) {
                                    flagC = 0;
                                }
                                head->keyFlags = (head->keyFlags & ~4ull) | (flagC << 2);
                            }
                            head->previousScale = unitW;
                            if (sdvFlareKeyField(keyTable, SDV_FLARE_KEY_KIND_VALUE) != 0) {
                                x3_sefGetSourceMatrix(&head->placement,
                                                      sdvFlareKeyField(keyTable, SDV_FLARE_KEY_KIND_VALUE));
                            } else {
                                Vu0CopyUnitMatrix(&head->placement, &x3_MMathUnitMatrix);
                            }
                            owner->headIds[owner->sequence.position] = headIndex;
                        } else {
                            x3_sdvFlareHeadRelease(headIndex);
                            owner->headIds[owner->sequence.position] = -1;
                        }
                    }
                }
                owner->sequence.position++;
                row = ((unsigned short *)owner->sequence.keys) + owner->sequence.position * 2;
            } while (elapsed >= (short)row[0] && (short)row[0] < 0x1000);
        }
    }

    owner->sequence.elapsed += (float)(int)x3_sefKeyframeStepBlock.frameStep;

    for (flareIndex = 0; flareIndex < SDV_FLARE_OWNER_HEADS; flareIndex++) {
        SdvFlareHead *ownedHead = x3_sdvFlareHeadGet(owner->headIds[flareIndex]);

        if (ownedHead != 0) {
            if (ownedHead->keyIndex >= 0) {
                ownedHead->time = ownedHead->time + (int)x3_sefKeyframeStepBlock.frameStep;
                key = ownedHead->keys + ownedHead->keyIndex;
                ownedHead->tag = key->tag;
                if ((short)ownedHead->time > (int)key[1].time) {
                    if (key[2].time >= 0x1000) {
                        if ((ownedHead->keyFlags & SDV_FLARE_HOLD_LAST_KEY) != 0) {
                            ownedHead->keyIndex = -1;
                            QuadwordCopyT0(&ownedHead->position, &key[1].start);
                            QuadwordCopyT0(&ownedHead->heading, &key[1].end);
                            ownedHead->previousScale = ownedHead->position.w;
                            ownedHead->position.w = 1.0f;
                            continue;
                        } else {
                            x3_sdvFlareHeadRelease(owner->headIds[flareIndex]);
                            owner->headIds[flareIndex] = -1;
                            continue;
                        }
                    } else {
                        ownedHead->keyIndex = ownedHead->keyIndex + 1;
                        key++;
                    }
                }
                progress =
                    zgs_console_div((float)((short)ownedHead->time - key->time), (float)(key[1].time - key->time));
                x3_MMathLerpKeyPoint(&ownedHead->position, &key->start, &key[1].start, progress);
                x3_MMathLerpKeyPoint(&ownedHead->heading, &key->end, &key[1].end, progress);
                ownedHead->heading.w = ((key[1].end.w - key->end.w) * progress) + key->end.w;
                ownedHead->previousScale = ((key[1].start.w - key->start.w) * progress) + key->start.w;
            }
            if ((ownedHead->keyFlags & SDV_FLARE_FOLLOW_SOURCE) == 1) {
                x3_sefGetSourceMatrix(&ownedHead->placement,
                                      sdvFlareKeyField(ownedHead->keys, SDV_FLARE_KEY_KIND_VALUE));
            }
        }
    }
}

SdvFlareTable x3_gSdvFlareTable;
