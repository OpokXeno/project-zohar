#include "data_folder.h"

#include "zohar/zp.h"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace {

std::filesystem::path pointer_file() {
    char root[1024];
    if (zp_default_root(root, sizeof(root)) != 0)
        return {};
    return std::filesystem::path(root) / "data-folder.txt";
}

} // namespace

std::string data_folder_remembered() {
    std::filesystem::path file = pointer_file();
    if (file.empty())
        return {};
    std::ifstream in(file);
    std::string line;
    if (!in || !std::getline(in, line))
        return {};
    while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
        line.pop_back();
    std::error_code ec;
    if (line.empty() || !std::filesystem::is_directory(std::filesystem::path(line), ec))
        return {};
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
    std::ofstream out(file, std::ios::trunc);
    out << folder << "\n";
    return static_cast<bool>(out);
}
