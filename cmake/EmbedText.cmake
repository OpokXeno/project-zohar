# Turns a text file into a C++ source that defines a string constant.
# Usage: cmake -DINPUT=file -DOUTPUT=file.cpp -DNAME=symbol -P EmbedText.cmake
file(READ "${INPUT}" content)
file(WRITE "${OUTPUT}" "// Generated from ${INPUT}. Do not edit.\nextern const char ${NAME}[];\nconst char ${NAME}[] = R\"zohar_text(${content})zohar_text\";\n")
