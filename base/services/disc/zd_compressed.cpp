/* Compressed image sources. Filled in with the CHD, CSO and ZSO readers. */
#include "zd_internal.h"

namespace zd {

std::unique_ptr<SectorSource> open_cso(const char *, int *error) {
    *error = Z_ERROR_FORMAT;
    return nullptr;
}

std::unique_ptr<SectorSource> open_chd(const char *, int *error) {
    *error = Z_ERROR_FORMAT;
    return nullptr;
}

} // namespace zd
