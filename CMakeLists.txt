cmake_minimum_required(VERSION 3.20)
project(slavezero VERSION 0.2.0 LANGUAGES C CXX)

# All games of this family run on Windows XP: 32 bit, v141_xp. Check builds (RE_CHECK, tools/check.ps1) use v143.
# macOS and Linux have a native build: clang and SDL2, tools/build-mac.sh (docs/macos.md).
if(WIN32 AND NOT RE_CHECK AND NOT (MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4 AND CMAKE_VS_PLATFORM_TOOLSET STREQUAL "v141_xp"))
  message(FATAL_ERROR "Build with tools/build.py (Visual Studio 2022, -A Win32 -T v141_xp)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT WIN32)
  # No fused multiply-add: the steps of the game have to come out as on Windows.
  add_compile_options(-ffp-contract=off)
  set(ANVIL_SDL ON)
  set(SLAVEZERO_WARNINGS -Wall -Wextra -Wno-missing-field-initializers -Werror)
else()
  enable_language(RC)
  set(SLAVEZERO_WARNINGS /W4 /WX)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  if(NOT RE_CHECK)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
  endif()
  # Set before the dependencies so that they are built the same way.
  add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>" "$<$<COMPILE_LANGUAGE:CXX>:/EHsc;/Zc:threadSafeInit-;/Zc:__cplusplus>")
  add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0501 WINVER=0x0501 _CRT_SECURE_NO_WARNINGS)
  include(cmake/ReCheck.cmake)
endif()

include(FetchContent)
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.8.14)
# zlib 1.4, pinned by commit. SOURCE_SUBDIR points nowhere: only the inflate sources below are built.
FetchContent_Declare(zlib GIT_REPOSITORY https://github.com/madler/zlib.git
  GIT_TAG 99623ef7097352da7993ba614161fd6a311e046e SOURCE_SUBDIR none)
FetchContent_MakeAvailable(anvil zlib)

add_library(zinflate STATIC ${zlib_SOURCE_DIR}/adler32.c ${zlib_SOURCE_DIR}/crc32.c ${zlib_SOURCE_DIR}/inffast.c
  ${zlib_SOURCE_DIR}/inflate.c ${zlib_SOURCE_DIR}/inftrees.c ${zlib_SOURCE_DIR}/zutil.c)
target_include_directories(zinflate SYSTEM PUBLIC ${zlib_SOURCE_DIR})

# Errors of MSVC that clang reports only on request.
include(cmake/ReWarnings.cmake)

add_subdirectory(engine)
add_subdirectory(app)
add_subdirectory(launcher)  # on macOS only its model, for the tests
if(WIN32)
  add_subdirectory(setup)
endif()
add_subdirectory(tests)
