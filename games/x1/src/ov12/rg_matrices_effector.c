/*
 * OV12 original TU 68: 0x00a36de8..0x00a380d8 (39 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_error.h"
#include "ov12/rg_get_frame_time.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_matrices_effector.h"
#include "ov12/rg_vector.h"
#include "ov12/xrg_rand_int.h"

/* RgHeapAlloc's byte counts: the matrix combine and constraint allocations. */
#define MATRIX_COMBINE_ALLOC_BYTES 0x140
#define MATRIX_CONSTRAINT_ALLOC_BYTES 0xD0

/* Capacity RgVector of units is created with. */
#define MATRIX_EFFECTOR_UNIT_CAPACITY 0x30

/* Per-pass weight ramps of the constraint and the combine effectors. */
#define MATRIX_CONSTRAINT_WEIGHT_STEP 0.3f
#define MATRIX_COMBINE_WEIGHT_RISE 0.4f
#define MATRIX_COMBINE_WEIGHT_FALL 0.15f

/* Per-unit record of a double effector: its two manipulators, in one heap block. */
typedef struct ManipulatorPair ManipulatorPair;
struct ManipulatorPair {
    SkeMani *first;
    SkeMani *second;
};

/*
 * MatrixEffector.units points at an RgVector of per-unit records. That container
 * belongs to rg_vector.c, so this file keeps the field as a generic pointer.
 */
static void _InitCombine(MatrixCombine *combine);
static void _EffectorSetActivity(MatrixEffector *effector, int activity);
static void _DestructEffector(MatrixEffector *effector);
static void _EffectorJob(MatrixEffector *effector);
static MatrixConstraint *_CreateConstraint(void);
static void _ConstraintSetRoot(MatrixConstraint *constraint, SkeMani *root, SkeMani *joint);
static void _ConstraintSetTop(MatrixConstraint *constraint, SkeMani *top);
static void _ManiGet(SkeMani *manipulator, RgMatrix matrix);
static void _InitEffector(MatrixEffector *effector);
static void _SingleEffectorJob(MatrixEffector *effector);
static void _DoubleEffectorJob(MatrixEffector *effector);
static void _ConstraintStartFunc(MatrixEffector *effector);
static void _InitConstraint(MatrixConstraint *constraint);

const char x1_matricesEffectorSourcePath[] = "../rg_matrices_effector.euc.c";
const char x1_matricesEffectorUnknownTypeMessage[] = "unknown effector type";
const char x1_matricesEffectorAssertEffNotNil[] = "pEff != NIL";
const char x1_matricesEffectorAssertIsSingle[] = "_IsSingleEffector(pEff)";
const char x1_matricesEffectorAssertIsDouble[] = "_IsDoubleEffector(pEff)";
static int s_inSingleIdentifier;
static int s_inDoubleIdentifier;

static void _ManiSet(SkeMani *manipulator, RgMatrix matrix) {
    if (manipulator == 0) {
        return;
    }
    if (manipulator->set != 0) {
        manipulator->set(manipulator, matrix);
    }
}

/* Reads a manipulator's matrix. The identity matrix is used when it has no getter. */
static void _ManiGet(SkeMani *manipulator, RgMatrix matrix) {
    if (manipulator != 0) {
        if (manipulator->get != 0) {
            manipulator->get(manipulator, matrix);
            return;
        }
        return x1_XrgUnitMatrix(matrix);
    }

    return x1_XrgUnitMatrix(matrix);
}

static void _InitEffector(MatrixEffector *effector) {
    void *units;

    effector->identifier = 0;
    units = x1_CreateRgVector(MATRIX_EFFECTOR_UNIT_CAPACITY, x1_matricesEffectorSourcePath, 75);
    effector->x1_start = 0;
    effector->units = units;
    effector->apply = 0;
    effector->destruct = 0;
    effector->set_activity = 0;
    effector->activity = 1;
}

/* Frees each unit and then the unit vector. */
static void _DestructSingleEffector(MatrixEffector *effector) {
    unsigned int count;
    unsigned int index;
    void *unit;

    index = 0;
    count = x1_RgVectorSize(effector->units);
    if (count != 0) {
        do {
            unit = x1_RgVectorIndex(effector->units, index, x1_matricesEffectorSourcePath, 100);
            index++;
            if (unit != 0) {
                x1_RgHeapFree(x1_InstanceOfRgHeap(), unit, x1_matricesEffectorSourcePath, 102);
            }
        } while (index < count);
    }
    x1_DisposeRgVector(effector->units, x1_matricesEffectorSourcePath, 104);
}

/* Frees both manipulators and the pair record of every unit, then the unit vector. */
static void _DestructDoubleEffector(MatrixEffector *effector) {
    unsigned int count;
    unsigned int index;
    ManipulatorPair *pair;

    index = 0;
    count = x1_RgVectorSize(effector->units);
    if (count != 0) {
        do {
            pair = x1_RgVectorIndex(effector->units, index, x1_matricesEffectorSourcePath, 113);
            index++;
            if (pair->first != 0) {
                x1_RgHeapFree(x1_InstanceOfRgHeap(), pair->first, x1_matricesEffectorSourcePath, 115);
            }
            if (pair->second != 0) {
                x1_RgHeapFree(x1_InstanceOfRgHeap(), pair->second, x1_matricesEffectorSourcePath, 117);
            }
            x1_RgHeapFree(x1_InstanceOfRgHeap(), pair, x1_matricesEffectorSourcePath, 118);
        } while (index < count);
    }
    x1_DisposeRgVector(effector->units, x1_matricesEffectorSourcePath, 120);
}

/* Frees the units for the effector kind, then runs its destruct hook. */
static void _DestructEffector(MatrixEffector *effector) {
    void *identifier;

    identifier = effector->identifier;
    if (identifier == &s_inDoubleIdentifier) {
        _DestructDoubleEffector(effector);
    } else if (identifier == &s_inSingleIdentifier) {
        _DestructSingleEffector(effector);
    } else {
        x1_RgError(x1_matricesEffectorUnknownTypeMessage, x1_matricesEffectorSourcePath, 130);
    }
    if (effector->destruct != 0) {
        effector->destruct(effector);
    }
}

/* Runs one pass: start hook, then apply to each unit matrix and store it back. */
static void _SingleEffectorJob(MatrixEffector *effector) {
    unsigned int unit_count;
    unsigned int index;
    void *manipulator;
    void (*apply)();
    RgMatrix matrix;

    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 140);
    }
    if (effector->x1_start != 0) {
        effector->x1_start(effector);
    }

    if (effector->apply != 0) {
        apply = effector->apply;
        unit_count = x1_RgVectorSize(effector->units);
        if (effector->identifier != &s_inSingleIdentifier) {
            x1_assert_prog(x1_matricesEffectorAssertIsSingle, x1_matricesEffectorSourcePath, 149);
        }
        for (index = 0; index < unit_count; index++) {
            manipulator = x1_RgVectorIndex(effector->units, index, x1_matricesEffectorSourcePath, 152);
            _ManiGet(manipulator, matrix);
            apply(effector, matrix);
            _ManiSet(manipulator, matrix);
        }
    }
}

/* Runs one pass: start hook, then apply to each pair of unit matrices and store both back. */
static void _DoubleEffectorJob(MatrixEffector *effector) {
    unsigned int unit_count;
    unsigned int index;
    ManipulatorPair *pair;
    void (*apply)();
    RgMatrix first_matrix;
    RgMatrix second_matrix;

    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 162);
    }
    if (effector->x1_start != 0) {
        effector->x1_start(effector);
    }

    if (effector->apply != 0) {
        apply = effector->apply;
        unit_count = x1_RgVectorSize(effector->units);
        for (index = 0; index < unit_count; index++) {
            pair = x1_RgVectorIndex(effector->units, index, x1_matricesEffectorSourcePath, 173);
            _ManiGet(pair->first, first_matrix);
            _ManiGet(pair->second, second_matrix);
            apply(effector, first_matrix, second_matrix);
            _ManiSet(pair->first, first_matrix);
            _ManiSet(pair->second, second_matrix);
        }
    }
}

/* Stores the activity flag and calls the effector's set_activity hook. */
static void _EffectorSetActivity(MatrixEffector *effector, int activity) {
    void (*set_activity)(MatrixEffector *effector, int activity);

    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 187);
    }
    set_activity = effector->set_activity;
    effector->activity = activity;
    if (set_activity != 0) {
        set_activity(effector, activity);
    }
}

static void _EffectorAddUnit(MatrixEffector *effector, SkeMani *unit) {
    if (unit != 0) {
        x1_RgVectorPush(effector->units, unit);
    }
}

/* Allocates a pair record for two manipulators and appends it to the units. */
static void _EffectorAddDoubleUnit(MatrixEffector *effector, SkeMani *first, SkeMani *second) {
    ManipulatorPair *pair;

    pair = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(ManipulatorPair), x1_matricesEffectorSourcePath, 202);
    pair->first = first;
    pair->second = second;
    x1_RgVectorPush(effector->units, pair);
}

static void _EffectorJob(MatrixEffector *effector) {
    void (*job)(MatrixEffector *effector);

    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 214);
    }
    job = effector->job;
    if (job != 0) {
        job(effector);
    }
}

static void _InitSingleEffector(MatrixEffector *effector) {
    _InitEffector(effector);
    effector->identifier = &s_inSingleIdentifier;
    effector->job = _SingleEffectorJob;
}

static void _InitDoubleEffector(MatrixEffector *effector) {
    _InitEffector(effector);
    effector->identifier = &s_inDoubleIdentifier;
    effector->job = _DoubleEffectorJob;
}

/*
 * Moves the constraint weight up while the effector is active and down otherwise,
 * clamped to [0, 1]. Builds the root and constrained frames from the three manipulators.
 * Identity frames are used while any manipulator is missing.
 */
static void _ConstraintStartFunc(MatrixEffector *effector) {
    /* The hook slot passes the effector, which begins the constraint record. */
    MatrixConstraint *constraint = (MatrixConstraint *)effector;
    RgMatrix root_frame;
    RgMatrix top_frame;
    RgMatrix root_matrix;
    RgMatrix joint_matrix;
    RgMatrix top_matrix;
    RgVector direction;
    RgVector blended_axis;
    float bound;

    if (constraint->joint_manipulator == 0 || constraint->root_manipulator == 0 || constraint->top_manipulator == 0) {
        x1_XrgUnitMatrix(constraint->root_inverse);
        x1_XrgUnitMatrix(constraint->constrained_frame);
        return;
    }

    /* A pose made again for a picture between two logic frames leaves the weight as it is. */
    if (!x1_RgShownReplay) {
        if (constraint->effector.activity != 0) {
            constraint->weight += MATRIX_CONSTRAINT_WEIGHT_STEP;
        } else {
            constraint->weight -= MATRIX_CONSTRAINT_WEIGHT_STEP;
        }
        bound = 0.0f;
        if (bound > constraint->weight) {
            constraint->weight = 0.0f;
        } else {
            constraint->weight = constraint->weight > 1.0f ? 1.0f : constraint->weight;
        }
    }

    _ManiGet(constraint->root_manipulator, root_matrix);
    _ManiGet(constraint->joint_manipulator, joint_matrix);
    _ManiGet(constraint->top_manipulator, top_matrix);

    /* Root frame, aimed from the root toward the top manipulator. */
    x1_XrgSubVector(direction, &top_matrix[12], &root_matrix[12]);
    x1_XrgCalcMatrixXtoZ(root_frame, direction, &root_matrix[8]);
    x1_XrgCopyVector(&root_frame[12], &joint_matrix[12]);
    root_frame[15] = 1.0f;
    x1_XrgInvMatrix(constraint->root_inverse, root_frame);

    /* Blends the target-direction frame with the root frame by the weight. */
    x1_XrgSubVector(direction, constraint->point_to, &root_matrix[12]);
    x1_XrgCalcMatrixXtoZ(top_frame, direction, &root_matrix[8]);
    x1_XrgLinearIntpVector(direction, top_frame, root_frame, constraint->weight);
    x1_XrgCopyVector(blended_axis, &root_frame[4]);
    x1_XrgCalcMatrixXtoY(constraint->constrained_frame, direction, blended_axis);
    x1_XrgCopyVector(&constraint->constrained_frame[12], &joint_matrix[12]);
}

static void _ConstraintFunc(MatrixConstraint *constraint, RgMatrix matrix) {
    x1_XrgMulMatrix(matrix, constraint->root_inverse, matrix);
    x1_XrgMulMatrix(matrix, constraint->constrained_frame, matrix);
}

/* Frees the top, root and joint manipulators that the constraint holds. */
static void _ConstraintDestructFunc(MatrixEffector *effector) {
    /* The hook slot passes the effector, which begins the constraint record. */
    MatrixConstraint *constraint = (MatrixConstraint *)effector;
    if (constraint->top_manipulator != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), constraint->top_manipulator, x1_matricesEffectorSourcePath, 326);
    }
    if (constraint->root_manipulator != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), constraint->root_manipulator, x1_matricesEffectorSourcePath, 328);
    }
    if (constraint->joint_manipulator == 0) {
        return;
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), constraint->joint_manipulator, x1_matricesEffectorSourcePath, 330);
}

static void _InitConstraint(MatrixConstraint *constraint) {
    MatrixEffector *effector;

    effector = &constraint->effector;
    _InitSingleEffector(effector);
    effector->x1_start = _ConstraintStartFunc;
    effector->apply = _ConstraintFunc;
    effector->destruct = _ConstraintDestructFunc;
    constraint->root_manipulator = 0;
    constraint->joint_manipulator = 0;
    constraint->top_manipulator = 0;
    constraint->weight = 0.0f;
    x1_XrgUnitVector(constraint->point_to);
}

static MatrixConstraint *_CreateConstraint(void) {
    MatrixConstraint *constraint;

    constraint = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(MatrixConstraint), x1_matricesEffectorSourcePath, 352);
    if (constraint == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 353);
    }
    _InitConstraint(constraint);
    return constraint;
}

static void _ConstraintSetRoot(MatrixConstraint *constraint, SkeMani *root, SkeMani *joint) {
    if (constraint->root_manipulator != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), constraint->root_manipulator, x1_matricesEffectorSourcePath, 363);
    }
    if (constraint->joint_manipulator != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), constraint->joint_manipulator, x1_matricesEffectorSourcePath, 365);
    }
    constraint->root_manipulator = root;
    constraint->joint_manipulator = joint;
}

static void _ConstraintSetTop(MatrixConstraint *constraint, SkeMani *top) {
    if (constraint->top_manipulator != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), constraint->top_manipulator, x1_matricesEffectorSourcePath, 375);
    }
    constraint->top_manipulator = top;
}

static void _ConstraintGetPointTo(MatrixConstraint *constraint, RgVector output) {
    x1_XrgCopyVector(output, constraint->point_to);
}

static void _ConstraintSetPointTo(MatrixConstraint *constraint, RgVector input) {
    x1_XrgCopyVector(constraint->point_to, input);
}

/*
 * Refreshes the root and top matrices and their inverses. The combine weight rises
 * while the effector is active and falls otherwise, clamped to [0, 1].
 */
static void _CombineStartFunc(MatrixEffector *effector) {
    /* The hook slot passes the effector, which begins the combine record. */
    MatrixCombine *combine = (MatrixCombine *)effector;
    if (combine->root == 0)
        return;
    if (combine->top == 0)
        return;

    _ManiGet(combine->root, combine->root_matrix);
    _ManiGet(combine->top, combine->top_matrix);
    x1_XrgInvMatrix(combine->root_inverse, combine->root_matrix);
    x1_XrgInvMatrix(combine->top_inverse, combine->top_matrix);

    /* A pose made again for a picture between two logic frames leaves the weight as it is. */
    if (!x1_RgShownReplay) {
        float weight = 0.0f;
        float step = MATRIX_COMBINE_WEIGHT_RISE;
        float boundary;

        if (combine->effector.activity == 0)
            step = -MATRIX_COMBINE_WEIGHT_FALL;

        boundary = weight;
        weight = combine->weight + step;
        combine->weight = weight;
        if (weight < boundary) {
            combine->weight = boundary;
        } else {
            boundary = 1.0f;
            if (!(boundary < weight))
                boundary = weight;
            combine->weight = boundary;
        }
    }
}

/*
 * Blends the first matrix toward root * top^-1 * second by the combine weight, when
 * the weight is positive.
 */
static void _CombineFunc(MatrixCombine *combine, RgMatrix first, RgMatrix second) {
    RgMatrix transform;
    RgVector x_axis;
    RgVector y_axis;
    RgVector translation;

    if (combine->weight > 0.0f) {
        x1_XrgMulMatrix(transform, combine->top_inverse, second);
        x1_XrgMulMatrix(transform, combine->root_matrix, transform);
        x1_XrgLinearIntpVector(x_axis, transform, first, combine->weight);
        x1_XrgLinearIntpVector(y_axis, transform + 4, first + 4, combine->weight);
        x1_XrgLinearIntpVector(translation, transform + 12, first + 12, combine->weight);
        x1_XrgCalcMatrixXtoY(first, x_axis, y_axis);
        x1_XrgCopyVector(first + 12, translation);
    }
}

/* Frees the root and top manipulators that the combine holds. */
static void _CombineDestructFunc(MatrixEffector *effector) {
    /* The hook slot passes the effector, which begins the combine record. */
    MatrixCombine *combine = (MatrixCombine *)effector;
    if (combine->root != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), combine->root, x1_matricesEffectorSourcePath, 453);
    }
    if (combine->top == 0) {
        return;
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), combine->top, x1_matricesEffectorSourcePath, 455);
}

static void _InitCombine(MatrixCombine *combine) {
    if (combine == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 462);
    }
    _InitDoubleEffector(&combine->effector);
    combine->effector.x1_start = _CombineStartFunc;
    combine->effector.apply = _CombineFunc;
    combine->root = 0;
    combine->effector.destruct = _CombineDestructFunc;
    combine->top = 0;
}

MatrixCombine *x1_CreateRgMatEffCombine(void) {
    MatrixCombine *combine;

    combine = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(MatrixCombine), x1_matricesEffectorSourcePath, 475);
    _InitCombine(combine);
    return combine;
}

void x1_RgMatEffCombineSetRoot(MatrixCombine *combine, SkeMani *root, SkeMani *top) {
    if (combine->root != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), combine->root, x1_matricesEffectorSourcePath, 488);
    }
    combine->root = root;
    if (combine->top != 0) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), combine->top, x1_matricesEffectorSourcePath, 491);
    }
    combine->top = top;
}

void x1_RgMatricesEffectorSetActivity(MatrixEffector *effector, int activity) {
    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 500);
    }
    _EffectorSetActivity(effector, activity);
}

void x1_DisposeRgMatricesEffector(MatrixEffector *effector) {
    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 506);
    }
    _DestructEffector(effector);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), effector, x1_matricesEffectorSourcePath, 508);
}

void x1_RgMatricesEffectorAddManipulator(MatrixEffector *effector, SkeMani *unit) {
    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 513);
    }
    if (effector->identifier != &s_inSingleIdentifier) {
        x1_assert_prog(x1_matricesEffectorAssertIsSingle, x1_matricesEffectorSourcePath, 514);
    }
    _EffectorAddUnit(effector, unit);
}

void x1_RgMatricesEffectorAddDoubleMani(MatrixEffector *effector, SkeMani *first, SkeMani *second) {
    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 520);
    }
    if (effector->identifier != &s_inDoubleIdentifier) {
        x1_assert_prog(x1_matricesEffectorAssertIsDouble, x1_matricesEffectorSourcePath, 521);
    }
    _EffectorAddDoubleUnit(effector, first, second);
}

void x1_RgMatricesEffectorJob(MatrixEffector *effector) {
    if (effector == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 527);
    }
    _EffectorJob(effector);
}

MatrixConstraint *x1_CreateRgMatEffConstraint(void) {
    return _CreateConstraint();
}

void x1_RgMatEffConstraintSetRoot(MatrixConstraint *constraint, SkeMani *root, SkeMani *joint) {
    if (constraint == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 538);
    }
    _ConstraintSetRoot(constraint, root, joint);
}

void x1_RgMatEffConstraintSetTop(MatrixConstraint *constraint, SkeMani *top) {
    if (constraint == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 544);
    }
    _ConstraintSetTop(constraint, top);
}

void x1_RgMatEffConstraintSetTarget(MatrixConstraint *constraint, RgVector target) {
    if (constraint == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 550);
    }
    _ConstraintSetPointTo(constraint, target);
}

void x1_RgMatEffConstraintGetTarget(MatrixConstraint *constraint, RgVector target) {
    if (constraint == 0) {
        x1_assert_prog(x1_matricesEffectorAssertEffNotNil, x1_matricesEffectorSourcePath, 556);
    }
    _ConstraintGetPointTo(constraint, target);
}
