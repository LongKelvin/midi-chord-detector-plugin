# =============================================================================
# Optional sfizz (SFZ player, BSD-2-Clause) integration.
#
#   include(cmake/MCDSfizz.cmake)
#   mcd_add_sfizz("<path to sfizz source>")       -> sets MCD_HAS_SFIZZ (TRUE/FALSE)
#   mcd_link_sfizz(<target>)                       -> links sfizz + defines MCD_HAS_SFIZZ=0/1
#
# sfizz is fetched like JUCE (not vendored):
#   git clone --depth 1 --branch 1.2.3 --recurse-submodules --shallow-submodules \
#       https://github.com/sfztools/sfizz.git Resources/sfizz
# build.ps1 / build.sh do this automatically. Without it the project still
# builds; SFZ sounds then fall back to the synthesized instruments.
#
# NOTE (MSVC): sfizz builds with the static runtime (/MT). Call
# mcd_use_static_msvc_runtime() *before* creating any target so the whole
# project matches (also avoids a VC++ redistributable dependency).
# =============================================================================

set(MCD_SFIZZ_VERSION "1.2.3")

macro(mcd_use_static_msvc_runtime)
    if(MSVC)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endmacro()

macro(mcd_add_sfizz SFIZZ_SOURCE_DIR)
    set(MCD_HAS_SFIZZ FALSE)
    if(EXISTS "${SFIZZ_SOURCE_DIR}/CMakeLists.txt"
       AND EXISTS "${SFIZZ_SOURCE_DIR}/external/abseil-cpp/CMakeLists.txt")
        # Library only: no JACK client, renderer, plugins, tests or libsndfile (LGPL).
        foreach(_opt SFIZZ_JACK SFIZZ_RENDER SFIZZ_SHARED SFIZZ_TESTS SFIZZ_BENCHMARKS
                     SFIZZ_DEMOS SFIZZ_DEVTOOLS SFIZZ_USE_SNDFILE SFIZZ_GIT_SUBMODULE_CHECK)
            set(${_opt} OFF CACHE BOOL "" FORCE)
        endforeach()
        add_subdirectory("${SFIZZ_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/sfizz" EXCLUDE_FROM_ALL)
        set(MCD_HAS_SFIZZ TRUE)
        message(STATUS "sfizz found at ${SFIZZ_SOURCE_DIR}: SFZ support ENABLED")
    else()
        message(WARNING
            "sfizz not found at ${SFIZZ_SOURCE_DIR} (or its submodules are missing): SFZ support DISABLED.\n"
            "Fetch it with:\n"
            "  git clone --depth 1 --branch ${MCD_SFIZZ_VERSION} --recurse-submodules --shallow-submodules "
            "https://github.com/sfztools/sfizz.git \"${SFIZZ_SOURCE_DIR}\"")
    endif()
endmacro()

function(mcd_link_sfizz TARGET_NAME)
    if(MCD_HAS_SFIZZ)
        target_link_libraries(${TARGET_NAME} PRIVATE sfizz::sfizz)
        target_compile_definitions(${TARGET_NAME} PRIVATE MCD_HAS_SFIZZ=1)
    else()
        target_compile_definitions(${TARGET_NAME} PRIVATE MCD_HAS_SFIZZ=0)
    endif()
endfunction()
