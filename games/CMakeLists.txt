# Game modules. Each game has a converter part (used by zconv) and, later, its engine and game code.
add_library(zohar_x1_convert STATIC x1/convert/x1_archive.cpp)
target_include_directories(zohar_x1_convert PUBLIC x1/convert)
target_link_libraries(zohar_x1_convert PUBLIC zohar_base PRIVATE zohar_warnings zohar_xxhash)
