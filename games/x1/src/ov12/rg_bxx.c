/*
 * OV12 original TU 73: 0x00a3ea10..0x00a3f230 (15 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_bxx.h"
#include "ov12/rg_error.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_linkdata.h"

/* Size of one picture record (sizeof(RgBxxPic)). */
#define RG_BXX_PIC_SIZE 0x60
#define RG_BXX_LINK_DATA_COUNT 2
/* Archives that are loaded at the same time. */
#define RG_BXX_OWNER_MAX 64

/* The table of owners RgBxxPic.ownerSlot refers to (slot 1 is entry 0). */
static RgBxx *s_apOwner[RG_BXX_OWNER_MAX];

static RgBxxHeader *_GetHeader(RgBxx *pBxx);
static RgBxxPic *_GetPicTop(RgBxx *pBxx);
static int _FindPicByName(RgBxx *pBxx, const char *pszName);

extern const char x1_bxxAssertBxxNotNil[];
extern const char x1_bxxSourcePath[];
extern const char x1_bxxInvalidLinkMemoryFormat[];
extern const char x1_bxxInvalidLoadMemoryFormat[];
extern const char x1_bxxNameParameterName[];
extern const char x1_bxxDataDirectory[];
extern const char x1_bxxAssertDataNotNil[];
extern const char x1_bxxAssertLoadNil[];
extern const char x1_bxxDataFormatErrorFormat[];
typedef struct RgBxxMessageBlock {
    char linkRequired[24];
    char pictureSize[24];
    char headerSize[28];
    char empty[4];
} RgBxxMessageBlock;
extern const RgBxxMessageBlock x1_bxxAssertMessageBlock;
extern const char x1_bxxTextureIdErrorFormat[];
extern const char x1_bxxAssertNameNotNil[];
extern const char x1_bxxUnknownTextureNameFormat[];

#define RG_BXX_NOT_NULL x1_bxxAssertBxxNotNil
#define RG_BXX_SOURCE_FILE x1_bxxSourcePath
#define RG_BXX_INVALID_LINK_MEMORY x1_bxxInvalidLinkMemoryFormat
#define RG_BXX_INVALID_LOAD_MEMORY x1_bxxInvalidLoadMemoryFormat
#define RG_BXX_NAME_PARAMETER x1_bxxNameParameterName
#define RG_BXX_DATA_ROOT x1_bxxDataDirectory
#define RG_BXX_DATA_REQUIRED x1_bxxAssertDataNotNil
#define RG_BXX_LOAD_REQUIRED x1_bxxAssertLoadNil
#define RG_BXX_DATA_FORMAT_ERROR x1_bxxDataFormatErrorFormat
#define RG_BXX_LINK_REQUIRED x1_bxxAssertMessageBlock.linkRequired
#define RG_BXX_TEXTURE_COUNT_ERROR x1_bxxTextureIdErrorFormat
#define RG_BXX_NAME_REQUIRED x1_bxxAssertNameNotNil
#define RG_BXX_UNKNOWN_TEXTURE x1_bxxUnknownTextureNameFormat

static void _InitBxx(RgBxx *pBxx, const char *pszName, int nMode) {
    if (pBxx == 0) {
        x1_assert_prog(RG_BXX_NOT_NULL, RG_BXX_SOURCE_FILE, 34);
    }
    pBxx->m_pLink = 0;
    pBxx->m_pLoad = 0;
    strcpy(pBxx->m_szName, pszName);
    pBxx->m_nMode = nMode;
}

/* Frees the link and load data of a bxx, reporting memory the heap no longer holds. */
static void _DestructBxx(RgBxx *pBxx, const char *pszFile, int nLine) {
    RgHeap *heap;

    if (pBxx == 0) {
        x1_assert_prog(RG_BXX_NOT_NULL, RG_BXX_SOURCE_FILE, 43);
    }
    heap = x1_InstanceOfRgHeap();
    if (x1_RgHeapIsInvalidMemory(heap, pBxx->m_pLink)) {
        x1_RgError(RG_BXX_INVALID_LINK_MEMORY, RG_BXX_SOURCE_FILE, 46, pszFile, nLine, pBxx->m_szName, pBxx->m_nMode);
    }
    heap = x1_InstanceOfRgHeap();
    if (x1_RgHeapIsInvalidMemory(heap, pBxx->m_pLoad)) {
        x1_RgError(RG_BXX_INVALID_LOAD_MEMORY, RG_BXX_SOURCE_FILE, 49, pszFile, nLine, pBxx->m_szName, pBxx->m_nMode);
    }
    if (pBxx->m_pLink != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pBxx->m_pLink, RG_BXX_SOURCE_FILE, 53);
    }
    {
        unsigned int slot;

        for (slot = 0; slot < RG_BXX_OWNER_MAX; slot++) {
            if (s_apOwner[slot] == pBxx) {
                s_apOwner[slot] = 0;
            }
        }
    }
    if (pBxx->m_pLoad != 0) {
        x1_DisposeRgFileSysData_sub(pBxx->m_pLoad, RG_BXX_SOURCE_FILE, 55);
    }
}

/* Allocates a bxx, stores its name and mode, and returns it. */
RgBxx *x1_CreateRgBxx_sub(const char *pszName, int nMode) {
    RgHeap *heap;
    RgBxx *pBxx;

    heap = x1_InstanceOfRgHeap();
    pBxx = x1_RgHeapAlloc(heap, sizeof(RgBxx), RG_BXX_SOURCE_FILE, 62);
    _InitBxx(pBxx, pszName, nMode);
    return pBxx;
}

/*
 * Creates a bxx named pszArchiveName and attaches the data of the file pszName to it.
 */
RgBxx *x1_LoadRgBxx_sub(const char *pszName, const char *pszArchiveName, int nMode) {
    struct RgFileSysData *pFile;
    RgBxx *pBxx;

    pBxx = x1_CreateRgBxx_sub(pszArchiveName, nMode);
    if (pszName == 0) {
        x1_assert_prog(RG_BXX_NAME_PARAMETER, RG_BXX_SOURCE_FILE, 71);
    }
    pFile = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), pszName, RG_BXX_DATA_ROOT);
    if (pFile == 0) {
        x1_assert_prog(RG_BXX_DATA_REQUIRED, RG_BXX_SOURCE_FILE, 73);
    }
    x1_RgBxxSetData(pBxx, pFile->data);
    pBxx->m_pLoad = pFile;
    return pBxx;
}

/* Frees a bxx together with its data. */
void x1_DisposeRgBxx_sub(RgBxx *pBxx, const char *pszFile, int nLine) {
    if (pBxx == 0) {
        x1_assert_prog(RG_BXX_NOT_NULL, RG_BXX_SOURCE_FILE, 81);
    }
    _DestructBxx(pBxx, pszFile, nLine);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pBxx, RG_BXX_SOURCE_FILE, 83);
}

/*
 * Replaces the link data of a bxx with pData and sets the owner of each picture record.
 */
void x1_RgBxxSetData(RgBxx *pBxx, void *pData) {
    RgHeap *heap;
    RgLinkData *pLink;
    RgBxxPic *pic;
    unsigned int count;
    unsigned int picIndex;
    unsigned int ownerSlot;

    if (pBxx == 0) {
        x1_assert_prog(RG_BXX_NOT_NULL, RG_BXX_SOURCE_FILE, 93);
    }
    if (pBxx->m_pLoad != 0) {
        x1_assert_prog(RG_BXX_LOAD_REQUIRED, RG_BXX_SOURCE_FILE, 94);
    }
    if (pBxx->m_pLink != 0) {
        heap = x1_InstanceOfRgHeap();
        x1_RgHeapFree(heap, pBxx->m_pLink, RG_BXX_SOURCE_FILE, 96);
        pBxx->m_pLink = 0;
    }
    if (pData != 0) {
        heap = x1_InstanceOfRgHeap();
        pLink = x1_RgHeapAlloc(heap, sizeof(RgLinkData), RG_BXX_SOURCE_FILE, 100);
        pBxx->m_pLink = pLink;
        x1_InitRgLinkData(pLink, pData);
        if (x1_RgLinkDataNumOfData(pBxx->m_pLink) != RG_BXX_LINK_DATA_COUNT) {
            x1_RgError(RG_BXX_DATA_FORMAT_ERROR, RG_BXX_SOURCE_FILE, 103, x1_RgLinkDataNumOfData(pBxx->m_pLink));
        }
        count = x1_RgBxxGetTexNum(pBxx);
        pic = _GetPicTop(pBxx);
        picIndex = 0;
        {
            unsigned int slot;

            /* The archive's slot in the table of owners: the one it has, else the first free. */
            ownerSlot = RG_BXX_OWNER_MAX;
            for (slot = 0; slot < RG_BXX_OWNER_MAX; slot++) {
                if (s_apOwner[slot] == pBxx) {
                    ownerSlot = slot;
                    break;
                }
                if (s_apOwner[slot] == 0 && ownerSlot == RG_BXX_OWNER_MAX) {
                    ownerSlot = slot;
                }
            }
            if (ownerSlot == RG_BXX_OWNER_MAX) {
                x1_RgError(RG_BXX_DATA_FORMAT_ERROR, RG_BXX_SOURCE_FILE, 103, 0);
                ownerSlot = 0;
            }
            s_apOwner[ownerSlot] = pBxx;
        }
        if (count != 0) {
            do {
                picIndex++;
                pic->ownerSlot = ownerSlot + 1;
                pic++;
            } while (picIndex < count);
        }
    }
}

/* Returns the header stored at index 0 of the link data. */
static RgBxxHeader *_GetHeader(RgBxx *pBxx) {
    if (pBxx == 0) {
        x1_assert_prog(RG_BXX_NOT_NULL, RG_BXX_SOURCE_FILE, 124);
    }
    if (pBxx->m_pLink == 0) {
        x1_assert_prog(RG_BXX_LINK_REQUIRED, RG_BXX_SOURCE_FILE, 125);
    }
    return x1_RgLinkDataGetIndex(pBxx->m_pLink, 0);
}

/* Returns the first picture record, which follows the header. */
static RgBxxPic *_GetPicTop(RgBxx *pBxx) {
    RgBxxHeader *header;

    if (pBxx == 0) {
        x1_assert_prog(RG_BXX_NOT_NULL, RG_BXX_SOURCE_FILE, 132);
    }
    if (pBxx->m_pLink == 0) {
        x1_assert_prog(RG_BXX_LINK_REQUIRED, RG_BXX_SOURCE_FILE, 133);
    }
    header = _GetHeader(pBxx);
    return (RgBxxPic *)(header + 1);
}

/* The archive a picture record belongs to, or 0 for a record that no archive loaded. */
RgBxx *x1_RgBxxPicOwner(RgBxxPic *pic) {
    unsigned int slot = pic->ownerSlot;

    if (slot == 0 || slot > RG_BXX_OWNER_MAX) {
        return 0;
    }
    return s_apOwner[slot - 1];
}

RgBxxHeader *x1_RgBxxGetHeader(RgBxx *pBxx) {
    return _GetHeader(pBxx);
}

int x1_RgBxxGetTexNum(RgBxx *pBxx) {
    return _GetHeader(pBxx)->numTex;
}

/* Returns the picture record at index id; reports an error when id is out of range. */
RgBxxPic *x1_RgBxxGetPicID(RgBxx *pBxx, unsigned int id) {
    RgBxxHeader *header;
    RgBxxPic *picTop;
    unsigned int count;

    header = _GetHeader(pBxx);
    picTop = _GetPicTop(pBxx);
    count = header->numTex;
    if (id >= count) {
        x1_RgError(RG_BXX_TEXTURE_COUNT_ERROR, RG_BXX_SOURCE_FILE, 162, id, count);
    }
    return &picTop[id];
}

/* Returns the index of the first picture whose name begins with pszName, or -1. */
static int _FindPicByName(RgBxx *pBxx, const char *pszName) {
    RgBxxHeader *header;
    RgBxxPic *picTop;
    unsigned int nameLength;
    unsigned int picIndex;

    header = _GetHeader(pBxx);
    picTop = _GetPicTop(pBxx);
    if (pszName == 0) {
        x1_assert_prog(RG_BXX_NAME_REQUIRED, RG_BXX_SOURCE_FILE, 175);
    }
    nameLength = strlen(pszName);
    picIndex = 0;
    if (header->numTex != 0) {
        do {
            if (strncmp(pszName, picTop[picIndex].name, nameLength) == 0) {
                return picIndex;
            }
            picIndex++;
        } while (picIndex < (unsigned int)header->numTex);
    }
    return -1;
}

/* Returns the index of the named picture; reports an error when no picture has that name. */
int x1_RgBxxGetFindPic(RgBxx *pBxx, const char *pszName) {
    int index;

    index = _FindPicByName(pBxx, pszName);
    if (index < 0) {
        x1_RgError(RG_BXX_UNKNOWN_TEXTURE, RG_BXX_SOURCE_FILE, 192, pszName);
    }
    return index;
}

/* Returns the named picture record, or 0 when no picture has that name. */
RgBxxPic *x1_RgBxxGetPic(RgBxx *pBxx, const char *pszName) {
    RgBxxPic *picTop;
    int index;

    picTop = _GetPicTop(pBxx);
    index = _FindPicByName(pBxx, pszName);
    if (index < 0) {
        return 0;
    }
    return &picTop[index];
}

/* Returns link data entry 1 of the bxx. */
void *x1_RgBxxGetXtx(RgBxx *pBxx) {
    if (pBxx == 0) {
        x1_assert_prog(RG_BXX_NOT_NULL, RG_BXX_SOURCE_FILE, 212);
    }
    if (pBxx->m_pLink == 0) {
        x1_assert_prog(RG_BXX_LINK_REQUIRED, RG_BXX_SOURCE_FILE, 213);
    }
    return x1_RgLinkDataGetIndex(pBxx->m_pLink, 1);
}

const char x1_bxxAssertBxxNotNil[16] = "pBxx != NIL";
const char x1_bxxSourcePath[16] = "../rg_bxx.euc.c";
const char x1_bxxInvalidLinkMemoryFormat[48] = "invalid memory (link) %s %d\n(created %s %d)";
const char x1_bxxInvalidLoadMemoryFormat[48] = "invalid memory (load) %s %d\n(created %s %d)";
const char x1_bxxNameParameterName[8] = "pszName";
const char x1_bxxDataDirectory[16] = "data\\nisimori\\";
const char x1_bxxAssertDataNotNil[16] = "pData != NIL";
const char x1_bxxAssertLoadNil[24] = "pBxx->m_pLoad == NIL";
const char x1_bxxDataFormatErrorFormat[40] = "bxx data format error (link num %d)";
const RgBxxMessageBlock x1_bxxAssertMessageBlock = {"pBxx->m_pLink != NIL", "sizeof(RgBxxPic) == 96",
                                                 "sizeof(RgBxxHeader) == 48", ""};
const char x1_bxxTextureIdErrorFormat[40] = "texture ID error (id=%d count=%d)";
const char x1_bxxAssertNameNotNil[16] = "pszName != NIL";
const char x1_bxxUnknownTextureNameFormat[24] = "unknown texture name %s";
