# MPEG-2 program stream container probe (NitroSystem .ngs movies).
# Pure stdlib, no decoder and no engine types.
if(TARGET kotonoha_format_mpegps)
    return()
endif()

add_library(kotonoha_format_mpegps STATIC src/Container.cpp)
target_include_directories(kotonoha_format_mpegps PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_mpegps PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_mpegps PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaMpegPsTests tests/ContainerTest.cpp)
    target_link_libraries(KotonohaMpegPsTests PRIVATE kotonoha_format_mpegps)
    add_test(NAME Kotonoha.MpegPs COMMAND KotonohaMpegPsTests)
    set_tests_properties(Kotonoha.MpegPs PROPERTIES LABELS "synthetic;fast")
endif()
