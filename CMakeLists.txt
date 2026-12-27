cmake_minimum_required(VERSION 3.22)
set(VOX_VERSION "1.1.0" CACHE STRING "Release version (GitHub sets this from the tag)")
set(VOX_REPO "gtavaot-a11y/DKC-LAB-Vox-Effect" CACHE STRING "Where the plugin looks for updates")
project(DKCVoxEffect VERSION ${VOX_VERSION} LANGUAGES C CXX)
add_compile_definitions(VOX_VERSION="${VOX_VERSION}" VOX_REPO="${VOX_REPO}")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 7.0.12 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# JUCE 7 assumes Windows always hands it a display factory; without one it crashes the host. Check first.
if(JUCE_DIR)
    set(VOX_JUCE "${JUCE_DIR}")
else()
    set(VOX_JUCE "${juce_SOURCE_DIR}")
endif()
set(VOX_WIN "${VOX_JUCE}/modules/juce_gui_basics/native/juce_Windowing_windows.cpp")
file(READ "${VOX_WIN}" VOX_SRC)
string(REPLACE "while (factory->EnumAdapters" "while (factory != nullptr && factory->EnumAdapters" VOX_NEW "${VOX_SRC}")
if(NOT VOX_NEW STREQUAL VOX_SRC)
    file(WRITE "${VOX_WIN}" "${VOX_NEW}")
endif()

set(VOX_FORMATS VST3)
if(APPLE)
    list(APPEND VOX_FORMATS AU)
endif()

juce_add_plugin(DKCVox
    COMPANY_NAME "DKC"
    PRODUCT_NAME "DKC LAB Vox Effect"
    PLUGIN_MANUFACTURER_CODE Dkcl
    PLUGIN_CODE Dkvx
    FORMATS ${VOX_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_Effect
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx
    VST3_AUTO_MANIFEST FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(VoxAssets SOURCES Assets/logo.png)
target_sources(DKCVox PRIVATE Source/Processor.cpp Source/Editor.cpp)
target_compile_definitions(DKCVox PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(DKCVox
    PRIVATE VoxAssets juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags)
if(MINGW)
    target_link_options(DKCVox_VST3 PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if(VOX_TESTS)
    juce_add_console_app(VoxTest PRODUCT_NAME "VoxTest")
    target_sources(VoxTest PRIVATE Tests/Test.cpp Source/Processor.cpp Source/Editor.cpp)
    target_compile_definitions(VoxTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_PLUGINHOST_VST3=1 JucePlugin_Name="DKC LAB Vox Effect" VOX_TEST=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(VoxTest PRIVATE VoxAssets juce::juce_audio_utils juce::juce_dsp juce::juce_cryptography juce::juce_recommended_config_flags)
    if(MINGW)
        target_link_options(VoxTest PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
endif()
