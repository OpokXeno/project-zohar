/* The collision and layout queries of main/Undulate.c against the collision files of the
 * user's pack: the first field map MC_VOK21 and the largest file of the disc, MC_KAS10.
 *
 * The expected values come from an independent walk of the file bytes written here from
 * the layout in documentation/formats/maps-and-field-data.md ("Collision and layout data"):
 *   - a 20-byte head: type 2, the counts of direct headers, second headers and locator
 *     groups, and the file offsets of the four tables, which follow each other
 *   - 20-byte mesh headers: triangle count, identifier and the offsets of the vertices,
 *     the normals, the triangles and the attribute table
 *   - 8-byte group entries (first identifier, count, offset of 16-byte locators)
 *   - 8-byte record entries (count, offset of mesh headers), ended by a negative count
 *   - 24-byte triangles: attribute index, plane offset, three vertex offsets, the normal
 *     offset and three neighbour offsets (-1 for an open edge)
 * The floor height at (x, z) is (planeOffset - nx * x - nz * z) / ny. A point is inside a
 * triangle when its three edge orientations in the x/z plane are zero or negative.
 *
 * The game code must answer from the file as loaded: the bytes are hashed before the
 * file is installed and after the last query.
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/Undulate.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK

float x1_UnduCheck(float *sample, void *move, UnduParam *param);
void x1_UnduParamInit(UnduParam *param);

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 40)                                                                                         \
                printf("FAILED line %d: %s\n", __LINE__, #condition);                                                  \
        }                                                                                                              \
    } while (0)

static ZfsSystem *files;
static ZmemScope *scope;

/* ---- The independent reader ---- */
static const unsigned char *bytes;
static int byte_count;

static unsigned int rd8(int offset) {
    return bytes[offset];
}
static unsigned int rd16(int offset) {
    return bytes[offset] | (bytes[offset + 1] << 8);
}
static int rds16(int offset) {
    return (int16_t)rd16(offset);
}
static unsigned int rd32(int offset) {
    return rd16(offset) | (rd16(offset + 2) << 16);
}
static float rdf(int offset) {
    unsigned int bits = rd32(offset);
    float value;

    memcpy(&value, &bits, 4);
    return value;
}

static uint64_t hash_bytes(const unsigned char *data, int size) {
    uint64_t hash = 0xcbf29ce484222325ull;
    int index;

    for (index = 0; index < size; index++) {
        hash ^= data[index];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

/* One mesh, read from its 20-byte header at `header`. */
typedef struct Mesh {
    int header;
    int count;
    int identifier;
    int vertices;
    int normals;
    int triangles;
    int attributes;
} Mesh;

static Mesh mesh_at(int header) {
    Mesh mesh;

    mesh.header = header;
    mesh.count = (int)rd16(header);
    mesh.identifier = (int)rd16(header + 2);
    mesh.vertices = (int)rd32(header + 4);
    mesh.normals = (int)rd32(header + 8);
    mesh.triangles = (int)rd32(header + 12);
    mesh.attributes = (int)rd32(header + 16);
    return mesh;
}

typedef struct Triangle {
    double x[3], y[3], z[3];
    double nx, ny, nz, plane;
    int neighbor[3];
    int attribute_index;
    int usable; /* clockwise with an area, with a normal that gives a height */
} Triangle;

static Triangle triangle_at(const Mesh *mesh, int index) {
    Triangle triangle;
    int at = mesh->triangles + 24 * index;
    int corner;
    int normal = mesh->normals + (int)rd16(at + 14);
    double area;

    triangle.attribute_index = (int)rd16(at);
    triangle.plane = rdf(at + 4);
    for (corner = 0; corner < 3; corner++) {
        int vertex = mesh->vertices + (int)rd16(at + 8 + 2 * corner);

        triangle.x[corner] = rdf(vertex);
        triangle.y[corner] = rdf(vertex + 4);
        triangle.z[corner] = rdf(vertex + 8);
        triangle.neighbor[corner] = rds16(at + 16 + 2 * corner);
    }
    triangle.nx = rdf(normal);
    triangle.ny = rdf(normal + 4);
    triangle.nz = rdf(normal + 8);
    area = (triangle.x[1] - triangle.x[0]) * (triangle.z[2] - triangle.z[0]) -
           (triangle.x[2] - triangle.x[0]) * (triangle.z[1] - triangle.z[0]);
    triangle.usable = isfinite(triangle.nx) && isfinite(triangle.ny) && isfinite(triangle.nz) &&
                      fabs(triangle.ny) > 0.05 && fabs(area) > 1e-3;
    return triangle;
}

/* Orientation of (p, a, b) in the x/z plane, the sign the documentation gives. */
static double orient(double px, double pz, double ax, double az, double bx, double bz) {
    return px * az + ax * bz + bx * pz - px * bz - ax * pz - bx * az;
}

/* 1 inside, 0 outside, -1 too close to an edge to tell in single precision. */
static int inside(const Triangle *triangle, double px, double pz) {
    int corner;
    int result = 1;

    for (corner = 0; corner < 3; corner++) {
        int next = (corner + 1) % 3;
        double value = orient(px, pz, triangle->x[corner], triangle->z[corner], triangle->x[next], triangle->z[next]);
        double size = fabs(px) + fabs(pz) + fabs(triangle->x[corner]) + fabs(triangle->z[corner]) +
                      fabs(triangle->x[next]) + fabs(triangle->z[next]);
        double margin = 1e-5 * (1.0 + size * size);

        if (value >= margin)
            return 0;
        if (value > -margin)
            result = -1;
    }
    return result;
}

static double height_at(const Triangle *triangle, double px, double pz) {
    return (triangle->plane - triangle->nx * px - triangle->nz * pz) / triangle->ny;
}

static int close_to(double actual, double expected) {
    return fabs(actual - expected) <= 2e-3 * (1.0 + fabs(expected));
}

/* Attribute value (low word) of a triangle. */
static unsigned int attribute_of(const Mesh *mesh, const Triangle *triangle) {
    return rd32(mesh->attributes + 8 * triangle->attribute_index);
}

/*
 * The brute-force reference at a point: how many triangles of the mesh hold it, the
 * highest of their heights, the index of the last one. Returns 0 when the point cannot
 * be used (too close to an edge, or on a triangle that gives no height).
 */
static int reference(const Mesh *mesh, double px, double pz, int *holders, double *highest, int *holder) {
    int index;

    *holders = 0;
    *highest = -1e30;
    *holder = -1;
    for (index = 0; index < mesh->count; index++) {
        Triangle triangle = triangle_at(mesh, index);
        int state = inside(&triangle, px, pz);

        if (state < 0)
            return 0;
        if (state == 0)
            continue;
        if (!triangle.usable)
            return 0;
        (*holders)++;
        *holder = index;
        if (height_at(&triangle, px, pz) > *highest)
            *highest = height_at(&triangle, px, pz);
    }
    return 1;
}

/* ---- Totals for the report ---- */
typedef struct Totals {
    int meshes;
    int triangles;
    int locators;
    int records;
    int floor_points;
    int single_points;
    int open_edges;
    int clipped;
    int crossings;
    int attribute_walls;
    int misses;
} Totals;

/* Floor queries on one mesh. `header` is what the game returned for it, or null for the default mesh. */
static void check_floor(const Mesh *mesh, LayoutHeader *header, Totals *totals, int step) {
    int index;

    for (index = 0; index < mesh->count; index += step) {
        Triangle triangle = triangle_at(mesh, index);
        double px = (triangle.x[0] + triangle.x[1] + triangle.x[2]) / 3.0;
        double pz = (triangle.z[0] + triangle.z[1] + triangle.z[2]) / 3.0;
        int holders, holder;
        double highest;
        UnduParam param;
        float sample[4];
        float height;

        if (!triangle.usable || inside(&triangle, px, pz) != 1)
            continue;
        if (!reference(mesh, px, pz, &holders, &highest, &holder) || holders == 0)
            continue;

        /* The highest floor at or below a sample far above the map. */
        x1_UnduParamInit(&param);
        param.attrMask = UNDU_QUERY_FLOOR_BELOW;
        param.header = header;
        sample[0] = (float)px;
        sample[1] = 1.0e6f;
        sample[2] = (float)pz;
        sample[3] = 1.0f;
        height = x1_UnduCheck(sample, 0, &param);
        CHECK(isfinite(height));
        CHECK(close_to(height, highest));
        CHECK(param.height == height);
        CHECK(param.queryFlags != 0);
        totals->floor_points++;

        if (holders == 1) {
            /* One floor only: every kind of query returns its height, and the query block
             * names the triangle by its place in the file and carries its attribute. */
            x1_UnduParamInit(&param);
            param.header = header;
            height = x1_UnduCheck(sample, 0, &param);
            CHECK(close_to(height, height_at(&triangle, px, pz)));
            CHECK(param.queryFlags == mesh->triangles + 24 * index);
            CHECK(param.attribute == attribute_of(mesh, &triangle));
            CHECK(param.resultFlags == 0);
            if (header == 0) {
                CHECK(close_to(x1_UnduGet((float)px, (float)pz), height_at(&triangle, px, pz)));
                CHECK(close_to(x1_UnduGet2(0, (float)px, (float)pz), height_at(&triangle, px, pz)));
            }
            totals->single_points++;
        }
    }
}

/* Moves from the middle of a triangle across each of its edges. */
static void check_moves(const Mesh *mesh, LayoutHeader *header, Totals *totals, int step) {
    int index;

    for (index = 0; index < mesh->count; index += step) {
        Triangle triangle = triangle_at(mesh, index);
        double px = (triangle.x[0] + triangle.x[1] + triangle.x[2]) / 3.0;
        double pz = (triangle.z[0] + triangle.z[1] + triangle.z[2]) / 3.0;
        int holders, holder, edge;
        double highest;

        if (!triangle.usable || inside(&triangle, px, pz) != 1)
            continue;
        if (!reference(mesh, px, pz, &holders, &highest, &holder) || holders != 1)
            continue;
        for (edge = 0; edge < 3; edge++) {
            int next = (edge + 1) % 3;
            double mx = (triangle.x[edge] + triangle.x[next]) / 2.0;
            double mz = (triangle.z[edge] + triangle.z[next]) / 2.0;
            double length = sqrt((mx - px) * (mx - px) + (mz - pz) * (mz - pz));
            UnduParam param;
            float sample[4];
            float move[4];
            float height;

            if (length < 0.05)
                continue;
            sample[0] = (float)px;
            sample[1] = (float)highest;
            sample[2] = (float)pz;
            sample[3] = 1.0f;
            if (triangle.neighbor[edge] == -1) {
                /* An open edge always stops a move. In block mode the query reports no
                 * floor and the edge it met. */
                double tx = px + (mx - px) * 1.5;
                double tz = pz + (mz - pz) * 1.5;

                x1_UnduParamInit(&param);
                param.attrMask = UNDU_QUERY_MODE_BLOCK;
                param.header = header;
                move[0] = (float)(tx - px);
                move[1] = 0.0f;
                move[2] = (float)(tz - pz);
                move[3] = 0.0f;
                height = x1_UnduCheck(sample, move, &param);
                CHECK(height == UNDU_NO_HEIGHT);
                CHECK(param.resultFlags == edge + 1);
                CHECK(param.queryFlags == 0);
                totals->open_edges++;

                /* In clip mode the move ends just before the edge, still on the triangle. */
                sample[0] = (float)px;
                sample[1] = (float)highest;
                sample[2] = (float)pz;
                x1_UnduParamInit(&param);
                param.attrMask = UNDU_QUERY_MODE_CLIP;
                param.header = header;
                height = x1_UnduCheck(sample, move, &param);
                if (inside(&triangle, sample[0], sample[2]) != 0) {
                    double done = sqrt((sample[0] - px) * (sample[0] - px) + (sample[2] - pz) * (sample[2] - pz));

                    CHECK(param.resultFlags == edge + 1);
                    CHECK(param.queryFlags == mesh->triangles + 24 * index);
                    CHECK(close_to(height, height_at(&triangle, sample[0], sample[2])));
                    CHECK(done < length + 1e-3 && done > length * 0.9 - 2e-3);
                    totals->clipped++;
                }
            } else {
                /* A step just across a shared edge lands on the neighbour, unless the
                 * neighbour is a wall for the query's wall mode. */
                int other_index = triangle.neighbor[edge] / 24;
                Triangle other = triangle_at(mesh, other_index);
                double ox = (other.x[0] + other.x[1] + other.x[2]) / 3.0;
                double oz = (other.z[0] + other.z[1] + other.z[2]) / 3.0;
                double tx = mx + (ox - mx) * 0.2;
                double tz = mz + (oz - mz) * 0.2;
                int other_holders, other_holder;
                double other_highest;
                unsigned int attribute = attribute_of(mesh, &other);

                if (!other.usable || inside(&other, tx, tz) != 1)
                    continue;
                if (!reference(mesh, tx, tz, &other_holders, &other_highest, &other_holder) || other_holders != 1)
                    continue;
                move[0] = (float)(tx - px);
                move[1] = 0.0f;
                move[2] = (float)(tz - pz);
                move[3] = 0.0f;
                x1_UnduParamInit(&param);
                param.attrMask = UNDU_QUERY_MODE_BLOCK;
                param.header = header;
                height = x1_UnduCheck(sample, move, &param);
                CHECK(close_to(height, other_highest));
                CHECK(param.queryFlags == mesh->triangles + 24 * other_index);
                CHECK(param.attribute == attribute);
                CHECK(param.resultFlags == 0);
                CHECK(fabs(sample[0] - tx) < 1e-3 && fabs(sample[2] - tz) < 1e-3);
                totals->crossings++;

                if (attribute & 1) {
                    /* Attribute bit 0 is a wall for wall mode 1 (query flag 0x100). */
                    sample[0] = (float)px;
                    sample[1] = (float)highest;
                    sample[2] = (float)pz;
                    x1_UnduParamInit(&param);
                    param.attrMask = UNDU_QUERY_MODE_BLOCK | 0x100;
                    param.header = header;
                    height = x1_UnduCheck(sample, move, &param);
                    CHECK(height == UNDU_NO_HEIGHT);
                    CHECK(param.resultFlags == edge + 1);
                    totals->attribute_walls++;
                }
            }
        }
    }
}

static void check_file(const char *path, int step) {
    ZfsFile *file = zfs_open(files, path);
    unsigned char *data;
    unsigned char *copy;
    uint64_t before;
    Totals totals;
    int direct_count, second_count, group_count;
    int direct, second, groups, records;
    int index, entry;
    Mesh first;
    double low_x = 1e30, high_x = -1e30, low_z = 1e30, high_z = -1e30;

    memset(&totals, 0, sizeof(totals));
    if (!file) {
        printf("%s is not in the pack\n", path);
        failures++;
        return;
    }
    byte_count = (int)zfs_size(file);
    data = zmem_alloc(scope, (size_t)byte_count + 16, 16, path);
    copy = malloc((size_t)byte_count);
    if (!data || !copy || zfs_read(file, 0, data, byte_count) != 0) {
        printf("cannot read %s\n", path);
        failures++;
        zfs_close(file);
        return;
    }
    zfs_close(file);
    memcpy(copy, data, (size_t)byte_count);
    bytes = copy; /* the reference reads its own copy */
    before = hash_bytes(data, byte_count);

    /* The head and the order of the tables. */
    CHECK(rd8(0) == 2);
    direct_count = (int)rd8(1);
    second_count = (int)rd8(2);
    group_count = (int)rd8(3);
    direct = (int)rd32(4);
    second = (int)rd32(8);
    groups = (int)rd32(12);
    records = (int)rd32(16);
    CHECK(direct == 0x14);
    CHECK(second == direct + 20 * direct_count);
    CHECK(groups == second + 20 * second_count);
    CHECK(records == groups + 8 * group_count);
    CHECK(direct_count >= 1);

    /* Before a file is installed there is nothing to find. */
    x1_UnduInit(0);
    CHECK(x1_UnduDataGetHeader(0, 0x8000) == 0);
    CHECK(x1_UnduGet(0.0f, 0.0f) == 0.0f);

    x1_UnduInit((union UnduColiBlob *)data);

    /* Direct and second headers, by index and by identifier. */
    for (index = 0; index < direct_count + second_count; index++) {
        int is_second = index >= direct_count;
        int number = is_second ? index - direct_count : index;
        int at = is_second ? second + 20 * number : direct + 20 * number;
        int kind = is_second ? 0x100 : 0;
        int count = is_second ? second_count : direct_count;
        Mesh mesh = mesh_at(at);
        int first_with_identifier = -1;

        for (entry = 0; entry < count; entry++) {
            if ((int)rd16((is_second ? second : direct) + 20 * entry + 2) == mesh.identifier) {
                first_with_identifier = entry;
                break;
            }
        }
        CHECK((unsigned char *)x1_UnduDataGetHeader(kind, 0x8000u | (unsigned int)number) == data + at);
        CHECK((unsigned char *)x1_UnduDataGetHeader(kind, (unsigned int)mesh.identifier) ==
              data + (is_second ? second : direct) + 20 * first_with_identifier);
        CHECK(mesh.vertices < mesh.normals && mesh.normals < mesh.triangles);
        CHECK(mesh.triangles + 24 * mesh.count <= byte_count);
        CHECK(mesh.attributes == (int)rd32(direct + 16));
        totals.meshes++;
        totals.triangles += mesh.count;
        check_floor(&mesh, x1_UnduDataGetHeader(kind, 0x8000u | (unsigned int)number), &totals, step);
        check_moves(&mesh, x1_UnduDataGetHeader(kind, 0x8000u | (unsigned int)number), &totals, step);
    }
    CHECK(x1_UnduDataGetHeader(0, 0x8000u | (unsigned int)direct_count) == 0);
    CHECK(x1_UnduDataGetHeader(0x100, 0x8000u | (unsigned int)second_count) == 0);

    /* Locator groups: 16-byte locators, by index and by identifier. */
    for (index = 0; index < group_count; index++) {
        int at = groups + 8 * index;
        int first_identifier = (int)rd16(at);
        int count = (int)rd16(at + 2);
        int locators = (int)rd32(at + 4);

        for (entry = 0; entry < count; entry++) {
            LayoutHeader *locator = x1_UnduDataGetHeader(0x200 + index, 0x8000u | (unsigned int)entry);

            CHECK((unsigned char *)locator == data + locators + 16 * entry);
            CHECK((unsigned char *)x1_UnduDataGetHeader(0x200 + index, (unsigned int)(first_identifier + entry)) ==
                  data + locators + 16 * entry);
            if (locator) {
                CHECK(locator->locator.x == rdf(locators + 16 * entry));
                CHECK(locator->locator.y == rdf(locators + 16 * entry + 4));
                CHECK(locator->locator.z == rdf(locators + 16 * entry + 8));
                CHECK(locator->locator.w == rdf(locators + 16 * entry + 12));
            }
            totals.locators++;
        }
        CHECK(x1_UnduDataGetHeader(0x200 + index, 0x8000u | (unsigned int)count) == 0);
    }
    CHECK(x1_UnduDataGetHeader(0x200 + group_count, 0x8000) == 0);

    /* Record lists, ended by a negative count. */
    for (index = 0; rds16(records + 8 * index) >= 0; index++) {
        int count = rds16(records + 8 * index);
        int headers = (int)rd32(records + 8 * index + 4);

        for (entry = 0; entry < count; entry++) {
            Mesh mesh = mesh_at(headers + 20 * entry);
            LayoutHeader *header = x1_UnduDataGetHeader(0x300 + index, 0x8000u | (unsigned int)entry);

            CHECK((unsigned char *)header == data + headers + 20 * entry);
            CHECK(mesh.triangles + 24 * mesh.count <= byte_count);
            totals.meshes++;
            totals.triangles += mesh.count;
            check_floor(&mesh, header, &totals, step);
            check_moves(&mesh, header, &totals, step);
        }
        CHECK(x1_UnduDataGetHeader(0x300 + index, 0x8000u | (unsigned int)count) == 0);
        totals.records++;
    }
    CHECK(x1_UnduDataGetHeader(0x300 + index, 0x8000) == 0);

    /* The default mesh of a query without a header is the first direct one. */
    first = mesh_at(direct);
    check_floor(&first, 0, &totals, step);
    check_moves(&first, 0, &totals, step);

    /* Points outside the walk floor: no floor, the documented miss value. */
    for (index = 0; index < first.count; index++) {
        Triangle triangle = triangle_at(&first, index);

        for (entry = 0; entry < 3; entry++) {
            if (triangle.x[entry] < low_x)
                low_x = triangle.x[entry];
            if (triangle.x[entry] > high_x)
                high_x = triangle.x[entry];
            if (triangle.z[entry] < low_z)
                low_z = triangle.z[entry];
            if (triangle.z[entry] > high_z)
                high_z = triangle.z[entry];
        }
    }
    for (index = 0; index < 4; index++) {
        float x = (float)(index & 1 ? high_x + 50.0 : low_x - 50.0);
        float z = (float)(index & 2 ? high_z + 50.0 : low_z - 50.0);
        UnduParam param;
        float sample[4] = {x, 0.0f, z, 1.0f};

        CHECK(x1_UnduGet(x, z) == UNDU_NO_HEIGHT);
        x1_UnduParamInit(&param);
        CHECK(param.height == UNDU_NO_HEIGHT);
        CHECK(x1_UnduCheck(sample, 0, &param) == UNDU_NO_HEIGHT);
        CHECK(param.queryFlags == 0 && param.attribute == 0);
        totals.misses++;
    }

    /* The file is as it was loaded. */
    CHECK(hash_bytes(data, byte_count) == before);
    CHECK(memcmp(data, copy, (size_t)byte_count) == 0);
    CHECK(data[0] == 2);

    printf("%s: %d bytes, hash %016llx unchanged, direct %d, second %d, groups %d (%d locators), records %d, "
           "%d meshes, %d triangles\n",
           path, byte_count, (unsigned long long)before, direct_count, second_count, group_count, totals.locators,
           totals.records, totals.meshes, totals.triangles);
    printf("  walk floor: %d triangles, x %.2f..%.2f, z %.2f..%.2f\n", first.count, low_x, high_x, low_z, high_z);
    printf("  floor points checked %d (%d on a single floor), misses %d, open edges that stop a move %d, "
           "clipped moves %d, crossings into a neighbour %d, attribute walls %d\n",
           totals.floor_points, totals.single_points, totals.misses, totals.open_edges, totals.clipped,
           totals.crossings, totals.attribute_walls);
    CHECK(totals.floor_points > 0 && totals.single_points > 0 && totals.open_edges > 0 && totals.crossings > 0);
    x1_UnduInit(0);
    free(copy);
}

int main(void) {
    FILE *probe;

    zrt_float_mode_enter();
    probe = fopen(PACK_PATH, "rb");
    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game range\n");
        return 1;
    }
    scope = zmem_scope_open(ZMEM_SESSION, "test");
    files = zfs_create(2);
    if (!scope || !files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }

    /* The query block holds two real pointers and no file address. */
    CHECK(sizeof(((UnduParam *)0)->queryFlags) == 4);
    CHECK(x1_UnduDefaultParam() != 0);

    check_file("data\\map\\MC_VOK21.id", 1);
    check_file("data\\map\\MC_KAS10.id", 1);

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
