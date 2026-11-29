# RealLive GAN animation container header parser. Pure stdlib.
if(TARGET kotonoha_format_gan)
    return()
endif()

add_library(kotonoha_format_gan STATIC src/GanCodec.cpp)
target_include_directories(kotonoha_format_gan PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_gan PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_gan PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaGanTests tests/GanCodecTest.cpp)
    target_link_libraries(KotonohaGanTests PRIVATE kotonoha_format_gan)
    if(TARGET kotonoha_format_g00)
        target_link_libraries(KotonohaGanTests PRIVATE kotonoha_format_g00)
    endif()
    add_test(NAME Kotonoha.Gan COMMAND KotonohaGanTests)
    set_tests_properties(Kotonoha.Gan PROPERTIES LABELS "synthetic;fast")
endif()
