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
find_package(iPlug2 REQUIRED)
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
file(CONFIGURE OUTPUT "${generated}/Notices.txt" CONTENT "${notices}" @ONLY)

iplug_add_plugin(SpectralPainter
    FORMATS APP
    SOURCES Instrument.cpp Editor.cpp ${win_rc}
    LINK spectral
    RESOURCES ${menu} "${generated}/Notices.txt")
target_include_directories(SpectralPainter-app PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${generated}")
if(APPLE)
    add_custom_command(TARGET SpectralPainter-app POST_BUILD
        COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:SpectralPainter-app>" VERBATIM)
elseif(WIN32)
    add_custom_command(TARGET SpectralPainter-app POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${generated}/Notices.txt"
            "$<TARGET_FILE_DIR:SpectralPainter-app>" VERBATIM)
endif()
