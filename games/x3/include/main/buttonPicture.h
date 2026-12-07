/* header_harvest: hand-maintained (its types and prototypes are written by hand; the harvest would drop them). */
#ifndef INCLUDE_MAIN_BUTTONPICTURE_H
#define INCLUDE_MAIN_BUTTONPICTURE_H

typedef int s32;

typedef signed char s8;

typedef struct {
    unsigned char bytes[8];
} TextTagOffset;

/* One button picture entry (a button name in the text replaced by a picture), 0x20 bytes, in the table at
 * gButtonPictureTable (20 entries). */
struct TextTag {
    s32 key;    /* +0x00: the text step the picture belongs to, 0 when the entry is free */
    s8 tagKind; /* +0x04: the button number */
    unsigned char unk_05[0x3];
    s32 frames; /* +0x08: position of the tag in the text, not a frame count */
    unsigned char unk_0C[0x4];
    TextTagOffset placementOffset; /* +0x10: x and y as a fraction of the window width and height */
    unsigned char unk_18[0x8];
};

#endif /* INCLUDE_MAIN_BUTTONPICTURE_H */
