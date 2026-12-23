cmake_minimum_required(VERSION 3.29)

set(
  CMAKE_MSVC_RUNTIME_LIBRARY
  "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
set(CMAKE_C_FLAGS_MINSIZEREL "/O1 /Ob2 /DNDEBUG")
set(CMAKE_CXX_FLAGS_MINSIZEREL "/O1 /Ob2 /DNDEBUG")

project(setdll LANGUAGES C CXX RC)

if(NOT WIN32)
  message(FATAL_ERROR "setdll only supports Windows.")
endif()

if(NOT MSVC)
  message(
    FATAL_ERROR
    "setdll requires an MSVC-compatible compiler frontend."
  )
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_VS_PLATFORM_NAME)
  string(TOLOWER "${CMAKE_VS_PLATFORM_NAME}" SETDLL_ARCH)
  if(SETDLL_ARCH STREQUAL "win32")
    set(SETDLL_ARCH x86)
  endif()
else()
  set(SETDLL_ARCH "" CACHE STRING "Target architecture")
  set_property(CACHE SETDLL_ARCH PROPERTY STRINGS x86 x64 arm64)
endif()

if(NOT SETDLL_ARCH MATCHES "^(x86|x64|arm64)$")
  message(FATAL_ERROR "SETDLL_ARCH must be x86, x64, or arm64.")
endif()

set(
  SETDLL_BUILD_VERSION
  ""
  CACHE STRING
  "Override the embedded build version"
)
set(
  SETDLL_EFFECTIVE_BUILD_VERSION
  "${SETDLL_BUILD_VERSION}"
)

if(NOT SETDLL_EFFECTIVE_BUILD_VERSION)
  find_package(Git QUIET)
  if(Git_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/.git")
    execute_process(
      COMMAND
        "${GIT_EXECUTABLE}" -C "${CMAKE_SOURCE_DIR}"
        rev-parse --short=7 HEAD
      RESULT_VARIABLE SETDLL_GIT_RESULT
      OUTPUT_VARIABLE SETDLL_GIT_COMMIT
      OUTPUT_STRIP_TRAILING_WHITESPACE
      ERROR_QUIET
    )
    if(SETDLL_GIT_RESULT EQUAL 0)
      set(
        SETDLL_EFFECTIVE_BUILD_VERSION
        "alpha-${SETDLL_GIT_COMMIT}"
      )
    endif()
  endif()
endif()

if(SETDLL_EFFECTIVE_BUILD_VERSION)
  if(
    NOT "${SETDLL_EFFECTIVE_BUILD_VERSION}"
      MATCHES "^[0-9A-Za-z][0-9A-Za-z.-]*$"
  )
    message(
      FATAL_ERROR
      "Invalid build version: "
      "${SETDLL_EFFECTIVE_BUILD_VERSION}"
    )
  endif()
endif()

add_compile_definitions(
  UNICODE
  _UNICODE
  $<$<CONFIG:Debug>:_DEBUG>
)

add_compile_options(
  $<$<COMPILE_LANGUAGE:C,CXX>:/W3>
  $<$<COMPILE_LANGUAGE:C,CXX>:/source-charset:utf-8>
  $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<CONFIG:Release,RelWithDebInfo,MinSizeRel>>:/EHs-c->
)

add_library(detours STATIC
  detours/src/detours.cpp
  detours/src/disasm.cpp
  detours/src/image.cpp
  detours/src/modules.cpp
)

target_include_directories(detours PUBLIC detours/src)
target_compile_options(detours PRIVATE
  $<$<COMPILE_LANG_AND_ID:CXX,Clang>:-Wno-unknown-pragmas>
  $<$<COMPILE_LANG_AND_ID:CXX,Clang>:-Wno-reorder-ctor>
  $<$<COMPILE_LANG_AND_ID:CXX,Clang>:-Wno-unused-local-typedef>
)

if(SETDLL_ARCH STREQUAL "x86")
  target_compile_definitions(detours PRIVATE _X86_)
  target_sources(detours PRIVATE detours/src/disolx86.cpp)
elseif(SETDLL_ARCH STREQUAL "x64")
  target_compile_definitions(detours PRIVATE _AMD64_)
  target_sources(detours PRIVATE detours/src/disolx64.cpp)
else()
  target_compile_definitions(detours PRIVATE _ARM64_)
  target_sources(detours PRIVATE detours/src/disolarm64.cpp)
endif()

add_executable(setdll WIN32
  src/ansi.cc
  src/arch.cc
  src/command_line.cc
  src/console.cc
  src/dialog.cc
  src/imports.cc
  src/inject.cc
  src/main.cc
  src/setdll.rc
)

if(SETDLL_EFFECTIVE_BUILD_VERSION)
  set(
    SETDLL_VERSION_DEFINITIONS
    "RELEASE_VER_STR=\"${SETDLL_EFFECTIVE_BUILD_VERSION}\""
  )
  if(
    "${SETDLL_EFFECTIVE_BUILD_VERSION}"
      MATCHES
      "^([0-9]+)[.]([0-9]+)[.]([0-9]+)(-[0-9A-Za-z][0-9A-Za-z.-]*)?$"
  )
    list(
      APPEND
      SETDLL_VERSION_DEFINITIONS
      "RELEASE_VER_MAIN=${CMAKE_MATCH_1}"
      "RELEASE_VER_SUB=${CMAKE_MATCH_2}"
      "RELEASE_VER_FIX=${CMAKE_MATCH_3}"
    )
  endif()
  target_compile_definitions(
    setdll PRIVATE ${SETDLL_VERSION_DEFINITIONS}
  )
  message(
    STATUS
    "setdll build version: "
    "${SETDLL_EFFECTIVE_BUILD_VERSION}"
  )
endif()

target_link_libraries(setdll PRIVATE
  comctl32
  comdlg32
  detours
  shell32
)

target_link_options(setdll PRIVATE
  LINKER:/DYNAMICBASE
  LINKER:/ENTRY:wWinMainCRTStartup
  # setdll.rc has it.
  LINKER:/MANIFEST:NO
)

# The Hybrid CRT: the Universal CRT comes from Windows 10, and only the rest of
# the runtime, which Windows lacks, is linked in.
# https://github.com/microsoft/WindowsAppSDK/blob/main/docs/Coding-Guidelines/HybridCRT.md
target_link_options(setdll PRIVATE
  $<$<NOT:$<CONFIG:Debug>>:LINKER:/NODEFAULTLIB:libucrt.lib>
  $<$<NOT:$<CONFIG:Debug>>:LINKER:/DEFAULTLIB:ucrt.lib>
)

set_property(
  TARGET detours setdll
  PROPERTY INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE
)

# `build test` builds and runs the tests; other builds leave them out.
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
add_subdirectory(googletest EXCLUDE_FROM_ALL)
# GoogleTest sets its own flags, which conflict with this project's.
set_property(TARGET gtest gtest_main PROPERTY COMPILE_OPTIONS "")

add_executable(setdll_tests EXCLUDE_FROM_ALL
  src/ansi.cc
  src/arch.cc
  src/imports.cc
  src/inject.cc
  tests/command_line_test.cc
  tests/inject_test.cc
)
target_include_directories(setdll_tests PRIVATE src)
target_link_libraries(setdll_tests PRIVATE
  detours
  gtest_main
)
# They run it.
add_dependencies(setdll_tests setdll)
