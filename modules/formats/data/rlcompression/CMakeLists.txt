# RealLive XOR/LZSS script decoder. Pure stdlib, header-only.
if(TARGET kotonoha_format_rlcompression)
    return()
endif()

add_library(kotonoha_format_rlcompression INTERFACE)
target_include_directories(kotonoha_format_rlcompression INTERFACE
    "${CMAKE_CURRENT_LIST_DIR}/include"
)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaRealLiveCompressionTests tests/CompressionTest.cpp)
    target_link_libraries(KotonohaRealLiveCompressionTests PRIVATE
        kotonoha_format_rlcompression)
    add_test(NAME Kotonoha.RealLiveCompression
             COMMAND KotonohaRealLiveCompressionTests)
    set_tests_properties(Kotonoha.RealLiveCompression PROPERTIES
        LABELS "synthetic;fast")
endif()
