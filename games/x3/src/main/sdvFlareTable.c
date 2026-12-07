#include "common.h"
#include "shared.h"

void x3_sefPacketFlush(void);
struct XglPacket;

#include "main/Packet.h"

#include "main/sv_get_image_item.h"
#include "gs.h"
#include "quadword.h"
#include "vu0_macro.h"
XglPacket *x3_xglPacketGetCurrent(void);
void sceVif1PkCnt(XglPacket *packet, unsigned int count);
void sceVif1PkAddCode(XglPacket *packet, unsigned int tag);

/* VIF codes (command in bits 24..30): FLUSH, MSCNT, and MSCAL whose immediate is the micro program address / 8. */
#define VIF_CODE_FLUSH 0x11000000

typedef int s32;

/* One keyframe of a flare: start vector (position, w = scale), end vector (tint, w = alpha) and the key's time and tag.
 */
typedef struct SdvFlareKey {
    Vector4 start;       /* +0x00 */
    Vector4 end;         /* +0x10 */
    unsigned short time; /* +0x20 */
    unsigned short tag;  /* +0x22 */
    unsigned char unmodeled_24[0x0C];
} SdvFlareKey;

/* The key run's header sits in front of its first key: kind value and flags at these byte offsets. */
#define SDV_FLARE_KEY_KIND_VALUE (-8)
#define SDV_FLARE_KEY_FLAG_A (-6)
#define SDV_FLARE_KEY_FLAG_B (-4)
#define SDV_FLARE_KEY_FLAG_C (-2)
#define SDV_FLARE_KEY_FIELD(keys, byteOffset) (*(short *)((unsigned char *)(keys) + (byteOffset)))

/* One part (sprite) of a flare: weight, kind and the two image/palette pairs. */
typedef struct SdvFlarePart {
    float weight;        /* +0x00: size weight of the sprite */
    short kind;          /* +0x04: sprite kind 1, 2 or 3; 0x1000 or more ends the list */
    unsigned char blend; /* +0x06 */
    unsigned char unmodeled_07;
    short image0;   /* +0x08 */
    short palette0; /* +0x0A */
    short image1;   /* +0x0C */
    short palette1; /* +0x0E */
} SdvFlarePart;

/* One image record of the 64-entry image table (0x18 bytes): the picture of one flare sprite. */
typedef struct SdvFlareImage {
    unsigned long long tex0;     /* +0x00 */
    unsigned long long clutTex0; /* +0x08 */
    float weight;                /* +0x10: size weight of the sprite */
    unsigned char kind;          /* +0x14 */
    unsigned char blend;         /* +0x15 */
    unsigned char width;         /* +0x16 */
    unsigned char height;        /* +0x17 */
} SdvFlareImage;

/* The 64-bit flags word of a flare head: bits 0..2 come from the key header's flags A, B and C. */
typedef union SdvFlareKeyFlags {
    unsigned long long word;
    unsigned char lowByte;
} SdvFlareKeyFlags;

/* One flare head of the 16-entry head table (0x90 bytes): the matrix, the motion block and the image record ids. */
typedef struct SdvFlareHead {
    unsigned char unmodeled_000[0x40]; /* +0x00: the matrix, Vu0CopyUnitMatrix */
    Vector4 position;                  /* +0x40 */
    Vector4 heading;                   /* +0x50 */
    float previousScale;               /* +0x60 */
    unsigned short time;               /* +0x64 */
    short keyIndex;                    /* +0x66 */
    unsigned short tag;                /* +0x68 */
    unsigned char unmodeled_06A[2];
    SdvFlareKey *keys;         /* +0x6C */
    signed char imageIds[16];  /* +0x70: image records of the flare, -1 for none */
    SdvFlareKeyFlags keyFlags; /* +0x80 */
    unsigned char unmodeled_088[0x90 - 0x88];
} SdvFlareHead;

/* The lens flare table of the SDV effect player (0xF60 bytes): flare heads, image records and their claim flags. */
typedef struct SdvFlareTable {
    SdvFlareHead heads[16];           /* +0x000 */
    SdvFlareImage imageRecords[64];   /* +0x900 */
    signed char headFlags[16];        /* +0xF00: 1 while the head is claimed */
    signed char imageRecordFlags[64]; /* +0xF10: 1 while the image record is claimed */
    unsigned char headCursor;         /* +0xF50: the next head to try */
    unsigned char imageRecordCursor;  /* +0xF51: the next image record to try */
    unsigned char unmodeled_F52[0x0E];
} SdvFlareTable;

extern SdvFlareTable x3_gSdvFlareTable[];

/* Resets the current VIF packet count to zero, then appends a FLUSH code to the packet. */
void x3_sefPacketFlush(void) {
    XglPacket *packet;

    packet = x3_xglPacketGetCurrent();
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddCode(packet, VIF_CODE_FLUSH);
}

/* Claims the next free flare head of the 16-entry head table; returns its index, or -1 when all are claimed. */
int x3_sdvFlareAllocHead(void) {
    int cursor;
    int i;

    cursor = x3_gSdvFlareTable->headCursor;
    for (i = 0; i < 16; i++) {
        if (x3_gSdvFlareTable->headFlags[cursor] == 0) {
            x3_gSdvFlareTable->headFlags[cursor] = 1;
            x3_gSdvFlareTable->headCursor = (cursor + 1) % 16;
            return cursor;
        }
        cursor = (cursor + 1) % 16;
    }
    return -1;
}

void *x3_sdvFlareHeadGet(int index);

void *x3_sdvFlareImageRelease(s32 packetSlotIndex);

/* Releases the flare head at headIndex: releases every image record it lists, clears its motion block and image ids,
   frees the head. */
void x3_sdvFlareHeadRelease(int headIndex) {
    SdvFlareHead *head;
    int i;

    head = x3_sdvFlareHeadGet(headIndex);
    if (head != 0) {
        for (i = 0; i < 16; i++) {
            x3_sdvFlareImageRelease(head->imageIds[i]);
        }
        memset(&head->position, 0, 0x30);
        memset(head->imageIds, -1, 16);
        x3_gSdvFlareTable->headFlags[headIndex] = 0;
        x3_gSdvFlareTable->headCursor = headIndex;
    }
}

/* Claims the next free image record of the 64-entry image table; returns its index, or -1 when all are claimed. */
int x3_sdvFlareAllocImage(void) {
    int cursor;
    int i;

    cursor = x3_gSdvFlareTable->imageRecordCursor;
    for (i = 0; i < 64; i++) {
        if (x3_gSdvFlareTable->imageRecordFlags[cursor] == 0) {
            x3_gSdvFlareTable->imageRecordFlags[cursor] = 1;
            x3_gSdvFlareTable->imageRecordCursor = (cursor + 1) % 64;
            return cursor;
        }
        cursor = (cursor + 1) % 64;
    }
    return -1;
}

void *x3_sdvFlareImageGet(s32);

/* Releases image record imageIndex: clears its 0x18 bytes, clears its claim flag and moves the image
   cursor to it. Returns the table address of the index (callers ignore it), or 0 when that record is not in use. */
void *x3_sdvFlareImageRelease(s32 imageIndex) {
    unsigned char *imageRecord;

    imageRecord = x3_sdvFlareImageGet(imageIndex);
    if (imageRecord != 0) {
        memset(imageRecord, 0, 0x18);
        imageRecord = (unsigned char *)x3_gSdvFlareTable + imageIndex;
        imageRecord[0xF10] = 0;
        ((unsigned char *)x3_gSdvFlareTable)[0xF51] = imageIndex;
    }
    return imageRecord;
}

/* Clears the whole flare table, then sets the image ids of every flare head to -1 (no image record). */
void x3_sdvFlareInitTable(void) {
    int i;

    memset(x3_gSdvFlareTable, 0, sizeof(SdvFlareTable));
    for (i = 0; i < 16; i++) {
        memset(x3_gSdvFlareTable->heads[i].imageIds, -1, 16);
    }
}

SvTypeListEntry *x3_svGetImageListItem(int type, unsigned int flags);

/* Builds the GS TEX0 word of an image and palette pair into *tex0Out; the image's size goes to outWidth and outHeight.
   Index bit 0x100 selects list 0 for the image. Sets *dst to 0 when either index is missing. */
void x3_sdvFlareEncodeImagePair(u64 *tex0Out, u8 *outWidth, u8 *outHeight, int listType, unsigned int imageIndex,
                             unsigned int paletteIndex) {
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
    pixelFormat = image->bitsPerPixel == 8 ? 19 : 20;
    *tex0Out = GS_SET_TEX0(image->basePointer, image->bufferWidthPixels >> 6, pixelFormat, image->textureWidthExponent,
                           image->textureHeightExponent, 1, 0, palette->basePointer, 0, 0, 0, 1);
    if (outWidth != 0) {
        *outWidth = image->width;
    }
    if (outHeight != 0) {
        *outHeight = image->height;
    }
}

/* The flare owner of an effect (16 bytes): its time, its row table and the head indices of the four flares it started.
 */
typedef struct SdvFlareOwner {
    float time;           /* +0x00 */
    short *rows;          /* +0x04: {frame, index} rows of four bytes */
    signed char position; /* +0x08 */
    unsigned char unmodeled_09[3];
    signed char headIds[4]; /* +0x0C: head of each flare started, -1 for none */
} SdvFlareOwner;

typedef struct SdvFlareEffect {
    unsigned char unmodeled_00[0x08];
    short entryId; /* +0x08 */
} SdvFlareEffect;

extern float x3_sefKeyframeStepBlock[];
extern SdvFlareEffect *x3_sefCurrentEffectRecord;
extern unsigned char x3_MMathUnitMatrix[];
void *x3_scGetImmAdrImmIdx2(int scriptBase, short *immediateTable, int immediateIndex);
void x3_sefGetSourceMatrix(void *packet, short kindValue);
void x3_MMathLerpKeyPoint(Vector4 *outPoint, const Vector4 *start, const Vector4 *next, float parameter);

/* Per-frame update of one flare owner. When its next row is due, claims a flare head and image records for the row's
   parts and installs the keys; then advances every flare head of the owner along its keys. */
void x3_sdvFlareUpdateOwner(SdvFlareOwner *owner, int scriptBase, int elapsed) {
    SdvFlareHead *head;
    SdvFlareKey *keyTable;
    SdvFlareKey *key;
    SdvFlarePart *rowParts;
    SdvFlarePart *imagePart;
    SdvFlareImage *image;
    int flareIndex;
    short *row;
    float progress;
    int headIndex;
    int imageRecordIndex;
    int imageCount;

    if (owner->rows == 0) {
        return;
    }
    if (owner->position < 4) {
        row = owner->rows + owner->position * 2;
        if (elapsed >= row[0] && row[0] < 0x1000) {
            float unitW = 1.0f;
            do {
                keyTable = x3_scGetImmAdrImmIdx2(scriptBase, row, 1);
                if (keyTable != 0) {
                    headIndex = x3_sdvFlareAllocHead();
                    head = (headIndex < 16U && x3_gSdvFlareTable->headFlags[headIndex] == 1)
                               ? &x3_gSdvFlareTable->heads[headIndex]
                               : 0;
                    if (head != 0) {
                        rowParts = x3_scGetImmAdrImmIdx2(scriptBase, (short *)((unsigned char *)keyTable - 10), 0);
                        if (rowParts != 0) {
                            imageCount = 0;
                            if (rowParts->kind < 0x1000) {
                                imagePart = rowParts;
                                while (imageCount < 16 && imagePart->kind < 0x1000) {
                                    int entryId;

                                    imageRecordIndex = x3_sdvFlareAllocImage();
                                    image = (imageRecordIndex < 64U &&
                                             x3_gSdvFlareTable->imageRecordFlags[imageRecordIndex] == 1)
                                                ? &x3_gSdvFlareTable->imageRecords[imageRecordIndex]
                                                : 0;
                                    if (image == 0) {
                                        break;
                                    }
                                    entryId = x3_sefCurrentEffectRecord->entryId;
                                    image->kind = imagePart->kind;
                                    image->blend = imagePart->blend;
                                    image->weight = imagePart->weight;
                                    x3_sdvFlareEncodeImagePair(&image->tex0, &image->width, &image->height, entryId,
                                                            imagePart->image0, imagePart->palette0);
                                    x3_sdvFlareEncodeImagePair(&image->clutTex0, 0, 0, entryId, imagePart->image1,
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
                            head->keyFlags.lowByte = 0;
                            /* Key flags: bit 0 = flagA != 0, bit 1 = flagB != 0, bit 2 = flagC == 0x2000.
                               kept apart: each bit is its own block, the block order decides the emitted code. */
                            {
                                {
                                    unsigned long long flagA = 0ULL;
                                    if (SDV_FLARE_KEY_FIELD(keyTable, SDV_FLARE_KEY_FLAG_A) != 0) {
                                        flagA = 1ULL;
                                    }
                                    head->keyFlags.word = (head->keyFlags.word & ~1) | flagA;
                                }
                                {
                                    unsigned long long flagB = 1ULL;
                                    if (SDV_FLARE_KEY_FIELD(keyTable, SDV_FLARE_KEY_FLAG_B) == 0) {
                                        flagB = 0ULL;
                                    }
                                    head->keyFlags.word = (head->keyFlags.word & ~2ULL) | (flagB << 1);
                                }
                                {
                                    unsigned long long flagC = 1ULL;
                                    if (SDV_FLARE_KEY_FIELD(keyTable, SDV_FLARE_KEY_FLAG_C) != 0x2000) {
                                        flagC = 0ULL;
                                    }
                                    head->keyFlags.word = (head->keyFlags.word & ~4ULL) | (flagC << 2);
                                }
                            }
                            head->previousScale = unitW;
                            if (SDV_FLARE_KEY_FIELD(keyTable, SDV_FLARE_KEY_KIND_VALUE) != 0) {
                                x3_sefGetSourceMatrix(head, SDV_FLARE_KEY_FIELD(keyTable, SDV_FLARE_KEY_KIND_VALUE));
                            } else {
                                Vu0CopyUnitMatrix(head, &x3_MMathUnitMatrix);
                            }
                            owner->headIds[owner->position] = headIndex;
                        } else {
                            x3_sdvFlareHeadRelease(headIndex);
                            owner->headIds[owner->position] = -1;
                        }
                    }
                }
                owner->position++;
                row = owner->rows + owner->position * 2;
            } while (elapsed >= row[0] && row[0] < 0x1000);
        }
    }

    owner->time += (float)(int)x3_sefKeyframeStepBlock[1];

    for (flareIndex = 0; flareIndex < 4; flareIndex++) {
        SdvFlareHead *ownedHead = 0;
        int headId = owner->headIds[flareIndex];
        if (headId >= 0 && headId < 16 && x3_gSdvFlareTable->headFlags[headId] == 1) {
            ownedHead = &x3_gSdvFlareTable->heads[headId];
        }
        if (ownedHead != 0) {
            if (ownedHead->keyIndex >= 0) {
                ownedHead->time = ownedHead->time + (int)x3_sefKeyframeStepBlock[1];
                key = ownedHead->keys + ownedHead->keyIndex;
                ownedHead->tag = key->tag;
                if ((short)ownedHead->time > (int)key[1].time) {
                    if (key[2].time >= 0x1000) {
                        if ((ownedHead->keyFlags.word & 4) != 0) {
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
                progress = (float)((short)ownedHead->time - key->time) / (float)(key[1].time - key->time);
                x3_MMathLerpKeyPoint(&ownedHead->position, &key->start, &key[1].start, progress);
                x3_MMathLerpKeyPoint(&ownedHead->heading, &key->end, &key[1].end, progress);
                ownedHead->heading.w = ((key[1].end.w - key->end.w) * progress) + key->end.w;
                ownedHead->previousScale = ((key[1].start.w - key->start.w) * progress) + key->start.w;
            }
            if ((ownedHead->keyFlags.word & 1) == 1) {
                x3_sefGetSourceMatrix(ownedHead, SDV_FLARE_KEY_FIELD(ownedHead->keys, SDV_FLARE_KEY_KIND_VALUE));
            }
        }
    }
}

SdvFlareTable x3_gSdvFlareTable[1];
