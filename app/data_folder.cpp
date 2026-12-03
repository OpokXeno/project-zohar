#include "data_folder.h"

#include "zohar/zp.h"

#include <filesystem>
#include <fstream>
#include <system_error>

std::filesystem::path data_folder_path(const std::string &utf8) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t *>(utf8.data()), utf8.size()));
}

namespace {

/* The system's user folder is UTF-8 too: a user name with an accent is part of it. */
std::filesystem::path pointer_file() {
    char root[1024];
    if (zp_default_root(root, sizeof(root)) != 0)
        return {};
    return data_folder_path(root) / "data-folder.txt";
}

} // namespace

std::string data_folder_string(const std::filesystem::path &path) {
    const std::u8string utf8 = path.u8string();
    return std::string(reinterpret_cast<const char *>(utf8.data()), utf8.size());
}

std::string data_folder_remembered() {
    std::filesystem::path file = pointer_file();
    if (file.empty())
        return {};
    std::ifstream in(file);
    std::string line;
    if (!in || !std::getline(in, line))
        return {};
    /* A file edited with Windows line ends; a space or any other byte is part of the folder's name. */
    if (!line.empty() && line.back() == '\r')
        line.pop_back();
    /* A byte 0 would end the name for the system and leave the rest in the string. */
    if (line.find('\0') != std::string::npos)
        return {};
    try {
        std::error_code ec;
        if (line.empty() || !std::filesystem::is_directory(data_folder_path(line), ec))
            return {};
    } catch (const std::exception &) {
        return {}; /* a path the system cannot make of these bytes */
    }
    return line;
}

bool data_folder_remember(const std::string &folder) {
    std::filesystem::path file = pointer_file();
    if (file.empty())
        return false;
    std::error_code ec;
    if (folder.empty()) {
        std::filesystem::remove(file, ec);
        return !ec;
    }
    /* The file holds one line, and a byte 0 would end the name for the system. */
    if (folder.find_first_of(std::string("\r\n\0", 3)) != std::string::npos)
        return false;
    /* Written beside the pointer file and moved over it, so that a failed write keeps the folder chosen before. */
    std::filesystem::path temp = file;
    temp += ".tmp";
    {
        std::ofstream out(temp, std::ios::trunc);
        out << folder << "\n";
        out.close();
        if (!out) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, file, ec);
    if (ec) {
        std::filesystem::remove(temp, ec);
        return false;
    }
    return true;
}
