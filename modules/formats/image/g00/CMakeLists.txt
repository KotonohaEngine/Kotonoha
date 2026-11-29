# RealLive G00/PDT image decoder and ANM sprite animation.
# Pure stdlib codec: returns neutral RGBA pixels and region metadata.
if(TARGET kotonoha_format_g00)
    return()
endif()

add_library(kotonoha_format_g00 STATIC src/Images.cpp)
target_include_directories(kotonoha_format_g00 PUBLIC
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
target_compile_features(kotonoha_format_g00 PUBLIC cxx_std_17)
set_target_properties(kotonoha_format_g00 PROPERTIES CXX_EXTENSIONS OFF)
