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

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(
    FATAL_ERROR
    "setdll builds as a 32-bit program, which every Windows runs."
  )
endif()

# CMake picks ThinLTO, which leaves the program larger.
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  set(CMAKE_CXX_COMPILE_OPTIONS_IPO -flto=full)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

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
  $<$<COMPILE_LANGUAGE:CXX>:/GR->
  $<$<AND:$<COMPILE_LANG_AND_ID:CXX,Clang>,$<CONFIG:MinSizeRel>>:/clang:-Oz>
)

add_executable(setdll WIN32
  src/ansi.cc
  src/command_line.cc
  src/console.cc
  src/inject.cc
  src/main.cc
  src/painter.cc
  src/pe_file.cc
  src/setdll.rc
  src/strings.cc
  src/theme.cc
  src/window.cc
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
  d2d1
  dwmapi
  dwrite
  ole32
  runtimeobject
  shell32
  uxtheme
  version
  windowscodecs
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
  TARGET setdll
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
  src/inject.cc
  src/pe_file.cc
  tests/command_line_test.cc
  tests/inject_test.cc
  tests/pe_file_test.cc
  tests/test_files.cc
  tests/window_test.cc
)
target_include_directories(setdll_tests PRIVATE src)
target_link_libraries(setdll_tests PRIVATE gtest_main)
# They run it.
add_dependencies(setdll_tests setdll)
