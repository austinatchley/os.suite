# Build:  cmake -S plugin -B plugin/build && cmake --build plugin/build --config Release
# JUCE 8.0.4 is fetched unless -DJUCE_DIR=/path/to/JUCE is given.
cmake_minimum_required(VERSION 3.22)
project(ParticleBus VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(JUCE_DIR "" CACHE PATH "Path to a JUCE checkout (8.x)")
include(FetchContent)
if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(JUCE)
endif()
include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/OsLimiter.cmake)

# The look is os.limiter's own: its theme, widgets and fonts, from the pinned commit
set(OSL_PLUGIN ${oslimiter_SOURCE_DIR}/plugin)
juce_add_binary_data(OslFonts SOURCES
  ${OSL_PLUGIN}/Resources/fonts/Inter-Regular.ttf ${OSL_PLUGIN}/Resources/fonts/Inter-SemiBold.ttf
  ${OSL_PLUGIN}/Resources/fonts/JetBrainsMono-Regular.ttf ${OSL_PLUGIN}/Resources/fonts/JetBrainsMono-Bold.ttf)
set_target_properties(OslFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Knobs, keys and surfaces, rendered by art/
file(GLOB PANEL_ART CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/*.png ${CMAKE_CURRENT_SOURCE_DIR}/Resources/*.jpg)
juce_add_binary_data(PanelArt HEADER_NAME PanelArt.h NAMESPACE PanelArt SOURCES ${PANEL_ART})
set_target_properties(PanelArt PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(os_limiter_look INTERFACE)
target_include_directories(os_limiter_look SYSTEM INTERFACE ${OSL_PLUGIN}/Source ${OSL_PLUGIN}/Source/ui)
target_link_libraries(os_limiter_look INTERFACE OslFonts PanelArt)

set(PLUGIN_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginProcessor.cpp ${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginEditor.cpp)
set(PLUGIN_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/Source ${CMAKE_CURRENT_SOURCE_DIR}/../engine/include)

juce_add_plugin(ParticleBus
  COMPANY_NAME "os.10"
  BUNDLE_ID com.os10.osparticlebus
  PLUGIN_MANUFACTURER_CODE Os10
  PLUGIN_CODE Ospb
  FORMATS VST3 AU Standalone
  PRODUCT_NAME "os-particle-bus"
  PLUGIN_NAME "os.particle-bus"
  DESCRIPTION "Mix-bus processor with a final limiter"
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(ParticleBus PRIVATE ${PLUGIN_SOURCES})
target_include_directories(ParticleBus PRIVATE ${PLUGIN_INCLUDES})
target_compile_definitions(ParticleBus PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ParticleBus PRIVATE os_limiter os_limiter_look juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(APPLE)
  # JUCE signs the VST3 and then adds moduleinfo.json, which breaks the signature: sign the finished bundle again
  add_custom_command(TARGET ParticleBus_VST3 POST_BUILD
    COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:ParticleBus_VST3>"
    COMMAND codesign --verify --deep --strict "$<TARGET_BUNDLE_DIR:ParticleBus_VST3>"
    VERBATIM)
endif()

# Checks the processor against the engine. With a file name it also draws the editor to a PNG.
juce_add_console_app(pbus_plugin_tests PRODUCT_NAME "pbus_plugin_tests")
target_sources(pbus_plugin_tests PRIVATE tests/PluginTests.cpp ${PLUGIN_SOURCES})
target_include_directories(pbus_plugin_tests PRIVATE ${PLUGIN_INCLUDES})
target_compile_definitions(pbus_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
  JUCE_STANDALONE_APPLICATION=1 JucePlugin_Name="os.particle-bus" JucePlugin_VersionString="${PROJECT_VERSION}")
target_link_libraries(pbus_plugin_tests PRIVATE os_limiter os_limiter_look juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags)
