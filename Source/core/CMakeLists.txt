add_library(cartographer_core STATIC
  src/Rng.cpp
  src/Kepler.cpp
  src/Scales.cpp
  src/GravityField.cpp
  src/AlignmentDetector.cpp
  src/SolarActivity.cpp
  src/CometSystem.cpp
  src/AsteroidBelt.cpp
  src/DroneVoice.cpp
  src/BellBank.cpp
  src/GrainCloud.cpp
  src/NoiseTexture.cpp
  src/MasterStage.cpp
  src/Engine.cpp)
target_include_directories(cartographer_core PUBLIC include)
target_compile_features(cartographer_core PUBLIC cxx_std_17)
cartographer_set_warnings(cartographer_core)

# The DSP core must stay JUCE-free. Deferred to the end of the top-level configure so links added
# later are seen too; inspects LINK_LIBRARIES and INTERFACE_LINK_LIBRARIES recursively.
function(cartographer_assert_juce_free target)
  foreach(_prop LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
    get_target_property(_libs ${target} ${_prop})
    if(NOT _libs)
      continue()
    endif()
    foreach(_lib IN LISTS _libs)
      if(_lib MATCHES "(^|[:>])juce")
        message(FATAL_ERROR "cartographer_core must not link JUCE targets (found: ${_lib})")
      endif()
      if(TARGET ${_lib})
        get_property(_seen GLOBAL PROPERTY CARTOGRAPHER_JUCE_SCAN_${_lib})
        if(NOT _seen)
          set_property(GLOBAL PROPERTY CARTOGRAPHER_JUCE_SCAN_${_lib} TRUE)
          cartographer_assert_juce_free(${_lib})
        endif()
      endif()
    endforeach()
  endforeach()
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL cartographer_assert_juce_free cartographer_core)
