cmake_minimum_required(VERSION 3.22)
project(Drive808 VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(Drive808 PRODUCT_NAME "808 Drive" COMPANY_NAME "Homemade"
    PLUGIN_MANUFACTURER_CODE Hmde PLUGIN_CODE D808 FORMATS VST3
    IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE VST3_CATEGORIES Instrument Synth)
target_sources(Drive808 PRIVATE Plugin.cpp)
target_compile_definitions(Drive808 PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(Drive808 PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
