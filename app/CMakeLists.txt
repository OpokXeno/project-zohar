# Program entry, launcher and game session.
add_executable(zohar main.cpp session.cpp launcher.cpp)
target_link_libraries(zohar PRIVATE zohar_x1_port zohar_base zohar_warnings)
