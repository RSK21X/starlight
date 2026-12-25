cmake_minimum_required(VERSION 3.22)

project(starlight VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Platform configuration
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Build architecture" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Minimum macOS deployment target" FORCE)
elseif(MSVC)
    add_compile_options(/utf-8 /bigobj)
    add_compile_definitions(NOMINMAX _USE_MATH_DEFINES)
endif()

add_subdirectory(external/JUCE)

juce_add_binary_data(starlight_fonts
    HEADER_NAME "StarlightFonts.h"
    NAMESPACE starlight_fonts
    SOURCES
        assets/fonts/Inter-Regular.ttf
        assets/fonts/Inter-Medium.ttf
        assets/fonts/Inter-SemiBold.ttf
        assets/fonts/Inter-Bold.ttf
        assets/fonts/NotoSansSC-Regular.otf
        assets/fonts/NotoSansSC-Medium.otf
        assets/fonts/NotoSansSC-SemiBold.otf
)

set(STARLIGHT_CORE_SOURCES
    src/dsp/MusicalTime.h
    src/dsp/SeedRng.h
    src/dsp/ModulationMatrix.h
    src/dsp/LfoEngine.h
    src/dsp/LfoEngine.cpp
    src/dsp/VoicePlayer.h
    src/dsp/VoicePlayer.cpp
    src/dsp/RelayArbiter.h
    src/dsp/RelayArbiter.cpp
    src/model/StarlightState.h
    src/model/StarlightState.cpp
    src/audio/AudioAnalyzer.h
    src/audio/AudioAnalyzer.cpp
    src/audio/OfflineSlicer.h
    src/audio/OfflineSlicer.cpp
    src/audio/CacheManager.h
    src/audio/CacheManager.cpp
    src/audio/LibraryScanner.h
    src/audio/LibraryScanner.cpp
    src/audio/Exporter.h
    src/audio/Exporter.cpp
)

set(STARLIGHT_PLUGIN_SOURCES
    ${STARLIGHT_CORE_SOURCES}
    src/PluginProcessor.h
    src/PluginProcessor.cpp
    src/ui/DesignTokens.h
    src/ui/LayoutUtils.h
    src/ui/LayoutDebugOverlay.h
    src/ui/UserPreferences.h
    src/ui/Typography.h
    src/ui/Typography.cpp
    src/ui/Theme.h
    src/ui/Icons.h
    src/ui/StarlightLookAndFeel.h
    src/ui/StarlightLookAndFeel.cpp
    src/ui/SoundMatterRenderer.h
    src/ui/SoundMatterRenderer.cpp
    src/ui/ParameterControls.h
    src/ui/ParameterControls.cpp
    src/ui/CollageFlowComponent.h
    src/ui/CollageFlowComponent.cpp
    src/ui/QuickLoadControl.h
    src/ui/QuickLoadControl.cpp
    src/ui/PrecisionModeComponent.h
    src/ui/PrecisionModeComponent.cpp
    src/ui/ContextualInspector.h
    src/ui/ContextualInspector.cpp
    src/ui/OrganismCanvas.h
    src/ui/OrganismCanvas.cpp
    src/PluginEditor.h
    src/PluginEditor.cpp
)

# V1 distribution format: VST3 (plus Standalone for local auditioning & QA)
juce_add_plugin(starlight
    COMPANY_NAME "starlight"
    BUNDLE_ID "audio.starlight.vst3"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Stlt
    PLUGIN_CODE Stl1
    FORMATS VST3 Standalone
    PRODUCT_NAME "starlight"
)

target_sources(starlight PRIVATE ${STARLIGHT_PLUGIN_SOURCES})

target_include_directories(starlight PRIVATE src)

target_compile_definitions(starlight
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_USE_FLAC=1
        JUCE_USE_OGGVORBIS=0
        JUCE_USE_MP3AUDIOFORMAT=0
        JUCE_SILENCE_XCODE_15_LINKER_WARNING=1
)

target_link_libraries(starlight
    PRIVATE
        starlight_fonts
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Automated DSP & Relay test runner
juce_add_console_app(starlight_tests
    PRODUCT_NAME "starlight_tests"
)

target_sources(starlight_tests
    PRIVATE
        ${STARLIGHT_PLUGIN_SOURCES}
        tests/StarlightTests.cpp
)

target_include_directories(starlight_tests PRIVATE src)

target_compile_definitions(starlight_tests
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_FLAC=1
        JUCE_STANDALONE_APPLICATION=1
        JUCE_SILENCE_XCODE_15_LINKER_WARNING=1
)

target_link_libraries(starlight_tests
    PRIVATE
        starlight_fonts
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

enable_testing()
add_test(NAME StarlightDspTests COMMAND starlight_tests)

# Headless real-renderer UI snapshot tool for visual QA
juce_add_console_app(starlight_ui_snapshots
    PRODUCT_NAME "starlight_ui_snapshots"
)

target_sources(starlight_ui_snapshots
    PRIVATE
        ${STARLIGHT_PLUGIN_SOURCES}
        tests/UiSnapshotTool.cpp
)

target_include_directories(starlight_ui_snapshots PRIVATE src)

target_compile_definitions(starlight_ui_snapshots
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_FLAC=1
        JUCE_STANDALONE_APPLICATION=1
        JUCE_SILENCE_XCODE_15_LINKER_WARNING=1
        STARLIGHT_ENABLE_LAYOUT_DEBUG=1
)

target_link_libraries(starlight_ui_snapshots
    PRIVATE
        starlight_fonts
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# Headless real-sample audio & UI plate capture tool for launch film production
juce_add_console_app(starlight_film_capture
    PRODUCT_NAME "starlight_film_capture"
)

target_sources(starlight_film_capture
    PRIVATE
        ${STARLIGHT_PLUGIN_SOURCES}
        tests/FilmCaptureTool.cpp
)

target_include_directories(starlight_film_capture PRIVATE src)

target_compile_definitions(starlight_film_capture
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_FLAC=1
        JUCE_STANDALONE_APPLICATION=1
        JUCE_SILENCE_XCODE_15_LINKER_WARNING=1
)

target_link_libraries(starlight_film_capture
    PRIVATE
        starlight_fonts
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
