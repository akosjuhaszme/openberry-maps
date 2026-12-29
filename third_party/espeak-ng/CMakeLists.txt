# eSpeak NG as a static library, for the app and for the host tests. See README.md.
file(GLOB OBM_ESPEAK_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/src/libespeak-ng/*.c"
    "${CMAKE_CURRENT_LIST_DIR}/src/ucd-tools/src/*.c")
add_library(espeakng STATIC ${OBM_ESPEAK_SOURCES})
target_include_directories(espeakng
    BEFORE PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/config"
        "${CMAKE_CURRENT_LIST_DIR}/src/libespeak-ng"
        "${CMAKE_CURRENT_LIST_DIR}/src/ucd-tools/src/include"
    PUBLIC "${CMAKE_CURRENT_LIST_DIR}/src/include")
target_compile_definitions(espeakng
    PUBLIC LIBESPEAK_NG_EXPORT=1
    PRIVATE "PATH_ESPEAK_DATA=\"/nonexistent\"")
target_compile_options(espeakng PRIVATE -O2 -fwrapv -fvisibility=hidden -w)
set_target_properties(espeakng PROPERTIES C_STANDARD 99 C_EXTENSIONS ON)
