cmake_minimum_required(VERSION 3.15)

# Project version - single source of truth for version numbers
set(PROJECT_VERSION "3.2.1")

project(MidiChordDetector VERSION ${PROJECT_VERSION})

# Optional SFZ support via sfizz (fetched into Resources/sfizz). sfizz uses the
# static MSVC runtime, so the whole project does (no VC++ redistributable needed).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/MCDSfizz.cmake)
mcd_use_static_msvc_runtime()

# JUCE Framework Setup
# Priority order:
# 1. JUCE_DIR from command line (-DJUCE_DIR=...)
# 2. Environment variable JUCE_DIR
# 3. Project Resources folder (./Resources/JUCE)
# 4. Legacy: C:\Audio\juce-8.0.12-windows\JUCE
# 5. Legacy: C:\Audio\JUCE

if(NOT DEFINED JUCE_DIR)
    # Try environment variable
    if(DEFINED ENV{JUCE_DIR})
        set(JUCE_DIR "$ENV{JUCE_DIR}" CACHE PATH "Path to JUCE framework")
        message(STATUS "Using JUCE from environment variable: ${JUCE_DIR}")
    # Try Resources folder (same directory as CMakeLists.txt)
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/JUCE/CMakeLists.txt")
        set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/Resources/JUCE" CACHE PATH "Path to JUCE framework")
        get_filename_component(JUCE_DIR "${JUCE_DIR}" ABSOLUTE)
        message(STATUS "Found JUCE in project Resources folder: ${JUCE_DIR}")
    # Try default Windows location (version specific) - legacy
    elseif(EXISTS "C:/Audio/juce-8.0.12-windows/JUCE/CMakeLists.txt")
        set(JUCE_DIR "C:/Audio/juce-8.0.12-windows/JUCE" CACHE PATH "Path to JUCE framework")
        message(STATUS "Found JUCE at legacy location: ${JUCE_DIR}")
    # Try default Windows location (generic) - legacy
    elseif(EXISTS "C:/Audio/JUCE/CMakeLists.txt")
        set(JUCE_DIR "C:/Audio/JUCE" CACHE PATH "Path to JUCE framework")
        message(STATUS "Found JUCE at legacy location: ${JUCE_DIR}")
    else()
        message(FATAL_ERROR 
            "JUCE not found! Please specify JUCE_DIR:\n"
            "  cmake -DJUCE_DIR=\"C:/Path/To/JUCE\" ..\n"
            "Or set environment variable:\n"
            "  set JUCE_DIR=C:\\Path\\To\\JUCE\n"
            "Or run the build script which will auto-download JUCE to Resources/JUCE\n"
            "Download from: https://github.com/juce-framework/JUCE")
    endif()
endif()

# Verify JUCE installation
if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR 
        "JUCE CMakeLists.txt not found at: ${JUCE_DIR}\n"
        "Please ensure JUCE is properly installed at this location.")
endif()

message(STATUS "Using JUCE from: ${JUCE_DIR}")
add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)

mcd_add_sfizz("${CMAKE_CURRENT_SOURCE_DIR}/Resources/sfizz")

# Override VST3 copy destination so builds work without admin privileges.
# Defaults to the user-level VST3 folder on Windows ($APPDATA/VST3).
# Pass -DJUCE_VST3_COPY_DIR_OVERRIDE="C:/Program Files/Common Files/VST3"
# (as administrator) to install system-wide instead.
if(WIN32)
    if(DEFINED JUCE_VST3_COPY_DIR_OVERRIDE)
        set_property(GLOBAL PROPERTY JUCE_VST3_COPY_DIR "${JUCE_VST3_COPY_DIR_OVERRIDE}")
    else()
        set_property(GLOBAL PROPERTY JUCE_VST3_COPY_DIR "$ENV{APPDATA}/VST3")
    endif()
    message(STATUS "VST3 copy destination: $<GENEX_EVAL:$<TARGET_PROPERTY:MidiChordDetector,JUCE_VST3_COPY_DIR>>")
endif()

#===============================================================================
# Binary Resources — Bravura SMuFL font (required by NotationComponent.h)
#
# Run once before your first build:
#   powershell -ExecutionPolicy Bypass -File setup_fonts.ps1
#
# build.ps1 calls this automatically; manual download:
#   https://github.com/steinbergmedia/bravura/releases  →  redist/Bravura.otf
#===============================================================================
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/fonts/Bravura.otf")
    message(FATAL_ERROR
        "Bravura.otf not found.\n"
        "Run the setup script to download it automatically:\n"
        "  powershell -ExecutionPolicy Bypass -File setup_fonts.ps1\n"
        "Or download from: https://github.com/steinbergmedia/bravura/releases\n"
        "and place the file at: ${CMAKE_CURRENT_SOURCE_DIR}/fonts/Bravura.otf")
endif()

juce_add_binary_data(BinaryData
    SOURCES
        fonts/Bravura.otf
        branding/logo/symbol-color-dark-bg.svg
)

#===============================================================================
# VST3 Plugin Target
#===============================================================================
juce_add_plugin(MidiChordDetector
    COMPANY_NAME "K-Instruments"
    COMPANY_WEBSITE "https://k-instruments.cloud/midi-chord-detector/"
    PLUGIN_MANUFACTURER_CODE Mprg
    PLUGIN_CODE Mcdt
    FORMATS VST3 Standalone
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD TRUE
    PRODUCT_NAME "MIDI Chord Detector"
    VST3_CATEGORIES "Instrument"
    # App icon: small cut for 16/32 px, full mark from 48 px up. JUCE turns these into the standalone
    # .exe/.app icon and, on Windows, the VST3 bundle's Plugin.ico + desktop.ini (Explorer folder icon).
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/branding/icons/app-icon-1024.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/branding/icons/app-icon-32.png"
)

# Common MIDI pipeline (JUCE-free core + JUCE adapters) and built-in sound engine
file(GLOB MIDI_PIPELINE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/midi/*.cpp")
file(GLOB MIDI_JUCE_ADAPTER_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/midi/juce/*.cpp")
file(GLOB_RECURSE SOUND_ENGINE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/sound_engine/*.cpp")

# Source files
set(MCD_PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/chord_detection/api/ChordAnalyzer.cpp
    ${MIDI_PIPELINE_SOURCES}
    ${MIDI_JUCE_ADAPTER_SOURCES}
    ${SOUND_ENGINE_SOURCES}
    Source/ui/SoundPanelComponent.cpp
    Source/ui/MidiSourcePanelComponent.cpp
    Source/plugin/SoundFontManager.cpp
    # Chord detection modules
    Source/chord_detection/detector/ChordDetector.cpp
    Source/chord_detection/detector/ChordSpeller.cpp
    Source/chord_detection/detector/VoicingAnalyzer.cpp
    Source/chord_detection/detector/ChordFormatter.cpp
    Source/chord_detection/detector/NoteUtils.cpp
    # UI components (shared between plugin and standalone)
    Source/ui/ChordDisplayComponent.cpp
    Source/ui/PianoKeyboardView.cpp
)
target_sources(MidiChordDetector PRIVATE ${MCD_PLUGIN_SOURCES})

# Compile definitions
target_compile_definitions(MidiChordDetector
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
)

# Link JUCE modules
target_link_libraries(MidiChordDetector
    PRIVATE
        BinaryData
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)
mcd_link_sfizz(MidiChordDetector)

# C++17 required
target_compile_features(MidiChordDetector PRIVATE cxx_std_17)

# Include directories
target_include_directories(MidiChordDetector
    PRIVATE
        Source
)

#===============================================================================
# Default SoundFonts — fetched into soundfonts/ by setup_soundfonts.ps1 /
# build.sh (not stored in git). Copied into the VST3 bundle
# (Contents/Resources/SoundFonts) and next to the standalone executable.
# Optional: without them the plugin falls back to its synthesized sounds.
#===============================================================================
file(GLOB MCD_SOUNDFONT_CONTENT "${CMAKE_CURRENT_SOURCE_DIR}/soundfonts/*")

if(MCD_SOUNDFONT_CONTENT)
    list(LENGTH MCD_SOUNDFONT_CONTENT _sf_count)
    message(STATUS "Bundling ${_sf_count} SoundFont file(s)/SFZ librar(y/ies) from soundfonts/")

    # copy_directory_if_different avoids re-copying ~1 GB of samples on every build
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
        set(_copy_dir_cmd copy_directory_if_different)
    else()
        set(_copy_dir_cmd copy_directory)
    endif()

    # PRE_LINK so the files are inside the bundle before JUCE's post-build install copy
    set(_vst3_sf_dir "$<GENEX_EVAL:$<TARGET_PROPERTY:MidiChordDetector_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>/Contents/Resources/SoundFonts")
    add_custom_command(TARGET MidiChordDetector_VST3 PRE_LINK
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_vst3_sf_dir}"
        COMMAND ${CMAKE_COMMAND} -E ${_copy_dir_cmd} "${CMAKE_CURRENT_SOURCE_DIR}/soundfonts" "${_vst3_sf_dir}"
        VERBATIM)

    if(APPLE)
        set(_app_sf_dir "$<TARGET_BUNDLE_CONTENT_DIR:MidiChordDetector_Standalone>/Resources/SoundFonts")
    else()
        set(_app_sf_dir "$<TARGET_FILE_DIR:MidiChordDetector_Standalone>/SoundFonts")
    endif()
    add_custom_command(TARGET MidiChordDetector_Standalone POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_app_sf_dir}"
        COMMAND ${CMAKE_COMMAND} -E ${_copy_dir_cmd} "${CMAKE_CURRENT_SOURCE_DIR}/soundfonts" "${_app_sf_dir}"
        VERBATIM)
else()
    message(WARNING
        "No SoundFonts found in soundfonts/. The built-in instrument will use its synthesized fallback sounds.\n"
        "Run: powershell -ExecutionPolicy Bypass -File setup_soundfonts.ps1   (or ./build.sh on macOS/Linux)")
endif()

#===============================================================================
# Debug Monitor app (MIDI monitor for testing; the user-facing app is MidiChordDetector_Standalone)
#===============================================================================
juce_add_gui_app(MidiChordDetectorStandalone
    COMPANY_NAME "K-Instruments"
    COMPANY_WEBSITE "https://k-instruments.cloud/midi-chord-detector/"
    PRODUCT_NAME "MIDI Chord Detector Debug Monitor"
    VERSION "${PROJECT_VERSION}"
    # Light-tile variant of the app icon, so the MIDI-monitor app is distinguishable from the plugin's standalone
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/branding/icons/app-icon-light-1024.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/branding/icons/app-icon-light-32.png"
)

# Standalone source files
target_sources(MidiChordDetectorStandalone
    PRIVATE
        Source/standalone/Main.cpp
        Source/standalone/MainComponent.cpp
        # Shared MIDI interpretation + snapshot-driven analysis
        Source/midi/NoteStateTracker.cpp
        Source/chord_detection/api/ChordAnalyzer.cpp
        # Chord detection modules
        Source/chord_detection/detector/ChordDetector.cpp
        Source/chord_detection/detector/ChordSpeller.cpp
        Source/chord_detection/detector/VoicingAnalyzer.cpp
        Source/chord_detection/detector/ChordFormatter.cpp
        Source/chord_detection/detector/NoteUtils.cpp
        # UI components (shared between plugin and standalone)
        Source/ui/PianoKeyboardView.cpp
)

# Compile definitions for standalone
target_compile_definitions(MidiChordDetectorStandalone
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:MidiChordDetectorStandalone,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:MidiChordDetectorStandalone,JUCE_VERSION>"
)

# Link JUCE modules for standalone
target_link_libraries(MidiChordDetectorStandalone
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_devices
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# C++17 for standalone
target_compile_features(MidiChordDetectorStandalone PRIVATE cxx_std_17)

# Include directories for standalone
target_include_directories(MidiChordDetectorStandalone
    PRIVATE
        Source
)

# JUCE regenerates the Windows version resource only when the icon changes; also do it when the version/name does
if(WIN32)
    foreach(_t MidiChordDetector MidiChordDetectorStandalone)
        get_target_property(_info ${_t} JUCE_INFO_FILE)
        get_target_property(_gen ${_t} JUCE_GENERATED_SOURCES_DIRECTORY)
        add_custom_command(OUTPUT "${_gen}/${_t}_resources.rc" APPEND DEPENDS "${_info}")
    endforeach()
endif()

#===============================================================================
# Plugin integration tests (JUCE-based; processor end-to-end, MIDI file loader,
# state save/restore, editor construction). Off by default to keep plugin
# builds fast:  cmake -B build -DMCD_BUILD_INTEGRATION_TESTS=ON
#               cmake --build build --config Release --target MidiChordDetectorIntegrationTests
#===============================================================================
option(MCD_BUILD_INTEGRATION_TESTS "Build the JUCE-based plugin integration tests" OFF)

if(MCD_BUILD_INTEGRATION_TESTS)
    juce_add_console_app(MidiChordDetectorIntegrationTests
        PRODUCT_NAME "MidiChordDetectorIntegrationTests")

    target_sources(MidiChordDetectorIntegrationTests
        PRIVATE
            Source/tests/integration/PluginIntegrationTests.cpp
            ${MCD_PLUGIN_SOURCES}
    )

    target_compile_definitions(MidiChordDetectorIntegrationTests
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_DISPLAY_SPLASH_SCREEN=0
            JUCE_REPORT_APP_USAGE=0
            JUCE_MODAL_LOOPS_PERMITTED=1   # tests pump the message loop
            # Plugin macros normally provided by juce_add_plugin
            JucePlugin_Name="MIDI Chord Detector"
            JucePlugin_WantsMidiInput=1
            JucePlugin_ProducesMidiOutput=1
            JucePlugin_IsMidiEffect=0
            JucePlugin_IsSynth=1
            MCD_DEV_SOUNDFONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/soundfonts"
    )

    target_link_libraries(MidiChordDetectorIntegrationTests
        PRIVATE
            BinaryData
            juce::juce_audio_utils
            juce::juce_audio_processors
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )

    target_compile_features(MidiChordDetectorIntegrationTests PRIVATE cxx_std_17)
    target_include_directories(MidiChordDetectorIntegrationTests PRIVATE Source)
    mcd_link_sfizz(MidiChordDetectorIntegrationTests)
endif()
