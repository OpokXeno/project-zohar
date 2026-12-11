#include "disc_packs.h"

#include "conversion.h"

#include "zohar/zlog.h"

#include <vector>

struct DiscPacks {
    ZfsSystem *files = nullptr;
    std::string folder;
    std::vector<ZGameDiscSpec> discs;
    std::vector<bool> mounted;
    std::vector<bool> render_mounted; /* the render pack of the disc (ZGameDiscSpec.render_pack) */
    int log = 0;
    bool looked = false;
    uint64_t last_ns = 0;
    unsigned mask = 0;
};

DiscPacks *disc_packs_create(ZfsSystem *files, const std::string &folder, const ZGameDiscSpec *discs, int disc_count,
                             int log) {
    DiscPacks *packs = new DiscPacks();
    packs->files = files;
    packs->folder = folder;
    packs->discs.assign(discs, discs + disc_count);
    packs->mounted.assign(static_cast<size_t>(disc_count), false);
    packs->render_mounted.assign(static_cast<size_t>(disc_count), false);
    packs->log = log;
    return packs;
}

void disc_packs_destroy(DiscPacks *packs) {
    delete packs;
}

/* Mounts the render pack of a disc whose pack is mounted (ZGameDiscSpec.render_pack). The converter
 * writes it after the disc's pack, so it may appear a look later. True when it is mounted. */
static bool mount_render_pack(DiscPacks *packs, size_t disc) {
    const ZGameDiscSpec &spec = packs->discs[disc];
    if (!spec.render_pack || packs->render_mounted[disc])
        return true;
    const std::string path = packs->folder + spec.render_pack;
    if (pack_present(path, ZPK_KIND_RENDER, nullptr) && zfs_mount_pack(packs->files, path.c_str(), 0, nullptr) == Z_OK) {
        packs->render_mounted[disc] = true;
        zlog_write(packs->log, ZLOG_INFO, "twins of %s: %s", spec.label, path.c_str());
        return true;
    }
    if (!packs->looked)
        zlog_write(packs->log, ZLOG_WARN, "no twins of %s at %s", spec.label, path.c_str());
    return false;
}

unsigned disc_packs_mount_present(DiscPacks *packs) {
    unsigned mask = 0;
    for (size_t disc = 0; disc < packs->discs.size(); disc++) {
        const ZGameDiscSpec &spec = packs->discs[disc];
        if (!spec.pack) {
            mask |= 1u << disc;
            continue;
        }
        if (!packs->mounted[disc]) {
            const std::string path = packs->folder + spec.pack;
            /* A pack still being written does not open at its name: it stays where it is. */
            if (!pack_present(path, ZPK_KIND_MAIN, nullptr)) {
                if (!packs->looked)
                    zlog_write(packs->log, ZLOG_WARN, "no data of %s at %s", spec.label, path.c_str());
                continue;
            }
            int result = zfs_mount_pack(packs->files, path.c_str(), 0, nullptr);
            if (result != Z_OK) {
                if (!packs->looked)
                    zlog_write(packs->log, ZLOG_WARN, "no data of %s at %s (%d)", spec.label, path.c_str(), result);
                continue;
            }
            packs->mounted[disc] = true;
            zlog_write(packs->log, ZLOG_INFO, "data of %s: %s", spec.label, path.c_str());
        }
        /* The disc counts as there when its render pack is mounted too: the game draws its files
         * with the twins that pack holds. */
        if (mount_render_pack(packs, disc))
            mask |= 1u << disc;
    }
    packs->looked = true;
    packs->mask = mask;
    return mask;
}

unsigned disc_packs_look(DiscPacks *packs, uint64_t now_ns, uint64_t interval_ns) {
    if (packs->looked && now_ns >= packs->last_ns && now_ns - packs->last_ns < interval_ns)
        return packs->mask;
    packs->last_ns = now_ns;
    return disc_packs_mount_present(packs);
}
