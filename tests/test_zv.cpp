/* Movie decoding against the user's converted game data. Without the data or without the
 * decoding library the test is skipped: no movie can be part of the repository. */
#include "zohar/zfs.h"
#include "zohar/zv.h"
#include "ztest.h"

#include <cstdio>
#include <cstdlib>
#include <string>

static int decode(ZfsSystem *fs, const char *key, int limit, int *width, int *height, long long *sum) {
    ZfsFile *file = zfs_open(fs, key);
    if (!file)
        return -100;
    ZvOpenParams params = {ZV_KIND_AUTO, 0};
    ZvMovie *movie = zv_open(file, &params);
    if (!movie)
        return -101;
    int rate_num = 0, rate_den = 0;
    int64_t pictures = 0;
    zv_info(movie, width, height, &rate_num, &rate_den, &pictures);
    printf("%s: %dx%d, rate %d/%d, %lld pictures stated\n", key, *width, *height, rate_num, rate_den,
           static_cast<long long>(pictures));
    int count = 0;
    ZvPicture picture;
    *sum = 0;
    while (count < limit) {
        int result = zv_next_picture(movie, &picture);
        if (result != 1)
            break;
        if (picture.index != count || picture.width != *width || picture.height != *height)
            return -102;
        for (int i = 0; i < picture.width * picture.height * 4; i += 4099)
            *sum += picture.rgba[i];
        count++;
    }
    zv_close(movie);
    return count;
}

int main(int argc, char **argv) {
    const char *pack = std::getenv("ZOHAR_TEST_PACK");
    std::string path = pack ? pack : "";
    if (path.empty() && argc > 2)
        path = argv[2];
    ZfsSystem *fs = zfs_create(1);
    if (!zv_available() || path.empty() || zfs_mount_pack(fs, path.c_str(), 0, nullptr) != Z_OK) {
        printf("no decoding library or no game data (set ZOHAR_TEST_PACK to a main pack), skipped\n");
        return 77;
    }
    int width = 0, height = 0;
    long long sum = 0, again = 0;
    /* A logo movie in the game's own picture stream format, decoded to its end. */
    int count = decode(fs, "data\\namco.ipu", 100000, &width, &height, &sum);
    printf("data\\namco.ipu: %d pictures decoded\n", count);
    ZTEST_CHECK(count > 10);
    ZTEST_CHECK(width > 0 && height > 0);
    ZTEST_CHECK(sum > 0); /* not all black */
    /* Decoding is repeatable. */
    int count_again = decode(fs, "data\\namco.ipu", 100000, &width, &height, &again);
    ZTEST_CHECK(count_again == count && again == sum);
    zfs_destroy(fs);
    ZTEST_END();
}
