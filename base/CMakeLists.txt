# The base: infrastructure and services behind C interfaces.
add_library(zohar_base STATIC
    infra/log/zlog.cpp
    infra/cfg/zcfg.cpp
    infra/platform/zp.cpp
)
target_include_directories(zohar_base PUBLIC include)
target_link_libraries(zohar_base PRIVATE zohar_warnings zohar_toml SDL3::SDL3)
