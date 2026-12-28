cmake_minimum_required(VERSION 3.20)
project(SpectralPainter VERSION 0.1.0 LANGUAGES CXX)

add_library(spectral STATIC core/Painting.cpp core/Synth.cpp editor/ProjectState.cpp)
target_include_directories(spectral PUBLIC core)
target_compile_features(spectral PUBLIC cxx_std_17)
set_target_properties(spectral PROPERTIES POSITION_INDEPENDENT_CODE ON)

include(CTest)
if(BUILD_TESTING)
    add_executable(core_tests tests/core_tests.cpp)
    target_link_libraries(core_tests PRIVATE spectral)
    add_test(NAME core COMMAND core_tests)
endif()

if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 17)
    add_library(mac_audio INTERFACE)
    target_include_directories(mac_audio INTERFACE mac)
    target_compile_options(mac_audio INTERFACE -fobjc-arc -Wall -Wextra)
    target_link_libraries(mac_audio INTERFACE spectral "-framework AVFAudio" "-framework Foundation")

    add_executable(Painter MACOSX_BUNDLE mac/Main.mm mac/Canvas.mm mac/ChordPanel.mm)
    set_target_properties(Painter PROPERTIES
        OUTPUT_NAME "Spectral Painter"
        MACOSX_BUNDLE_GUI_IDENTIFIER "app.spectralpainter.standalone"
        MACOSX_BUNDLE_BUNDLE_NAME "Spectral Painter"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "1")
    target_link_libraries(Painter PRIVATE mac_audio "-framework AppKit" "-framework QuartzCore"
        "-framework CoreGraphics")
    if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
        add_custom_command(TARGET Painter POST_BUILD
            COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:Painter>" VERBATIM)
    endif()
    if(BUILD_TESTING)
        add_executable(audio_tests tests/mac_audio.mm)
        target_link_libraries(audio_tests PRIVATE mac_audio)
        add_test(NAME mac_audio COMMAND audio_tests)
    endif()
endif()

option(SPECTRAL_IPLUG "Build the native iPlug2 / NanoVG standalone" OFF)
option(SPECTRAL_VST3 "Build the VST3 instrument alongside the iPlug2 standalone" OFF)
if(SPECTRAL_IPLUG OR SPECTRAL_VST3)
    if(MSVC)
        set_property(TARGET spectral PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        if(BUILD_TESTING)
            set_property(TARGET core_tests PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        endif()
    endif()
    add_subdirectory(native)
endif()
