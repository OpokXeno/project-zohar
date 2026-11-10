# Program entry and launcher.
add_executable(zohar main.cpp)
target_link_libraries(zohar PRIVATE zohar_base zohar_warnings)
