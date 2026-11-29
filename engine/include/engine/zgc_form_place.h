/* The place of a file of a path's editable forms as a person sees it in an extracted folder or a mod
 * (zmod_path_of_key: the kind folder, then the game path), for the messages of the converters. */
#ifndef ZOHAR_ZGC_FORM_PLACE_H
#define ZOHAR_ZGC_FORM_PLACE_H

#include "zohar/zmod.h"

#include <string>

namespace zgc {

/* The place of the form named name (its parts separated by '/' or '\\') of the game path path. */
inline std::string form_place(const std::string &path, const std::string &name) {
    std::string key = path + ZMOD_FORMS_SUFFIX "\\" + name;
    for (char &c : key)
        if (c == '/')
            c = '\\';
    char place[1024];
    if (zmod_path_of_key(key.c_str(), 0, place, sizeof(place)) == ZMOD_KIND_NONE)
        return key;
    return place;
}

} // namespace zgc

#endif
