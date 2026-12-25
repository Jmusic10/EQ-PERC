cmake_minimum_required(VERSION 3.22)
project(EQPerc VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(EQPerc PRODUCT_NAME "EQ Perc" COMPANY_NAME "Jezoar Martinez"
  PLUGIN_MANUFACTURER_CODE Jzmt PLUGIN_CODE Eqpc FORMATS VST3 VST3_CATEGORIES Fx EQ)
target_sources(EQPerc PRIVATE Source/Plugin.cpp)
target_compile_definitions(EQPerc PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(EQPerc PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
