cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(KickDuck VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)

include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
  set(FORMATS AU)
else()
  set(FORMATS VST3)
endif()

juce_add_plugin(KickDuck
  PRODUCT_NAME "Kick Duck"
  COMPANY_NAME "Safa"
  PLUGIN_MANUFACTURER_CODE Safa
  PLUGIN_CODE Kdk1
  FORMATS ${FORMATS}
  AU_MAIN_TYPE kAudioUnitType_Effect)

target_sources(KickDuck PRIVATE Source/Plugin.cpp)
target_compile_definitions(KickDuck PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(KickDuck PRIVATE juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)
