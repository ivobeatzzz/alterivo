cmake_minimum_required(VERSION 3.22)

# Mac: binario universal (Apple Silicon + Intel)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Versión mínima de macOS")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Arquitecturas")

project(VoxIvo VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: se descarga la primera vez. Con -DVOXIVO_JUCE_DIR=/ruta/JUCE se usa una copia local.
set(VOXIVO_JUCE_DIR "" CACHE PATH "Copia local de JUCE (opcional)")
if(VOXIVO_JUCE_DIR AND EXISTS "${VOXIVO_JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${VOXIVO_JUCE_DIR}" JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.17-security
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(VOXIVO_FORMATS VST3 AU)
else()
    set(VOXIVO_FORMATS VST3)
endif()

juce_add_plugin(VoxIvo
    COMPANY_NAME                "IVO Beatz"
    BUNDLE_ID                   com.ivobeatz.voxivo
    PLUGIN_MANUFACTURER_CODE    Ivob
    PLUGIN_CODE                 Voxi
    FORMATS                     ${VOXIVO_FORMATS}
    PRODUCT_NAME                "voxIVO"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Fx "Pitch Shift"
    AU_MAIN_TYPE                kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD     FALSE)

set(VOXIVO_SOURCES
    Source/PluginProcessor.cpp
    Source/core/Params.cpp
    Source/engine/VoxEngine.cpp
    Source/presets/Presets.cpp
    Source/ui/Widgets.cpp
    Source/ui/Display.cpp
    Source/ui/PluginEditor.cpp)
target_sources(VoxIvo PRIVATE ${VOXIVO_SOURCES})
target_include_directories(VoxIvo PRIVATE Source)

# Fuentes de la marca IVO (Sora y Manrope, licencia OFL) incrustadas en el plugin
juce_add_binary_data(VoxIvoFonts SOURCES
    fonts/Sora-Light.ttf
    fonts/Sora-SemiBold.ttf
    fonts/Sora-Bold.ttf
    fonts/Manrope-Bold.ttf
    fonts/Manrope-ExtraBold.ttf)
set_target_properties(VoxIvoFonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

if(MSVC)
    target_compile_options(VoxIvo PRIVATE /utf-8)
endif()

target_compile_definitions(VoxIvo PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(VoxIvo
    PRIVATE
        VoxIvoFonts
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Pruebas (opcional): cmake -DVOXIVO_TESTS=ON   (en Linux sin cabeceras extra de sistema)
option(VOXIVO_TESTS "Compilar las pruebas" OFF)
if(VOXIVO_TESTS)
    set(VOXIVO_TEST_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0
        JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0 JUCE_USE_XCURSOR=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    # motor de audio solo
    juce_add_console_app(VoxIvoEngineTest PRODUCT_NAME "VoxIvoEngineTest")
    target_sources(VoxIvoEngineTest PRIVATE tests/EngineTest.cpp Source/engine/VoxEngine.cpp)
    target_include_directories(VoxIvoEngineTest PRIVATE Source tests)
    target_compile_definitions(VoxIvoEngineTest PRIVATE ${VOXIVO_TEST_DEFS})
    target_link_libraries(VoxIvoEngineTest PRIVATE juce::juce_dsp juce::juce_audio_formats juce::juce_recommended_config_flags)
    # voces reales desde archivos de audio
    juce_add_console_app(VoxIvoRealVoiceTest PRODUCT_NAME "VoxIvoRealVoiceTest")
    target_sources(VoxIvoRealVoiceTest PRIVATE tests/RealVoiceTest.cpp Source/engine/VoxEngine.cpp)
    target_include_directories(VoxIvoRealVoiceTest PRIVATE Source tests)
    target_compile_definitions(VoxIvoRealVoiceTest PRIVATE ${VOXIVO_TEST_DEFS})
    target_link_libraries(VoxIvoRealVoiceTest PRIVATE juce::juce_dsp juce::juce_audio_formats juce::juce_recommended_config_flags)
    # plugin completo (procesador, estado, interfaz)
    juce_add_console_app(VoxIvoPluginTest PRODUCT_NAME "VoxIvoPluginTest")
    target_sources(VoxIvoPluginTest PRIVATE tests/PluginTest.cpp ${VOXIVO_SOURCES})
    target_include_directories(VoxIvoPluginTest PRIVATE Source tests)
    target_compile_definitions(VoxIvoPluginTest PRIVATE ${VOXIVO_TEST_DEFS} JucePlugin_Name="voxIVO" JucePlugin_VersionString="${PROJECT_VERSION}")
    target_link_libraries(VoxIvoPluginTest PRIVATE VoxIvoFonts juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
