# The program's English interface texts: the language file en.toml built into a small library,
# so that the program has every text without a file beside it. The same file ships in the folder
# lang, where a changed copy replaces the built-in texts.
set(_in "${PROJECT_SOURCE_DIR}/app/lang/en.toml")
set(_out "${CMAKE_CURRENT_BINARY_DIR}/en.toml.cpp")
add_custom_command(OUTPUT "${_out}"
    COMMAND ${CMAKE_COMMAND} -DINPUT=${_in} -DOUTPUT=${_out} -DNAME=zohar_lang_english_text
            -P "${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake"
    DEPENDS "${_in}" "${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake"
    VERBATIM)
add_library(zohar_lang STATIC english.cpp "${_out}")
target_include_directories(zohar_lang PUBLIC "${PROJECT_SOURCE_DIR}/app")
target_link_libraries(zohar_lang PUBLIC zohar_base PRIVATE zohar_warnings)
