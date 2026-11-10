# Command-line tools.
add_executable(zconv zconv/main.cpp)
target_link_libraries(zconv PRIVATE zohar_base zohar_x1_convert zohar_stb zohar_warnings)

add_library(zohar_imgcmp STATIC zimgcmp/compare.cpp)
target_include_directories(zohar_imgcmp PUBLIC zimgcmp)
target_link_libraries(zohar_imgcmp PRIVATE zohar_warnings)
add_executable(zimgcmp zimgcmp/main.cpp)
target_link_libraries(zimgcmp PRIVATE zohar_imgcmp zohar_stb)

add_executable(zspike zspike/main.cpp)
target_link_libraries(zspike PRIVATE zohar_base zohar_stb zohar_warnings)

add_executable(zmodel zmodel/main.cpp)
target_link_libraries(zmodel PRIVATE zohar_base zohar_x1_convert zohar_warnings)

add_executable(zscript zscript/main.cpp)
target_link_libraries(zscript PRIVATE zohar_base zohar_warnings)

add_executable(zview zview/main.cpp)
target_link_libraries(zview PRIVATE zohar_base zohar_stb zohar_warnings)
