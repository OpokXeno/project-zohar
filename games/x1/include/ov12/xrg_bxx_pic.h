#ifndef INCLUDE_OV12_XRG_BXX_PIC_H
#define INCLUDE_OV12_XRG_BXX_PIC_H

struct RgBxxPic;
struct ZrImage;

/* Functions and data used by other translation units. */
/* The image of the rectangle of the picture, whose own corner is the picture's (x, y) in the
 * archive's texture. Null when the picture has no image (no twin in the render pack). */
struct ZrImage *x1_XrgBxxPicImage(struct RgBxxPic *texture);
/* Frees the images of every archive. */
void x1_XrgBxxPicturesRelease(void);

#endif /* INCLUDE_OV12_XRG_BXX_PIC_H */
