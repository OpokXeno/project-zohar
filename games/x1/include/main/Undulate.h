#ifndef INCLUDE_MAIN_UNDULATE_H
#define INCLUDE_MAIN_UNDULATE_H

#include "common.h"
#include "shared.h"

/* UnduCheck / UnduParamInit height meaning "no collision surface found". */
#define UNDU_NO_HEIGHT (-1000.0f)

/*
 * UnduDataGetHeader identifier: with this bit set the low 15 bits index the
 * header array directly instead of being searched for in the identifiers.
 */
#define UNDU_HEADER_DIRECT 0x8000
#define UNDU_HEADER_INDEX_MASK 0x7fff

/* UnduParam.attrMask (the query flags UnduCheck reads) */
enum {
    UNDU_QUERY_MODE_MASK = 0x7,      /* what to do on a wall hit */
    UNDU_QUERY_MODE_BLOCK = 1,       /* stop the move */
    UNDU_QUERY_MODE_SLIDE = 2,       /* slide along the wall edge */
    UNDU_QUERY_MODE_CLIP = 3,        /* clip the move to where it meets the edge */
    UNDU_QUERY_SAME_LEVEL = 0x10,    /* only accept ground within the height tolerance of the sample */
    UNDU_QUERY_HEIGHT_TABLE = 0x20,  /* surfaces of the height-table kind take GameLoopState.attribute_heights */
    UNDU_QUERY_VERTEX_RANGE = 0x400, /* reject ground outside the triangle's vertical extent */
    UNDU_QUERY_FLOOR_BELOW = 0x800   /* only accept ground at or below the sample */
};

/*
 * UnduDataGetHeader's result (src/main/Undulate.c): the bounded four-component
 * result that layout.c, call_java_method.c, map_1.c and game_debug_menu.c read:
 * a position (x, y, z) and the facing angle (w), passed whole to the Vector4
 * geometry helpers.
 */
typedef struct LayoutHeader {
    Vector4 locator;
} LayoutHeader;

/*
 * The query block UnduCheck reads and writes through UnduParamInit
 * (src/main/Undulate.c owns both). One definition for every user: get.c
 * (UnduTemp, UnduTest), set_motion.c, the camera probes of game_camera.c, the
 * actors' undulation blocks. The original block was 0x40 bytes with two
 * 4-byte pointers. Here the two pointers are real pointers, so the block is
 * sizeof(UnduParam) bytes and nothing may assume the old offsets after
 * `height`.
 *
 * queryFlags and queryCursor are triangle references: the byte offset of the
 * triangle the last query landed on (and the one before) from the start of
 * the map's collision file, or 0 for none. The original kept addresses there.
 * Callers only clear them or test them against 0.
 */
typedef struct UnduParam {
    int queryFlags;                 /* triangle reference of the last result, 0 = none */
    int queryCursor;                /* triangle reference of the result before it */
    short attrMask;                 /* the UNDU_QUERY flags */
    unsigned short resultFlags;     /* which edge stopped the move (0 = none) */
    unsigned char crossCheckCountX; /* edge resolutions allowed per move */
    unsigned char crossCheckCountZ; /* neighbour steps allowed per resolution */
    unsigned char unmodeled_0e[2];
    float limit;                  /* height tolerance */
    float height;                 /* the result height */
    LayoutHeader *header;         /* mesh header from UnduDataGetHeader, null = first walk floor */
    void *exclude;                /* work area of the query, null = the built-in one */
    unsigned long long attribute; /* attribute table entry of the result triangle */
    unsigned char unmodeled_28[8];
    long long excluded_units; /* Check_Undu stores the excluded mask. */
    long long query_mode;     /* Check_Undu stores the included mask. */
} UnduParam;

/* Functions and data used by other translation units. */
extern signed char x1_FLAG_FRAME_60;
extern int x1_StudioEntrySkip;
extern float x1_UnduGet2(void *queryAddress, float x, float z);
LayoutHeader *x1_UnduDataGetHeader(int map_index, unsigned int unit_index);
float x1_UnduGet(float x, float z);
union UnduColiBlob;
void x1_UnduInit(union UnduColiBlob *data);
/*
 * The built-in query block, which the original kept at the start of the
 * scratchpad: what a null query of UnduGet2 uses. Callers that built a query
 * "in the scratchpad" use this block. Its work area is the built-in one.
 */
UnduParam *x1_UnduDefaultParam(void);

/*
 * One triangle of a mesh of the current collision file, for debug drawing: its corners (x, y,
 * z), its normal, its attribute table entry, and per edge (AB, BC, CA) whether it is open (no
 * neighbour: a move always stops there), the neighbour's attribute, and whether this triangle
 * is the one that draws the edge.
 */
typedef struct UnduDebugTriangle {
    float corner[3][3];
    float normal[3];
    unsigned long long attribute;
    unsigned long long neighbor_attribute[3];
    int index;           /* in the mesh's triangle array */
    unsigned char open;  /* bit e: edge e has no neighbour */
    unsigned char owned; /* bit e: edge e is open or its neighbour comes later */
} UnduDebugTriangle;
int x1_UnduDebugMesh(const LayoutHeader *mesh, void (*visit)(void *user, const UnduDebugTriangle *triangle),
                     void *user);

#endif /* INCLUDE_MAIN_UNDULATE_H */
