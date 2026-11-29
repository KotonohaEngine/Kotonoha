# Artemis BOWG/BOWX retail save codec.
if(TARGET kotonoha_format_artemissave)
    return()
endif()

find_package(ZLIB REQUIRED)

add_library(kotonoha_format_artemissave STATIC src/SaveCodec.cpp)
target_include_directories(kotonoha_format_artemissave PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_link_libraries(kotonoha_format_artemissave PUBLIC ZLIB::ZLIB)
target_compile_features(kotonoha_format_artemissave PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_artemissave PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaArtemisSaveTests tests/SaveCodecTest.cpp)
    target_link_libraries(KotonohaArtemisSaveTests PRIVATE
        kotonoha_format_artemissave)
    add_test(NAME Kotonoha.ArtemisSave COMMAND KotonohaArtemisSaveTests)
    set_tests_properties(Kotonoha.ArtemisSave PROPERTIES
        LABELS "synthetic;fast")
endif()
