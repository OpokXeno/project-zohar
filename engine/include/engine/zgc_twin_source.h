/* What a game's twin builder reads the game's files from, for the render pack and for the twins
 * of the files that mods change (zgame.h, ZGameModding.build_twins). Shared by the games'
 * converters. */
#ifndef ZOHAR_ZGC_TWIN_SOURCE_H
#define ZOHAR_ZGC_TWIN_SOURCE_H

#include "zohar/zfs.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace zgc {

/* The files: the entries of a main pack, or the game's files as the mods make them. The entries
 * are numbered, and an entry that is not common to every disc is none of them (info is false).
 * Reads may run on several threads at once. */
class TwinSource {
  public:
    virtual ~TwinSource() = default;
    virtual uint64_t count() const = 0;
    virtual bool info(uint64_t index, std::string &path, uint64_t &size) const = 0;
    virtual int read(uint64_t index, void *out, size_t size) const = 0;
    /* The index of a path, or -1. */
    virtual int64_t find(const std::string &path) const = 0;
    /* An entry of the files below the builder's output, such as a twin of the render pack, by its
     * key. False when there is none. */
    virtual bool read_below(const std::string &key, std::vector<uint8_t> &data) const {
        (void)key;
        (void)data;
        return false;
    }
    virtual bool has_below(const std::string &key) const {
        (void)key;
        return false;
    }
};

class PackTwinSource : public TwinSource {
  public:
    explicit PackTwinSource(const ZpkPack *pack) : pack_(pack) {}
    uint64_t count() const override { return zpk_entry_count(pack_); }
    bool info(uint64_t index, std::string &path, uint64_t &size) const override {
        ZpkEntryInfo entry;
        if (zpk_entry_info(pack_, index, &entry) != Z_OK || entry.tag != 0)
            return false;
        path = entry.key;
        size = entry.size;
        return true;
    }
    int read(uint64_t index, void *out, size_t size) const override { return zpk_read(pack_, index, 0, out, size); }
    int64_t find(const std::string &path) const override { return zpk_find(pack_, path.c_str(), 0); }

  private:
    const ZpkPack *pack_;
};

/* The game's files through a file system with the mods mounted: the entries of the main pack and
 * the changed paths that it does not have, each with the bytes the file system gives. */
class ViewTwinSource : public TwinSource {
  public:
    ViewTwinSource(ZfsSystem *files, const ZpkPack *main, const std::set<std::string> &changed) : files_(files) {
        for (uint64_t i = 0, n = zpk_entry_count(main); i < n; i++) {
            ZpkEntryInfo entry;
            if (zpk_entry_info(main, i, &entry) == Z_OK && entry.tag == 0)
                add(entry.key);
        }
        for (const std::string &path : changed)
            if (index_.count(path) == 0)
                add(path);
    }
    uint64_t count() const override { return paths_.size(); }
    bool info(uint64_t index, std::string &path, uint64_t &size) const override {
        if (index >= paths_.size())
            return false;
        path = paths_[index];
        size = sizes_[index];
        return true;
    }
    int read(uint64_t index, void *out, size_t size) const override {
        if (index >= paths_.size())
            return Z_ERROR_NOT_FOUND;
        ZfsFile *file = zfs_open(files_, paths_[index].c_str());
        if (!file)
            return Z_ERROR_NOT_FOUND;
        int result = zfs_read(file, 0, out, static_cast<int64_t>(size));
        zfs_close(file);
        return result;
    }
    int64_t find(const std::string &path) const override {
        auto found = index_.find(path);
        return found == index_.end() ? -1 : static_cast<int64_t>(found->second);
    }
    bool read_below(const std::string &key, std::vector<uint8_t> &data) const override {
        ZfsFile *file = zfs_open(files_, key.c_str());
        if (!file)
            return false;
        data.resize(static_cast<size_t>(zfs_size(file)));
        bool ok = zfs_read(file, 0, data.data(), static_cast<int64_t>(data.size())) == Z_OK;
        zfs_close(file);
        return ok;
    }
    bool has_below(const std::string &key) const override {
        ZfsFile *file = zfs_open(files_, key.c_str());
        zfs_close(file);
        return file != nullptr;
    }

  private:
    void add(const std::string &path) {
        ZfsFile *file = zfs_open(files_, path.c_str());
        if (!file)
            return;
        index_[path] = paths_.size();
        paths_.push_back(path);
        sizes_.push_back(static_cast<uint64_t>(zfs_size(file)));
        zfs_close(file);
    }
    ZfsSystem *files_;
    std::vector<std::string> paths_;
    std::vector<uint64_t> sizes_;
    std::map<std::string, size_t> index_;
};

/* What a build makes: every twin (no changed list), or the twins whose inputs include a changed
 * path, the files that the builder reads for them. */
struct TwinScope {
    const std::set<std::string> *changed = nullptr;
    bool all() const { return changed == nullptr; }
    bool has(const std::string &path) const { return changed == nullptr || changed->count(path) != 0; }
    bool any(const std::vector<std::string> &paths) const {
        for (const std::string &path : paths)
            if (has(path))
                return true;
        return false;
    }
};

} // namespace zgc

#endif
