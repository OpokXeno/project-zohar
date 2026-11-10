function(zohar_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE zohar_base zohar_warnings)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME ${name} COMMAND ${name} ${CMAKE_CURRENT_BINARY_DIR})
endfunction()

zohar_test(test_zlog test_zlog.cpp)
zohar_test(test_zcfg test_zcfg.cpp)
zohar_test(test_zp test_zp.cpp)
zohar_test(test_zfs test_zfs.cpp)
zohar_test(test_zd test_zd.cpp)
target_link_libraries(test_zd PRIVATE zohar_lz4 miniz)

# The program starts, opens a hidden window, runs three frames and ends.
add_test(NAME app_smoke COMMAND zohar --smoke-test --data-dir ${CMAKE_CURRENT_BINARY_DIR}/app_smoke_root)
set_tests_properties(app_smoke test_zp PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")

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
