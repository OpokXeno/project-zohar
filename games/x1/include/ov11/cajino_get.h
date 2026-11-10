#ifndef INCLUDE_OV11_CAJINO_GET_H
#define INCLUDE_OV11_CAJINO_GET_H

/* One eight-byte viewer text record: the sample's title and info strings.
 * Both fields are pointers into .rodata; text[0] is the title, text[1] the info. */
struct x1_ViewerText {
    char *text[2];
};

/* Functions and data used by other translation units. */
extern struct x1_ViewerText x1_ViewerText[30]; /* 30 records (0xF0 bytes) at ov11:0x00a0ba20. */
const char *x1_Cajino_GetTitle(int index);
const char *x1_Cajino_GetInfo(int index);

#endif /* INCLUDE_OV11_CAJINO_GET_H */
