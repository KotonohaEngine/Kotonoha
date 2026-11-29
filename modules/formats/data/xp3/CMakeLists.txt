# Kirikiri XP3 outer-header probe (including PackinOne altered magic).
# Pure stdlib; no payload/index decryption is attempted.
if(TARGET kotonoha_format_xp3)
    return()
endif()

add_library(kotonoha_format_xp3 STATIC src/Xp3.cpp)
target_include_directories(kotonoha_format_xp3 PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_xp3 PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_xp3 PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaXp3Tests tests/Xp3Test.cpp)
    target_link_libraries(KotonohaXp3Tests PRIVATE kotonoha_format_xp3)
    add_test(NAME Kotonoha.Xp3 COMMAND KotonohaXp3Tests)
    set_tests_properties(Kotonoha.Xp3 PROPERTIES LABELS "synthetic;fast")
endif()
