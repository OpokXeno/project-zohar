# Program entry, launcher and game session. The program holds the game modules, whose code is
# built with Clang only: another compiler builds the base and the tools without the program.

# The movie decoding libraries beside the programs of this folder on Windows (cmake/FFmpeg.cmake).
cmake_language(DEFER CALL zohar_ffmpeg_copy_dlls)

if(NOT TARGET zohar_x1_main)
    return()
endif()
add_executable(zohar main.cpp session.cpp launcher.cpp display.cpp input_options.cpp input_screen.cpp overrides.cpp
    settings_view.cpp ui_strings.cpp)
target_link_libraries(zohar PRIVATE zohar_x1_convert zohar_x1_saves zohar_base zohar_imgui zohar_stb zohar_xxhash zohar_warnings)
# Every library of the game goes whole into the program. A weak stand-in of the port satisfies a
# reference, so the linker would never take the object of a library that holds the real
# function: with whole libraries the real function is always present and wins.
foreach(_unit port main ssd ov01 ov02 ov10 ov11 ov12)
    if(TARGET zohar_x1_${_unit})
        target_link_libraries(zohar PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,zohar_x1_${_unit}>")
    endif()
endforeach()
# The interface language files go beside the program, in the folder where it looks for them.
add_custom_command(TARGET zohar POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/lang $<TARGET_FILE_DIR:zohar>/lang
    VERBATIM)
