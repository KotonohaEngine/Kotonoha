# School Days HQ retail save codecs (FlgH global flags, SLog local saves).
# Pure stdlib, game-neutral byte format; no engine or SDL types.
if(TARGET kotonoha_format_schooldayssave)
    return()
endif()

add_library(kotonoha_format_schooldayssave STATIC
    src/SchoolDaysPersistenceCodec.cpp
)
target_include_directories(kotonoha_format_schooldayssave PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_schooldayssave PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_schooldayssave PROPERTIES CXX_EXTENSIONS OFF)

if(BUILD_TESTING AND NOT ANDROID AND NOT EMSCRIPTEN)
    add_executable(KotonohaSchoolDaysSaveTests tests/SaveCodecTest.cpp)
    target_link_libraries(KotonohaSchoolDaysSaveTests PRIVATE
        kotonoha_format_schooldayssave)
    add_test(NAME Kotonoha.SchoolDaysSave COMMAND KotonohaSchoolDaysSaveTests)
    set_tests_properties(Kotonoha.SchoolDaysSave PROPERTIES
        LABELS "synthetic;fast")
endif()
