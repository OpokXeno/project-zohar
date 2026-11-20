/*
 * TU-local declarations of ov01/tu021 (src/ov01/m_ef_create.c).
 */

#ifndef SRC_OV01_M_EF_CREATE_H
#define SRC_OV01_M_EF_CREATE_H

#include "shared.h"

/*
 * MOutputDebugStringWarn (main:0x002eef50): defined as C in
 * src/main/m_output_debug_string.c, still asm-owned in its own TU (main
 * tu218); declared TU-locally here the same way ov01/tu022 (src/ov01/m_ef.h)
 * declares it until main's own TU claims it.
 */
extern void x1_MOutputDebugStringWarn(const char *format, ...);

#include "ov01/m_ef_create.h"

#define MEF_TYPE_COUNT 14

typedef int (*MEfObjCtor)(MEfObjRecord *self);

/* Constructors of the effect TUs that have no header of their own; this
 * factory (m_ef_create.c) is their only C caller. */
int x1_MEfCreate_MSP00(MEfObjRecord *self);
int x1_MEfCreate_SMP01(MEfObjRecord *self);
int x1_MEfCreate_MSP02(MEfObjRecord *self);
int x1_MEfCreate_GAMERA(MEfObjRecord *self);
int x1_MEfCreate_DORA(MEfObjRecord *self);

/* ---- What the creators of the effect TUs use ---- */

#include "main/m_math.h"
#include "main/m_ef_obj.h"
#include "main/xgl_2.h"
#include "ov01/m_ef.h"
#include "engine/zgs_vec.h"

/* The camera of the effect objects (main/m_ef_obj.c). */
extern MEfObjCamParams x1_mefCamParams;

/* The texture corners of the squares of MEfMake4Vertex and MEfMake4Vertex2. */
extern const float x1_McEfSTQtbl[4][4];

/*
 * What the effect objects draw between two logic frames. The objects' updates and post steps run
 * once per logic frame and their draws run on every picture, so a draw places what moves at the
 * part of the logic frame that the picture reaches, between the state before the step and the
 * state after it. At the original rate every one of these gives the logic's own value.
 */
/* The part of the logic frame that the picture reaches, 0 to 1 (1 for whole logic frames). */
float x1_MEfShownReached(void);
/* The frame count of the step that the stored state holds: the post step counts a frame after
 * the picture of the logic frame that runs it, so the pictures that follow see one more. */
int x1_MEfStepFrame(int frame);
/* `from` to `to` by `reached`, `to` itself at 1. */
float x1_MEfShownBlend(float from, float to, float reached);
/* The same for the x, y and z of a point, the w of `to`. */
void x1_MEfShownPoint(Vector4 *out, const Vector4 *from, const Vector4 *to, float reached);
/* The point of the newest trail slot, which the step just made, drawn along the step that
 * `from` to `to` took: the part of the step that the picture has not reached yet is taken back. */
void x1_MEfShownSlide(Vector4 *out, const Vector4 *point, const Vector4 *from, const Vector4 *to, float reached);
/* The colour and the half size of trail slot `slot` at a picture: the slots age by one slot
 * per logic frame, so the table entries blend from those of the slot before. The newest slot
 * fades in. */
void x1_MEfShownTrailColor(unsigned int out[4], const unsigned int (*table)[4], int slot, float reached);
float x1_MEfShownTrailSize(const float *table, int slot, float reached);
/* The colour of the slot that the last logic step took out of a trail, fading out by `reached`. */
void x1_MEfShownTailColor(unsigned int out[4], const unsigned int (*table)[4], int slot, float reached);

/* The hit of the battle effect in progress (main/sef.c). */
void x1_sefHitEffect(void);

/* The arc tangent of the main program (main/srs.c). */
float x1_srsAtan2(float deltaX, float deltaZ);

/* The math library of the main program (main/m_math.c) beyond its public header. */
float x1_MMathMakeRandom(void);
float x1_MMathMakeRandom2PI(void);
float x1_MMathCalcRotNear(float first, float second);
float x1_MMathCalcLengthXZ(const Vector4 *vector);
float x1_MMathCalcLengthYZ(const Vector4 *vector);
float x1_MMathCalcDist(const Vector4 *first, const Vector4 *second);
float x1_MMathCalcDir(const Vector4 *from, const Vector4 *to);
Vector4 *x1_MMathCalcAngle(Vector4 *out, Vector4 *source, Vector4 *target);
Vector4 *x1_MMathAddRotateVectorY(Vector4 *destination, float angle, const Vector4 *base, const Vector4 *offset);
Vector4 *x1_MMathSubVectorDivS(Vector4 *destination, const Vector4 *first, const Vector4 *second, float scale);
Vector4 *x1_MMathDivVectorS(Vector4 *destination, const Vector4 *source, float scale);
Vector4 *x1_MMathVectorInterpolation(Vector4 *destination, const Vector4 *first, const Vector4 *second,
                                     float parameter);
Matrix4 *x1_MMathRotateMatrixX(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x1_MMathRotateMatrixY(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x1_MMathRotateMatrixZ(Matrix4 *out, Matrix4 *matrix, float angle);
Matrix4 *x1_MMathRotateMatrixYX(Matrix4 *out, const Matrix4 *matrix, const Vector4 *angles);
Vector4 *x1_MMathApplyMatrix(Vector4 *out, Matrix4 *matrix, const Vector4 *vector);
Matrix4 *x1_MMathTranslateMatrix(Matrix4 *out, Matrix4 *matrix, const Vector4 *translation);
Vector4 *x1_MMathCalcVectorMatrix(Vector4 *out, const Matrix4 *matrix);
int x1_MMathRotTransPersClip(Vector4 *destination, const StudioCamera *camera, const Matrix4 *matrix,
                             const Vector4 *point);

#endif /* SRC_OV01_M_EF_CREATE_H */
