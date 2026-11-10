# Command-line tools.
add_executable(zconv zconv/main.cpp)
target_link_libraries(zconv PRIVATE zohar_base zohar_warnings)
