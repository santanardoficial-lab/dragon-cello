cmake_minimum_required(VERSION 3.22)
project(DragonCelloPRO VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(DragonCello
    COMPANY_NAME "Dragon" PRODUCT_NAME "Dragon Cello PRO"
    PLUGIN_MANUFACTURER_CODE Drgn PLUGIN_CODE Dcel
    FORMATS VST3 Standalone IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE
    VST3_CATEGORIES Instrument Synth)
juce_add_binary_data(DCData SOURCES Resources/ui.png)
target_sources(DragonCello PRIVATE Source/Plugin.cpp)
target_compile_definitions(DragonCello PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(DragonCello PRIVATE DCData juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
