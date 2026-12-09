cmake_minimum_required(VERSION 3.22)
project(DeVerb VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.8
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

set(DEVERB_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND DEVERB_FORMATS AU)
endif()

juce_add_plugin(DeVerb
    COMPANY_NAME "DIY"
    PLUGIN_MANUFACTURER_CODE Diyz
    PLUGIN_CODE Dvrb
    FORMATS ${DEVERB_FORMATS}
    PRODUCT_NAME "DeVerb"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Restoration)

target_sources(DeVerb PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/DereverbEngine.h)

target_compile_definitions(DeVerb PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(DeVerb PRIVATE
    juce::juce_audio_utils
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
