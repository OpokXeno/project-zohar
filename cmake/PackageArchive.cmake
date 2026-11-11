# Writes the release archive of a build (cmake/Package.cmake defines what goes into it).
#   cmake -DBUILD_DIR=<build folder> -DOUT_DIR=<folder> -DNAME=<archive name> -DFORMAT=zip|tar.gz
#         -DCOMPONENT=<install component> [-DSTRIP=ON] -P cmake/PackageArchive.cmake
# The files are installed into OUT_DIR/stage/NAME and packed into OUT_DIR/NAME.FORMAT, with the
# folder NAME at the top of the archive. An earlier stage folder and archive are removed first.
foreach(_var BUILD_DIR OUT_DIR NAME FORMAT COMPONENT)
    if(NOT ${_var})
        message(FATAL_ERROR "PackageArchive.cmake needs -D${_var}=...")
    endif()
endforeach()

set(_stage "${OUT_DIR}/stage")
set(_archive "${OUT_DIR}/${NAME}.${FORMAT}")
file(REMOVE_RECURSE "${_stage}")
file(REMOVE "${_archive}")
file(MAKE_DIRECTORY "${_stage}")

set(_install ${CMAKE_COMMAND} --install "${BUILD_DIR}" --prefix "${_stage}/${NAME}" --component "${COMPONENT}")
if(STRIP)
    list(APPEND _install --strip)
endif()
execute_process(COMMAND ${_install} RESULT_VARIABLE _result OUTPUT_VARIABLE _output ERROR_VARIABLE _output)
if(NOT _result EQUAL 0)
    message(FATAL_ERROR "installing the release files failed:\n${_output}")
endif()

if(FORMAT STREQUAL "zip")
    set(_tar cf "${_archive}" --format=zip)
elseif(FORMAT STREQUAL "tar.gz")
    set(_tar czf "${_archive}" --format=gnutar)
else()
    message(FATAL_ERROR "unknown archive format ${FORMAT}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} -E tar ${_tar} "${NAME}" WORKING_DIRECTORY "${_stage}" RESULT_VARIABLE _result)
if(NOT _result EQUAL 0)
    message(FATAL_ERROR "packing ${_archive} failed")
endif()
message(STATUS "release archive: ${_archive}")
