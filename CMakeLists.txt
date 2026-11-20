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
    message(WARNING "The game code is built with Clang only. With ${CMAKE_C_COMPILER_ID} this build has the base, "
                    "the converter, the tools and their tests, but not the game libraries and not the program.")
endif()

# Warnings for new code. Ported game code sets its own relaxed set.
add_library(zohar_warnings INTERFACE)
target_compile_options(zohar_warnings INTERFACE -Wall -Wextra -Werror -Wno-unused-parameter)

# Code whose results the game state depends on rounds every multiply and every add on its own,
# as the original's float unit did: no fused multiply-add. Compilers fuse by default on ARM64
# (and with FMA enabled on x86-64), which would give results that differ from the original and
# between the platforms. MSVC itself does not fuse under /fp:precise, its default, unless
# /fp:contract is given. Linked by the game libraries, the port's code and the base's runtime,
# script and vertex stage sources.
add_library(zohar_fp_strict INTERFACE)
if(MSVC AND CMAKE_C_COMPILER_ID MATCHES "Clang")
    target_compile_options(zohar_fp_strict INTERFACE /clang:-ffp-contract=off)
elseif(MSVC)
    target_compile_options(zohar_fp_strict INTERFACE /fp:precise)
else()
    target_compile_options(zohar_fp_strict INTERFACE -ffp-contract=off)
endif()

# Unused code of the static libraries is dropped at link time. This also removes
# the imports that such code would bring in (the Rust runtime inside the graphics
# library carries network functions that nothing calls).
add_compile_options(-ffunction-sections -fdata-sections)
if(APPLE)
    add_link_options(-Wl,-dead_strip)
elseif(NOT MSVC)
    add_link_options(-Wl,--gc-sections)
endif()

# Source file names that the code keeps as text (asserts, log lines) are written relative to
# the source and build folders, so that no program names a folder of the build machine. Debug
# information keeps its full paths: the release archive strips it.
if(NOT MSVC)
    add_compile_options("-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/=" "-fmacro-prefix-map=${CMAKE_BINARY_DIR}/=")
endif()

if(ZOHAR_SANITIZE)
    # Address and undefined behaviour sanitizers at -O1 with frame pointers. Game code is
    # built with -fwrapv, so signed overflow is defined there and its check is left out.
    # Address reports may continue (ASAN_OPTIONS=halt_on_error=0) so that one session can
    # collect several of them. Reports from the prebuilt graphics library and the driver
    # are suppressed by tools/ci/asan.supp, ubsan.supp and lsan.supp, which the asan test
    # preset passes to every test (CMakePresets.json).
    add_compile_options(-O1 -fsanitize=address,undefined -fno-sanitize=signed-integer-overflow
                        -fsanitize-recover=address -fsanitize-address-globals-dead-stripping
                        -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
    # The address sanitizer keeps a global's metadata in a section linked to the global, and
    # only lld drops both together when the global is unused. With the system linker every
    # instrumented global stays and pulls in code the test programs do not link.
    find_program(ZOHAR_LLD ld.lld)
    if(ZOHAR_LLD AND NOT APPLE AND NOT MSVC)
        add_link_options(-fuse-ld=lld)
    endif()
endif()

include(cmake/Dependencies.cmake)
include(cmake/FFmpeg.cmake)

add_subdirectory(base)
add_subdirectory(engine)
add_subdirectory(games)
add_subdirectory(app/strings)
add_subdirectory(app)
add_subdirectory(tools)
# The release archive needs the program, which a build without the game libraries does not make.
if(TARGET zohar)
    include(cmake/Package.cmake)
endif()

if(ZOHAR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
