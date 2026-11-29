# RealLive FONT__INFO / FONTZC__INFO glyph-table parser. Pure stdlib.
if(TARGET kotonoha_format_fontinfo)
    return()
endif()

add_library(kotonoha_format_fontinfo STATIC src/FontInfo.cpp)
target_include_directories(kotonoha_format_fontinfo PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_fontinfo PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_fontinfo PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaFontInfoTests tests/FontInfoTest.cpp)
    target_link_libraries(KotonohaFontInfoTests PRIVATE kotonoha_format_fontinfo kotonoha_format_cz)
    add_test(NAME Kotonoha.FontInfo COMMAND KotonohaFontInfoTests)
    set_tests_properties(Kotonoha.FontInfo PROPERTIES LABELS "synthetic;fast")
endif()
