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
