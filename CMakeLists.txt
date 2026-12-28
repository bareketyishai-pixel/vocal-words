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
FetchContent_Declare(eigen URL https://gitlab.com/libeigen/eigen/-/archive/3.4.0/eigen-3.4.0.tar.gz SOURCE_SUBDIR do-not-build)
FetchContent_MakeAvailable(JUCE whisper eigen)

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
  Assets/IBMPlexSansHebrew_500Medium.ttf Assets/IBMPlexSansHebrew_700Bold.ttf Assets/SecularOne_400Regular.ttf Assets/Karantina_700Bold.ttf)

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

# ---------------------------------------------------------------- Karaoke Maker
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS Engine/*.cpp)
add_library(DemucsEngine STATIC ${ENGINE_SOURCES})
target_include_directories(DemucsEngine PUBLIC ${eigen_SOURCE_DIR} PUBLIC Engine)
if(MSVC)
  target_compile_options(DemucsEngine PRIVATE /arch:AVX2 /bigobj /EHsc /W0 /fp:fast)
  target_compile_definitions(DemucsEngine PRIVATE _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES NOMINMAX)
  target_compile_definitions(DemucsEngine PUBLIC EIGEN_MAX_ALIGN_BYTES=32)
else()
  target_compile_options(DemucsEngine PRIVATE -O3 -mavx2 -mfma -mf16c -w)
  target_compile_definitions(DemucsEngine PUBLIC EIGEN_MAX_ALIGN_BYTES=32)
endif()

juce_add_plugin(KaraokeMaker
  COMPANY_NAME "Bareket Studio"
  COMPANY_COPYRIGHT "Bareket Studio"
  BUNDLE_ID com.bareketstudio.karaokemaker
  PLUGIN_MANUFACTURER_CODE Bark
  PLUGIN_CODE Kark
  FORMATS VST3
  PRODUCT_NAME "Karaoke Maker"
  DESCRIPTION "Removes the singing from a song"
  VST3_CATEGORIES Fx Tools
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(KaraokeMaker PRIVATE Karaoke/KaraokeProcessor.cpp Karaoke/KaraokeEditor.cpp Karaoke/Separator.cpp)
target_compile_definitions(KaraokeMaker PUBLIC JUCE_WEB_BROWSER=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(KaraokeMaker
  PRIVATE VocalWordsAssets DemucsEngine juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
if(MSVC)
  target_compile_options(KaraokeMaker PRIVATE /bigobj)
endif()

juce_add_console_app(KaraokeTests PRODUCT_NAME "KaraokeTests")
target_sources(KaraokeTests PRIVATE Tests/KaraokeTests.cpp)
target_include_directories(KaraokeTests PRIVATE Karaoke $<TARGET_PROPERTY:KaraokeMaker,INCLUDE_DIRECTORIES>)
target_compile_definitions(KaraokeTests PRIVATE $<TARGET_PROPERTY:KaraokeMaker,COMPILE_DEFINITIONS>)
target_link_libraries(KaraokeTests PRIVATE KaraokeMaker)

# ---------------------------------------------------------------- Sheep Shears
juce_add_plugin(SheepShears
  COMPANY_NAME "Bareket Studio"
  COMPANY_COPYRIGHT "Bareket Studio"
  BUNDLE_ID com.bareketstudio.sheepshears
  PLUGIN_MANUFACTURER_CODE Bark
  PLUGIN_CODE Shep
  FORMATS VST3
  PRODUCT_NAME "Sheep Shears"
  DESCRIPTION "Tames every S, consonant and breath by itself"
  VST3_CATEGORIES Fx Dynamics
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(SheepShears PRIVATE Sheep/SheepProcessor.cpp Sheep/SheepEditor.cpp Sheep/Detector.cpp)
target_compile_definitions(SheepShears PUBLIC JUCE_WEB_BROWSER=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0)
target_link_libraries(SheepShears
  PRIVATE VocalWordsAssets juce::juce_audio_utils juce::juce_audio_processors juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

juce_add_console_app(SheepTests PRODUCT_NAME "SheepTests")
target_sources(SheepTests PRIVATE Tests/SheepTests.cpp)
target_include_directories(SheepTests PRIVATE Sheep $<TARGET_PROPERTY:SheepShears,INCLUDE_DIRECTORIES>)
target_compile_definitions(SheepTests PRIVATE $<TARGET_PROPERTY:SheepShears,COMPILE_DEFINITIONS>)
target_link_libraries(SheepTests PRIVATE SheepShears)

# ---------------------------------------------------------------- Molten
juce_add_console_app(MoltenVoiceTests PRODUCT_NAME "MoltenVoiceTests")
target_sources(MoltenVoiceTests PRIVATE Tests/MoltenVoiceTests.cpp Molten/Voice.cpp)
target_include_directories(MoltenVoiceTests PRIVATE Molten)
target_compile_definitions(MoltenVoiceTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(MoltenVoiceTests PRIVATE juce::juce_dsp juce::juce_audio_basics PUBLIC juce::juce_recommended_config_flags)

juce_add_plugin(Molten
  COMPANY_NAME "Bareket Studio"
  COMPANY_COPYRIGHT "Bareket Studio"
  BUNDLE_ID com.bareketstudio.molten
  PLUGIN_MANUFACTURER_CODE Bark
  PLUGIN_CODE Mltn
  FORMATS VST3
  PRODUCT_NAME "Molten"
  DESCRIPTION "Pitch, timing and tone of every sung note"
  VST3_CATEGORIES Fx "Pitch Shift"
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Molten PRIVATE Molten/MoltenProcessor.cpp Molten/MoltenEditor.cpp Molten/Voice.cpp)
target_compile_definitions(Molten PUBLIC JUCE_WEB_BROWSER=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(Molten
  PRIVATE VocalWordsAssets juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
if(MSVC)
  target_compile_options(Molten PRIVATE /bigobj)
endif()

juce_add_console_app(MoltenTests PRODUCT_NAME "MoltenTests")
target_sources(MoltenTests PRIVATE Tests/MoltenTests.cpp)
target_include_directories(MoltenTests PRIVATE Molten $<TARGET_PROPERTY:Molten,INCLUDE_DIRECTORIES>)
target_compile_definitions(MoltenTests PRIVATE $<TARGET_PROPERTY:Molten,COMPILE_DEFINITIONS>)
target_link_libraries(MoltenTests PRIVATE Molten)

# ---------------------------------------------------------------- Apse
juce_add_console_app(ChoirTests PRODUCT_NAME "ChoirTests")
target_sources(ChoirTests PRIVATE Tests/ChoirTests.cpp Apse/Choir.cpp Molten/Voice.cpp)
target_include_directories(ChoirTests PRIVATE Apse Molten)
target_compile_definitions(ChoirTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(ChoirTests PRIVATE juce::juce_dsp juce::juce_audio_basics PUBLIC juce::juce_recommended_config_flags)

juce_add_plugin(Apse
  COMPANY_NAME "Bareket Studio"
  COMPANY_COPYRIGHT "Bareket Studio"
  BUNDLE_ID com.bareketstudio.apse
  PLUGIN_MANUFACTURER_CODE Bark
  PLUGIN_CODE Apse
  FORMATS VST3
  PRODUCT_NAME "Apse"
  DESCRIPTION "One voice becomes a choir"
  VST3_CATEGORIES Fx Tools
  IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(Apse PRIVATE Apse/ApseProcessor.cpp Apse/ApseEditor.cpp Apse/Choir.cpp Molten/Voice.cpp)
target_compile_definitions(Apse PUBLIC JUCE_WEB_BROWSER=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_REPORT_APP_USAGE=0 JUCE_USE_MP3AUDIOFORMAT=1)
target_link_libraries(Apse
  PRIVATE VocalWordsAssets juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
if(MSVC)
  target_compile_options(Apse PRIVATE /bigobj)
endif()

juce_add_console_app(ApseTests PRODUCT_NAME "ApseTests")
target_sources(ApseTests PRIVATE Tests/ApseTests.cpp)
target_include_directories(ApseTests PRIVATE Apse $<TARGET_PROPERTY:Apse,INCLUDE_DIRECTORIES>)
target_compile_definitions(ApseTests PRIVATE $<TARGET_PROPERTY:Apse,COMPILE_DEFINITIONS>)
target_link_libraries(ApseTests PRIVATE Apse)
