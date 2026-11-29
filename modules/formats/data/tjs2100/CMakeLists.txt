# Compiled TJS2100 script container parser. Pure stdlib.
if(TARGET kotonoha_format_tjs2100)
    return()
endif()

add_library(kotonoha_format_tjs2100 STATIC src/Tjs2100.cpp)
target_include_directories(kotonoha_format_tjs2100 PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_tjs2100 PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_tjs2100 PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaTjs2100Tests tests/Tjs2100Test.cpp)
    target_link_libraries(KotonohaTjs2100Tests PRIVATE kotonoha_format_tjs2100)
    add_test(NAME Kotonoha.Tjs2100 COMMAND KotonohaTjs2100Tests)
    set_tests_properties(Kotonoha.Tjs2100 PROPERTIES LABELS "synthetic;fast")
endif()
