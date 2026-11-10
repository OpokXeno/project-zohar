function(zohar_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE zohar_base zohar_warnings)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME ${name} COMMAND ${name} ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

zohar_test(test_zlog test_zlog.cpp)
zohar_test(test_zcfg test_zcfg.cpp)
zohar_test(test_zp test_zp.cpp)
zohar_test(test_zmem test_zmem.cpp)
zohar_test(test_zrt test_zrt.cpp)
zohar_test(test_zi test_zi.cpp)
zohar_test(test_zfs test_zfs.cpp)
zohar_test(test_zd test_zd.cpp)
target_link_libraries(test_zd PRIVATE zohar_lz4 miniz)

# The program starts, opens a hidden window, runs three frames and ends.
add_test(NAME app_smoke COMMAND zohar --smoke-test --data-dir ${CMAKE_CURRENT_BINARY_DIR}/app_smoke_root)
set_tests_properties(app_smoke test_zp test_zrt PROPERTIES
    ENVIRONMENT "SDL_VIDEODRIVER=dummy;LSAN_OPTIONS=suppressions=${PROJECT_SOURCE_DIR}/tools/ci/lsan.supp:print_suppressions=0")

zohar_test(test_x1_archive test_x1_archive.cpp)
target_link_libraries(test_x1_archive PRIVATE zohar_x1_convert)

# The device layer on each graphics path of the machine. A missing path skips its test.
add_executable(test_zr_gpu test_zr_gpu.cpp)
target_link_libraries(test_zr_gpu PRIVATE zohar_base zohar_warnings)
target_include_directories(test_zr_gpu PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
foreach(backend default vulkan gl)
    add_test(NAME test_zr_gpu_${backend} COMMAND test_zr_gpu ${CMAKE_CURRENT_BINARY_DIR} ${backend})
    set_tests_properties(test_zr_gpu_${backend} PROPERTIES SKIP_RETURN_CODE 77 LABELS gpu)
endforeach()
add_test(NAME test_zr_gpu_software_gl COMMAND test_zr_gpu ${CMAKE_CURRENT_BINARY_DIR} gl)
set_tests_properties(test_zr_gpu_software_gl PROPERTIES SKIP_RETURN_CODE 77 LABELS gpu
    ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;__GLX_VENDOR_LIBRARY_NAME=mesa;__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json")

zohar_test(test_imgcmp test_imgcmp.cpp)
target_link_libraries(test_imgcmp PRIVATE zohar_imgcmp)

# Public headers compile as C17 and fixed layouts hold.
add_executable(test_layout test_layout.c)
target_link_libraries(test_layout PRIVATE zohar_base zohar_warnings)
add_test(NAME test_layout COMMAND test_layout)

# Repository rules.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_test(NAME check_includes COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/ci/check_includes.py ${PROJECT_SOURCE_DIR})
    add_test(NAME legal_scan_source COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/ci/legal_scan.py source ${PROJECT_SOURCE_DIR})
    add_test(NAME legal_scan_binary COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/ci/legal_scan.py binary
             $<TARGET_FILE:zohar> $<TARGET_FILE:zconv> $<TARGET_FILE:zimgcmp>)
endif()

zohar_test(test_x1_convert test_x1_convert.cpp)
target_link_libraries(test_x1_convert PRIVATE zohar_x1_convert)

# Ported game code. Each test links the game's unit library with stand-ins for what is not ported yet.
if(TARGET zohar_x1_main)
    add_executable(test_x1_thread test_x1_thread.c)
    target_link_libraries(test_x1_thread PRIVATE zohar_x1_main zohar_x1_port zohar_x1_flags zohar_base)
    add_test(NAME test_x1_thread COMMAND test_x1_thread)
endif()

# The render services on each graphics path of the machine.
add_executable(test_zr test_zr.cpp)
target_link_libraries(test_zr PRIVATE zohar_base zohar_warnings)
target_include_directories(test_zr PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
foreach(backend default gl)
    add_test(NAME test_zr_${backend} COMMAND test_zr ${CMAKE_CURRENT_BINARY_DIR} ${backend})
    set_tests_properties(test_zr_${backend} PROPERTIES SKIP_RETURN_CODE 77 LABELS gpu)
endforeach()
add_test(NAME test_zr_software_gl COMMAND test_zr ${CMAKE_CURRENT_BINARY_DIR} gl)
set_tests_properties(test_zr_software_gl PROPERTIES SKIP_RETURN_CODE 77 LABELS gpu
    ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;__GLX_VENDOR_LIBRARY_NAME=mesa;__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json")
