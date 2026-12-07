#include "x3_effect_twin.h"

#include "engine/zgc_font_twin.h"
#include "x3_xc.h"

#include <cctype>

namespace x3 {

bool is_common_effect_package(const std::string &path) {
    std::string lower;
    for (char ch : path)
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    auto ends_with = [&](const char *tail) {
        const std::string t(tail);
        return lower.size() >= t.size() && lower.compare(lower.size() - t.size(), t.size(), t) == 0;
    };
    return ends_with("\\esp\\default.esp") || ends_with("\\esp\\cfdef.esp");
}

bool container_effect_sections(const uint8_t *data, size_t size, std::vector<uint8_t> &payload,
                               std::vector<std::pair<size_t, size_t>> &sections, std::string &error) {
    sections.clear();
    XcHeader header;
    if (!xc_unpack(data, size, payload, error, &header))
        return false;
    std::vector<XcSection> list;
    if (!xc_sections(header, payload.data(), payload.size(), list, error))
        return false;
    for (const XcSection &s : list)
        if (s.name == "esp" && s.size != 0)
            sections.push_back({s.offset, s.size});
    return true;
}

bool build_effect_twin(const uint8_t *data, size_t size, bool common_package,
                       const std::vector<zgc::EffectPair> &common_pairs, EffectTwin &out, std::string &error) {
    static const std::vector<zgc::EffectPair> no_pairs;
    out.twin.clear();
    out.report = zgc::EffectTwinReport();
    if (!zgc::is_effect_file(data, size)) {
        error = "not an effect file";
        return false;
    }
    if (!zgc::build_effect_twin(data, size, common_package ? common_pairs : no_pairs,
                               common_package ? zgc::kEffectCommonAreaBlock : zgc::kEffectListAreaBlock, out.twin,
                               out.report, error))
        return false;
    zgc::content_key(data, size, out.key);
    out.lookup = zgc::effect_lookup_name(zgc::effect_lookup_key(data, size));
    return true;
}

} // namespace x3
