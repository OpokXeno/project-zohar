# Program entry, launcher and game session.
add_executable(zohar main.cpp session.cpp launcher.cpp)
target_link_libraries(zohar PRIVATE zohar_x1_convert zohar_base zohar_imgui zohar_stb zohar_xxhash zohar_warnings)
# The overlays' libraries whole: their functions must win over the port's weak stand-ins. The
# port's library goes whole as well, because the overlays call into it after the linker has
# passed it.
foreach(_unit port ov01 ov02 ov10 ov12)
    if(TARGET zohar_x1_${_unit})
        target_link_libraries(zohar PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,zohar_x1_${_unit}>")
    endif()
endforeach()
