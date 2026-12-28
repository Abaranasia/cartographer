# Catch2 is fetched at a pinned commit by default so every build uses the same bytes. Offline options:
#   -DFETCHCONTENT_SOURCE_DIR_CATCH2=<path>      use a local checkout
#   -DCARTOGRAPHER_USE_SYSTEM_CATCH2=ON          use an installed Catch2 3.x
option(CARTOGRAPHER_USE_SYSTEM_CATCH2 "Use an installed Catch2 3.x instead of the pinned fetch" OFF)

if(CARTOGRAPHER_USE_SYSTEM_CATCH2)
  find_package(Catch2 3 REQUIRED)
else()
  include(FetchContent)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    # v3.8.1, pinned to the commit SHA so a moved tag cannot change the build.
    GIT_TAG        2b60af89e23d28eefc081bc930831ee9d45ea58b
    SYSTEM)
  FetchContent_MakeAvailable(Catch2)
endif()

if(catch2_SOURCE_DIR)
  list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()
include(Catch)

add_executable(cartographer_tests
  test_rng.cpp
  test_kepler.cpp
  test_scales.cpp
  test_gravity.cpp
  test_alignment.cpp
  test_solar.cpp
  test_drone_voice.cpp
  test_bell_bank.cpp
  test_grain_cloud.cpp
  test_noise_texture.cpp
  test_master_stage.cpp
  test_comet.cpp
  test_belt.cpp
  test_engine.cpp
  test_engine_golden.cpp
  test_performance.cpp)
target_include_directories(cartographer_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
find_package(Threads REQUIRED)
target_link_libraries(cartographer_tests PRIVATE cartographer_core Catch2::Catch2WithMain Threads::Threads)
cartographer_set_warnings(cartographer_tests)
catch_discover_tests(cartographer_tests)

# Guard: the core must link no JUCE target (re-checks the final link line from the generated build).
add_test(NAME core_links_no_juce
  COMMAND ${CMAKE_COMMAND}
    "-DLIBS=$<TARGET_PROPERTY:cartographer_core,LINK_LIBRARIES>;$<TARGET_PROPERTY:cartographer_core,INTERFACE_LINK_LIBRARIES>"
    -P ${CMAKE_SOURCE_DIR}/cmake/CheckNoJuceLinks.cmake)
