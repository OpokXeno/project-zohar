cmake_minimum_required(VERSION 3.25)
project(zohar VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(ZOHAR_SYSTEM_SDL "Use the system SDL 3 package when it is found" ON)
option(ZOHAR_BUILD_TESTS "Build the tests that need no game data" ON)
option(ZOHAR_SANITIZE "Build with the address and undefined behavior sanitizers" OFF)

if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
    message(WARNING "Game modules are supported with Clang only. The base also builds with GCC.")
endif()

# Warnings for new code. Ported game code sets its own relaxed set.
add_library(zohar_warnings INTERFACE)
target_compile_options(zohar_warnings INTERFACE -Wall -Wextra -Werror -Wno-unused-parameter)

# Unused code of the static libraries is dropped at link time. This also removes
# the imports that such code would bring in (the Rust runtime inside the graphics
# library carries network functions that nothing calls).
add_compile_options(-ffunction-sections -fdata-sections)
if(APPLE)
    add_link_options(-Wl,-dead_strip)
elseif(NOT MSVC)
    add_link_options(-Wl,--gc-sections)
endif()

if(ZOHAR_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

include(cmake/Dependencies.cmake)
include(cmake/FFmpeg.cmake)

add_subdirectory(base)
add_subdirectory(games)
add_subdirectory(app)
add_subdirectory(tools)

if(ZOHAR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
