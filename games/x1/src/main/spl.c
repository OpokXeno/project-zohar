#include "common.h"
#include "shared.h"
#include "spl.h"
#include "main/spl.h"
#include "engine/zgs_console_float.h"

/* SplineState.first_key: low nibble is the key kind, high nibble how SPL_init2 weights the samples. */
#define SPL_KEY_KIND_MASK 0x0f
#define SPL_KEY_KIND_WEIGHTED 8 /* samples already carry their weights */
#define SPL_KEY_SCHEME_MASK 0xf0
#define SPL_KEY_SCHEME_LENGTH 0x00  /* cumulative sum of point vector lengths, setWeightLen */
#define SPL_KEY_SCHEME_LENGTH2 0x20 /* cumulative chord length between points, setWeightLen2 */
#define SPL_KEY_SCHEME_INDEX 0x30   /* sample index */
#define SPL_KEY_SCHEME_TIME 0x40    /* last_key frame time */

float x1_minCardinalInterval = 9.9999999747524271e-07f;

/*
 * Stores the samples and prepares the spline for weight_mode: 1 builds the cardinal
 * coefficients, 2 weights the points by accumulated length, 3 does both.
 */
void x1_SPL_init(SplineState *spline, unsigned int weight_mode, const float *samples, unsigned int sample_count,
                 unsigned int component_count) {
    spline->component_count = component_count;
    spline->weight_mode = (unsigned short)weight_mode;
    spline->samples = samples;
    spline->sample_count = (unsigned short)sample_count;

    switch ((int)weight_mode) {
    case 0: return;
    case 1: SPL_cardinalInit(spline); return;
    case 2: setWeightLen((SplinePoint *)samples, (int)sample_count); return;
    case 3:
        setWeightLen((SplinePoint *)samples, (int)sample_count);
        SPL_cardinalInit(spline);
        break;
    default: break;
    }
}

/* Sets each point's weight to the sum of the chord lengths between consecutive points before it. */
static void setWeightLen2(SplinePoint *points, int count) {
    int index = 4;
    int limit = count << 2;
    float weight = 0.0f;
    SplinePoint *current;

    points->weight = weight;
    if (index < limit) {
        current = points + 1;
        while (index < limit) {
            Vector4 difference;
            float length;

            difference.x = current->x - current[-1].x;
            difference.y = current->y - current[-1].y;
            difference.z = current->z - current[-1].z;
            current->weight = weight;
            x1_xglVectorLength(&length, &difference);
            weight += length;
            index += 4;
            ++current;
        }
    }
}

/* Sets each point's weight to the sum of the vector lengths of the points before it. */
static void setWeightLen(SplinePoint *points, int count) {
    int index = 0;
    int limit = count << 2;
    float weight = 0.0f;
    SplinePoint *current;

    if (index < limit) {
        current = points;

        while (index < limit) {
            Vector4 point;
            float length;

            current->weight = weight;
            point.x = current->x;
            point.y = current->y;
            point.z = current->z;
            x1_xglVectorLength(&length, &point);
            weight += length;
            index += 4;
            ++current;
        }
    }
}

/* Gives the points weights from 0 up to duration in equal steps. */
static void setWeightTime(SplinePoint *points, int count, float duration) {
    int index = 0;
    int limit = count << 2;
    float weight = 0.0f;
    float step = zgs_console_div(duration, (float)(count - 1));

    while (index < limit) {
        index += 4;
        points->weight = weight;
        weight += step;
        ++points;
    }
}

/* Gives the points their index as weight: 0, 1, 2, ... */
static void setWeightIndex(SplinePoint *points, int count) {
    int index = 0;
    int limit = count << 2;
    float weight = 0.0f;

    while (index < limit) {
        index += 4;
        points->weight = weight;
        weight += 1.0f;
        ++points;
    }
}

/*
 * Sets up a spline over samples: weights the points by the scheme in first_key unless they
 * already carry weights, then prepares the coefficients for interpolation_mode.
 */
void x1_SPL_init2(SplineState *spline, int interpolation_mode, float *samples, int sample_count,
                  unsigned int component_count) {
    if ((spline->first_key & SPL_KEY_KIND_MASK) != SPL_KEY_KIND_WEIGHTED) {
        unsigned short weight_scheme = spline->first_key & SPL_KEY_SCHEME_MASK;
        interpolation_mode += 2;
        switch (weight_scheme) {
        case SPL_KEY_SCHEME_LENGTH: setWeightLen((SplinePoint *)samples, sample_count); break;
        case SPL_KEY_SCHEME_LENGTH2: setWeightLen2((SplinePoint *)samples, sample_count); break;
        case SPL_KEY_SCHEME_TIME:
            setWeightTime((SplinePoint *)samples, sample_count, (float)(short)spline->last_key);
            break;
        case SPL_KEY_SCHEME_INDEX: setWeightIndex((SplinePoint *)samples, sample_count); break;
        }
    }
    spline->first_key = spline->first_key & SPL_KEY_KIND_MASK;
    spline->samples = samples;
    spline->sample_count = sample_count;
    spline->component_count = component_count;
    spline->weight_mode = interpolation_mode;
    switch (interpolation_mode) {
    case 3:
    case 1: SPL_cardinalInit(spline); break;
    case 2:
    case 0: return;
    }
}

/* Builds the cardinal spline terms (linear, quadratic, cubic) of every component from the samples. */
static void SPL_cardinalInit(SplineState *spline) {
    /* The original kept these tables in the processor's scratchpad memory. Only the
     * calling thread uses them during one call. */
    static struct SplineWorkspace workspace_storage;
    struct SplineWorkspace *workspace = &workspace_storage;
    float *next_curvature_cell;
    int component = 0;
    float *linear = spline->coefficients[SPL_LINEAR_TERM];
    float *quadratic = spline->coefficients[SPL_QUADRATIC_TERM];
    float *cubic = spline->coefficients[SPL_CUBIC_TERM];
    unsigned short sample_count = spline->sample_count;
    int components = spline->component_count;
    const float *samples = spline->samples;
    int last = (short)sample_count - 1;
    int penultimate;
    int final_interval;

    if (components <= 0)
        return;
    penultimate = (short)sample_count - 2;
    final_interval = last - 1;
    do {
        int segment;
        float *last_curvature = &workspace->second_derivative[last];

        {
            /* Build the interval and slope tables, then forward-eliminate the system. */
            segment = 0;
            if (segment < last) {
                unsigned int stride = spline->component_count + 1;
                do {
                    int current = segment * stride;
                    int next = (segment + 1) * stride;
                    float interval = samples[next] - samples[current];

                    workspace->interval[segment] = interval;
                    if (interval == 0.0f)
                        workspace->interval[segment] = x1_minCardinalInterval;
                    workspace->slope[segment] = zgs_console_div(
                        samples[next + component + 1] - samples[current + component + 1], workspace->interval[segment]);
                } while (++segment < last);
            }

            workspace->diagonal[0] = (workspace->interval[0] + workspace->interval[1]) * 2.0f;
            workspace->right_hand_side[0] = (workspace->slope[1] - workspace->slope[0]) * 6.0f;
            for (segment = 1; segment < last; ++segment) {
                float previous_interval = workspace->interval[segment - 1];
                float previous_diagonal = workspace->diagonal[segment - 1];

                workspace->diagonal[segment] =
                    (workspace->interval[segment] + previous_interval) * 2.0f -
                    zgs_console_div(previous_interval * previous_interval, previous_diagonal);
                workspace->right_hand_side[segment] =
                    (workspace->slope[segment] - workspace->slope[segment - 1]) * 6.0f -
                    zgs_console_div(previous_interval * workspace->right_hand_side[segment - 1], previous_diagonal);
            }
        }

        /* Back-substitute for the second derivatives. */
        workspace->second_derivative[0] = 0.0f;
        *last_curvature = 0.0f;
        for (segment = penultimate; segment > 0; --segment) {
            workspace->second_derivative[segment] =
                zgs_console_div(workspace->right_hand_side[segment] -
                                    workspace->interval[segment] * workspace->second_derivative[segment + 1],
                                workspace->diagonal[segment]);
        }

        /* Derive the quadratic, linear and cubic terms of each segment for this component. */
        segment = 0;
        if (segment <= final_interval) {
            float (*curvatures)[32] = &workspace->second_derivative;
            do {
                unsigned int stride = (unsigned int)components + 1;
                int index = segment * stride + component;
                float *second_derivative = &(*curvatures)[segment];
                float interval;
                float difference;

                quadratic[index] = second_derivative[0] * 0.5f;
                next_curvature_cell = &second_derivative[1];
                interval = workspace->interval[segment];
                difference = samples[(segment + 1) * stride + component + 1] - samples[index + 1];
                linear[index] = (-interval / 6.0f) * *next_curvature_cell - (interval / 3.0f) * second_derivative[0] +
                                zgs_console_div(1.0f, interval) * difference;
                {
                    float next_curvature = *next_curvature_cell;
                    float current_curvature = (*curvatures)[segment];
                    float curvature_change = next_curvature - current_curvature;

                    cubic[index] = zgs_console_div(1.0f, workspace->interval[segment] * 6.0f) * curvature_change;
                }
            } while (++segment <= penultimate);
        }
        ++component;
    } while (component < components);
}

/* Returns the value of component index (0-based) at frame. Returns 0 for weight modes other than 0 and 1. */
float x1_SPL_getValue(void *spline, int index, float frame) {
    SplineState *state = spline;
    const float *samples = state->samples;
    const float *time;
    const float *row_base;
    unsigned int components = state->component_count;
    const float *linear = state->coefficients[SPL_LINEAR_TERM];
    const float *quadratic = state->coefficients[SPL_QUADRATIC_TERM];
    const float *cubic = state->coefficients[SPL_CUBIC_TERM];
    int last = (short)state->sample_count - 1;
    int selection;
    int sample_offset = last * (components + 1);
    float distance = 0.0f;

    ++index;
    if (frame <= samples[0])
        return samples[index];
    if (samples[sample_offset] <= frame)
        return samples[sample_offset + index];
    row_base = samples;
    /* Mode 0 searches forward for the bracketing samples; mode 1 walks back from the last sample. */
    selection = (short)state->weight_mode;
    switch (selection) {
    case 0: {
        int upper_offset;
        float value;
        float difference;

        time = (const float *)((const unsigned char *)row_base + components * sizeof(float));
        selection = 1;
        if (time[1] <= frame) {
            do {
                if (frame == row_base[selection * (components + 1)])
                    return row_base[selection * (components + 1) + index];
                ++selection;
            } while (row_base[selection * (components + 1)] <= frame);
        }
        upper_offset = selection * (components + 1);
        sample_offset = (selection - 1) * (components + 1);
        distance = zgs_console_div(frame - row_base[sample_offset], row_base[upper_offset] - row_base[sample_offset]);
        value = row_base[sample_offset + index];
        difference = row_base[upper_offset + index] - value;
        return value + distance * difference;
    }
    case 1: {
        int component_offset;
        unsigned int component_bytes;
        float value;
        float difference;
        float sample_time;

        if ((selection = last) >= 0) {
            component_bytes = components * sizeof(float);
            time = row_base + selection * (components + 1) + 1;
            while (selection >= 0) {
                sample_time = *--time;
                distance = frame - sample_time;
                if (distance >= 0.0f)
                    break;
                time = (const float *)((const unsigned char *)time - component_bytes);
                --selection;
            }
        }
        sample_offset = selection * (components + 1);
        component_offset = sample_offset + index;
        value = row_base[component_offset];
        difference = linear[component_offset - 1] +
                     distance * (quadratic[component_offset - 1] + distance * cubic[component_offset - 1]);
        return value + distance * difference;
    }
    default: return 0.0f;
    }
}

/* Writes the x, y and z spline values at frame into destination, after easing frame by first_key. */
void x1_SPL_getValueXYZ(float *destination, void *state, float frame) {
    const SplineState *spline = state;
    int components;
    unsigned int stride;
    int last;
    int end;
    float elapsed;
    float weight;
    const float *samples;
    const float (*linear)[96];
    const float (*quadratic)[96];
    const float (*cubic)[96];
    unsigned int sample_count;
    int segment;
    int row_index;
    short easing_mode;
    short weight_mode;

    components = spline->component_count;
    stride = spline->component_count + 1;
    last = (short)spline->sample_count - 1;
    end = last * stride;
    elapsed = 0.0f;
    samples = spline->samples;
    linear = &spline->coefficients[SPL_LINEAR_TERM];
    quadratic = &spline->coefficients[SPL_QUADRATIC_TERM];
    cubic = &spline->coefficients[SPL_CUBIC_TERM];
    sample_count = spline->sample_count;

    /* Ease frame with the curve selected by first_key (modes 0 to 3). The products and the
     * quotient follow the console's float unit: a spline of one key has last_key 0, the
     * console's 1 / 0 is the largest float and frame 0 times it is 0, so the spline gives its
     * first key. IEEE arithmetic would give infinity, then NaN for frame 0. */
    easing_mode = spline->first_key;
    switch (easing_mode) {
    case 0: {
        float inverse = zgs_console_div(1.0f, (float)(short)spline->last_key);
        weight = zgs_console_mul(frame, inverse);
        frame = zgs_console_mul(zgs_console_mul(weight, weight), samples[end]);
        break;
    }
    case 1: {
        float duration = samples[end];
        float inverse = zgs_console_div(1.0f, (float)(short)spline->last_key);
        weight = 1.0f - zgs_console_mul(frame, inverse);
        frame = duration - zgs_console_mul(zgs_console_mul(weight, weight), duration);
        break;
    }
    case 2: {
        float inverse = zgs_console_div(1.0f, (float)(short)spline->last_key);
        weight = zgs_console_mul(frame, inverse);
        frame = zgs_console_mul(weight, samples[end]);
        break;
    }
    case 3: {
        float square = zgs_console_mul(frame, frame);
        float inverse = zgs_console_div(1.0f, (float)(short)spline->last_key);
        float inverse_square = zgs_console_mul(inverse, inverse);
        float rise = zgs_console_mul(zgs_console_mul(square, 3.0f), inverse_square);
        float fall = zgs_console_mul(zgs_console_mul(2.0f, zgs_console_mul(zgs_console_mul(square, frame), inverse_square)),
                                    inverse);
        frame = zgs_console_mul(samples[end], rise - fall);
        break;
    }
    }

    if (frame <= samples[0]) {
        destination[0] = samples[1];
        destination[1] = samples[2];
        destination[2] = samples[3];
        return;
    }
    if (samples[end] <= frame) {
        destination[0] = samples[end + 1];
        destination[1] = samples[end + 2];
        destination[2] = samples[end + 3];
        return;
    }

    /* Modes 0 and 2 interpolate linearly between samples; modes 1 and 3 use the cubic terms. */
    weight_mode = (short)spline->weight_mode;
    switch (weight_mode) {
    case 0:
    case 2: {
        segment = 1;
        while (samples[segment * (components + 1)] <= frame) {
            if (frame == samples[segment * (components + 1)]) {
                destination[0] = samples[segment * (components + 1) + 1];
                destination[1] = samples[segment * (components + 1) + 2];
                destination[2] = samples[segment * (components + 1) + 3];
                return;
            }
            ++segment;
        }
        row_index = segment * stride;
        end = (segment - 1) * stride;
        elapsed = zgs_console_div(frame - samples[end], samples[row_index] - samples[end]);
        for (segment = 0; segment < components; ++segment) {
            float difference = samples[row_index + segment + 1] - samples[end + segment + 1];
            destination[segment] = samples[end + segment + 1] + difference * elapsed;
        }
        return;
    }
    case 1:
    case 3:
        segment = (short)sample_count - 1;
        if (segment >= 0) {
            elapsed = frame - samples[segment * ((unsigned int)components + 1)];
            if (!(elapsed >= 0.0f)) {
                do {
                    --segment;
                    if (segment < 0)
                        break;
                    elapsed = frame - samples[segment * ((unsigned int)components + 1)];
                } while (!(elapsed >= 0.0f));
            }
        }
        row_index = segment * stride;
        for (segment = 0; segment < components; ++segment) {
            int index = segment + row_index;
            destination[segment] =
                samples[index + 1] +
                elapsed * ((*linear)[index] + elapsed * ((*quadratic)[index] + elapsed * (*cubic)[index]));
        }
        return;
    }
}
