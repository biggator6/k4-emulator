cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Oldest macOS supported")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal build")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
project(K4Emulation VERSION 0.4.2 LANGUAGES C CXX)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # no separate Visual C++ runtime needed
  add_compile_options(/utf-8 /permissive-)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use a local copy with -DJUCE_DIR_LOCAL=/path/to/JUCE, otherwise JUCE is downloaded.
set(JUCE_DIR_LOCAL "" CACHE PATH "Local JUCE checkout")
if(JUCE_DIR_LOCAL)
  add_subdirectory(${JUCE_DIR_LOCAL} ${CMAKE_BINARY_DIR}/JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
  enable_language(OBJCXX)
  set(K4_FORMATS AU VST3 Standalone)
else()
  set(K4_FORMATS VST3 Standalone)
endif()

set(K4_WINDOW Source/PluginEditor.cpp Source/Controls.cpp Source/Views.cpp Source/Pages.cpp)
juce_add_plugin(K4Emulation
  PRODUCT_NAME "K4 Emulation"
  COMPANY_NAME "Gato Gordo Labs"
  BUNDLE_ID com.gatogordolabs.k4emulation
  PLUGIN_MANUFACTURER_CODE K4em
  PLUGIN_CODE K4s1
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT TRUE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  AU_MAIN_TYPE kAudioUnitType_MusicDevice
  VST3_CATEGORIES Instrument Synth
  COPY_PLUGIN_AFTER_BUILD ${APPLE}
  FORMATS ${K4_FORMATS})

target_sources(K4Emulation PRIVATE
  Source/Fields.cpp Source/PatchBank.cpp Source/RomSet.cpp Source/PluginProcessor.cpp ${K4_WINDOW})
target_include_directories(K4Emulation PUBLIC engine Source)
target_compile_definitions(K4Emulation PUBLIC
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(K4Emulation
  PRIVATE juce::juce_audio_utils juce::juce_cryptography
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(K4_TESTS "Build the self test" OFF)
if(K4_TESTS)
  juce_add_console_app(k4_selftest PRODUCT_NAME "k4_selftest")
  target_sources(k4_selftest PRIVATE tests/selftest.cpp
    Source/Fields.cpp Source/PatchBank.cpp Source/RomSet.cpp Source/PluginProcessor.cpp ${K4_WINDOW})
  target_include_directories(k4_selftest PRIVATE engine Source)
  target_compile_definitions(k4_selftest PRIVATE JucePlugin_Name="K4 Emulation" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
  target_link_libraries(k4_selftest PRIVATE juce::juce_audio_utils juce::juce_cryptography juce::juce_recommended_config_flags)
endif()
