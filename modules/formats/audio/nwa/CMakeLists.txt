# RealLive NWA voice decoder and OVK/NWK slice-table parser.
# Pure-stdlib header-only codec returning canonical interleaved PCM.
if(TARGET kotonoha_format_nwa)
    return()
endif()

add_library(kotonoha_format_nwa INTERFACE)
target_include_directories(kotonoha_format_nwa INTERFACE
    "${CMAKE_CURRENT_LIST_DIR}/include"
)
