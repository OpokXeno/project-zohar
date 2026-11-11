#include "compare.h"
#include "ztest.h"

#include <vector>

int main() {
    const int W = 512, H = 448;
    std::vector<uint8_t> a(W * H * 3), b;
    for (size_t i = 0; i < a.size(); i++)
        a[i] = static_cast<uint8_t>((i * 7) % 251);
    imgcmp::Thresholds t;

    /* Identical pictures pass with zero everywhere. */
    b = a;
    imgcmp::Result r = imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr);
    ZTEST_CHECK(r.pass && r.differing_pixels == 0 && r.largest_cluster == 0 && r.mean_error == 0.0);
    ZTEST_CHECK_EQ(r.compared_pixels, W * H);

    /* A difference of exactly the channel limit does not count, one more does. */
    b = a;
    b[0] = static_cast<uint8_t>(a[0] + 8);
    ZTEST_CHECK_EQ(imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr).differing_pixels, 0);
    b[0] = static_cast<uint8_t>(a[0] + 9);
    ZTEST_CHECK_EQ(imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr).differing_pixels, 1);

    /* A block of 8 x 8 pixels is one cluster of 64 and passes. 8 x 9 does not. */
    auto paint = [&](int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; y++)
            for (int x = x0; x < x0 + w; x++)
                for (int c = 0; c < 3; c++)
                    b[(y * W + x) * 3 + c] = static_cast<uint8_t>(a[(y * W + x) * 3 + c] ^ 0x80);
    };
    b = a;
    paint(100, 100, 8, 8);
    r = imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr);
    ZTEST_CHECK_EQ(r.largest_cluster, 64);
    ZTEST_CHECK(r.pass);
    paint(100, 108, 8, 1);
    r = imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr);
    ZTEST_CHECK_EQ(r.largest_cluster, 72);
    ZTEST_CHECK(!r.pass);

    /* Two blocks that touch only at a corner are two clusters. */
    b = a;
    paint(10, 10, 4, 4);
    paint(14, 14, 4, 4);
    r = imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr);
    ZTEST_CHECK_EQ(r.largest_cluster, 16);
    ZTEST_CHECK_EQ(r.differing_pixels, 32);

    /* Many scattered pixels exceed the share although every cluster is small. */
    b = a;
    for (int y = 0; y < H; y += 4)
        for (int x = 0; x < W; x += 4)
            paint(x, y, 1, 1);
    r = imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr);
    ZTEST_CHECK_EQ(r.largest_cluster, 1);
    ZTEST_CHECK(r.differing_share > 0.06 && !r.pass);

    /* A small error everywhere stays under the channel limit but fails the mean. */
    b = a;
    for (size_t i = 0; i < b.size(); i++)
        b[i] = static_cast<uint8_t>(a[i] < 250 ? a[i] + 2 : a[i]);
    r = imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, nullptr);
    ZTEST_CHECK(r.differing_pixels == 0 && r.mean_error > 1.9 && !r.pass);

    /* A mask leaves the damaged block out, and the difference picture marks it. */
    b = a;
    paint(200, 200, 20, 20);
    std::vector<uint8_t> mask(W * H, 255), diff;
    r = imgcmp::compare(a.data(), b.data(), W, H, 3, nullptr, t, &diff);
    ZTEST_CHECK(!r.pass);
    ZTEST_CHECK(diff[(200 * W + 200) * 3] == 255 && diff[(200 * W + 200) * 3 + 1] == 0);
    ZTEST_CHECK(diff[0] == a[0] / 3);
    for (int y = 200; y < 220; y++)
        for (int x = 200; x < 220; x++)
            mask[y * W + x] = 0;
    r = imgcmp::compare(a.data(), b.data(), W, H, 3, mask.data(), t, nullptr);
    ZTEST_CHECK(r.pass);
    ZTEST_CHECK_EQ(r.compared_pixels, W * H - 400);

    /* A picture drawn one line lower than the reference: moved by (0, 1) it matches, and the last
     * line of the reference, which has no partner, is left out. */
    b.assign(a.size(), 0);
    for (int y = 1; y < H; y++)
        for (int x = 0; x < W * 3; x++)
            b[(y * W) * 3 + x] = a[((y - 1) * W) * 3 + x];
    r = imgcmp::compare(b.data(), a.data(), W, H, 3, nullptr, t, nullptr);
    ZTEST_CHECK(!r.pass);
    std::vector<uint8_t> moved, valid;
    imgcmp::align(b.data(), W, H, 3, 0, 1, moved, valid);
    ZTEST_CHECK(valid[(H - 1) * W] == 0 && valid[(H - 2) * W + 5] == 255);
    r = imgcmp::compare(moved.data(), a.data(), W, H, 3, valid.data(), t, nullptr);
    ZTEST_CHECK(r.pass && r.differing_pixels == 0);
    ZTEST_CHECK_EQ(r.compared_pixels, W * (H - 1));
    /* A sideways move leaves out the columns at the edge it uncovers. */
    imgcmp::align(a.data(), W, H, 3, -2, 0, moved, valid);
    ZTEST_CHECK(valid[0] == 0 && valid[1] == 0 && valid[2] == 255);
    ZTEST_CHECK(moved[2 * 3] == a[0]);
    ZTEST_END();
}
