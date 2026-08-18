cmake_minimum_required(VERSION 3.24)

project(StomperAYRESNative VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

FetchContent_Declare(
  JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.12
  GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(JUCE)

set(STOMPER_CORE_SOURCES
  src/AbletonBridgePacket.cpp
  src/AppConfig.cpp
  src/AudioInputDiagnostics.cpp
  src/TapTempo.cpp
  src/TunerCore.cpp
  src/UiConfig.cpp
)

juce_add_gui_app(StomperAYRESNative
  PRODUCT_NAME "StomperAYRES Foot Display Native"
  COMPANY_NAME "StomperAYRES"
  VERSION "0.1.0"
  ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/resources/stomperayres_icon.png"
  ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/resources/stomperayres_icon_small.png"
)

target_sources(StomperAYRESNative PRIVATE
  src/Main.cpp
  src/MainComponent.cpp
  ${STOMPER_CORE_SOURCES}
)

target_include_directories(StomperAYRESNative PRIVATE src)

target_compile_definitions(StomperAYRESNative PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_MODAL_LOOPS_PERMITTED=1
)

target_link_libraries(StomperAYRESNative PRIVATE
  juce::juce_audio_devices
  juce::juce_gui_basics
  juce::juce_recommended_config_flags
  juce::juce_recommended_lto_flags
  juce::juce_recommended_warning_flags
)

if(WIN32)
  target_link_libraries(StomperAYRESNative PRIVATE dwmapi)
endif()

juce_generate_juce_header(StomperAYRESNative)

enable_testing()

add_executable(StomperAYRESCoreTests
  tests/TestMain.cpp
  ${STOMPER_CORE_SOURCES}
)

target_include_directories(StomperAYRESCoreTests PRIVATE src)
target_compile_definitions(StomperAYRESCoreTests PRIVATE
  STOMPER_TEST_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
  JUCE_USE_MP3AUDIOFORMAT=1
  JUCE_USE_CURL=0
  JUCE_WEB_BROWSER=0
)
target_link_libraries(StomperAYRESCoreTests PRIVATE
  juce::juce_audio_formats
  juce::juce_recommended_config_flags
)
add_test(NAME StomperAYRESCoreTests COMMAND StomperAYRESCoreTests)

juce_add_console_app(StomperAYRESAudioProbe
  PRODUCT_NAME "StomperAYRES Audio Probe"
  COMPANY_NAME "StomperAYRES"
  VERSION "0.1.0"
)

target_sources(StomperAYRESAudioProbe PRIVATE
  tools/AudioInputProbe.cpp
  src/AppConfig.cpp
)

target_include_directories(StomperAYRESAudioProbe PRIVATE src)
target_compile_definitions(StomperAYRESAudioProbe PRIVATE
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
)
target_link_libraries(StomperAYRESAudioProbe PRIVATE
  juce::juce_audio_devices
  juce::juce_recommended_config_flags
)
juce_generate_juce_header(StomperAYRESAudioProbe)
