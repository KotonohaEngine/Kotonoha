# NitroSystem version-3 PAK reader using the shared FileSystem byte source.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.21)
    project(kotonoha_provider_nitropak LANGUAGES CXX)
    include(CTest)
elseif(NOT DEFINED BUILD_TESTING)
    include(CTest)
endif()

if(TARGET kotonoha_provider_nitropak)
    return()
endif()

find_package(ZLIB REQUIRED)

add_library(kotonoha_provider_nitropak STATIC
    src/PakArchive.cpp
)

target_include_directories(kotonoha_provider_nitropak PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_link_libraries(kotonoha_provider_nitropak PUBLIC ZLIB::ZLIB)
if(TARGET KotonohaEngine)
    target_sources(kotonoha_provider_nitropak PRIVATE src/NitroPakAssets.cpp)
    target_link_libraries(kotonoha_provider_nitropak PUBLIC KotonohaEngine)
else()
    # Standalone parser tests use the exact same SDL-backed local source;
    # the engine-specific AssetProvider adapter is not part of this build.
    find_package(SDL3 CONFIG REQUIRED)
    target_sources(kotonoha_provider_nitropak PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../../../lib/src/filesystem/sources/SDLFileSource.cpp")
    target_include_directories(kotonoha_provider_nitropak PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}/../../../lib/include")
    target_link_libraries(kotonoha_provider_nitropak PRIVATE SDL3::SDL3)
endif()
target_compile_features(kotonoha_provider_nitropak PUBLIC cxx_std_17)
set_target_properties(kotonoha_provider_nitropak PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaNitroPakTests tests/PakArchiveTest.cpp)
    target_link_libraries(KotonohaNitroPakTests PRIVATE
        kotonoha_provider_nitropak)
    add_test(NAME Kotonoha.NitroPak COMMAND KotonohaNitroPakTests)
    set_tests_properties(Kotonoha.NitroPak PROPERTIES LABELS "synthetic;fast")
endif()
