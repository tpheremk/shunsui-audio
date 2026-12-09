cmake_minimum_required(VERSION 3.22)
project(ShunsuiAudio VERSION 1.1.0 LANGUAGES C CXX)

if((NOT WIN32 AND NOT APPLE) OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Shunsui Audio targets 64-bit Windows and macOS.")
endif()

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_subdirectory(.deps/JUCE)
juce_add_binary_data(ShunsuiArtwork
    NAMESPACE ShunsuiArt
    SOURCES art/GaeguRegular.ttf art/GaeguBold.ttf art/Neucha.ttf art/paper.png art/cassette.png)

function(add_shunsui_plugin target bundle_name code bundle is_synth category)
    juce_add_plugin(${target}
        COMPANY_NAME "tpheremk"
        BUNDLE_ID "${bundle}"
        PLUGIN_MANUFACTURER_CODE AuLn
        PLUGIN_CODE ${code}
        PRODUCT_NAME "${bundle_name}"
        PLUGIN_NAME "Shunsui Audio"
        DESCRIPTION "Convert links to WAV files for FL Studio"
        IS_SYNTH ${is_synth}
        NEEDS_MIDI_INPUT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        VST3_CATEGORIES ${category} Tools
        FORMATS VST3)

    target_sources(${target} PRIVATE src/Plugin.cpp src/Worker.cpp src/StickerArtwork.cpp src/Localization.cpp)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
    endif()
    target_link_libraries(${target} PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags ShunsuiArtwork)

    if(APPLE)
        set(backend_resources
            backend/download.mjs backend/analysis.mjs art/OFL.txt art/Neucha-OFL.txt)
        file(GLOB beatnet_resources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/backend/BeatNet/*")
        set_source_files_properties(${backend_resources} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        set_source_files_properties(${beatnet_resources} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/BeatNet)
        target_sources(${target}_VST3 PRIVATE ${backend_resources} ${beatnet_resources})
        return()
    endif()

    add_custom_target(${target}_Backend
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target}_VST3>/../Resources"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/backend/download.mjs"
            "$<TARGET_FILE_DIR:${target}_VST3>/../Resources/download.mjs"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/backend/analysis.mjs"
            "$<TARGET_FILE_DIR:${target}_VST3>/../Resources/analysis.mjs"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/backend/BeatNet"
            "$<TARGET_FILE_DIR:${target}_VST3>/../Resources/BeatNet"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/art/OFL.txt"
            "$<TARGET_FILE_DIR:${target}_VST3>/../Resources/Gaegu-LICENSE.txt"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/art/Neucha-OFL.txt"
            "$<TARGET_FILE_DIR:${target}_VST3>/../Resources/Neucha-LICENSE.txt"
        VERBATIM)
    add_dependencies(${target}_VST3 ${target}_Backend)
endfunction()

# Keep both VST3 class IDs so existing projects can find their plug-ins after a rescan.
add_shunsui_plugin(ShunsuiAudio "Shunsui Audio" Aul1 audio.audiolink.plugin TRUE Instrument)
add_shunsui_plugin(ShunsuiAudioFX "Shunsui Audio FX" ShFx audio.shunsui.effect FALSE Fx)

set(shunsui_setup_version 1.1.0)
juce_add_gui_app(ShunsuiSetup
    VERSION "${shunsui_setup_version}"
    COMPANY_NAME "tpheremk"
    BUNDLE_ID "audio.shunsui.setup"
    PRODUCT_NAME "Shunsui Audio Setup"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/art/cassette.png")
set_target_properties(ShunsuiSetup PROPERTIES EXCLUDE_FROM_ALL TRUE)
target_sources(ShunsuiSetup PRIVATE setup/Main.cpp src/StickerArtwork.cpp)
if(WIN32)
    get_target_property(setup_resource_dir ShunsuiSetup JUCE_GENERATED_SOURCES_DIRECTORY)
    add_custom_command(OUTPUT "${setup_resource_dir}/ShunsuiSetup_resources.rc" APPEND
        DEPENDS "${setup_resource_dir}/Info.txt")
    target_sources(ShunsuiSetup PRIVATE setup/Installation.cpp)
    target_compile_options(ShunsuiSetup PRIVATE /utf-8)
    target_link_options(ShunsuiSetup PRIVATE /DEPENDENTLOADFLAG:0x800)
else()
    target_sources(ShunsuiSetup PRIVATE setup/InstallationMac.cpp)
endif()
target_include_directories(ShunsuiSetup PRIVATE src)
target_compile_features(ShunsuiSetup PRIVATE cxx_std_20)
target_compile_definitions(ShunsuiSetup PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 SHUNSUI_SETUP_VERSION="${shunsui_setup_version}")
target_link_libraries(ShunsuiSetup PRIVATE juce::juce_gui_basics juce::juce_cryptography ShunsuiArtwork)
