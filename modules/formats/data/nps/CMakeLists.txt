# NitroSystem NPS script parser. Pure stdlib, game-neutral.
if(TARGET kotonoha_format_nps)
    return()
endif()

add_library(kotonoha_format_nps STATIC src/NpsScript.cpp src/NpsRuntime.cpp)
target_include_directories(kotonoha_format_nps PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_nps PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_nps PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaNpsTests tests/NpsScriptTest.cpp)
    target_link_libraries(KotonohaNpsTests PRIVATE kotonoha_format_nps)
    add_test(NAME Kotonoha.Nps COMMAND KotonohaNpsTests)
    set_tests_properties(Kotonoha.Nps PROPERTIES LABELS "synthetic;fast")
endif()
