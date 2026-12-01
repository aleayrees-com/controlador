cmake_minimum_required(VERSION 3.24)
project(PadsWorshipVST3 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED JUCE_SOURCE_DIR AND EXISTS "${JUCE_SOURCE_DIR}/CMakeLists.txt")
  add_subdirectory("${JUCE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/juce")
else()
  include(FetchContent)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.12
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
endif()

include(FetchContent)
FetchContent_Declare(SoundTouch
  GIT_REPOSITORY https://codeberg.org/soundtouch/soundtouch.git
  GIT_TAG f738b1132ec1fd56efc90367898244cf52d9e6a5)
set(SOUNDSTRETCH OFF CACHE BOOL "" FORCE)
set(SOUNDTOUCH_DLL ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(SoundTouch)

juce_add_plugin(PadsWorshipVST3
  COMPANY_NAME "ALEXANDRE AYRES"
  BUNDLE_ID "br.alexandreayres.padsworship"
  PRODUCT_NAME "Pads Worship"
  # Mantém o identificador do plugin para projetos existentes do REAPER continuarem a abrir.
  PLUGIN_MANUFACTURER_CODE KBer
  PLUGIN_CODE PdWs
  IS_SYNTH TRUE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  VST3_CATEGORIES "Instrument|Sampler"
  FORMATS VST3)

target_sources(PadsWorshipVST3 PRIVATE
  Source/DrumTempo.cpp
  Source/DrumPlayback.cpp
  Source/DrumKeyboardCapture.cpp
  Source/DrumKeys.cpp
  Source/DrumPanel.cpp
  Source/DrumSampleBank.cpp
  Source/LoopTiming.cpp
  Source/NoteInput.cpp
  Source/PadCatalog.cpp
  Source/PadLayer.cpp
  Source/PhoneSetupClient.cpp
  Source/PhoneSetupPanel.cpp
  Source/PluginEditor.cpp
  Source/PluginDrumTiming.cpp
  Source/PluginProcessor.cpp
  Source/RemoteLink.cpp)
target_include_directories(PadsWorshipVST3 PRIVATE Source)
if(MSVC)
  target_compile_options(PadsWorshipVST3 PRIVATE /utf-8)
endif()
target_compile_definitions(PadsWorshipVST3 PRIVATE
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0)
target_link_libraries(PadsWorshipVST3 PRIVATE
  juce::juce_audio_utils
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags)
add_dependencies(PadsWorshipVST3_VST3 SoundTouchDLL)
add_custom_command(TARGET PadsWorshipVST3_VST3 POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    $<TARGET_FILE:SoundTouchDLL> $<TARGET_FILE_DIR:PadsWorshipVST3_VST3>)
if(WIN32)
  target_link_libraries(PadsWorshipVST3 PRIVATE user32)
endif()
juce_generate_juce_header(PadsWorshipVST3)

option(PADS_BUILD_SMOKE "Build VST3 host smoke check" OFF)
if(PADS_BUILD_SMOKE)
  juce_add_console_app(PadsWorshipSmoke PRODUCT_NAME "Pads Worship Smoke")
  target_sources(PadsWorshipSmoke PRIVATE
    Source/DrumTempo.cpp
    Source/DrumKeys.cpp
    Source/DrumKeyboardCapture.cpp
    Source/DrumPlayback.cpp
    Source/DrumSampleBank.cpp
    Source/LoopTiming.cpp
    Tests/DrumSmoke.cpp
    Tests/HostSmoke.cpp)
  target_compile_definitions(PadsWorshipSmoke PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
  if(MSVC)
    target_compile_options(PadsWorshipSmoke PRIVATE /utf-8)
  endif()
  target_link_libraries(PadsWorshipSmoke PRIVATE
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
  add_dependencies(PadsWorshipSmoke SoundTouchDLL)
  add_custom_command(TARGET PadsWorshipSmoke POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      $<TARGET_FILE:SoundTouchDLL> $<TARGET_FILE_DIR:PadsWorshipSmoke>)
  if(WIN32)
    target_link_libraries(PadsWorshipSmoke PRIVATE user32)
  endif()
  juce_generate_juce_header(PadsWorshipSmoke)
endif()
