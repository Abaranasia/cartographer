cmake_minimum_required(VERSION 3.25)
project(Cartographer VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
include(CartographerWarnings)

option(CARTOGRAPHER_SANITIZE "Build everything with AddressSanitizer + UBSan (clang/gcc only)" OFF)
if(CARTOGRAPHER_SANITIZE)
  if(MSVC)
    message(FATAL_ERROR "CARTOGRAPHER_SANITIZE is not supported with MSVC (use a clang/gcc toolchain)")
  endif()
  add_compile_options(-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all)
endif()

enable_testing()
add_subdirectory(Source/core)
add_subdirectory(tests)

# Opt-in JUCE plugin (VST3 + Standalone). OFF by default: the default build stays JUCE-free.
# Use a separate build directory (e.g. build-plugin) when turning this on.
option(CARTOGRAPHER_BUILD_PLUGIN "Build the JUCE VST3 + Standalone plugin (local JUCE or pinned fetch)" OFF)
set(CARTOGRAPHER_JUCE_DIR "${CMAKE_SOURCE_DIR}/../../JUCE" CACHE PATH
  "Path to a JUCE checkout containing CMakeLists.txt (used when CARTOGRAPHER_BUILD_PLUGIN=ON)")
include(JucePin)
option(CARTOGRAPHER_JUCE_FETCH "Download pinned JUCE ${CARTOGRAPHER_JUCE_VERSION} when CARTOGRAPHER_JUCE_DIR has no JUCE" ON)
if(CARTOGRAPHER_BUILD_PLUGIN)
  if(EXISTS "${CARTOGRAPHER_JUCE_DIR}/CMakeLists.txt")
    set(_cartographer_juce_src "${CARTOGRAPHER_JUCE_DIR}")
    message(WARNING "Cartographer: using local JUCE at '${CARTOGRAPHER_JUCE_DIR}', which bypasses the pinned "
      "JUCE ${CARTOGRAPHER_JUCE_VERSION} (${CARTOGRAPHER_JUCE_SHA}) and is not verified against it. "
      "Point -DCARTOGRAPHER_JUCE_DIR at a checkout that does not exist to use the pinned download.")
  elseif(CARTOGRAPHER_JUCE_FETCH)
    message(STATUS "Cartographer: no JUCE at '${CARTOGRAPHER_JUCE_DIR}'; fetching JUCE ${CARTOGRAPHER_JUCE_VERSION} "
      "(${CARTOGRAPHER_JUCE_SHA}). On failure set -DCARTOGRAPHER_JUCE_DIR=<JUCE checkout> "
      "or -DCARTOGRAPHER_JUCE_FETCH=OFF.")
    include(FetchContent)
    FetchContent_Declare(juce
      URL https://github.com/juce-framework/JUCE/archive/${CARTOGRAPHER_JUCE_SHA}.tar.gz
      URL_HASH SHA256=${CARTOGRAPHER_JUCE_SHA256}
      SOURCE_SUBDIR cartographer-download-only) # no CMakeLists.txt there: download only
    FetchContent_MakeAvailable(juce)
    if(NOT EXISTS "${juce_SOURCE_DIR}/CMakeLists.txt")
      message(FATAL_ERROR "Cartographer: fetched JUCE not available at '${juce_SOURCE_DIR}'. "
        "Set -DCARTOGRAPHER_JUCE_DIR=<JUCE checkout> or -DCARTOGRAPHER_JUCE_FETCH=OFF.")
    endif()
    set(_cartographer_juce_src "${juce_SOURCE_DIR}")
  else()
    message(FATAL_ERROR
      "CARTOGRAPHER_JUCE_DIR='${CARTOGRAPHER_JUCE_DIR}' does not contain a JUCE CMakeLists.txt and "
      "CARTOGRAPHER_JUCE_FETCH=OFF. Set -DCARTOGRAPHER_JUCE_DIR=<path to a JUCE checkout>, "
      "or set CARTOGRAPHER_JUCE_FETCH=ON, or leave CARTOGRAPHER_BUILD_PLUGIN=OFF.")
  endif()
  enable_language(C) # JUCE's CMake requires the C language to be enabled
  add_subdirectory("${_cartographer_juce_src}" "${CMAKE_BINARY_DIR}/juce" EXCLUDE_FROM_ALL)
  add_subdirectory(Source/plugin EXCLUDE_FROM_ALL)
  # Plugin-layer Catch2 tests; build with `--target cartographer_plugin_tests`, then run ctest.
  add_subdirectory(tests/plugin EXCLUDE_FROM_ALL)
  add_custom_target(cartographer_plugin_tests DEPENDS CartographerPluginTests)
  add_custom_target(cartographer_plugin DEPENDS CartographerPlugin_VST3 CartographerPlugin_Standalone)
endif()
