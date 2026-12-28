# Keep SDK flags, generated resources and platform dependencies local to this target.
enable_language(C)
if(NOT IPLUG2_DIR)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(iplug_source
        URL https://codeload.github.com/iPlug2/iPlug2/tar.gz/04619fa22e87946e4a01a95dff5b0c7fb4d91f2b
        URL_HASH SHA256=eeba7c81268fc2a4e7f7715124fae774621a6ba4c50144234c88080b5c48e1c7
        SOURCE_SUBDIR skip_sdk_examples)
    FetchContent_MakeAvailable(iplug_source)
    set(IPLUG2_DIR "${iplug_source_SOURCE_DIR}")
endif()

set(IPLUG_DEPLOY_PLUGINS OFF)
set(IGRAPHICS_BACKEND NANOVG)
include("${IPLUG2_DIR}/iPlug2.cmake")
set(formats APP)
if(SPECTRAL_VST3)
    include(FetchContent)
    # iPlug's VST3 module looks for a VST3_SDK folder in IPLUG_DEPS_DIR.
    # Keep downloaded files in the build tree even for a read-only iPlug checkout.
    include("${IPLUG2_CMAKE_DIR}/IPlug.cmake")
    if(NOT EXISTS "${IPLUG_DEPS_DIR}/VST3_SDK/pluginterfaces/vst/ivstaudioprocessor.h")
        FetchContent_Declare(steinberg
            GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
            GIT_TAG 3cdf9ca5d1f5b1b21e0a86832aa4abe55607bd96 # 3.8.1 build 84
            GIT_SUBMODULES base pluginterfaces public.sdk
            SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/steinberg/VST3_SDK"
            SOURCE_SUBDIR skip_sdk_examples)
        FetchContent_MakeAvailable(steinberg)
        set(iplug_deps "${IPLUG_DEPS_DIR}")
        get_filename_component(IPLUG_DEPS_DIR "${steinberg_SOURCE_DIR}" DIRECTORY)
        include("${IPLUG2_CMAKE_DIR}/VST3.cmake")
        set(IPLUG_DEPS_DIR "${iplug_deps}")
    endif()
    list(APPEND formats VST3)
endif()
find_package(iPlug2 REQUIRED)
if(SPECTRAL_VST3 AND NOT IPLUG2_VST3_SUPPORTED)
    message(FATAL_ERROR "VST3 requested but the Steinberg SDK is incomplete")
endif()
foreach(extra iPlug2_Extras_IWebViewControl_obj iPlug2_Extras_FlexBox_obj)
    if(TARGET ${extra})
        set_property(TARGET ${extra} PROPERTY EXCLUDE_FROM_ALL TRUE)
    endif()
endforeach()

# Reuse iPlug's standard device preferences and application menus.
set(template "${IPLUG2_DIR}/Examples/IPlugInstrument/resources")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/resources")
file(MAKE_DIRECTORY "${generated}")
configure_file("${template}/resource.h" "${generated}/resource.h" COPYONLY)
function(app_resource source name)
    file(READ "${template}/${source}" data)
    string(REPLACE "IPlugInstrument" "Spectral Painter" data "${data}")
    string(REPLACE "AcmeInc" "Spectral Painter" data "${data}")
    string(REPLACE "Copyright 2020 Acme Inc" "Spectral Painter" data "${data}")
    string(REGEX REPLACE "IDI_ICON1[ \t]+ICON[^\n]*\n" "" data "${data}")
    string(REPLACE "ROBOTO_FN TTF ROBOTO_FN" "" data "${data}")
    file(CONFIGURE OUTPUT "${generated}/${name}" CONTENT "${data}" @ONLY)
endfunction()

if(APPLE)
    app_resource(main.rc_mac_menu main.rc_mac_menu)
    app_resource(main.rc_mac_dlg main.rc_mac_dlg)
    app_resource(IPlugInstrument-macOS-MainMenu.xib MainMenu.xib)
    set(menu "${generated}/MainMenu.nib")
    add_custom_command(OUTPUT "${menu}" COMMAND ibtool --compile "${menu}" "${generated}/MainMenu.xib"
        DEPENDS "${generated}/MainMenu.xib" VERBATIM)
elseif(WIN32)
    enable_language(RC)
    configure_file(config.h config.h COPYONLY)
    app_resource(main.rc main.rc)
    set(win_rc "${generated}/main.rc")
endif()

# Collect notices from the pinned SDK, including the license in RtMidi.h.
set(notices "")
foreach(path LICENSE.txt Dependencies/IGraphics/MetalNanoVG/LICENSE
        Dependencies/IGraphics/NanoVG/LICENSE.txt Dependencies/IGraphics/NanoSVG/LICENSE.txt
        Dependencies/IPlug/RTAudio/LICENSE Dependencies/IPlug/RTMidi/RtMidi.h)
    file(READ "${IPLUG2_DIR}/${path}" license)
    if(path MATCHES "RtMidi.h$")
        string(REGEX MATCH "RtMidi: realtime MIDI[^*]+" license "${license}")
        if(NOT license MATCHES "Permission is hereby granted")
            message(FATAL_ERROR "Cannot locate RtMidi license in ${path}")
        endif()
    endif()
    string(APPEND notices "${path}\n\n${license}\n\n")
endforeach()
if(SPECTRAL_VST3)
    file(READ "${VST3_SDK_DIR}/LICENSE.txt" vst_license)
    string(APPEND notices "Steinberg VST3 SDK\n\n${vst_license}")
endif()
file(CONFIGURE OUTPUT "${generated}/Notices.txt" CONTENT "${notices}" @ONLY)

iplug_add_plugin(SpectralPainter
    FORMATS ${formats}
    SOURCES Instrument.cpp Editor.cpp
    LINK spectral
    RESOURCES "${generated}/Notices.txt")
target_sources(SpectralPainter-app PRIVATE ${menu} ${win_rc})
if(APPLE)
    set_source_files_properties("${menu}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()
target_include_directories(SpectralPainter-app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${generated}")
if(APPLE)
    add_custom_command(TARGET SpectralPainter-app POST_BUILD
        COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:SpectralPainter-app>" VERBATIM)
elseif(WIN32)
    add_custom_command(TARGET SpectralPainter-app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${generated}/Notices.txt"
            "$<TARGET_FILE_DIR:SpectralPainter-app>" VERBATIM)
endif()
if(SPECTRAL_VST3)
    if(APPLE)
        add_custom_command(TARGET SpectralPainter-vst3 POST_BUILD
            COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:SpectralPainter-vst3>" VERBATIM)
    elseif(WIN32)
        add_custom_command(TARGET SpectralPainter-vst3 POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${generated}/Notices.txt"
                "${CMAKE_BINARY_DIR}/out/SpectralPainter.vst3/Contents/Resources/" VERBATIM)
    endif()
endif()

if(BUILD_TESTING AND SPECTRAL_VST3 AND (APPLE OR WIN32))
    add_executable(vst3_host_test ../tests/vst3_host.cpp
        "${VST3_SDK_DIR}/public.sdk/source/common/memorystream.cpp"
        "${VST3_SDK_DIR}/public.sdk/source/vst/vstinitiids.cpp"
        "${VST3_SDK_DIR}/pluginterfaces/base/coreiids.cpp"
        "${VST3_SDK_DIR}/pluginterfaces/base/funknown.cpp")
    target_include_directories(vst3_host_test PRIVATE "${VST3_SDK_DIR}")
    target_link_libraries(vst3_host_test PRIVATE spectral)
    add_dependencies(vst3_host_test SpectralPainter-vst3)
    if(APPLE)
        target_link_libraries(vst3_host_test PRIVATE "-framework CoreFoundation")
        add_test(NAME vst3_host COMMAND vst3_host_test "$<TARGET_BUNDLE_DIR:SpectralPainter-vst3>")
    else()
        add_test(NAME vst3_host COMMAND vst3_host_test "$<TARGET_FILE:SpectralPainter-vst3>")
    endif()
endif()
