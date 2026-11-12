/* The world drawing of the debug overlay without a window: the projection through a view, the
 * clipping against the near plane, the layer registry with its switches, and the actions
 * world.layer and world.labels. */
#include "zohar/zdbg_content.h"
#include "zohar/zdbg_world.h"
#include "ztest.h"

#include <cmath>
#include <cstring>

namespace {

/* A camera at the origin looking along +z: clip x = x, y = y, z = z - 2 and w = z, so that the
 * near plane (w + z = 0) lies at z = 1 and there is no far plane. A pixel is the divided x and y
 * times 100 from the centre of a 512 x 448 picture. */
bool test_view(void *user, ZdbgWorldView *out) {
    if (user && !*static_cast<bool *>(user))
        return false;
    std::memset(out->m, 0, sizeof(out->m));
    out->m[0] = 1;   /* x from x */
    out->m[5] = 1;   /* y from y */
    out->m[10] = 1;  /* z from z */
    out->m[14] = -2; /* z constant */
    out->m[11] = 1;  /* w from z */
    out->scale[0] = out->scale[1] = 100;
    out->offset[0] = 256;
    out->offset[1] = 224;
    out->width = 512;
    out->height = 448;
    return true;
}

bool near(float a, float b) {
    return std::fabs(a - b) < 1e-3f;
}

int emits = 0;

/* One line in view, one behind the camera, one crossing the near plane, a square crossing it,
 * a box, a circle and a label. */
void emit_scene(void *) {
    emits++;
    const float a[3] = {0, 0, 5}, b[3] = {1, 0, 5};
    const float c[3] = {0, 0, -3}, d[3] = {1, 0, 0.5f};
    const float e[3] = {2, 0, 0}, f[3] = {2, 0, 3};
    zdbg_world_line(a, b, 0xFFFFFFFFu);
    zdbg_world_line(c, d, 0xFFFFFFFFu);
    zdbg_world_line(e, f, 0xFFFFFFFFu);
    const float square[12] = {-1, 0, 0, 1, 0, 0, 1, 0, 4, -1, 0, 4};
    zdbg_world_convex(square, 4, 0xFFFFFFFFu, 0x80FFFFFFu);
    const float low[3] = {-1, -1, 3}, high[3] = {1, 1, 4};
    zdbg_world_box(low, high, 0xFFFFFFFFu);
    zdbg_world_circle(a, 0.5f, 1, 0xFFFFFFFFu);
    zdbg_world_text(a, 0xFFFFFFFFu, "label %d", 1);
}

void emit_nothing(void *) {}

const char *never(void *) {
    return "not now";
}

int submit(const char *line) {
    return zdbg_action_submit(line, ZDBG_FROM_COMMAND_LINE, nullptr, 0);
}

} // namespace

int main() {
    zdbg_content_clear();
    zdbg_world_clear();
    zdbg_world_register();

    /* No view: nothing projects. */
    const float p[3] = {1, 0, 2};
    float px[2] = {0, 0}, seg[4] = {0, 0, 0, 0};
    ZTEST_CHECK(!zdbg_world_project(p, px));

    /* Projection. */
    zdbg_world_set_view_source(test_view, nullptr);
    ZTEST_CHECK(zdbg_world_project(p, px));
    ZTEST_CHECK(near(px[0], 306.0f));
    ZTEST_CHECK(near(px[1], 224.0f));
    const float behind[3] = {0, 0, 0.5f};
    ZTEST_CHECK(!zdbg_world_project(behind, px));
    const float back[3] = {0, 0, -2};
    ZTEST_CHECK(!zdbg_world_project(back, px));

    /* Clipping: the part in front of the near plane (z >= 1) is kept, cut exactly there. */
    const float e[3] = {2, 0, 0}, f[3] = {2, 0, 3};
    ZTEST_CHECK(zdbg_world_clip_line(e, f, seg));
    ZTEST_CHECK(near(seg[0], 456.0f)); /* (2, 0, 1): x / w = 2 */
    ZTEST_CHECK(near(seg[1], 224.0f));
    ZTEST_CHECK(near(seg[2], 256.0f + 200.0f / 3.0f));
    /* The same segment given the other way round. */
    ZTEST_CHECK(zdbg_world_clip_line(f, e, seg));
    ZTEST_CHECK(near(seg[2], 456.0f));
    /* Wholly behind the camera, and wholly between the camera and the near plane. */
    const float g[3] = {0, 0, -3}, h[3] = {1, 0, -1};
    ZTEST_CHECK(!zdbg_world_clip_line(g, h, seg));
    const float i[3] = {0, 0, 0.2f}, j[3] = {1, 0, 0.9f};
    ZTEST_CHECK(!zdbg_world_clip_line(i, j, seg));
    /* A segment through the camera's own plane (w = 0) is cut at the near plane, not mirrored. */
    const float k[3] = {1, 0, -4}, l[3] = {1, 0, 4};
    ZTEST_CHECK(zdbg_world_clip_line(k, l, seg));
    ZTEST_CHECK(near(seg[0], 356.0f)); /* (1, 0, 1) */
    ZTEST_CHECK(near(seg[2], 281.0f)); /* (1, 0, 4) */

    /* Layers: off when added, a switch given before the layer exists is kept for it. */
    ZTEST_CHECK_EQ(zdbg_world_layer_count(), 0);
    ZTEST_CHECK(!zdbg_world_any_on());
    ZTEST_CHECK_EQ(zdbg_world_layer_set("test.later", true), Z_ERROR_NOT_FOUND);
    ZdbgWorldLayerDesc d = {};
    d.id = "test.scene";
    d.title_key = "Test scene";
    d.emit = emit_scene;
    zdbg_add_world_layer(&d);
    d.id = "test.later";
    d.emit = emit_nothing;
    zdbg_add_world_layer(&d);
    d.id = "test.never";
    d.unavailable = never;
    zdbg_add_world_layer(&d);
    ZTEST_CHECK_EQ(zdbg_world_layer_count(), 3);
    ZTEST_CHECK(!zdbg_world_layer_on("test.scene"));
    ZTEST_CHECK(zdbg_world_layer_on("test.later"));
    ZTEST_CHECK(zdbg_world_any_on());
    /* Adding it again replaces it in its place and keeps the switch. */
    d.id = "test.later";
    d.unavailable = nullptr;
    zdbg_add_world_layer(&d);
    ZTEST_CHECK_EQ(zdbg_world_layer_count(), 3);
    ZTEST_CHECK(zdbg_world_layer_on("test.later"));

    /* Measuring runs the emit through the projection without drawing. */
    ZdbgWorldStats stats = {};
    ZTEST_CHECK_EQ(zdbg_world_layer_measure("test.scene", &stats), Z_OK);
    ZTEST_CHECK_EQ(emits, 1);
    ZTEST_CHECK_EQ(stats.submitted, 7);
    ZTEST_CHECK_EQ(stats.drawn, 6); /* all but the line behind the camera */
    ZTEST_CHECK_EQ(stats.labels, 1);
    ZTEST_CHECK_EQ(zdbg_world_layer_measure("test.never", &stats), Z_ERROR_UNSUPPORTED);
    ZTEST_CHECK_EQ(zdbg_world_layer_measure("test.none", &stats), Z_ERROR_NOT_FOUND);
    /* Without labels the label is not counted as drawn. */
    zdbg_world_set_labels(false);
    ZTEST_CHECK_EQ(zdbg_world_layer_measure("test.scene", &stats), Z_OK);
    ZTEST_CHECK_EQ(stats.labels, 0);
    ZTEST_CHECK_EQ(stats.submitted, 6);
    zdbg_world_set_labels(true);
    /* A view the game does not give (a menu): every shape is submitted, none drawn. */
    bool shown = false;
    zdbg_world_set_view_source(test_view, &shown);
    ZTEST_CHECK_EQ(zdbg_world_layer_measure("test.scene", &stats), Z_OK);
    ZTEST_CHECK_EQ(stats.submitted, 7);
    ZTEST_CHECK_EQ(stats.drawn, 0);
    zdbg_world_set_view_source(test_view, nullptr);
    /* Primitives outside an emit do nothing. */
    const float a[3] = {0, 0, 5};
    zdbg_world_line(a, a, 0xFFFFFFFFu);

    /* The actions, by name and for every layer. */
    ZTEST_CHECK_EQ(submit("world.layer name=test.scene on=1"), Z_OK);
    ZTEST_CHECK_EQ(submit("world.layer name=test.later on=0"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK(zdbg_world_layer_on("test.scene"));
    ZTEST_CHECK(!zdbg_world_layer_on("test.later"));
    ZTEST_CHECK_EQ(submit("world.layer name=all on=0"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK(!zdbg_world_any_on());
    ZTEST_CHECK_EQ(submit("world.layer all 1"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK(zdbg_world_layer_on("test.scene"));
    ZTEST_CHECK(zdbg_world_layer_on("test.later"));
    ZTEST_CHECK(zdbg_world_layer_on("test.never"));
    /* An unknown name fails when the request runs. */
    ZTEST_CHECK_EQ(submit("world.layer name=test.none on=1"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZdbgActionRecord record;
    ZTEST_CHECK(zdbg_action_record(zdbg_action_record_count() - 1, &record));
    ZTEST_CHECK(record.status != Z_OK);
    ZTEST_CHECK_EQ(submit("world.labels on=0"), Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    ZTEST_CHECK(!zdbg_world_labels());
    /* Viewing changes nothing in the game: no action counts as a change. */
    ZTEST_CHECK_EQ(zdbg_session_changes(), 0);

    /* The figures of a layer. */
    const char *id = nullptr;
    bool on = false;
    ZTEST_CHECK(zdbg_world_layer_info(0, &id, &on, &stats));
    ZTEST_CHECK_STR(id, "test.scene");
    ZTEST_CHECK(on);
    ZTEST_CHECK(!zdbg_world_layer_info(3, &id, &on, &stats));

    zdbg_world_clear();
    ZTEST_CHECK_EQ(zdbg_world_layer_count(), 0);
    ZTEST_CHECK(!zdbg_world_any_on());
    zdbg_content_clear();
    ZTEST_END();
}
