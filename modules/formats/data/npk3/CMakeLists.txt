# NPK3 v1 archive header probe (Nitro+ N2System). Pure stdlib.
if(TARGET kotonoha_format_npk3)
    return()
endif()

add_library(kotonoha_format_npk3 STATIC src/Npk3.cpp)
target_include_directories(kotonoha_format_npk3 PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_npk3 PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_npk3 PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaNpk3Tests tests/Npk3Test.cpp)
    target_link_libraries(KotonohaNpk3Tests PRIVATE kotonoha_format_npk3)
    add_test(NAME Kotonoha.Npk3 COMMAND KotonohaNpk3Tests)
    set_tests_properties(Kotonoha.Npk3 PROPERTIES LABELS "synthetic;fast")
endif()
