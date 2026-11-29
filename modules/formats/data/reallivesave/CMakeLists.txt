# RealLive AVG_* native save header parser. Pure stdlib, no game data.
if(TARGET kotonoha_format_reallivesave)
    return()
endif()

add_library(kotonoha_format_reallivesave STATIC src/SaveCodec.cpp)
target_include_directories(kotonoha_format_reallivesave PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_reallivesave PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_reallivesave PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaRealLiveSaveTests tests/SaveCodecTest.cpp)
    target_link_libraries(KotonohaRealLiveSaveTests PRIVATE
        kotonoha_format_reallivesave)
    add_test(NAME Kotonoha.RealLiveSave COMMAND KotonohaRealLiveSaveTests)
    set_tests_properties(Kotonoha.RealLiveSave PROPERTIES
        LABELS "synthetic;fast")
endif()
