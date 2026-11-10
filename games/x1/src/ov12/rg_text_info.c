/*
 * OV12 original TU 37: 0x00a22668..0x00a22a78 (2 functions)
 */
#include "common.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_error.h"
#include "ov12/rg_read_text.h"
#include "ov12/rg_text_info.h"

/* Buffer size for one keyword or string token. */
#define RG_TEXT_INFO_TOKEN_MAX 128

const char x1_textInfoAssertParaListNotNil[24] = "pParaList != NIL";
const char x1_textInfoSourcePath[24] = "../rg_text_info.euc.c";
const char x1_textInfoAssertNameNotNil[16] = "pszName != NIL";
const char x1_textInfoAssertReadTextNotNil[24] = "pReadText != NIL";
const char x1_textInfoAssertStringNotNil[16] = "pStr != NIL";
const char x1_textInfoUnknownKeyWordFormat[24] = "unknown key word '%s'";
const char x1_textInfoEndMarkerString[8] = ".";
const char x1_textInfoUnknownParameterTypeFormat[40] = "unknown parameter type %d";

/* Returns the entry named pszName, or 0 when no entry before the end marker matches. */
struct RgTextInfoEntry *x1__FindEntry(struct RgTextInfoEntry *pParaList, const char *pszName) {
    struct RgTextInfoEntry *pEntry;

    if (pParaList == 0) {
        x1_assert_prog(x1_textInfoAssertParaListNotNil, x1_textInfoSourcePath, 22);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_textInfoAssertNameNotNil, x1_textInfoSourcePath, 23);
    }
    for (pEntry = pParaList; pEntry->type != RG_TEXT_INFO_END; pEntry++) {
        if (strcmp(pEntry->pszName, pszName) == 0) {
            return pEntry;
        }
    }
    return 0;
}

/* Reads keyword and value pairs until the end of the text, storing each value through its entry. */
void x1_RgTextInfoRead(struct RgReadText *pReadText, struct RgTextInfoEntry *pParaList, char *pData) {
    char pszName[RG_TEXT_INFO_TOKEN_MAX];
    char pszString[RG_TEXT_INFO_TOKEN_MAX];
    struct RgTextInfoEntry *pEntry;
    unsigned int type;
    unsigned int value_index;
    unsigned int offset_count;
    unsigned int address_count;
    int integer;
    float real;
    float *offset_elements;
    float *address_elements;

    if (pReadText == 0) {
        x1_assert_prog(x1_textInfoAssertReadTextNotNil, x1_textInfoSourcePath, 41);
    }
    if (pParaList == 0) {
        x1_assert_prog(x1_textInfoAssertParaListNotNil, x1_textInfoSourcePath, 42);
    }
    if (pData == 0) {
        x1_assert_prog(x1_textInfoAssertStringNotNil, x1_textInfoSourcePath, 43);
    }

    while (x1_RgReadTextIsEOF(pReadText) == 0) {
        x1_RgReadTextGetString(pReadText, pszName);
        pEntry = x1__FindEntry(pParaList, pszName);
        if (pEntry == 0) {
            x1_RgError(x1_textInfoUnknownKeyWordFormat, x1_textInfoSourcePath, 53, pszName);
        }
        type = pEntry->type;
        /* The entry type selects how the value is read and where it is stored. */
        switch (type) {
        case RG_TEXT_INFO_INT_OFFSET:
            integer = x1_RgReadTextGetInt(pReadText);
            /* Each descriptor supplies an offset into its caller's data layout. */
            *(int *)(pData + (unsigned int)pEntry->destination) = integer;
            break;
        case RG_TEXT_INFO_INT_ADDRESS:
            integer = x1_RgReadTextGetInt(pReadText);
            *(int *)pEntry->destination = integer;
            break;
        case RG_TEXT_INFO_FLOAT_OFFSET:
            real = x1_RgReadTextGetFloat(pReadText);
            *(float *)(pData + (unsigned int)pEntry->destination) = real;
            break;
        case RG_TEXT_INFO_FLOAT_ADDRESS:
            real = x1_RgReadTextGetFloat(pReadText);
            *(float *)pEntry->destination = real;
            break;
        case RG_TEXT_INFO_STRING_OFFSET:
            x1_RgReadTextGetString(pReadText, pData + (unsigned int)pEntry->destination);
            break;
        case RG_TEXT_INFO_STRING_ADDRESS: x1_RgReadTextGetString(pReadText, (char *)pEntry->destination); break;
        case RG_TEXT_INFO_BOOL_OFFSET:
            integer = x1_RgReadTextGetBool(pReadText);
            *(int *)(pData + (unsigned int)pEntry->destination) = integer;
            break;
        case RG_TEXT_INFO_BOOL_ADDRESS:
            integer = x1_RgReadTextGetBool(pReadText);
            *(int *)pEntry->destination = integer;
            break;
        case RG_TEXT_INFO_FLOAT_ARRAY_OFFSET:
            if ((unsigned int)pEntry->auxiliary != 0) {
                value_index = 0;
                do {
                    real = x1_RgReadTextGetFloat(pReadText);
                    offset_elements = (float *)(pData + (unsigned int)pEntry->destination);
                    offset_count = (unsigned int)pEntry->auxiliary;
                    offset_elements[value_index] = real;
                    value_index++;
                } while (value_index < offset_count);
            }
            break;
        case RG_TEXT_INFO_FLOAT_ARRAY_ADDRESS:
            if ((unsigned int)pEntry->auxiliary != 0) {
                value_index = 0;
                do {
                    real = x1_RgReadTextGetFloat(pReadText);
                    address_elements = (float *)pEntry->destination;
                    address_count = (unsigned int)pEntry->auxiliary;
                    address_elements[value_index] = real;
                    value_index++;
                } while (value_index < address_count);
            }
            break;
        /* Callbacks receive each string token up to the end marker "." */
        case RG_TEXT_INFO_CALLBACK_OFFSET:
            value_index = 0;
            x1_RgReadTextGetString(pReadText, pszString);
            while (strcmp(pszString, x1_textInfoEndMarkerString) != 0) {
                if (pEntry->auxiliary != 0) {
                    ((RgTextInfoParse)pEntry->auxiliary)(pData + (unsigned int)pEntry->destination, pszString,
                                                         value_index);
                }
                if (x1_RgReadTextIsEOF(pReadText) != 0) {
                    break;
                }
                x1_RgReadTextGetString(pReadText, pszString);
                value_index++;
            }
            break;
        case RG_TEXT_INFO_CALLBACK_ADDRESS:
            value_index = 0;
            x1_RgReadTextGetString(pReadText, pszString);
            while (strcmp(pszString, x1_textInfoEndMarkerString) != 0) {
                if (pEntry->auxiliary != 0) {
                    ((RgTextInfoParse)pEntry->auxiliary)(pEntry->destination, pszString, value_index);
                }
                if (x1_RgReadTextIsEOF(pReadText) != 0) {
                    break;
                }
                x1_RgReadTextGetString(pReadText, pszString);
                value_index++;
            }
            break;
        default: x1_RgError(x1_textInfoUnknownParameterTypeFormat, x1_textInfoSourcePath, 119, type); break;
        }
    }
}
