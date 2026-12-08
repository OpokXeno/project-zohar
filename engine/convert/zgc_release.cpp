#include "engine/zgc_release.h"

#include "zohar/zfs.h"

#include <cctype>
#include <cstring>
#include <filesystem>
#include <system_error>

namespace zgc {

const Release *find_release(const Release *list, size_t count, const char *boot_file) {
    std::string name = boot_file ? boot_file : "";
    size_t version = name.find(';');
    if (version != std::string::npos)
        name.resize(version);
    for (size_t i = 0; i < count; i++) {
        const char *known = list[i].boot_file;
        if (std::strlen(known) != name.size())
            continue;
        bool same = true;
        for (size_t c = 0; c < name.size() && same; c++)
            same =
                std::toupper(static_cast<unsigned char>(name[c])) == std::toupper(static_cast<unsigned char>(known[c]));
        if (same)
            return &list[i];
    }
    return nullptr;
}

std::string product_code(const char *boot_file) {
    std::string name = boot_file ? boot_file : "";
    /* Four letters, '_', three digits, '.', two digits. */
    if (name.size() != 11 || name[4] != '_' || name[8] != '.')
        return name;
    return name.substr(0, 4) + "-" + name.substr(5, 3) + name.substr(9, 2);
}

std::string pack_manifest(const std::string &pack_path) {
    int error = 0;
    ZpkPack *pack = zpk_open(pack_path.c_str(), &error);
    if (!pack)
        return std::string();
    std::string text;
    int64_t index = zpk_find(pack, ".manifest", 0);
    if (index >= 0) {
        ZpkEntryInfo info;
        zpk_entry_info(pack, static_cast<uint64_t>(index), &info);
        text.resize(static_cast<size_t>(info.size));
        if (zpk_read(pack, static_cast<uint64_t>(index), 0, text.data(), text.size()) != Z_OK)
            text.clear();
    }
    zpk_close(pack);
    return text;
}

uint64_t pack_file_bytes(const std::string &path) {
    /* The program's paths are UTF-8 on every system. */
    std::error_code ec;
    const uintmax_t size = std::filesystem::file_size(std::u8string(path.begin(), path.end()), ec);
    return ec ? 0 : static_cast<uint64_t>(size);
}

std::string manifest_value(const std::string &manifest, const char *key) {
    const std::string start = std::string(key) + " = ";
    for (size_t line = 0; line < manifest.size();) {
        size_t end = manifest.find('\n', line);
        if (end == std::string::npos)
            end = manifest.size();
        if (manifest.compare(line, start.size(), start) == 0) {
            std::string value = manifest.substr(line + start.size(), end - line - start.size());
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                value = value.substr(1, value.size() - 2);
            return value;
        }
        line = end + 1;
    }
    return std::string();
}

} // namespace zgc
