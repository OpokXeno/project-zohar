/*
 * TU-local declarations of main/tu215 (src/main/sdv.c): the timelines of an effect
 * scheduler (sound, camera, screen specials, trails) and the ambient light fade.
 */

#ifndef SRC_MAIN_SDV_H
#define SRC_MAIN_SDV_H

#include "main/act_1.h"
#include "main/sv_get_image_item.h"
#include "main/sc_get.h"
#include "main/sdv.h"
#include "main/sef.h"
#include "main/srs.h"
#include "main/xgl_light.h"
#include "main/xgl_sound.h"

/* The place of a key track: the index of the current key and the frame counter. */
typedef struct SdvKeyCursor {
    int position;
    int elapsed;
} SdvKeyCursor;

/*
 * One track of the camera timeline: its cursor and its keys in the script table, null for a
 * track the camera script does not have.
 */
typedef struct SdvCameraPhase {
    SdvKeyCursor cursor;
    const short *keys;
} SdvCameraPhase;

enum { SDV_CAMERA_POSITION = 0, SDV_CAMERA_ANGLE = 1, SDV_CAMERA_SCALE = 2, SDV_CAMERA_SHAKE = 3,
       SDV_CAMERA_PHASES = 4 };

/*
 * The camera timeline of a scheduler, laid over its SefCameraWork. sdvSelectCamera fills it
 * and sdvScheduleCamera steps it. selected is the chosen camera script, null when the
 * scheduler moves no camera. The original kept the two addresses as integers.
 */
typedef struct SdvCameraWork {
    const unsigned short *selected;
    short *table; /* the effect script table the places are taken from */
    int animation;
    SdvCameraPhase phases[SDV_CAMERA_PHASES];
} SdvCameraWork;

_Static_assert(sizeof(SdvCameraWork) <= SEF_CAMERA_WORK_BYTES, "the camera timeline fits the scheduler's work area");

/* A screen point: x and y in sixteenths of a pixel of the drawing space (or in pixels once
 * converted), z the depth, w the clip result of MMathRotTransPersClip (0x8000 outside). */
typedef struct SdvScreenPoint {
    int x;
    int y;
    int z;
    int w;
} SdvScreenPoint;

typedef union SdvScreenQuad {
    SdvScreenPoint point;
    Vector4 vector;
} SdvScreenQuad;

/* ---- Records of the effect script table. Disc layout: 16-bit words, never written. ---- */

/* One 20-byte key of a special effect table. */
typedef struct SdvSpecialKey {
    unsigned short time;       /* 1024 ends the table */
    unsigned short depth_step;
    unsigned char color[4];
    short x;
    short y;
    unsigned short width;
    unsigned short height;
    unsigned short intensity;
    short z;
} SdvSpecialKey;

/* A special effect table: the kind of effect, the actor point an offset follows, then the keys. */
typedef struct SdvSpecialTable {
    short kind;
    short part;
    SdvSpecialKey keys[1];
} SdvSpecialTable;

_Static_assert(sizeof(SdvSpecialKey) == 20 && __builtin_offsetof(SdvSpecialTable, keys) == 4,
               "disc layout of the special effect tables");

/* ---- Runtime records ---- */

/* One of the seven running special effects, laid over the scheduler's SefSpecialWork: the
 * matrix it was started with, the key it currently shows, its key table, the frame in it and
 * the key that frame belongs to. */
typedef struct SdvSpecialSlot {
    Matrix4 matrix;
    SdvSpecialKey key;
    const SdvSpecialTable *table;
    int frame;
    int index;
} SdvSpecialSlot;

#define SDV_SPECIAL_SLOTS 7
_Static_assert(SDV_SPECIAL_SLOTS * sizeof(SdvSpecialSlot) <= SEF_SPECIAL_WORK_BYTES,
               "the special slots fit the scheduler's work area");

/* An image of a trail: the image item and the palette item it is read through. The picture
 * is looked up when the trail is drawn. The original kept the texture register value that
 * named the two in video memory. */
typedef struct SdvAlterImage {
    const SvTypeListEntry *image;
    const SvTypeListEntry *palette;
} SdvAlterImage;

/*
 * What starts a trail (an alter): the request of its scheduler, the event's settings and up
 * to two images.
 */
typedef struct SdvAlterParameters {
    SefEffectRequest request;
    unsigned int rgba[4]; /* red, green, blue and alpha, 128 full */
    SdvAlterImage images[2];
    float length;          /* texture length of the whole trail */
    short selector[2];     /* the points of the two edges of the trail */
    short life;            /* frames the trail grows */
    short max_samples;
    unsigned short shrink; /* samples lost per frame after the life */
    short blend;
    short image_count;
    short mode; /* 2 scrolls the texture, 3 and 4 tie it to the samples */
    short image_index;
    short image_frames;
    short image_timer;
    short category; /* the draw pass of sdvDrawAlters */
} SdvAlterParameters;

#define SDV_ALTER_SAMPLES 128
#define SDV_ALTER_COUNT 16

/* One trail: two edges sampled every frame into rings of 128 positions. */
typedef struct SdvAlter {
    SdvAlterParameters parameters;
    Vector4 trail[2][SDV_ALTER_SAMPLES];
    float level[SDV_ALTER_SAMPLES]; /* texture position of each sample in modes 3 and 4 */
    float phase;
    short x1_cursor; /* samples drawn */
    unsigned short samples; /* the next sample of the rings */
    unsigned short active;
    unsigned short wrapped;
    short serial;
} SdvAlter;

/*
 * The parameters of a point of the battle camera (MCamSet, MCamMove of ov01/m_cam.c, whose
 * MCamPointParams is the same record). mode 0 takes fixedCoord, 1 one actor's point, 2 and 3
 * a point between two actors. The offset is added after: mode 1 a position, mode 2 polar
 * values. bank and perspectiveAngle are read by points 2 and 3.
 */
typedef struct SdvCameraOffset {
    int mode;
    Vector4 position;
    float polar[3];
} SdvCameraOffset;

typedef struct SdvCameraPoint {
    int mode;
    Vector4 fixedCoord;
    struct Actor *actor;
    int unitId;
    int partSelector;
    struct Actor *actorA;
    int atkUnitId;
    int partSelectorA;
    struct Actor *actorB;
    int defUnitId;
    int partSelectorB;
    float ratio;
    SdvCameraOffset offset;
    float bank;
    float perspectiveAngle;
} SdvCameraPoint;

/* A move of a camera point (MCamMoveRequest of ov01/m_cam.c). */
typedef struct SdvCameraMove {
    SdvCameraPoint target;
    int path;
    int mode;
    int duration;
    short fixOnArrival;
} SdvCameraMove;

/* ---- This file's functions ---- */
/* The prototypes that sef.c's own header repeats. */
int x1_sdvSelectCamera(SefCameraWork *choice, short *table, const unsigned short *cameraTable);
void x1_sdvExecAmbient(void);
void x1_sdvInitAmbient(void);
void x1_sdvInitSpecialWork(void);
void x1_sdvScheduleSound(SefTimeline *sound);
void x1_sdvScheduleCamera(SefCameraWork *camera);
void x1_sdvExecSpecial(SefTimeline *special, SefSpecialWork *work);
void x1_sdvDrawSpecial(SefTimeline *special, SefSpecialWork *work);
void x1_sdvScheduleAlter(SefTimeline *alter, SefEffectRequest *request);
void x1_sdvDrawAlters(int category);

void x1_sdvSaveAmbient(void);
void x1_sdvRestoreAmbient(void);
void x1_sdvSetAmbient(const Vector4 *map_rgb, const Vector4 *ambient);
int x1_sdvExecSeqTbl(SefTimeline *sequence);
int x1_sdvProgressKey(const short *keys, SdvKeyCursor *cursor, int stride);
void x1_sdvPlaySound(int sound_id, int unused, int flags);
int x1_sdvProgressPrm(int kind, SdvCameraPhase *phase, int size);
int x1_sdvCreateAlter(const SdvAlterParameters *parameters);
void x1_sdvInitAlter(SdvAlter *alter);
void x1_sdvDestroyAlter(SdvAlter *alter);
void x1_sdvKillAlter(int alter_id);
void x1_sdvExecAlter(SdvAlter *alter);
void x1_sdvDrawAlter(SdvAlter *alter, SGsPacket *packet);

/* ---- Functions of other files ---- */
/* sef.c */
extern short x1__hitFlag;
extern short x1__hitSignal;
extern short x1__sefBattleMode;
void x1_sefMemZero(void *dest, int size);
int x1_sefGetDmgNull(void);
void x1_sefGetPosition(Vector4 *position, void *source, int mode);
void x1_sefGetNullPosition(Vector4 *position, Actor *actor, unsigned int index, int flag);
void x1_sefGetWeaponPosition(Vector4 *position, Actor *actor, unsigned int index);
int x1_sefIsEntryBoss(void);
/* m_math.c */
Vector4 *x1_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second,
                                     float parameter);
Vector4 *x1_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector);
int x1_MMathRotTransPersClip(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                             const Vector4 *point);
/* xgl_studio.c, xgl_light.c */
StudioLight *x1_xglStudioGetLight2(void);
void x1_xglLightIntensityAmbient(StudioLight *lightSet, const XglLightQuadword *intensity);
/* game_defocus.c: the screen filters a special effect is shown with. */
void x1_GameDefocusSet(int index, int type, const int *settings);
/* The battle overlay: the color the map is multiplied with, and the battle camera. */
Vector4 *x1_mapMulGet(void);
void x1_mapMulSet(const Vector4 *value);
void x1_MCamSet(int kind, SdvCameraPoint *params);
void x1_MCamMove(int kind, SdvCameraMove *request);
Vector4 *x1_MCamGetCurrentCoord(Vector4 *coord, int kind);
void x1_MCamStopMove(int kind);
int x1_MCamIsMoving(int kind);
void x1_MCamShake(int value0, int value1, int value2, int value3, int value4);

#endif /* SRC_MAIN_SDV_H */
