cmake_minimum_required(VERSION 3.22)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(VocalWords VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(MSVC)
  add_compile_options(/utf-8)
endif()

include(FetchContent)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_AVX ON CACHE BOOL "" FORCE)
set(GGML_AVX2 ON CACHE BOOL "" FORCE)
set(GGML_FMA ON CACHE BOOL "" FORCE)
set(GGML_F16C ON CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW TRUE)
FetchContent_Declare(whisper GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git GIT_TAG c331e9ca30b539cb5104150cabd654b6d6cd011c)
FetchContent_MakeAvailable(JUCE whisper)

juce_add_plugin(VocalWords
  COMPANY_NAME "Bareket Studio"
  COMPANY_COPYRIGHT "Bareket Studio"
  BUNDLE_ID com.bareketstudio.vocalwords
  PLUGIN_MANUFACTURER_CODE Bark
  PLUGIN_CODE Vwrd
  FORMATS VST3
  PRODUCT_NAME "Vocal Words"
  DESCRIPTION "Effects on single sung words, in Hebrew"
  VST3_CATEGORIES Fx Delay
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(VocalWordsAssets SOURCES
  Assets/IBMPlexSansHebrew_500Medium.ttf Assets/IBMPlexSansHebrew_700Bold.ttf Assets/SecularOne_400Regular.ttf)

target_sources(VocalWords PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Recognizer.cpp Source/Words.cpp)
target_compile_definitions(VocalWords PUBLIC JUCE_WEB_BROWSER=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0)
target_link_libraries(VocalWords
  PRIVATE VocalWordsAssets whisper juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Checks that run without a host
juce_add_console_app(VocalWordsTests PRODUCT_NAME "VocalWordsTests")
target_sources(VocalWordsTests PRIVATE Tests/Tests.cpp)
target_include_directories(VocalWordsTests PRIVATE Source $<TARGET_PROPERTY:VocalWords,INCLUDE_DIRECTORIES>)
target_compile_definitions(VocalWordsTests PRIVATE $<TARGET_PROPERTY:VocalWords,COMPILE_DEFINITIONS>)
target_link_libraries(VocalWordsTests PRIVATE VocalWords)
