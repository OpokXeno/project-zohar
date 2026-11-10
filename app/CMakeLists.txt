# Program entry, launcher and game session.
add_executable(zohar main.cpp session.cpp launcher.cpp)
target_link_libraries(zohar PRIVATE zohar_x1_port zohar_x1_convert zohar_base zohar_imgui zohar_stb zohar_xxhash zohar_warnings)
# The battle overlay's library whole: its functions must win over the port's weak stand-ins.
if(TARGET zohar_x1_ov01)
    target_link_libraries(zohar PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,zohar_x1_ov01>")
endif()
