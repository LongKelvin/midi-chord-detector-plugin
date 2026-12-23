# =============================================================================
# CMakeLists.txt for Pattern-Based Chord Detection Tests
# =============================================================================
# Features:
# - Automatic test generation from JSON using Python
# - Graceful fallback if Python unavailable
# - Standalone tests without JUCE dependency
# =============================================================================

cmake_minimum_required(VERSION 3.15)
project(ChordDetectionTests VERSION 1.0.0)

include(${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/MCDSfizz.cmake)
mcd_use_static_msvc_runtime()

# C++ Standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# =============================================================================
# Chord Detection Source Files (Standalone - No JUCE Dependencies)
# =============================================================================
set(CHORD_DETECTION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../chord_detection")

set(CHORD_DETECTION_SOURCES
    ${CHORD_DETECTION_DIR}/detector/ChordDetector.cpp
    ${CHORD_DETECTION_DIR}/detector/ChordSpeller.cpp
    ${CHORD_DETECTION_DIR}/detector/VoicingAnalyzer.cpp
    ${CHORD_DETECTION_DIR}/detector/ChordFormatter.cpp
    ${CHORD_DETECTION_DIR}/detector/NoteUtils.cpp
)

# =============================================================================
# Python-Based Test Generation (Optional)
# =============================================================================
# If Python 3 is available, automatically generates C++ tests from JSON

find_package(Python3 COMPONENTS Interpreter)

# Path configuration
set(JSON_TEST_FILE "${CMAKE_CURRENT_SOURCE_DIR}/chord_tests.json")
set(GENERATED_TESTS_FILE "${CMAKE_CURRENT_BINARY_DIR}/generated_tests_from_json.h")
set(GENERATOR_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/json_to_cpp_tests.py")

# Generate C++ tests from JSON if Python is available
if(Python3_FOUND AND EXISTS "${JSON_TEST_FILE}" AND EXISTS "${GENERATOR_SCRIPT}")
    message(STATUS "Python 3 found - Enabling JSON test generation")
    message(STATUS "  Test JSON: ${JSON_TEST_FILE}")
    message(STATUS "  Generator: ${GENERATOR_SCRIPT}")
    message(STATUS "  Output: ${GENERATED_TESTS_FILE}")
    
    # Custom command to generate tests at build time
    add_custom_command(
        OUTPUT ${GENERATED_TESTS_FILE}
        COMMAND ${Python3_EXECUTABLE} ${GENERATOR_SCRIPT} ${JSON_TEST_FILE} > ${GENERATED_TESTS_FILE}
        DEPENDS ${JSON_TEST_FILE} ${GENERATOR_SCRIPT}
        COMMENT "Generating C++ tests from chord_tests.json..."
        VERBATIM
    )
    
    # Create a custom target for generation
    add_custom_target(GenerateTests DEPENDS ${GENERATED_TESTS_FILE})
    
    set(USE_GENERATED_TESTS TRUE)
    message(STATUS "JSON test generation: ENABLED")
else()
    if(NOT Python3_FOUND)
        message(WARNING "Python 3 not found - JSON test generation DISABLED")
    elseif(NOT EXISTS "${JSON_TEST_FILE}")
        message(WARNING "chord_tests.json not found - JSON test generation DISABLED")
    elseif(NOT EXISTS "${GENERATOR_SCRIPT}")
        message(WARNING "json_to_cpp_tests.py not found - JSON test generation DISABLED")
    endif()
    
    set(USE_GENERATED_TESTS FALSE)
    message(STATUS "JSON test generation: DISABLED (manual tests only)")
endif()

# =============================================================================
# Test Executable Configuration
# =============================================================================

# Include directories
include_directories(
    ${CHORD_DETECTION_DIR}/detector
    ${CMAKE_CURRENT_BINARY_DIR}  # For generated header
)

# Create test executable
add_executable(ChordDetectionTests
    ChordDetectionTests.cpp
    ${CHORD_DETECTION_SOURCES}
)

add_executable(VoicingBenchmark VoicingBenchmark.cpp ${CHORD_DETECTION_SOURCES})

# Link generated tests if available
if(USE_GENERATED_TESTS)
    add_dependencies(ChordDetectionTests GenerateTests)
    target_compile_definitions(ChordDetectionTests PRIVATE USE_JSON_GENERATED_TESTS=1)
    message(STATUS "Test executable configured with JSON-generated tests")
endif()

# =============================================================================
# Compiler Configuration
# =============================================================================

# Windows-specific settings
if(WIN32)
    target_compile_definitions(ChordDetectionTests PRIVATE 
        _USE_MATH_DEFINES
        _CRT_SECURE_NO_WARNINGS
    )
endif()

# Compiler warnings
if(MSVC)
    target_compile_options(ChordDetectionTests PRIVATE /W4)
else()
    target_compile_options(ChordDetectionTests PRIVATE -Wall -Wextra)
endif()

# =============================================================================
# Build Output Configuration  
# =============================================================================

# Set output directory
set_target_properties(ChordDetectionTests VoicingBenchmark PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release"
)

# =============================================================================
# EngineTests — JUCE-free tests for the MIDI pipeline, MIDI file player,
# chord analyzer and built-in sound engine (self-registering TEST_CASEs).
# =============================================================================
set(SOURCE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
find_package(Threads REQUIRED)
mcd_add_sfizz("${SOURCE_ROOT}/../Resources/sfizz")

file(GLOB ENGINE_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/engine/*.cpp")
# Non-recursive on purpose: Source/midi/juce/ holds JUCE adapters.
file(GLOB MIDI_PIPELINE_SOURCES CONFIGURE_DEPENDS "${SOURCE_ROOT}/midi/*.cpp")
file(GLOB_RECURSE SOUND_ENGINE_SOURCES CONFIGURE_DEPENDS "${SOURCE_ROOT}/sound_engine/*.cpp")

add_executable(EngineTests
    ${ENGINE_TEST_SOURCES}
    ${MIDI_PIPELINE_SOURCES}
    ${SOUND_ENGINE_SOURCES}
    ${SOURCE_ROOT}/chord_detection/api/ChordAnalyzer.cpp
    ${CHORD_DETECTION_SOURCES}
)
target_include_directories(EngineTests PRIVATE ${SOURCE_ROOT})
target_link_libraries(EngineTests PRIVATE Threads::Threads)
mcd_link_sfizz(EngineTests)

# Offline renderer: writes a WAV demo of every instrument preset (listening checks).
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/RenderPresets.cpp")
    add_executable(RenderPresets
        ${CMAKE_CURRENT_SOURCE_DIR}/tools/RenderPresets.cpp
        ${SOUND_ENGINE_SOURCES}
    )
    target_include_directories(RenderPresets PRIVATE ${SOURCE_ROOT})
    mcd_link_sfizz(RenderPresets)
    list(APPEND ENGINE_TARGETS RenderPresets)
endif()

foreach(tgt EngineTests ${ENGINE_TARGETS})
    if(WIN32)
        target_compile_definitions(${tgt} PRIVATE _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
    endif()
    if(MSVC)
        target_compile_options(${tgt} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${tgt} PRIVATE -Wall -Wextra)
    endif()
    set_target_properties(${tgt} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
        RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/Debug"
        RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/Release"
    )
endforeach()

# =============================================================================
# Build Summary
# =============================================================================

message(STATUS "")
message(STATUS "========================================")
message(STATUS "Pattern-Based Chord Detection Tests")
message(STATUS "========================================")
message(STATUS "Build Type:        ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Standard:      C++${CMAKE_CXX_STANDARD}")
message(STATUS "Python 3:          ${Python3_FOUND}")
message(STATUS "JSON Tests:        ${USE_GENERATED_TESTS}")
message(STATUS "Manual Tests:      22")
if(USE_GENERATED_TESTS)
    message(STATUS "Generated Tests:   168")
    message(STATUS "Total Tests:       190")
else()
    message(STATUS "Total Tests:       22")
endif()
message(STATUS "Output Directory:  ${CMAKE_BINARY_DIR}")
message(STATUS "========================================")
message(STATUS "")
