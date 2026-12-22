cmake_minimum_required(VERSION 3.22)

# Runtime estático no Windows: o VST3 não exige instalar o Visual C++ Redistributable
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(MelodyGrabber VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MelodyGrabber
    COMPANY_NAME "MelodyGrabber"
    PLUGIN_MANUFACTURER_CODE Mgrb
    PLUGIN_CODE Mgr1
    FORMATS VST3
    PRODUCT_NAME "MelodyGrabber"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Analyzer
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Sprites do HUD embutidos no plugin (BinaryData)
file(GLOB MG_ASSETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Resources/*.png)
juce_add_binary_data(MelodyGrabberAssets SOURCES ${MG_ASSETS})
set_target_properties(MelodyGrabberAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

target_sources(MelodyGrabber PRIVATE
    Source/Analyzer.h
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp)

target_compile_options(MelodyGrabber PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_compile_definitions(MelodyGrabber PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(MelodyGrabber
    PRIVATE
        MelodyGrabberAssets
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Alvo opcional para gerar prévias (capturas) do HUD sem DAW: cmake -DMG_PREVIEW=ON
option(MG_PREVIEW "Compila o executável de prévia do HUD" OFF)
if(MG_PREVIEW)
    juce_add_console_app(MelodyGrabberPreview PRODUCT_NAME "MelodyGrabberPreview")
    target_sources(MelodyGrabberPreview PRIVATE tests/preview.cpp)
    target_include_directories(MelodyGrabberPreview PRIVATE Source)
    target_compile_definitions(MelodyGrabberPreview PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(MelodyGrabberPreview PRIVATE MelodyGrabber juce::juce_audio_utils juce::juce_recommended_config_flags)
endif()
