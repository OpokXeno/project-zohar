#ifndef INCLUDE_OV12_RG_TEXT_INFO_H
#define INCLUDE_OV12_RG_TEXT_INFO_H

#include <stddef.h>

/* What RgTextInfoRead does with the value read for a keyword: stored at an
 * offset into the caller's data block, or through an address in the table. */
enum {
    RG_TEXT_INFO_INT_OFFSET,
    RG_TEXT_INFO_FLOAT_OFFSET,
    RG_TEXT_INFO_STRING_OFFSET,
    RG_TEXT_INFO_BOOL_OFFSET,
    RG_TEXT_INFO_FLOAT_ARRAY_OFFSET,
    RG_TEXT_INFO_CALLBACK_OFFSET,
    RG_TEXT_INFO_INT_ADDRESS,
    RG_TEXT_INFO_FLOAT_ADDRESS,
    RG_TEXT_INFO_STRING_ADDRESS,
    RG_TEXT_INFO_BOOL_ADDRESS,
    RG_TEXT_INFO_FLOAT_ARRAY_ADDRESS,
    RG_TEXT_INFO_CALLBACK_ADDRESS,
    RG_TEXT_INFO_END
};

/* Called with each value of a callback keyword. */
typedef void (*RgTextInfoParse)(void *destination, char *pszString, int index);

/*
 * One keyword of a table. The destination is the offset of the field in the caller's data
 * block for the *_OFFSET types and the address of the value for the *_ADDRESS types. The
 * second member is the element count of a float array or the callback of a callback type.
 * The offset and count views share their storage with the pointer views.
 */
struct RgTextInfoEntry {
    unsigned int type;
    const char *pszName;
    union {
        void *destination;
        size_t offset;
    };
    union {
        void *auxiliary;
        size_t count;
        RgTextInfoParse parse;
    };
};

/* Functions and data used by other translation units. */
struct RgReadText;
extern void x1_RgTextInfoRead(struct RgReadText *pReadText, struct RgTextInfoEntry *pParaList, char *pData);

#endif
