# VST3 + Standalone shell around cartographer_core. JUCE comes from the root CMakeLists (local
# CARTOGRAPHER_JUCE_DIR or pinned fetch).
# PLUGIN IDENTITY: COMPANY_NAME, PLUGIN_MANUFACTURER_CODE, PLUGIN_CODE and BUNDLE_ID feed the VST3
# class ID and the host's saved-project recall. They are frozen like the parameter IDs: never change
# them once a build has been released, or hosts will no longer find plugins in saved projects.
# Not checked against other developers' registered codes (Apple's registry is not queryable).
juce_add_plugin(CartographerPlugin
  COMPANY_NAME "Alter"
  PLUGIN_MANUFACTURER_CODE Cart
  PLUGIN_CODE Crtg
  PRODUCT_NAME "Cartographer"
  BUNDLE_ID com.alter.cartographer
  FORMATS VST3 Standalone
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  NEEDS_MIDI_OUTPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(CartographerPlugin PRIVATE
  CartographerLookAndFeel.cpp
  CartographerLookAndFeel.h
  ParameterLayout.cpp
  ParameterLayout.h
  PluginEditor.cpp
  PluginEditor.h
  PluginProcessor.cpp
  PluginProcessor.h
  PresetManager.cpp
  PresetManager.h
  StarChart.cpp
  StarChart.h)

target_compile_definitions(CartographerPlugin PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0)

# Warnings: JUCE's recommended flags only. cartographer_set_warnings (/WX, -Werror) is for first-party
# core code; JUCE module sources compile inside this target.
target_link_libraries(CartographerPlugin
  PRIVATE
    cartographer_core
    juce::juce_audio_utils
  PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
