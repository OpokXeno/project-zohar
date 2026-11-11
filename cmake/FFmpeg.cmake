# The movie decoding library: prebuilt shared libraries from tools/build/build_ffmpeg.sh.
# Defines the imported target zohar_ffmpeg and ZOHAR_HAVE_FFMPEG when the build is present. The
# build is looked for in the download cache (ZOHAR_DEP_CACHE, cmake/Dependencies.cmake).
set(_ffmpeg_tag n9.0.2)
string(TOLOWER "${CMAKE_SYSTEM_NAME}" _ffmpeg_system)
set(_ffmpeg_dir "${ZOHAR_DEP_CACHE}/ffmpeg-${_ffmpeg_tag}-${_ffmpeg_system}-${CMAKE_SYSTEM_PROCESSOR}")
set(ZOHAR_HAVE_FFMPEG OFF)
if(EXISTS "${_ffmpeg_dir}/.complete")
    add_library(zohar_ffmpeg INTERFACE)
    target_include_directories(zohar_ffmpeg SYSTEM INTERFACE "${_ffmpeg_dir}/include")
    foreach(_lib avformat avcodec swresample avutil)
        # Looked for again at every configure, so that another cache folder takes effect.
        unset(_ffmpeg_${_lib} CACHE)
        find_library(_ffmpeg_${_lib} NAMES ${_lib} PATHS "${_ffmpeg_dir}/lib" "${_ffmpeg_dir}/bin" NO_DEFAULT_PATH REQUIRED)
        target_link_libraries(zohar_ffmpeg INTERFACE "${_ffmpeg_${_lib}}")
    endforeach()
    set(ZOHAR_FFMPEG_LIBRARY_DIR "${_ffmpeg_dir}/lib")
    # Windows keeps the libraries themselves in bin, beside their import libraries' folder.
    set(ZOHAR_FFMPEG_RUNTIME_DIRS "${_ffmpeg_dir}/lib" "${_ffmpeg_dir}/bin")
    set(ZOHAR_HAVE_FFMPEG ON)
    message(STATUS "zohar: movie decoding library found in ${_ffmpeg_dir}")
else()
    message(STATUS "zohar: movie decoding library not built (run tools/build/build_ffmpeg.sh). Movies are disabled in this build")
endif()
