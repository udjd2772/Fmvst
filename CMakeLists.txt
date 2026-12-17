cmake_minimum_required(VERSION 3.22)
project(Fmvst VERSION 0.1.0)
# link the Visual C++ runtime into the binaries: they must run on a PC without the redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)   # unoptimised audio code is far too slow to judge
endif()

option(FMVST_BUILD_PLUGIN "Build the JUCE plugin" ON)

if(NOT MSVC)
  set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -ffast-math -fno-finite-math-only")   # vectorises the partial loops; tests need isfinite
else()
  add_compile_options(/fp:fast)
endif()

enable_testing()
file(GLOB FMVST_DATA CONFIGURE_DEPENDS src/data/*.cpp)
add_library(fmvst_bank STATIC src/bank/GmBank.cpp ${FMVST_DATA})
add_executable(render_test tests/render_test.cpp)
target_link_libraries(render_test PRIVATE fmvst_bank)
add_test(NAME render_test COMMAND render_test)
add_executable(midi_test tests/midi_test.cpp)
target_link_libraries(midi_test PRIVATE fmvst_bank)
add_test(NAME midi_test COMMAND midi_test)
add_executable(piano_probe tests/piano_probe.cpp)
target_link_libraries(piano_probe PRIVATE fmvst_bank)
add_executable(probe tools/probe.cpp)
target_link_libraries(probe PRIVATE fmvst_bank)


if(FMVST_BUILD_PLUGIN)
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)

  set(FORMATS VST3 Standalone)

  juce_add_plugin(Fmvst
    PRODUCT_NAME "Fmvst"
    PLUGIN_MANUFACTURER_CODE Udjd
    PLUGIN_CODE Fmv1
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth
    FORMATS ${FORMATS})

  target_sources(Fmvst PRIVATE src/plugin/Processor.cpp src/plugin/Editor.cpp)
  target_compile_definitions(Fmvst PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
  target_link_libraries(Fmvst PRIVATE fmvst_bank juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

  # the real processor, headless: plays a generated MIDI file the way a host does
  juce_add_console_app(player_test PRODUCT_NAME "player_test")
  target_sources(player_test PRIVATE tests/player_test.cpp src/plugin/Processor.cpp src/plugin/Editor.cpp)
  target_compile_definitions(player_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
  target_link_libraries(player_test PRIVATE fmvst_bank juce::juce_audio_utils juce::juce_recommended_config_flags)
  add_test(NAME player_test COMMAND player_test)
endif()
