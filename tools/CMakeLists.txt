# Command-line tools.
add_executable(zconv zconv/main.cpp)
target_link_libraries(zconv PRIVATE zohar_base zohar_x1_convert zohar_warnings)
