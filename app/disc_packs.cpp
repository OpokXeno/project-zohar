#include "disc_packs.h"

#include "conversion.h"

#include "zohar/zlog.h"

#include <vector>

struct DiscPacks {
    ZfsSystem *files = nullptr;
    std::string folder;
    std::vector<ZGameDiscSpec> discs;
    std::vector<bool> mounted;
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
    packs->log = log;
    return packs;
}

void disc_packs_destroy(DiscPacks *packs) {
    delete packs;
}

unsigned disc_packs_mount_present(DiscPacks *packs) {
    unsigned mask = 0;
    for (size_t disc = 0; disc < packs->discs.size(); disc++) {
        const ZGameDiscSpec &spec = packs->discs[disc];
        if (!spec.pack || packs->mounted[disc]) {
            mask |= 1u << disc;
            continue;
        }
        const std::string path = packs->folder + spec.pack;
        /* A pack still being written does not open at its name: it stays where it is. */
        if (!pack_present(path, ZPK_KIND_MAIN, nullptr)) {
            if (!packs->looked)
                zlog_write(packs->log, ZLOG_WARN, "no data of %s at %s", spec.label, path.c_str());
            continue;
        }
        int result = zfs_mount_pack(packs->files, path.c_str(), 0, nullptr);
        if (result == Z_OK) {
            packs->mounted[disc] = true;
            mask |= 1u << disc;
            zlog_write(packs->log, ZLOG_INFO, "data of %s: %s", spec.label, path.c_str());
        } else if (!packs->looked) {
            zlog_write(packs->log, ZLOG_WARN, "no data of %s at %s (%d)", spec.label, path.c_str(), result);
        }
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
