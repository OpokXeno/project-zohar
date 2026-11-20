# Code that the game modules share. The support library holds what every game's code needs
# from the port and what does not depend on one game: the replacements for the console's
# runtime library, the rules of the console's float units and the vector library.
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    add_library(zohar_engine_support STATIC support/zgs_compat.c support/zgs_vec.c)
    target_include_directories(zohar_engine_support PUBLIC include)
    target_compile_options(zohar_engine_support PRIVATE -std=gnu17 -fno-strict-aliasing -fwrapv -fsigned-char)
    target_link_libraries(zohar_engine_support PUBLIC zohar_base PRIVATE zohar_fp_strict)
endif()
