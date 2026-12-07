#include "common.h"
#include "shared.h"

/* Row-major 4x4 float matrix. */

void x3__CurRotTransPersFog(Vector4 *projected, const Vector4 *position, const Vector4 *fog);

int x3__CurRotTransPersClipFloat(Vector4 *projected, const Vector4 *position);

void x3__ModelCalcClipInitMat1(Matrix4 planeSet, Matrix4 clipMatrix);

int x3__ModelCalcClipMat1(const Vector4 *boundSphere);

/*
 * Transforms position by the current matrix (vf27..vf30) and writes it to projected with w
 * replaced by the fog value: fog.z + fog.w / w (w of the transformed point), clamped to [fog.x, fog.y].
 */
void x3__CurRotTransPersFog(Vector4 *projected, const Vector4 *position, const Vector4 *fog) {
    __asm__ __volatile__("lqc2 vf31, 0(%1)\n\t"
                         "lqc2 vf4, 0(%2)\n\t"
                         "vmulax.xyzw ACC, vf27, vf31x\n\t"
                         "vmadday.xyzw ACC, vf28, vf31y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf31z\n\t"
                         "vmaddw.xyzw vf31, vf30, vf0w\n\t"
                         "vdiv Q, vf0w, vf31w\n\t"
                         "vmulz.w vf1, vf0, vf4z\n\t"
                         "vwaitq\n\t"
                         "vmula.w ACC, vf1, vf0\n\t"
                         "vmaddq.w vf31, vf4, Q\n\t"
                         "vmaxx.w vf31, vf31, vf4x\n\t"
                         "vminiy.w vf31, vf31, vf4y\n\t"
                         "sqc2 vf31, 0(%0)"
                         :
                         : "r"(projected), "r"(position), "r"(fog)
                         : "$2", "memory");
}

/* Transforms position by the current matrix, perspective-divides it and stores the float result in projected; returns
 * the VU0 clip flags (vi18 & 0x3f). Float twin of _CurRotTransPersClipScreen. */
int x3__CurRotTransPersClipFloat(Vector4 *projected, const Vector4 *position) {
    register int clipFlags;

    __asm__ __volatile__("ctc2 $0, $vi18\n\t"
                         "lqc2 vf31, 0(%2)\n\t"
                         "vmulax.xyzw ACC, vf27, vf31x\n\t"
                         "vmadday.xyzw ACC, vf28, vf31y\n\t"
                         "vmaddaz.xyzw ACC, vf29, vf31z\n\t"
                         "vmaddw.xyzw vf31, vf30, vf0w\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vclipw.xyz vf31, vf31w\n\t"
                         "vdiv Q, vf0w, vf31w\n\t"
                         "vwaitq\n\t"
                         "vmulq.xyz vf31, vf31, Q\n\t"
                         "vmulq.w vf31w, vf0w, Q\n\t"
                         "vmulaw.xyz ACC, vf26, vf0w\n\t"
                         "vmadd.xyz vf31, vf31, vf25\n\t"
                         "sqc2 vf31, 0(%1)\n\t"
                         "cfc2 $2, $vi18\n\t"
                         "nop\n\t"
                         "andi $2, $2, 0x3f\n\t"
                         "move %0, $2"
                         : "=r"(clipFlags)
                         : "r"(projected), "r"(position)
                         : "$2", "memory");
    return clipFlags;
}

/* _ModelCalcClipInitMat1: loads the clip matrix pair (eight rows at clip) into vf24..vf31 and the matrix into
 * vf20..vf23. */
void x3__ModelCalcClipInitMat1(Matrix4 planeSet, Matrix4 clipMatrix) {
    __asm__ __volatile__("lqc2 vf24, 0(%0)\n\t"
                         "lqc2 vf25, 16(%0)\n\t"
                         "lqc2 vf26, 32(%0)\n\t"
                         "lqc2 vf27, 48(%0)\n\t"
                         "lqc2 vf28, 64(%0)\n\t"
                         "lqc2 vf29, 80(%0)\n\t"
                         "lqc2 vf30, 96(%0)\n\t"
                         "lqc2 vf31, 112(%0)\n\t"
                         "lqc2 vf20, 0(%1)\n\t"
                         "lqc2 vf21, 16(%1)\n\t"
                         "lqc2 vf22, 32(%1)\n\t"
                         "lqc2 vf23, 48(%1)"
                         :
                         : "r"(planeSet), "r"(clipMatrix)
                         : "memory");
}

/* Sphere test against the clip planes set up by _ModelCalcClipInitMat1: the centre (xyz) and radius (w) are checked
 * against six plane tests; returns 1 when none rejects the sphere, 0 otherwise. */
int x3__ModelCalcClipMat1(const Vector4 *boundSphere) {
    register int clipFlags;

    __asm__ __volatile__("lqc2 vf10, 0(%1)\n\t"
                         "vaddw.x vf2x, vf0x, vf10w\n\t"
                         "vmulax.xyz ACC, vf20, vf10x\n\t"
                         "vmadday.xyz ACC, vf21, vf10y\n\t"
                         "vmaddaz.xyz ACC, vf22, vf10z\n\t"
                         "vmaddw.xyz vf10, vf23, vf0w\n\t"
                         "qmfc2 $2, vf2\n\t"
                         "mtc1 $2, $f1\n\t"
                         "vmulax.xyzw ACC, vf28, vf10x\n\t"
                         "vmadday.xyzw ACC, vf29, vf10y\n\t"
                         "vmaddaz.xyzw ACC, vf30, vf10z\n\t"
                         "vmaddw.xyzw vf9, vf31, vf0w\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmr32.xyzw vf9, vf9\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmr32.xyzw vf9, vf9\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmulax.xyzw ACC, vf24, vf10x\n\t"
                         "vmadday.xyzw ACC, vf25, vf10y\n\t"
                         "vmaddaz.xyzw ACC, vf26, vf10z\n\t"
                         "vmaddw.xyzw vf9, vf27, vf0w\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmr32.xyzw vf9, vf9\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmr32.xyzw vf9, vf9\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "sub $2, $2, $2\n\t"
                         "addi $2, $2, 1\n\t"
                         "j 2f\n\t"
                         "1:\n\t"
                         "sub $2, $2, $2\n\t"
                         "2:\n\t"
                         "move %0, $2"
                         : "=r"(clipFlags)
                         : "r"(boundSphere)
                         : "$2", "$f0", "$f1", "memory");
    return clipFlags;
}

void x3__CurMatrixMul33normXYZW(float *dst, const float *src);
int x3__ModelCalcClipMat1Xy(const Vector4 *model);

/* Same plane test as _ModelCalcClipMat1 with the first bound taken as -w (vsubw) and four plane tests; returns 1 when
 * none rejects the model point, 0 otherwise. */
int x3__ModelCalcClipMat1Xy(const Vector4 *model) {
    register int clipFlags;

    __asm__ __volatile__("lqc2 vf10, 0(%1)\n\t"
                         "vsubw.x vf2x, vf0x, vf10w\n\t"
                         "vmulax.xyz ACC, vf20, vf10x\n\t"
                         "vmadday.xyz ACC, vf21, vf10y\n\t"
                         "vmaddaz.xyz ACC, vf22, vf10z\n\t"
                         "vmaddw.xyz vf10, vf23, vf0w\n\t"
                         "qmfc2 $2, vf2\n\t"
                         "mtc1 $2, $f1\n\t"
                         "vmulax.xyzw ACC, vf28, vf10x\n\t"
                         "vmadday.xyzw ACC, vf29, vf10y\n\t"
                         "vmaddaz.xyzw ACC, vf30, vf10z\n\t"
                         "vmaddw.xyzw vf9, vf31, vf0w\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmr32.xyzw vf9, vf9\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmulax.xyzw ACC, vf24, vf10x\n\t"
                         "vmadday.xyzw ACC, vf25, vf10y\n\t"
                         "vmaddaz.xyzw ACC, vf26, vf10z\n\t"
                         "vmaddw.xyzw vf9, vf27, vf0w\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "vmr32.xyzw vf9, vf9\n\t"
                         "qmfc2 $2, vf9\n\t"
                         "mtc1 $2, $f0\n\t"
                         "c.lt.s $f0, $f1\n\t"
                         "bc1f 1f\n\t"
                         "sub $2, $2, $2\n\t"
                         "addi $2, $2, 1\n\t"
                         "j 2f\n\t"
                         "1:\n\t"
                         "sub $2, $2, $2\n\t"
                         "2:\n\t"
                         "move %0, $2"
                         : "=r"(clipFlags)
                         : "r"(model)
                         : "$2", "$f0", "$f1", "memory");
    return clipFlags;
}

/* Interpolates the y component of two keys at time, from keyA.x to keyB.x. The VU0 path uses the
 * cubic weighting when blend is not negative and the linear weights otherwise. */
float x3_pxyKeyInterpolate(const Vector4 *keyA, const Vector4 *keyB, float time, float blend) {
    float interpolatedY;

    __asm__ __volatile__(".set noat\n\t"
                         ".set noreorder\n\t"
                         "lqc2 vf20, 0(%1)\n\t"
                         "lqc2 vf21, 0(%2)\n\t"
                         "mfc1 $8, %3\n\t"
                         "qmtc2 $8, vf19\n\t"
                         "vmr32.xyzw vf19, vf19\n\t"
                         "vmove.xyzw vf24, vf20\n\t"
                         "addiu $1, $0, 0\n\t"
                         "mtc1 $1, $f0\n\t"
                         "mfc1 $8, %4\n\t"
                         "nop\n\t"
                         "mtc1 $8, $f1\n\t"
                         "nop\n\t"
                         "c.lt.s $f1, $f0\n\t"
                         "nop\n\t"
                         "bc1t 1f\n\t"
                         "nop\n\t"
                         "vnop\n\t"
                         "vsub.x vf22, vf21, vf20\n\t"
                         "vsubx.w vf23, vf19, vf20x\n\t"
                         "vdiv Q, vf23w, vf22x\n\t"
                         "vwaitq\n\t"
                         "vsub.y vf24, vf20, vf21\n\t"
                         "vsub.xyzw vf25, vf25, vf25\n\t"
                         "vaddq.w vf25, vf25, Q\n\t"
                         "vsub.w vf26, vf25, vf0\n\t"
                         "vmulw.z vf26, vf21, vf25w\n\t"
                         "vmul.w vf30, vf20, vf26\n\t"
                         "vmul.w vf27, vf26, vf23\n\t"
                         "vmul.w vf28, vf25, vf25\n\t"
                         "vadd.w vf29, vf26, vf26\n\t"
                         "vaddw.z vf26, vf26, vf30w\n\t"
                         "vsub.w vf29, vf29, vf0\n\t"
                         "vmul.w vf29, vf29, vf28\n\t"
                         "vmuly.w vf29, vf29, vf24y\n\t"
                         "vmulz.w vf27, vf27, vf26z\n\t"
                         "vaddy.w vf27, vf27, vf20y\n\t"
                         "vadd.w vf27, vf27, vf29\n\t"
                         "vaddw.x vf25, vf25, vf27w\n\t"
                         "j 2f\n\t"
                         "nop\n\t"
                         "vnop\n\t"
                         "1:\n\t"
                         "vsub.x vf22, vf21, vf20\n\t"
                         "vdiv Q, vf0w, vf22x\n\t"
                         "vsubx.w vf25, vf19, vf20x\n\t"
                         "vaddw.x vf25, vf0, vf25w\n\t"
                         "vwaitq\n\t"
                         "vmulq.x vf25, vf25, Q\n\t"
                         "vsubx.w vf26, vf0, vf25x\n\t"
                         "vmuly.x vf25, vf25, vf21y\n\t"
                         "vmuly.w vf26, vf26, vf20y\n\t"
                         "vaddw.x vf25, vf25, vf26w\n\t"
                         "2:\n\t"
                         "qmfc2 $2, vf25\n\t"
                         "mtc1 $2, %0\n\t"
                         ".set reorder\n\t"
                         ".set at\n\t"
                         : "=&f"(interpolatedY)
                         : "r"(keyA), "r"(keyB), "f"(time), "f"(blend)
                         : "$1", "$2", "$8", "$f1");
    return interpolatedY;
}

/* Loads the four vectors at src, transforms them by the current matrix (vf27-vf29) into
 * the three result vectors and normalizes each result, storing the three vectors at dst. */
void x3__CurMatrixMul33normXYZW(float *normalizedVertices, const float *vertices) {
    __asm__ __volatile__("lqc2 vf20, 0(%1)\n\t"
                         "lqc2 vf21, 16(%1)\n\t"
                         "lqc2 vf22, 32(%1)\n\t"
                         "lqc2 vf26, 48(%1)\n\t"
                         "vmulax.xyz ACC, vf27, vf20x\n\t"
                         "vmadday.xyz ACC, vf28, vf20y\n\t"
                         "vmaddz.xyz vf20, vf29, vf20z\n\t"
                         "vmulax.xyz ACC, vf27, vf21x\n\t"
                         "vmadday.xyz ACC, vf28, vf21y\n\t"
                         "vmaddz.xyz vf21, vf29, vf21z\n\t"
                         "vmulax.xyz ACC, vf27, vf22x\n\t"
                         "vmadday.xyz ACC, vf28, vf22y\n\t"
                         "vmaddz.xyz vf22, vf29, vf22z\n\t"
                         "vmulax.xyz ACC, vf27, vf26x\n\t"
                         "vmadday.xyz ACC, vf28, vf26y\n\t"
                         "vmaddz.xyz vf26, vf29, vf26z\n\t"
                         "vsub.w vf19, vf19, vf19\n\t"
                         "vaddz.x vf25, vf0, vf20z\n\t"
                         "vaddy.x vf24, vf0, vf20y\n\t"
                         "vaddx.x vf23, vf0, vf20x\n\t"
                         "vaddz.y vf25, vf0, vf21z\n\t"
                         "vaddy.y vf24, vf0, vf21y\n\t"
                         "vaddx.y vf23, vf0, vf21x\n\t"
                         "vaddz.z vf25, vf0, vf22z\n\t"
                         "vaddy.z vf24, vf0, vf22y\n\t"
                         "vaddx.z vf23, vf0, vf22x\n\t"
                         "vaddz.w vf25, vf19, vf26z\n\t"
                         "vaddy.w vf24, vf19, vf26y\n\t"
                         "vaddx.w vf23, vf19, vf26x\n\t"
                         "vmula.xyzw ACC, vf23, vf23\n\t"
                         "vmadda.xyzw ACC, vf24, vf24\n\t"
                         "vmadd.xyzw vf10, vf25, vf25\n\t"
                         "vrsqrt Q, vf0w, vf10x\n\t"
                         "vwaitq\n\t"
                         "vmulq.x vf23, vf23, Q\n\t"
                         "vmulq.x vf24, vf24, Q\n\t"
                         "vmulq.x vf25, vf25, Q\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vrsqrt Q, vf0w, vf10y\n\t"
                         "vwaitq\n\t"
                         "vmulq.y vf23, vf23, Q\n\t"
                         "vmulq.y vf24, vf24, Q\n\t"
                         "vmulq.y vf25, vf25, Q\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vrsqrt Q, vf0w, vf10z\n\t"
                         "vwaitq\n\t"
                         "vmulq.z vf23, vf23, Q\n\t"
                         "vmulq.z vf24, vf24, Q\n\t"
                         "vmulq.z vf25, vf25, Q\n\t"
                         "vnop\n\t"
                         "vnop\n\t"
                         "vrsqrt Q, vf0w, vf10w\n\t"
                         "vwaitq\n\t"
                         "vmulq.w vf23, vf23, Q\n\t"
                         "vmulq.w vf24, vf24, Q\n\t"
                         "vmulq.w vf25, vf25, Q\n\t"
                         "sqc2 vf23, 0(%0)\n\t"
                         "sqc2 vf24, 16(%0)\n\t"
                         "sqc2 vf25, 32(%0)\n\t"
                         :
                         : "r"(normalizedVertices), "r"(vertices)
                         : "memory");
}
