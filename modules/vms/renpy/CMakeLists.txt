# Ren'Py virtual machine shared by DDLC and Katawa Shoujo.
# CPython interpreter metadata is shared across both Ren'Py game subdirectories.
# FindPython3 does not expose Python3_STDLIB on every CMake version.
# Resolve it with the selected interpreter rather than shipping an empty path.
if(NOT KOTONOHA_USE_PYTHON_STUBS)
    if(EMSCRIPTEN)
        if(NOT KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT)
            message(FATAL_ERROR
                "Ren'Py Emscripten requires KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT")
        endif()
        set(_renpy_python_stdlib
            "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/lib/python314.zip")
        if(NOT EXISTS "${_renpy_python_stdlib}")
            message(FATAL_ERROR
                "Ren'Py Emscripten CPython stdlib archive is missing: ${_renpy_python_stdlib}")
        endif()
        set(KOTONOHA_RENPY_PYTHON_STDLIB "${_renpy_python_stdlib}"
            CACHE INTERNAL "Ren'Py shared CPython standard library" FORCE)
        set(KOTONOHA_RENPY_PYTHON_VERSION "3.14" CACHE INTERNAL
            "Ren'Py shared CPython version" FORCE)
    elseif(ANDROID)
        # Android stages the CPython stdlib via Gradle from vcpkg-python;
        # do not try to execute the cross-compiled target interpreter on host.
        set(KOTONOHA_RENPY_PYTHON_STDLIB "" CACHE INTERNAL
            "Ren'Py shared CPython standard library" FORCE)
        set(KOTONOHA_RENPY_PYTHON_VERSION
            "${Python3_VERSION_MAJOR}.${Python3_VERSION_MINOR}" CACHE INTERNAL
            "Ren'Py shared CPython version" FORCE)
    else()
        if(NOT Python3_EXECUTABLE OR NOT Python3_VERSION_MAJOR OR NOT Python3_VERSION_MINOR)
            message(FATAL_ERROR "Ren'Py requires a configured CPython interpreter")
        endif()
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" -c "import sysconfig; print(sysconfig.get_path('stdlib'))"
            OUTPUT_VARIABLE _renpy_python_stdlib
            OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE _renpy_python_result
        )
        if(NOT _renpy_python_result EQUAL 0 OR
           NOT EXISTS "${_renpy_python_stdlib}/encodings/__init__.py")
            message(FATAL_ERROR
                "Cannot locate the CPython standard library for Ren'Py: ${_renpy_python_stdlib}")
        endif()
        set(KOTONOHA_RENPY_PYTHON_STDLIB "${_renpy_python_stdlib}" CACHE INTERNAL
            "Ren'Py shared CPython standard library" FORCE)
        set(KOTONOHA_RENPY_PYTHON_VERSION
            "${Python3_VERSION_MAJOR}.${Python3_VERSION_MINOR}" CACHE INTERNAL
            "Ren'Py shared CPython version" FORCE)
    endif()
endif()

if(TARGET kotonoha_vm_renpy)
    return()
endif()

if(KOTONOHA_USE_PYTHON_STUBS)
    set(_renpy_python_source "${CMAKE_CURRENT_LIST_DIR}/src/PythonDummy.cpp")
else()
    set(_renpy_python_source "${CMAKE_CURRENT_LIST_DIR}/src/Python.cpp")
endif()
add_library(kotonoha_vm_renpy STATIC
    "${CMAKE_CURRENT_LIST_DIR}/src/Vm.cpp" "${_renpy_python_source}")

target_include_directories(kotonoha_vm_renpy PUBLIC "${CMAKE_CURRENT_LIST_DIR}/include")
if(EMSCRIPTEN AND NOT KOTONOHA_USE_PYTHON_STUBS)
    set(_renpy_python_include
        "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/include/python3.14")
    set(_renpy_python_library
        "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/lib/libpython3.14.a")
    set(_renpy_python_ffi
        "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/lib/libffi.a")
    set(_renpy_python_mpdec
        "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/lib/libmpdec.a")
    set(_renpy_python_hacl
        "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/lib/libhacl.a")
    set(_renpy_python_expat
        "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/lib/libexpat.a")
    if(NOT EXISTS "${_renpy_python_include}/Python.h" OR
       NOT EXISTS "${_renpy_python_include}/pyconfig.h" OR
       NOT EXISTS "${_renpy_python_library}" OR
       NOT EXISTS "${_renpy_python_ffi}" OR
       NOT EXISTS "${_renpy_python_mpdec}" OR
       NOT EXISTS "${_renpy_python_hacl}" OR
       NOT EXISTS "${_renpy_python_expat}")
        message(FATAL_ERROR
            "Incomplete staged static CPython 3.14 Emscripten runtime under "
            "${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}")
    endif()
    target_include_directories(kotonoha_vm_renpy SYSTEM PRIVATE
        "${_renpy_python_include}")
    target_link_libraries(kotonoha_vm_renpy PRIVATE
        "${_renpy_python_library}" "${_renpy_python_ffi}"
        "${_renpy_python_mpdec}" "${_renpy_python_hacl}"
        "${_renpy_python_expat}")
    target_link_options(kotonoha_vm_renpy INTERFACE
        "SHELL:--preload-file \"${KOTONOHA_RENPY_EMSCRIPTEN_PYTHON_ROOT}/lib/python314.zip@/lib/python314.zip\""
        "-sUSE_ZLIB" "-sUSE_BZIP2" "-sUSE_SQLITE3"
        "-lpthread" "-ldl" "-lm")
    target_compile_definitions(kotonoha_vm_renpy PRIVATE
        KOTONOHA_RENPY_EMSCRIPTEN_PYTHON)
    target_link_libraries(kotonoha_vm_renpy PUBLIC KotonohaEngine
        PRIVATE DdlcFormats)
elseif(EMSCRIPTEN OR KOTONOHA_USE_PYTHON_STUBS)
    target_link_libraries(kotonoha_vm_renpy PUBLIC KotonohaEngine PRIVATE DdlcFormats)
else()
    if(TARGET Python3::Python)
        set_target_properties(Python3::Python PROPERTIES IMPORTED_GLOBAL TRUE)
    endif()
    target_link_libraries(kotonoha_vm_renpy PUBLIC KotonohaEngine PRIVATE DdlcFormats Python3::Python)
endif()
target_compile_features(kotonoha_vm_renpy PUBLIC cxx_std_20)
set_target_properties(kotonoha_vm_renpy PROPERTIES CXX_EXTENSIONS OFF)
