/*
 * OV12 original TU 64: 0x00a32c48..0x00a33bf8 (11 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_bg_builder.h"
#include "ov12/rg_bgobj.h"
#include "ov12/rg_dispmodel.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_geom_group.h"
#include "ov12/rg_geom_tray.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_simple_db.h"
#include "ov12/xrg_rand_int.h"
#include "ov12/rg_light.h"
#include "ov12/rg_read_text.h"
#include "ov12/rg_error.h"
#include "ov12/xrg_v_log.h"

/* The builder's layout: CreateRgBgBuilder allocates sizeof(RgBgBuilder), 0x90
 * bytes. */
struct RgBgBuilder {
    RgGeomGroup *group;              /* +0x00 */
    RgFileSysData *loadData;         /* +0x04: the loaded BG data file */
    unsigned char unmodeled_08[8];   /* +0x08 */
    RgLight light;                   /* +0x10 */
    RgSimpleDB *database;            /* +0x80: collision boxes by name */
    unsigned char unmodeled_84[0xc]; /* +0x84 */
};

/*
 * A collision-box entry _EntryColi allocates (RgHeapAlloc size 0x14) and
 * registers by name into a RgSimpleDB. halfWidth/halfHeight are half of the
 * width/height arguments; value1/value2 are the box's x/z position for the
 * "posbox" keyword.
 */
typedef struct RgColiEntry {
    int kind;         /* +0x00: RG_COLI_KIND_* */
    float halfWidth;  /* +0x04 */
    float halfHeight; /* +0x08 */
    float value1;     /* +0x0C */
    float value2;     /* +0x10 */
} RgColiEntry;

/* The geometry a collision box creates: "tray" gives a tray, "box" and
 * "posbox" a pillar. */
#define RG_COLI_KIND_TRAY 0
#define RG_COLI_KIND_PILLAR 1

/* Capacity and entry size of the collision-box database. */
#define RG_BG_BUILDER_DB_CAPACITY 0x40
#define RG_BG_BUILDER_DB_ENTRY_SIZE 0x40

/* Size of the text-token buffers of the parser. */
#define RG_BG_BUILDER_TOKEN_SIZE 0x100

/* Directional lights the "light0".."light2" keywords set. */
#define RG_BG_BUILDER_LIGHT_COUNT 3

/* Distance of one "grid" or "rand" cell. */
#define RG_BG_BUILDER_GRID_SCALE 10.0f

/* Hardness used when a keyword's "*" suffix is empty. */
#define RG_BG_BUILDER_DEFAULT_HARDNESS 10

const char x1_bgBuilderAssertDbNotNil[16] = "pDB != NIL";
const char x1_bgBuilderSourcePath[24] = "../rg_bg_builder.euc.c";
const char x1_bgBuilderAssertNameNotNil[16] = "pszName != NIL";
const char x1_bgBuilderAssertDatNotNil[16] = "pDat != NIL";
const char x1_bgBuilderAlreadyEntriedFormat[24] = "already entried '%s'";
const char x1_bgBuilderAssertBuilderNotNil[16] = "pBuilder != NIL";
const char x1_bgBuilderAssertGroupNotNil[16] = "pGroup != NIL";
const char x1_bgBuilderKeywordFile[8] = "file";
const char x1_bgBuilderDuplicateFileFormat[32] = "duplicate specified 'file %s'";
const char x1_bgBuilderDataDirectory[16] = "data\\nisimori\\";
const char x1_bgBuilderCannotLoadFileFormat[32] = "cannot load BG data file '%s'\n";
const char x1_bgBuilderKeywordTray[8] = "tray";
const char x1_bgBuilderFileNotSpecifiedMessage[24] = "not specified 'file'";
const char x1_bgBuilderKeywordBox[8] = "box";
const char x1_bgBuilderKeywordPosBox[8] = "posbox";
const char x1_bgBuilderUnknownKeywordFormat[32] = "unknown BG keyword '%s'\n";
const char x1_bgBuilderAssertObjAndKeywordNotNil[40] = "pObj != NIL && pszKeyWord != NIL";
const char x1_bgBuilderAssertReaderNotNil[16] = "pReader != NIL";
const char x1_bgBuilderParagraphBg[8] = "BG";
const char x1_bgBuilderStageNotExistFormat[24] = "not exist BG '%s'\n";
const char x1_bgBuilderParagraphData[8] = "DATA";
const char x1_bgBuilderAssertFalse[8] = "False";
const char x1_bgBuilderOptionNoFog[8] = "nofog";
const char x1_bgBuilderOptionNoHide[8] = "nohide";
const char x1_bgBuilderOptionHitBody[8] = "hitbody";
const char x1_bgBuilderUnknownOptionFormat[24] = "unknown option '%s'";
const char x1_bgBuilderKeywordPut[8] = "put";
const char x1_bgBuilderKeywordPos[8] = "pos";
const char x1_bgBuilderKeywordGrid[8] = "grid";
const char x1_bgBuilderKeywordRand[8] = "rand";
const char x1_bgBuilderKeywordLight[8] = "light";
const char x1_bgBuilderUnknownLightCodeFormat[24] = "unknown light-code '%c'";
const char x1_bgBuilderKeywordAmbient[8] = "amb";
const char x1_bgBuilderKeywordFog[8] = "fog";
const char x1_bgBuilderKeywordFogColor[8] = "fogcol";
const char x1_bgBuilderUnknownKeyWordFormat[24] = "unknown key word '%s'";
const char x1_bgBuilderCompleteFormat[16] = "complete BG %s\n";
const char x1_bgBuilderAssertGetBufNotNil[16] = "pGetBuf != NIL";

static int _GetTailParameter(const char *pszStr, int cDelim, int nBase);

/*
 * Creates the tray or pillar geometry for the collision box named pszVariant
 * and adds it to pGroup, placed at the box's x/z position. Returns 0 when no
 * such box is registered.
 */
static RgGeom *_CreateColi(RgSimpleDB *pDB, const char *pszVariant, RgGeomGroup *pGroup) {
    RgColiEntry *pEntry;
    RgGeom *pGeom;
    RgMatrix local;
    int index;

    if (pDB == 0) {
        x1_assert_prog(x1_bgBuilderAssertDbNotNil, x1_bgBuilderSourcePath, 45);
    }
    if (pszVariant == 0) {
        x1_assert_prog(x1_bgBuilderAssertNameNotNil, x1_bgBuilderSourcePath, 46);
    }
    index = x1_RgSimpleDBFind(pDB, pszVariant);
    if (index < 0) {
        return 0;
    }
    pEntry = x1_RgSimpleDBGet(pDB, index);
    if (pEntry == 0) {
        x1_assert_prog(x1_bgBuilderAssertDatNotNil, x1_bgBuilderSourcePath, 55);
    }
    x1_XrgUnitMatrix(local);
    if (pEntry->kind == RG_COLI_KIND_PILLAR) {
        pGeom = x1_RgGeomGroupCreatePiller(pGroup, 0);
    } else {
        pGeom = x1_RgGeomGroupCreateTray(pGroup, 0);
    }
    x1_RgGeomTraySetSize(pGeom, pEntry->halfWidth, pEntry->halfHeight);
    local[12] = pEntry->value1;
    local[14] = pEntry->value2;
    x1_RgGeomTraySetLocal(pGeom, local);
    return pGeom;
}

/*
 * Allocates a collision-box entry with the given kind and size and registers
 * it under pszName. Returns 0 and reports an error when the name is taken.
 */
static RgColiEntry *_EntryColi(RgSimpleDB *pDB, const char *pszName, int kind, float width, float height, float value1,
                               float value2) {
    RgColiEntry *pEntry;

    pEntry = 0;
    if (pDB == 0) {
        x1_assert_prog(x1_bgBuilderAssertDbNotNil, x1_bgBuilderSourcePath, 0x4F);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_bgBuilderAssertNameNotNil, x1_bgBuilderSourcePath, 0x50);
    }
    if (x1_RgSimpleDBFind(pDB, pszName) < 0) {
        pEntry = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgColiEntry), x1_bgBuilderSourcePath, 0x55);
        pEntry->kind = kind;
        pEntry->halfWidth = width * 0.5f;
        pEntry->halfHeight = height * 0.5f;
        pEntry->value1 = value1;
        pEntry->value2 = value2;
        x1_RgSimpleDBEntry(pDB, pEntry, pszName);
    } else {
        x1_RgError(x1_bgBuilderAlreadyEntriedFormat, x1_bgBuilderSourcePath, 0x64, pszName);
    }
    return pEntry;
}

/* Allocates a builder that adds its objects to pGroup, with an empty collision-box database. */
RgBgBuilder *x1_CreateRgBgBuilder(RgGeomGroup *pGroup) {
    RgBgBuilder *pBuilder;

    pBuilder = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgBgBuilder), x1_bgBuilderSourcePath, 129);
    if (pBuilder == 0) {
        x1_assert_prog(x1_bgBuilderAssertBuilderNotNil, x1_bgBuilderSourcePath, 130);
    }
    if (pGroup == 0) {
        x1_assert_prog(x1_bgBuilderAssertGroupNotNil, x1_bgBuilderSourcePath, 131);
    }
    pBuilder->group = pGroup;
    pBuilder->loadData = 0;
    pBuilder->database = x1_CreateRgSimpleDB(RG_BG_BUILDER_DB_CAPACITY, RG_BG_BUILDER_DB_ENTRY_SIZE);
    x1_InitRgLight(&pBuilder->light);
    return pBuilder;
}

void x1_DisposeRgBgBuilder(RgBgBuilder *pBuilder) {
    if (pBuilder == 0) {
        x1_assert_prog(x1_bgBuilderAssertBuilderNotNil, x1_bgBuilderSourcePath, 146);
    }
    x1_DisposeRgSimpleDB(pBuilder->database);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pBuilder, x1_bgBuilderSourcePath, 148);
}

/*
 * Reads the DATA paragraph until EOF. The "file" keyword loads a data file,
 * and tray, box and posbox register collision boxes in pDB. Returns the
 * loaded data file.
 */
static RgFileSysData *_ReadBgData(RgReadText *pReader, RgSimpleDB *pDB) {
    char token[RG_BG_BUILDER_TOKEN_SIZE];
    RgFileSysData *pDataFile;
    float width;
    float height;
    float positionX;
    float positionZ;

    pDataFile = 0;
    while (x1_RgReadTextIsEOF(pReader) == 0) {
        x1_RgReadTextGetString(pReader, token);
        if (strcmp(token, x1_bgBuilderKeywordFile) == 0) {
            if (pDataFile != 0) {
                x1_RgError(x1_bgBuilderDuplicateFileFormat, x1_bgBuilderSourcePath, 168, token);
            }
            x1_RgReadTextGetString(pReader, token);
            pDataFile = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), token, x1_bgBuilderDataDirectory);
            if (pDataFile == 0) {
                x1_RgError(x1_bgBuilderCannotLoadFileFormat, x1_bgBuilderSourcePath, 174, token);
            }
        } else if (strcmp(token, x1_bgBuilderKeywordTray) == 0) {
            if (pDataFile == 0) {
                x1_RgError(x1_bgBuilderFileNotSpecifiedMessage, x1_bgBuilderSourcePath, 179);
            }
            width = x1_RgReadTextGetFloat(pReader);
            height = x1_RgReadTextGetFloat(pReader);
            x1_RgReadTextGetString(pReader, token);
            _EntryColi(pDB, token, RG_COLI_KIND_TRAY, width, height, 0.0f, 0.0f);
        } else if (strcmp(token, x1_bgBuilderKeywordBox) == 0) {
            if (pDataFile == 0) {
                x1_RgError(x1_bgBuilderFileNotSpecifiedMessage, x1_bgBuilderSourcePath, 188);
            }
            width = x1_RgReadTextGetFloat(pReader);
            height = x1_RgReadTextGetFloat(pReader);
            x1_RgReadTextGetString(pReader, token);
            _EntryColi(pDB, token, RG_COLI_KIND_PILLAR, width, height, 0.0f, 0.0f);
        } else if (strcmp(token, x1_bgBuilderKeywordPosBox) == 0) {
            positionX = x1_RgReadTextGetFloat(pReader);
            positionZ = x1_RgReadTextGetFloat(pReader);
            width = x1_RgReadTextGetFloat(pReader);
            height = x1_RgReadTextGetFloat(pReader);
            x1_RgReadTextGetString(pReader, token);
            _EntryColi(pDB, token, RG_COLI_KIND_PILLAR, width, height, positionX, positionZ);
        } else {
            x1_RgError(x1_bgBuilderUnknownKeywordFormat, x1_bgBuilderSourcePath, 204, token);
        }
    }
    return pDataFile;
}

/*
 * Creates a background object from the model named variant. Its collision
 * geometry, if the database has one, is moved by the x and z of offset.
 */
static RgBgObj *_NewBgObj(RgSimpleDB *pDB, RgFileSysData *pData, RgGeomGroup *pGroup, RgVector offset,
                          const char *variant) {
    RgDispModel *dispModel;
    RgGeom *geomTray;
    RgMatrix local;
    RgBgObj *pObj;

    dispModel = x1_CreateXrgDispModelImpl(pData->data, variant);
    x1_RgDispModelSetMode(dispModel, RG_DISP_MODEL_MODE_FOG);
    geomTray = _CreateColi(pDB, variant, pGroup);
    if (geomTray != 0) {
        x1_RgGeomTrayGetLocal(geomTray, local);
        local[12] += offset[0];
        local[14] += offset[2];
        x1_RgGeomTraySetLocal(geomTray, local);
    }
    pObj = x1_CreateRgBgObj(dispModel, geomTray);
    if (geomTray != 0) {
        x1_RgGeomSetParent(geomTray, pObj);
    }
    return pObj;
}

/*
 * Returns the integer after the first cDelim in pszStr, or nBase when nothing
 * follows the delimiter. Returns -1 when the delimiter is absent.
 */
static int _GetTailParameter(const char *pszStr, int cDelim, int nBase) {
    char delimiter;

    delimiter = cDelim;
    while (*pszStr != delimiter && *pszStr != '\0') {
        pszStr++;
    }
    if (*pszStr != delimiter) {
        return -1;
    }
    if (pszStr[1] != '\0') {
        return atoi(pszStr + 1);
    }
    return nBase;
}

static void _SetBgObjAttr(RgBgObj *pObj, const char *pszKeyWord) {
    if (pObj == 0 || pszKeyWord == 0) {
        x1_assert_prog(x1_bgBuilderAssertObjAndKeywordNotNil, x1_bgBuilderSourcePath, 382);
    }
    x1_RgBgObjSetHardness(pObj, (float)_GetTailParameter(pszKeyWord, '*', RG_BG_BUILDER_DEFAULT_HARDNESS));
}

/*
 * Builds the objects of stage pszStageName from its BG paragraph: loads the
 * stage's data file, then handles one keyword at a time until the reader
 * reaches EOF.
 */
void x1_RgBgBuilderBuildFromText(RgBgBuilder *pBuilder, RgReadText *pReader, const char *pszStageName) {
    char bgDataName[RG_BG_BUILDER_TOKEN_SIZE];
    RgVector position;
    char keyword[RG_BG_BUILDER_TOKEN_SIZE];
    char variant[RG_BG_BUILDER_TOKEN_SIZE];
    int modeFlags;
    int ignoreHide;
    int enableBodyAttack;
    int firstX;
    int secondX;
    int firstZ;
    int secondZ;
    int x;
    int z;
    int lightIndex;
    char lightCode;
    unsigned char errorCode;
    float gridScale;
    RgFog fog;
    RgFog fogColor;
    RgDraw *pDraw;
    RgBgObj *pObj;
    RgDispModel *pDispModel;
    RgGeomGroup *pGroup;

    if (pBuilder == 0) {
        x1_assert_prog(x1_bgBuilderAssertBuilderNotNil, x1_bgBuilderSourcePath, 396);
    }
    if (pReader == 0) {
        x1_assert_prog(x1_bgBuilderAssertReaderNotNil, x1_bgBuilderSourcePath, 397);
    }

    /* Warns and returns when the stage has no BG paragraph. */
    x1_RgReadTextRewind(pReader);
    if (x1_RgReadTextFindParagraph(pReader, x1_bgBuilderParagraphBg, pszStageName) == 0) {
        x1_RgWarn(x1_bgBuilderStageNotExistFormat, x1_bgBuilderSourcePath, 405, pszStageName);
        return;
    }

    x1_RgReadTextRewind(pReader);
    x1_RgReadTextFindParagraph(pReader, x1_bgBuilderParagraphBg, pszStageName);
    x1_RgReadTextGetString(pReader, bgDataName);
    /* Loads the DATA paragraph that the BG entry names. */
    if (bgDataName[0] != '*') {
        x1_RgReadTextRewind(pReader);
        x1_RgReadTextFindParagraph(pReader, x1_bgBuilderParagraphData, bgDataName);
        pBuilder->loadData = _ReadBgData(pReader, pBuilder->database);
    } else {
        x1_assert_prog(x1_bgBuilderAssertFalse, x1_bgBuilderSourcePath, 432);
    }

    gridScale = RG_BG_BUILDER_GRID_SCALE;
    x1_RgReadTextRewind(pReader);
    x1_RgReadTextFindParagraph(pReader, x1_bgBuilderParagraphBg, pszStageName);
    x1_RgReadTextGetString(pReader, bgDataName);

    /* Each pass reads one keyword with its leading options and arguments. */
    while (x1_RgReadTextIsEOF(pReader) == 0) {
        pGroup = pBuilder->group;
        x1_RgReadTextGetString(pReader, keyword);
        pObj = 0;
        modeFlags = 0;
        ignoreHide = 0;
        enableBodyAttack = 0;
        pDispModel = 0;

        /* Leading "-" options apply to the object that the keyword creates. */
        if (keyword[0] == '-') {
            do {
                if (strcasecmp(keyword + 1, x1_bgBuilderOptionNoFog) == 0) {
                    modeFlags |= RG_DISP_MODEL_MODE_FOG;
                } else if (strcasecmp(keyword + 1, x1_bgBuilderOptionNoHide) == 0) {
                    ignoreHide = 1;
                } else if (strcasecmp(keyword + 1, x1_bgBuilderOptionHitBody) == 0) {
                    enableBodyAttack = 1;
                } else {
                    x1_RgError(x1_bgBuilderUnknownOptionFormat, x1_bgBuilderSourcePath, 462, keyword);
                }
                x1_RgReadTextGetString(pReader, keyword);
            } while (keyword[0] == '-');
        }

        x1_XrgClearVector(position);
        if (strncmp(keyword, x1_bgBuilderKeywordPut, 3) == 0) {
            x1_RgReadTextGetString(pReader, variant);
            pObj = _NewBgObj(pBuilder->database, pBuilder->loadData, pGroup, position, variant);
            x1_RgBgObjNotUseGeomLocal(pObj);
            pDispModel = x1_RgBgObjGetDispModel(pObj);
        } else if (strncmp(keyword, x1_bgBuilderKeywordPos, 3) == 0) {
            position[0] = x1_RgReadTextGetFloat(pReader);
            position[2] = x1_RgReadTextGetFloat(pReader);
            x1_RgReadTextGetString(pReader, variant);
            pObj = _NewBgObj(pBuilder->database, pBuilder->loadData, pGroup, position, variant);
            _SetBgObjAttr(pObj, keyword);
            pDispModel = x1_RgBgObjGetDispModel(pObj);
        } else if (strncmp(keyword, x1_bgBuilderKeywordGrid, 4) == 0) {
            x = x1_RgReadTextGetInt(pReader);
            z = x1_RgReadTextGetInt(pReader);
            x1_RgReadTextGetString(pReader, variant);
            position[0] = (float)x * gridScale;
            position[2] = (float)z * gridScale;
            pObj = _NewBgObj(pBuilder->database, pBuilder->loadData, pGroup, position, variant);
            _SetBgObjAttr(pObj, keyword);
            pDispModel = x1_RgBgObjGetDispModel(pObj);
        } else if (strncmp(keyword, x1_bgBuilderKeywordRand, 4) == 0) {
            /* Each axis takes a random cell between its two bounds, in either order. */
            firstX = x1_RgReadTextGetInt(pReader);
            secondX = x1_RgReadTextGetInt(pReader);
            firstZ = x1_RgReadTextGetInt(pReader);
            secondZ = x1_RgReadTextGetInt(pReader);
            x = x1_XrgRandIntRange(firstX < secondX ? firstX : secondX, firstX < secondX ? secondX : firstX);
            z = x1_XrgRandIntRange(firstZ < secondZ ? firstZ : secondZ, firstZ < secondZ ? secondZ : firstZ);
            x1_RgReadTextGetString(pReader, variant);
            position[0] = (float)x * gridScale;
            position[2] = (float)z * gridScale;
            pObj = _NewBgObj(pBuilder->database, pBuilder->loadData, pGroup, position, variant);
            _SetBgObjAttr(pObj, keyword);
            pDispModel = x1_RgBgObjGetDispModel(pObj);
        } else if (strncmp(keyword, x1_bgBuilderKeywordLight, 5) == 0) {
            /* lightN reads three direction values, then three color values. */
            lightCode = keyword[5];
            errorCode = (unsigned char)keyword[5];
            if (lightCode < '0' + RG_BG_BUILDER_LIGHT_COUNT) {
                if (lightCode >= '0') {
                    lightIndex = lightCode - '0';
                    pBuilder->light.direction[lightIndex][0] = x1_RgReadTextGetFloat(pReader);
                    pBuilder->light.direction[lightIndex][1] = x1_RgReadTextGetFloat(pReader);
                    pBuilder->light.direction[lightIndex][2] = x1_RgReadTextGetFloat(pReader);
                    pBuilder->light.color[lightIndex][0] = x1_RgReadTextGetFloat(pReader);
                    pBuilder->light.color[lightIndex][1] = x1_RgReadTextGetFloat(pReader);
                    pBuilder->light.color[lightIndex][2] = x1_RgReadTextGetFloat(pReader);
                } else {
                    x1_RgError(x1_bgBuilderUnknownLightCodeFormat, x1_bgBuilderSourcePath, 555, (char)errorCode);
                }
            } else {
                x1_RgError(x1_bgBuilderUnknownLightCodeFormat, x1_bgBuilderSourcePath, 555, (char)errorCode);
            }
        } else if (strcasecmp(keyword, x1_bgBuilderKeywordAmbient) == 0) {
            pBuilder->light.ambient_color[0] = x1_RgReadTextGetFloat(pReader);
            pBuilder->light.ambient_color[1] = x1_RgReadTextGetFloat(pReader);
            pBuilder->light.ambient_color[2] = x1_RgReadTextGetFloat(pReader);
        } else if (strcasecmp(keyword, x1_bgBuilderKeywordFog) == 0) {
            pDraw = x1_InstanceOfRgDraw();
            x1_RgDrawGetGlobalFog(pDraw, &fog);
            fog.dist[0] = x1_RgReadTextGetFloat(pReader);
            fog.dist[1] = x1_RgReadTextGetFloat(pReader);
            fog.dist[2] = x1_RgReadTextGetFloat(pReader);
            fog.dist[3] = x1_RgReadTextGetFloat(pReader);
            pDraw = x1_InstanceOfRgDraw();
            x1_RgDrawSetGlobalFog(pDraw, &fog);
        } else if (strcasecmp(keyword, x1_bgBuilderKeywordFogColor) == 0) {
            pDraw = x1_InstanceOfRgDraw();
            x1_RgDrawGetGlobalFog(pDraw, &fogColor);
            fogColor.color[0] = x1_RgReadTextGetFloat(pReader);
            fogColor.color[1] = x1_RgReadTextGetFloat(pReader);
            fogColor.color[2] = x1_RgReadTextGetFloat(pReader);
            pDraw = x1_InstanceOfRgDraw();
            x1_RgDrawSetGlobalFog(pDraw, &fogColor);
        } else {
            x1_RgError(x1_bgBuilderUnknownKeyWordFormat, x1_bgBuilderSourcePath, 582, keyword);
        }

        if (pObj != 0) {
            x1_RgBgObjIgnoreHide(pObj, ignoreHide);
            x1_RgBgObjEnableBodyAttack(pObj, enableBodyAttack);
        }
        if (pDispModel != 0) {
            x1_RgDispModelSetMode(pDispModel, 0);
            x1_RgDispModelResetMode(pDispModel, modeFlags);
        }
    }

    x1_XrgLog(x1_bgBuilderCompleteFormat, x1_bgBuilderSourcePath, 598, pszStageName);
}

RgFileSysData *x1_RgBgBuilderGetLoadData(RgBgBuilder *pBuilder) {
    if (pBuilder == 0) {
        x1_assert_prog(x1_bgBuilderAssertBuilderNotNil, x1_bgBuilderSourcePath, 609);
    }
    return pBuilder->loadData;
}

void x1_RgBgBuilderGetLight(RgBgBuilder *pBuilder, RgLight *pGetBuf) {
    if (pBuilder == 0) {
        x1_assert_prog(x1_bgBuilderAssertBuilderNotNil, x1_bgBuilderSourcePath, 617);
    }
    if (pGetBuf == 0) {
        x1_assert_prog(x1_bgBuilderAssertGetBufNotNil, x1_bgBuilderSourcePath, 618);
    }
    x1_RgLightCopy(pGetBuf, &pBuilder->light);
}
