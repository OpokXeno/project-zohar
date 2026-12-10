/*
 * Walks the model twins of the render pack (x1_model_twin.h) and fails on an infinity or a NaN in
 * any vertex array: positions, second texture coordinates, normals, float colors, face normals,
 * joint weights and morph targets. The converter writes the words the console reads as numbers near
 * 2^128 as finite stand-ins (x1_model_twin.cpp, wide_normals), so none may reach the renderer.
 *
 * Usage: test_x1_float_data_scan [render.zpk]
 * Exit code 77 means that the render pack is not there and the test was skipped.
 */
#include "zohar/zfs.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

static uint32_t word_at(const unsigned char *bytes, size_t index) {
    uint32_t word;
    memcpy(&word, bytes + index * 4, 4);
    return word;
}

/* The vertex arrays of a model twin of version 2 that hold floats: the section index and the
 * floats per element (positions, second coordinates, normals, float colors, face normals,
 * joint weights, morph targets). */
static const struct {
    int section;
    int floats;
    const char *name;
} kTwinFloatArrays[] = {{4, 4, "positions"},    {5, 1, "second coordinates"}, {6, 3, "normals"},
                        {7, 4, "float colors"}, {10, 3, "face normals"},     {12, 4, "joint weights"},
                        {13, 4, "morph targets"}};
#define TWIN_ARRAYS ((int)(sizeof(kTwinFloatArrays) / sizeof(kTwinFloatArrays[0])))
#define TWIN_HEADER 0x108
#define TWIN_SECTIONS_AT 0x88

/* The words of a model twin's vertex arrays that are an infinity or a NaN, by array. Returns
 * -1 when the twin's sections lie outside its bytes. */
static int64_t twin_nonfinite(const unsigned char *bytes, size_t size, uint64_t counts[TWIN_ARRAYS],
                              uint64_t *words) {
    int64_t total = 0;
    int a;

    if (size < TWIN_HEADER)
        return -1;
    for (a = 0; a < TWIN_ARRAYS; a++) {
        uint32_t offset = word_at(bytes, (TWIN_SECTIONS_AT + 8 * (size_t)kTwinFloatArrays[a].section) / 4);
        uint32_t count = word_at(bytes, (TWIN_SECTIONS_AT + 8 * (size_t)kTwinFloatArrays[a].section + 4) / 4);
        uint64_t n = (uint64_t)count * (uint64_t)kTwinFloatArrays[a].floats;
        uint64_t k;

        if (count == 0)
            continue;
        if ((offset & 3) != 0 || offset > size || n > (size - offset) / 4)
            return -1;
        *words += n;
        for (k = 0; k < n; k++) {
            float value;

            memcpy(&value, bytes + offset + k * 4, 4);
            if (!isfinite(value)) {
                counts[a]++;
                total++;
            }
        }
    }
    return total;
}

/* Walks the model twins of a render pack. Returns the number of twins with a non-finite
 * vertex value, or -1 when the pack cannot be opened. */
static int64_t scan_twins(const char *path) {
    int error = 0;
    ZpkPack *pack = zpk_open(path, &error);
    uint64_t entries;
    uint64_t index;
    unsigned char *buffer = 0;
    size_t capacity = 0;
    uint64_t twins = 0;
    uint64_t words = 0;
    int64_t bad_twins = 0;
    uint64_t counts[TWIN_ARRAYS] = {0};
    int a;

    if (pack == 0)
        return -1;
    entries = zpk_entry_count(pack);
    for (index = 0; index < entries; index++) {
        ZpkEntryInfo info;
        int64_t found;

        if (zpk_entry_info(pack, index, &info) != 0 || info.size < TWIN_HEADER)
            continue;
        if (info.size > capacity) {
            free(buffer);
            capacity = (size_t)info.size;
            buffer = (unsigned char *)malloc(capacity);
            if (buffer == 0) {
                zpk_close(pack);
                return -1;
            }
        }
        if (zpk_read(pack, index, 0, buffer, 4) != 0 || memcmp(buffer, "ZMD1", 4) != 0 ||
            zpk_read(pack, index, 0, buffer, (size_t)info.size) != 0)
            continue;
        twins++;
        found = twin_nonfinite(buffer, (size_t)info.size, counts, &words);
        if (found < 0) {
            printf("twin %s: the sections lie outside its bytes\n", info.key);
            bad_twins++;
        } else if (found > 0) {
            printf("twin %s: %lld non-finite words in its vertex arrays\n", info.key, (long long)found);
            bad_twins++;
        }
    }
    free(buffer);
    zpk_close(pack);
    printf("render pack %s: %llu model twins, %llu vertex array words\n", path, (unsigned long long)twins,
           (unsigned long long)words);
    for (a = 0; a < TWIN_ARRAYS; a++)
        if (counts[a])
            printf("  %s: %llu non-finite words\n", kTwinFloatArrays[a].name, (unsigned long long)counts[a]);
    if (twins == 0) {
        printf("render pack %s holds no model twin\n", path);
        return 1;
    }
    return bad_twins;
}

int main(int argc, char **argv) {
    const char *render_path = argc > 1 ? argv[1] : X1_TEST_RENDER_PACK;
    FILE *probe = fopen(render_path, "rb");
    int64_t bad_twins;

    if (!probe) {
        printf("pack %s not found, skipped\n", render_path);
        return 77;
    }
    fclose(probe);

    bad_twins = scan_twins(render_path);
    if (bad_twins < 0) {
        printf("FAILED: the render pack %s cannot be read\n", render_path);
        return 1;
    }
    if (bad_twins > 0) {
        printf("FAILED: %lld model twins carry an infinity or a NaN in a vertex array\n", (long long)bad_twins);
        return 1;
    }
    return 0;
}
