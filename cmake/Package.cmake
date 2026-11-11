# The portable release archive: install rules of the files a player gets, and the target
# zohar_archive that installs them into a folder and packs the folder (cmake/PackageArchive.cmake).
#
# The archive holds the program, the converter a player runs on their own disc, the project data
# pack of each game, the interface language files, the shared libraries that are not part of the
# operating system, the project's license, the license texts of every third-party component
# (licenses/) and README.txt. It never holds game data: the player converts their own disc.
#
#   zohar-<version>-<system>-<processor>/
#       zohar, zconv            the program and the converter (.exe on Windows)
#       x1.project.zpk          the game text tables, made by the build
#       lang/                   interface language files
#       lib/                    shared libraries (beside the program on Windows)
#       LICENSE.txt, README.txt
#       licenses/               one folder per third-party component, and its index README.md

set(ZOHAR_PACKAGE_COMPONENT zohar_release)

string(TOLOWER "${CMAKE_SYSTEM_NAME}" _package_system)
if(_package_system STREQUAL "darwin")
    set(_package_system macos)
endif()
string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _package_cpu)
if(_package_cpu MATCHES "^(amd64|x64)$")
    set(_package_cpu x86_64)
elseif(_package_cpu STREQUAL "aarch64")
    set(_package_cpu arm64)
endif()
set(ZOHAR_PACKAGE_NAME "zohar-${PROJECT_VERSION}-${_package_system}-${_package_cpu}")
if(WIN32)
    set(ZOHAR_PACKAGE_FORMAT zip)
else()
    set(ZOHAR_PACKAGE_FORMAT tar.gz)
endif()
set(ZOHAR_PACKAGE_DIR "${CMAKE_BINARY_DIR}/package")
set(ZOHAR_PACKAGE_FILE "${ZOHAR_PACKAGE_DIR}/${ZOHAR_PACKAGE_NAME}.${ZOHAR_PACKAGE_FORMAT}")

# Shared libraries go to lib/ and the programs find them through a run path relative to their
# own folder. Windows looks for them beside the program.
if(WIN32)
    set(_package_lib_dir .)
elseif(APPLE)
    set(_package_lib_dir lib)
    set_target_properties(zohar zconv PROPERTIES INSTALL_RPATH "@executable_path/lib")
else()
    set(_package_lib_dir lib)
    set_target_properties(zohar zconv PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
endif()

install(TARGETS zohar zconv
    RUNTIME_DEPENDENCY_SET zohar_release_libraries
    RUNTIME DESTINATION . COMPONENT ${ZOHAR_PACKAGE_COMPONENT})

# The libraries that every system of the platform has stay out of the archive. Everything else
# that the programs load is copied: the movie decoding library, and SDL when the build uses a
# shared SDL from outside the system folders.
set(_package_system_libraries
    "^/lib/" "^/lib32/" "^/lib64/" "^/usr/lib/" "^/usr/lib32/" "^/usr/lib64/" "^/System/"
    ".*[Ww][Ii][Nn][Dd][Oo][Ww][Ss]/[Ss][Yy][Ss][Tt][Ee][Mm]32/.*"
    ".*[Ww][Ii][Nn][Dd][Oo][Ww][Ss]/[Ss][Yy][Ss][Ww][Oo][Ww]64/.*")
set(_package_search_dirs "")
if(ZOHAR_HAVE_FFMPEG)
    # The libraries themselves: lib on Linux and macOS, bin on Windows (tools/build/build_ffmpeg.sh).
    list(APPEND _package_search_dirs ${ZOHAR_FFMPEG_RUNTIME_DIRS})
endif()
# Windows programs built for the MSVC runtime load vcruntime140.dll, vcruntime140_1.dll and
# msvcp140.dll, which only a machine with the Visual C++ Redistributable has (the universal C
# runtime, ucrtbase.dll and the api-ms-win-crt-* sets, is part of Windows 10 and later, and the
# movie decoding libraries need nothing else). Microsoft lets an application carry them beside
# itself under the Visual Studio license as distributable code. With this option the archive
# takes the copies of the Redist folder of the Visual Studio found by vswhere (or the folder
# given), found before the system's own copies, so that only what the programs load is copied.
# Off by default: carrying them is a decision about the license of the building machine's Visual
# Studio, and licenses/ then needs their component (tools/ci/legal_scan.py).
if(WIN32)
    option(ZOHAR_PACKAGE_MSVC_RUNTIME "Put the Visual C++ runtime libraries beside the program in the archive" OFF)
    set(ZOHAR_MSVC_REDIST_DIR "" CACHE PATH "Folder with vcruntime140.dll and msvcp140.dll (Microsoft.VC*.CRT)")
    if(ZOHAR_PACKAGE_MSVC_RUNTIME)
        set(_package_crt_dir "${ZOHAR_MSVC_REDIST_DIR}")
        if(NOT _package_crt_dir)
            set(_package_vswhere "$ENV{ProgramFiles\(x86\)}/Microsoft Visual Studio/Installer/vswhere.exe")
            if(EXISTS "${_package_vswhere}")
                execute_process(COMMAND "${_package_vswhere}" -latest -products * -property installationPath
                    OUTPUT_VARIABLE _package_vs OUTPUT_STRIP_TRAILING_WHITESPACE)
            endif()
            string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" _package_vs_cpu)
            if(_package_vs_cpu MATCHES "^(amd64|x86_64)$")
                set(_package_vs_cpu x64)
            endif()
            file(GLOB _package_crt_dirs LIST_DIRECTORIES true
                "${_package_vs}/VC/Redist/MSVC/*/${_package_vs_cpu}/Microsoft.VC*.CRT")
            list(SORT _package_crt_dirs COMPARE NATURAL ORDER DESCENDING)
            list(GET _package_crt_dirs 0 _package_crt_dir)
        endif()
        if(NOT EXISTS "${_package_crt_dir}/vcruntime140.dll")
            message(FATAL_ERROR "zohar: no Visual C++ runtime libraries found, set ZOHAR_MSVC_REDIST_DIR")
        endif()
        message(STATUS "zohar: the archive carries the Visual C++ runtime libraries of ${_package_crt_dir}")
        list(PREPEND _package_search_dirs "${_package_crt_dir}")
    endif()
endif()
install(RUNTIME_DEPENDENCY_SET zohar_release_libraries
    DESTINATION ${_package_lib_dir} COMPONENT ${ZOHAR_PACKAGE_COMPONENT}
    PRE_EXCLUDE_REGEXES "^[Aa][Pp][Ii]-[Mm][Ss]-.*" "^[Ee][Xx][Tt]-[Mm][Ss]-.*"
    POST_EXCLUDE_REGEXES ${_package_system_libraries}
    DIRECTORIES ${_package_search_dirs})

if(APPLE)
    # Changing the run path and stripping break the signature that the linker gives every
    # program on ARM64, and the system then refuses to start it. The installed files get a
    # local signature again. It names no one and needs no certificate.
    install(CODE [[
        file(GLOB _signed "${CMAKE_INSTALL_PREFIX}/zohar" "${CMAKE_INSTALL_PREFIX}/zconv"
             "${CMAKE_INSTALL_PREFIX}/lib/*.dylib")
        foreach(_file IN LISTS _signed)
            execute_process(COMMAND codesign --force --sign - "${_file}" RESULT_VARIABLE _result)
            if(NOT _result EQUAL 0)
                message(FATAL_ERROR "codesign failed on ${_file}")
            endif()
        endforeach()
    ]] COMPONENT ${ZOHAR_PACKAGE_COMPONENT})
endif()

# The project data pack of each game, made beside the program by app/CMakeLists.txt.
get_target_property(_package_program_dir zohar BINARY_DIR)
if(TARGET zohar_x1_project_pack)
    install(FILES "${_package_program_dir}/x1.project.zpk" DESTINATION . COMPONENT ${ZOHAR_PACKAGE_COMPONENT})
endif()

install(DIRECTORY "${PROJECT_SOURCE_DIR}/app/lang/" DESTINATION lang COMPONENT ${ZOHAR_PACKAGE_COMPONENT}
    FILES_MATCHING PATTERN "*.toml")

install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION . RENAME LICENSE.txt COMPONENT ${ZOHAR_PACKAGE_COMPONENT})
configure_file("${PROJECT_SOURCE_DIR}/app/package/README.txt.in" "${CMAKE_BINARY_DIR}/package-files/README.txt" @ONLY)
install(FILES "${CMAKE_BINARY_DIR}/package-files/README.txt" DESTINATION . COMPONENT ${ZOHAR_PACKAGE_COMPONENT})

# Every component folder of licenses/ with its license and notice texts, and the index.
file(GLOB _package_components LIST_DIRECTORIES true "${PROJECT_SOURCE_DIR}/licenses/*")
foreach(_component IN LISTS _package_components)
    get_filename_component(_name "${_component}" NAME)
    if(IS_DIRECTORY "${_component}" AND NOT _name STREQUAL "_cache")
        install(DIRECTORY "${_component}" DESTINATION licenses COMPONENT ${ZOHAR_PACKAGE_COMPONENT})
    endif()
endforeach()
install(FILES "${PROJECT_SOURCE_DIR}/licenses/README.md" DESTINATION licenses COMPONENT ${ZOHAR_PACKAGE_COMPONENT})

# zohar_archive: the archive of this build in build/<preset>/package/.
set(ZOHAR_PACKAGE_STRIP ON)
if(MSVC OR NOT CMAKE_STRIP)
    set(ZOHAR_PACKAGE_STRIP OFF)
endif()
add_custom_target(zohar_archive
    COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -DOUT_DIR=${ZOHAR_PACKAGE_DIR}
            -DNAME=${ZOHAR_PACKAGE_NAME} -DFORMAT=${ZOHAR_PACKAGE_FORMAT} -DCOMPONENT=${ZOHAR_PACKAGE_COMPONENT}
            -DSTRIP=${ZOHAR_PACKAGE_STRIP} -P ${PROJECT_SOURCE_DIR}/cmake/PackageArchive.cmake
    COMMENT "Writing the release archive ${ZOHAR_PACKAGE_FILE}"
    USES_TERMINAL VERBATIM)
add_dependencies(zohar_archive zohar zconv)
if(TARGET zohar_x1_project_pack)
    add_dependencies(zohar_archive zohar_x1_project_pack)
endif()
