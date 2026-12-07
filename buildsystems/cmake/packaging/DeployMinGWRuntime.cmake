# Deploy the MinGW GCC runtime and the vcpkg runtime DLLs next to a Windows
# executable.
#
# file(GET_RUNTIME_DEPENDENCIES) cannot reliably resolve the GCC runtime stack
# on a cross-compiling host: libwinpthread-1.dll, libgcc_s_*.dll and
# libstdc++-6.dll live in the compiler sysroot, outside the vcpkg search paths.
# Transitive imports (e.g. libplutosvg.dll pulled in by SDL3_ttf) can also be
# missed when the import table is inspected from a non-Windows host. Copy the
# complete deployment set explicitly instead of relying on import discovery.

if(NOT DEFINED TARGET_DIR OR NOT IS_DIRECTORY "${TARGET_DIR}")
    message(FATAL_ERROR
        "[Kotonoha] Missing or invalid runtime deployment directory: "
        "${TARGET_DIR}")
endif()

if(NOT DEFINED MINGW_RUNTIME_DLLS)
    set(MINGW_RUNTIME_DLLS "")
endif()
if(NOT DEFINED VCPKG_BIN_DIR)
    set(VCPKG_BIN_DIR "")
endif()
if(NOT DEFINED KOTONOHA_MINGW_XP_COMPAT)
    set(KOTONOHA_MINGW_XP_COMPAT OFF)
endif()

set(runtime_dlls ${MINGW_RUNTIME_DLLS})

if(VCPKG_BIN_DIR AND IS_DIRECTORY "${VCPKG_BIN_DIR}")
    file(GLOB vcpkg_dlls LIST_DIRECTORIES FALSE "${VCPKG_BIN_DIR}/*.dll")
    list(APPEND runtime_dlls ${vcpkg_dlls})
endif()

if(KOTONOHA_MINGW_XP_COMPAT)
    # No Kotonoha target imports avdevice. FFmpeg's optional device-capture
    # DLL imports wcscpy_s, which the XP MSVCRT does not export.
    list(FILTER runtime_dlls EXCLUDE REGEX "[/\\\\]avdevice-[0-9]+\\.dll$")
    file(GLOB xp_avdevice_dlls LIST_DIRECTORIES FALSE
        "${TARGET_DIR}/avdevice-*.dll")
    if(xp_avdevice_dlls)
        file(REMOVE ${xp_avdevice_dlls})
    endif()
endif()

foreach(dll IN LISTS runtime_dlls)
    if(NOT EXISTS "${dll}")
        message(FATAL_ERROR "[Kotonoha] Runtime DLL is missing: ${dll}")
    endif()
    file(COPY "${dll}" DESTINATION "${TARGET_DIR}")
endforeach()

if(KOTONOHA_MINGW_XP_COMPAT)
    if(NOT DEFINED XP_RUNTIME_PATCH_SCRIPT OR
       NOT EXISTS "${XP_RUNTIME_PATCH_SCRIPT}")
        message(FATAL_ERROR
            "[Kotonoha] XP runtime compatibility patch script is missing")
    endif()
    find_program(powershell_executable NAMES powershell.exe pwsh.exe REQUIRED)
    execute_process(
        COMMAND "${powershell_executable}" -NoProfile -ExecutionPolicy Bypass
            -File "${XP_RUNTIME_PATCH_SCRIPT}"
            "${TARGET_DIR}/libstdc++-6.dll"
        RESULT_VARIABLE patch_result
        OUTPUT_VARIABLE patch_output
        ERROR_VARIABLE patch_error
    )
    if(NOT patch_result EQUAL 0)
        message(FATAL_ERROR
            "[Kotonoha] Could not apply XP MinGW runtime compatibility "
            "patch: ${patch_error}")
    endif()
    message(STATUS "${patch_output}")
endif()

list(LENGTH runtime_dlls deployed_count)
message(STATUS "[Kotonoha] Deployed ${deployed_count} runtime DLLs to ${TARGET_DIR}")
