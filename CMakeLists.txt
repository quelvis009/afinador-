cmake_minimum_required(VERSION 3.22)

# Runtime de Visual C++ enlazado de forma estática: el usuario no necesita instalar nada extra
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "" FORCE)

project(AfinadorVoces VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(AfinadorVoces
    COMPANY_NAME "44Musik"
    PLUGIN_MANUFACTURER_CODE Mus4
    PLUGIN_CODE Afv1
    FORMATS VST3
    PRODUCT_NAME "Afinador de Voces"
    VST3_CATEGORIES Fx
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(AfinadorVoces PRIVATE
    Source/Engine.cpp
    Source/HostKeys.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(AfinadorVoces PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_compile_options(AfinadorVoces PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(AfinadorVoces
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

# Prueba opcional del motor de afinación (no se compila en GitHub por defecto)
option(AFV_BUILD_TESTS "Compilar pruebas del motor" OFF)
if(AFV_BUILD_TESTS)
    add_executable(EngineTest Tests/EngineTest.cpp)
    target_link_libraries(EngineTest PRIVATE AfinadorVoces juce::juce_audio_utils)
endif()
