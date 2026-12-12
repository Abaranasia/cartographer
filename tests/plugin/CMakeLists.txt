# Plugin-layer tests (opt-in: only reached when CARTOGRAPHER_BUILD_PLUGIN=ON). Catch2 (already used by
# the core tests) drives them; the test exe links the plugin's shared-code target, so it exercises the
# real AudioProcessor, APVTS layout, state and editor. A listener in plugin_test_main.cpp initialises JUCE.
add_executable(CartographerPluginTests
  plugin_test_main.cpp
  test_plugin_params.cpp
  test_plugin_state.cpp
  test_plugin_audio.cpp
  test_plugin_midi.cpp
  test_plugin_editor.cpp
  test_plugin_presets.cpp)
target_include_directories(CartographerPluginTests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${CMAKE_SOURCE_DIR}/Source/plugin)
# First-party warning flags (/WX) are not applied: JUCE headers are included here. JUCE's recommended
# warning flags come in through CartographerPlugin.
target_link_libraries(CartographerPluginTests PRIVATE
  CartographerPlugin
  cartographer_core
  juce::juce_audio_utils
  juce::juce_recommended_config_flags
  juce::juce_recommended_warning_flags
  Catch2::Catch2WithMain)
catch_discover_tests(CartographerPluginTests TEST_PREFIX "plugin: ")
