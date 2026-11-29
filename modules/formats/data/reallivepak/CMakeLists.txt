# RealLive PAK header probe. Pure stdlib; no game data is versioned.
if(TARGET kotonoha_format_reallivepak)
    return()
endif()

add_library(kotonoha_format_reallivepak STATIC src/Probe.cpp)
target_link_libraries(kotonoha_format_reallivepak PUBLIC
    kotonoha_format_rlcompression)
target_include_directories(kotonoha_format_reallivepak PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_reallivepak PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_reallivepak PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaRealLivePakProbeTests tests/PakProbeTest.cpp)
    target_link_libraries(KotonohaRealLivePakProbeTests PRIVATE
        kotonoha_format_reallivepak)
    add_test(NAME Kotonoha.RealLivePakProbe COMMAND KotonohaRealLivePakProbeTests)
    set_tests_properties(Kotonoha.RealLivePakProbe PROPERTIES
        LABELS "synthetic;fast")
endif()
