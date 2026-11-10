# The base: infrastructure and services behind C interfaces.
add_library(zohar_base STATIC
    infra/log/zlog.cpp
    infra/cfg/zcfg.cpp
    infra/platform/zp.cpp
    services/disc/zd.cpp
    services/disc/zd_compressed.cpp
    services/fs/zpk.cpp
    services/fs/zfs.cpp
)
target_include_directories(zohar_base PUBLIC include)
target_link_libraries(zohar_base PRIVATE zohar_warnings zohar_toml zohar_xxhash zohar_zstd zohar_lz4 zohar_chdr SDL3::SDL3)
