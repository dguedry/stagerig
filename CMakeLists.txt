cmake_minimum_required(VERSION 3.22)
# The version. CI and packagers pass -DSTAGERIG_VERSION= (the tag, v1.2.3 -> 1.2.3); a local build
# uses this line, which the release workflow bumps. Not a cache entry, so a build folder never keeps an old one.
if(NOT DEFINED STAGERIG_VERSION)
set(STAGERIG_VERSION "0.1.232")
endif()
project(StageRig VERSION ${STAGERIG_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# StageRig's few changes to JUCE live in patches/juce-*.patch and are applied to the
# submodule's checkout here; one already applied is left alone.
file(GLOB STAGERIG_JUCE_PATCHES "${CMAKE_CURRENT_SOURCE_DIR}/patches/juce-*.patch")
# git where there is one; otherwise patch, which every distribution's build root has
# (a source tarball built by rpmbuild or dpkg-buildpackage has no git).
find_program(STAGERIG_GIT git)
find_program(STAGERIG_PATCH patch)
foreach(p ${STAGERIG_JUCE_PATCHES})
    if(STAGERIG_GIT)
        set(check_cmd ${STAGERIG_GIT} apply --reverse --check "${p}")
        set(apply_cmd ${STAGERIG_GIT} apply "${p}")
    elseif(STAGERIG_PATCH)
        set(check_cmd ${STAGERIG_PATCH} -p1 -R --dry-run --silent -i "${p}")
        set(apply_cmd ${STAGERIG_PATCH} -p1 --forward --silent -i "${p}")
    else()
        message(FATAL_ERROR "Neither git nor patch is installed: one is needed to apply ${p} to external/JUCE")
    endif()
    execute_process(COMMAND ${check_cmd} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE"
                    INPUT_FILE /dev/null RESULT_VARIABLE already OUTPUT_QUIET ERROR_QUIET)
    if(NOT already EQUAL 0)
        execute_process(COMMAND ${apply_cmd} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/external/JUCE"
                        INPUT_FILE /dev/null RESULT_VARIABLE applied)
        if(NOT applied EQUAL 0)
            message(FATAL_ERROR "Could not apply ${p} to external/JUCE")
        endif()
        message(STATUS "Applied ${p} to JUCE")
    endif()
endforeach()

add_subdirectory(external/JUCE EXCLUDE_FROM_ALL)   # keeps JUCE's own install rules out of ours

# sfizz: the engine of the built-in sampler (SFZ instruments), compiled in. BSD
# (external/sfizz/LICENSE). No distribution packages it, and its makers archived
# it in 2026, so the version is pinned here. Only its library is built.
foreach(_off SFIZZ_JACK SFIZZ_RENDER SFIZZ_TESTS SFIZZ_BENCHMARKS SFIZZ_DEMOS SFIZZ_DEVTOOLS SFIZZ_SHARED SFIZZ_USE_SNDFILE ENABLE_LTO)
    set(${_off} OFF CACHE BOOL "" FORCE)
endforeach()
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/sfizz/external/abseil-cpp/CMakeLists.txt")
    message(FATAL_ERROR "sfizz is not checked out: run  git submodule update --init --recursive")
endif()
add_subdirectory(external/sfizz EXCLUDE_FROM_ALL)
# libaiff (sfizz's AIFF reader) byte-swaps the sample rate into a long double
# through uint16_t pointers; optimised under strict aliasing, the writes are
# dropped and every AIFF file reads as 0 Hz, so plays silent.
if(TARGET aiff)
    target_compile_options(aiff PRIVATE -fno-strict-aliasing)
endif()

juce_add_gui_app(StageRig
    PRODUCT_NAME "StageRig"
    COMPANY_NAME "dguedry"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Resources/stagerig-512.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Resources/stagerig-64.png"
    VERSION ${PROJECT_VERSION})

# App icon, plus the user manual: embedding docs/MANUAL.md rather than copying it
# means the in-app help cannot drift from the file in the repository.
# CLAP is header-only: the SDK is just the C API the plugins implement.
# Distributions ship it (libclap-dev, clap-devel) and prefer their own copy;
# the submodule is the fallback. Version 1.2 or later is needed.
add_library(ClapHeaders INTERFACE)
option(STAGERIG_SYSTEM_CLAP "Use the system's CLAP headers when they are new enough" ON)
set(_clap_include "${CMAKE_CURRENT_SOURCE_DIR}/external/clap/include")
if(STAGERIG_SYSTEM_CLAP)
    find_path(SYSTEM_CLAP_INCLUDE_DIR clap/clap.h)
    if(SYSTEM_CLAP_INCLUDE_DIR AND EXISTS "${SYSTEM_CLAP_INCLUDE_DIR}/clap/version.h")
        file(STRINGS "${SYSTEM_CLAP_INCLUDE_DIR}/clap/version.h" _clap_major REGEX "#define CLAP_VERSION_MAJOR")
        file(STRINGS "${SYSTEM_CLAP_INCLUDE_DIR}/clap/version.h" _clap_minor REGEX "#define CLAP_VERSION_MINOR")
        string(REGEX MATCH "[0-9]+" _clap_major "${_clap_major}")
        string(REGEX MATCH "[0-9]+" _clap_minor "${_clap_minor}")
        if(_clap_major GREATER 1 OR (_clap_major EQUAL 1 AND _clap_minor GREATER_EQUAL 2))
            set(_clap_include "${SYSTEM_CLAP_INCLUDE_DIR}")
        endif()
    endif()
endif()
if(NOT EXISTS "${_clap_include}/clap/clap.h")
    message(FATAL_ERROR "CLAP headers not found: install libclap-dev / clap-devel, or check out the external/clap submodule")
endif()
message(STATUS "CLAP headers: ${_clap_include}")
target_include_directories(ClapHeaders INTERFACE "${_clap_include}")

# Every picture the manual shows, so the in-app help is whole when installed.
file(STRINGS docs/MANUAL.md _manual_image_lines REGEX "^ *!\\[.*\\]\\(images/[^)]+\\)")
set(_manual_images "")
foreach(_line IN LISTS _manual_image_lines)
    string(REGEX REPLACE "^.*\\]\\((images/[^)]+)\\).*$" "docs/\\1" _img "${_line}")
    list(APPEND _manual_images "${_img}")
endforeach()
list(REMOVE_DUPLICATES _manual_images)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS docs/MANUAL.md)

juce_add_binary_data(StageRigAssets
    SOURCES ${_manual_images}
            Resources/stagerig-512.png Resources/stagerig-256.png Resources/stagerig-64.png
            Resources/stagerig-32.png
            docs/MANUAL.md docs/MANUAL.fr.md docs/MANUAL.de.md
            Translations/fr.txt Translations/de.txt
            # alphaTab draws Guitar Pro charts: StageRig runs it in QuickJS (Source/TabEngine.cpp, Resources/alphatab/README.md),
            # with driver.js around it, and turns its music signs into outlines from Bravura.
            Resources/alphatab/alphaTab.min.js Resources/tab/driver.js
            external/verovio/fonts/Bravura/Bravura.otf)

target_sources(StageRig PRIVATE
    Source/Main.cpp
    Source/Model.cpp
    Source/PluginHost.cpp
    Source/PluginScanner.cpp
    Source/PluginWatch.cpp
    Source/PluginId.cpp
    Source/ClapPluginFormat.cpp
    Source/PluginIcons.cpp
    Source/MappingSuggestions.cpp
    Source/Ipc/Protocol.cpp
    Source/RemotePlugin.cpp
    Source/LowLatency.cpp
    Source/FileHandleLimit.cpp
    Source/DeviceReservation.cpp
    Source/HelpWindow.cpp
    Source/SongsPanel.cpp
    Source/SongFileWindows.cpp
    Source/SoundsPacks.cpp
    Source/SoundsDownload.cpp
    Source/OptionsWindow.cpp
    Source/TrackTimeline.cpp
    Source/TempoDetect.cpp
    Source/ChartViewer.cpp
    Source/VelocityCurveEditor.cpp
    Source/SectionActions.cpp
    Source/SoundMessages.cpp
    Source/MidiMessageEditor.cpp
    Source/Recorder.cpp
    Source/Stretch.cpp
    Source/MidiFx.cpp
    Source/RemoteServer.cpp Source/OscControl.cpp Source/Charts.cpp Source/Notation.cpp Source/NotationPaint.cpp
    Source/TabPages.cpp Source/Hotspot.cpp Source/QrCode.cpp Source/PluginView.cpp
    Source/Engine.cpp
    Source/ChordFollow.cpp
    Source/SongPlayer.cpp
    Source/GmSynth.cpp
    Source/SfzSynth.cpp
    Source/Loudness.cpp
    Source/SoundFiles.cpp
    Source/SongFiles.cpp
    Source/SoundIndex.cpp
    Source/Library.cpp
    Source/LibraryWindow.cpp
    Source/PluginInstall.cpp
    Source/PluginInstallScan.cpp
    Source/DecentSampler.cpp
    Source/SamplerPluginFormat.cpp
    Source/VoiceEffects.cpp
    Source/MidiEditor.cpp
    Source/GmMixer.cpp
    Source/PatchDialog.cpp
    Source/MidiOuts.cpp
    Source/Midi2Inputs.cpp
    Source/PropertyExchange.cpp
    Source/ControlMaps.cpp
    Source/Surfaces.cpp
    Source/ControllerWindows.cpp
    Source/LearnWindow.cpp
    Source/UpdateCheck.cpp
    Source/PluginRatings.cpp
    Source/MainComponent.cpp)

target_include_directories(StageRig PRIVATE Source)

# The community library speaks HTTPS through libcurl, which JUCE loads when it
# is first used: its headers are needed to build, and a computer without
# libcurl only goes without the library.
find_path(CURL_HEADER_DIR curl/curl.h)
if(NOT CURL_HEADER_DIR)
    message(FATAL_ERROR "curl/curl.h not found: install libcurl4-openssl-dev (Debian, Ubuntu) or libcurl-devel (Fedora)")
endif()
target_include_directories(StageRig PRIVATE ${CURL_HEADER_DIR})

# The version goes to Main.cpp alone: as a definition on every file it would make
# each release recompile all of them, and CI's compiler cache miss every time.
set_property(SOURCE Source/Main.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    "JUCE_APPLICATION_VERSION_STRING=\"${PROJECT_VERSION}\"")

target_compile_definitions(StageRig PRIVATE
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:StageRig,JUCE_PRODUCT_NAME>"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=1
    JUCE_LOAD_CURL_SYMBOLS_LAZILY=1
    JUCE_ALSA=1
    JUCE_JACK=1
    JUCE_JACK_CLIENT_NAME="StageRig"
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LV2=1
    JUCE_PLUGINHOST_LADSPA=1
    JUCE_PLUGINHOST_VST=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_MODAL_LOOPS_PERMITTED=0)

# Verovio: draws MusicXML charts as pages of notation and moves them to the
# song's key, compiled in so a player installs nothing. LGPLv3
# (external/verovio/COPYING.LESSER). Its own build file is written to stand
# alone -- flags for the whole directory, a shared library, install rules -- so
# the library is built here from the same sources. Only MusicXML and MEI are
# read; the other formats are left out. It needs C++20.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/verovio/src/toolkit.cpp")
    message(FATAL_ERROR "Verovio is not checked out: run  git submodule update --init --recursive")
endif()
set(_vrv "${CMAKE_CURRENT_SOURCE_DIR}/external/verovio")
file(GLOB _vrv_src CONFIGURE_DEPENDS
    "${_vrv}/src/*.cpp" "${_vrv}/libmei/dist/*.cpp" "${_vrv}/libmei/addons/*.cpp"
    "${_vrv}/src/midi/*.cpp" "${_vrv}/src/crc/*.cpp")
# QuickJS (quickjs-ng, MIT): the small JavaScript engine alphaTab runs in. Its own five files, nothing of its
# command-line program; only Source/TabEngine.cpp includes it.
set(_qjs "${CMAKE_CURRENT_SOURCE_DIR}/external/quickjs")
add_library(StageRigScriptLib STATIC EXCLUDE_FROM_ALL
    "${_qjs}/quickjs.c" "${_qjs}/libregexp.c" "${_qjs}/libunicode.c" "${_qjs}/cutils.c" "${_qjs}/xsum.c")
target_compile_definitions(StageRigScriptLib PRIVATE _GNU_SOURCE)
set_target_properties(StageRigScriptLib PROPERTIES C_STANDARD 11 POSITION_INDEPENDENT_CODE ON)
target_compile_options(StageRigScriptLib PRIVATE -w)
target_link_libraries(StageRigScriptLib PUBLIC m ${CMAKE_DL_LIBS})

add_library(StageRigNotationLib STATIC EXCLUDE_FROM_ALL Source/NotationEngine.cpp Source/TabEngine.cpp ${_vrv_src} "${_vrv}/src/json/jsonxx.cc" "${_vrv}/src/pugi/pugixml.cpp")
target_include_directories(StageRigNotationLib SYSTEM PRIVATE
    "${_vrv}/include" "${_vrv}/include/vrv" "${_vrv}/include/crc" "${_vrv}/include/midi" "${_vrv}/include/hum"
    "${_vrv}/include/json" "${_vrv}/include/pugi" "${_vrv}/include/tuning-library" "${_vrv}/include/zip"
    "${_vrv}/libmei/dist" "${_vrv}/libmei/addons")
# sfizz carries its own pugixml and tuning library, of other versions, under the
# same names; two of each in one program would be mixed up at link time. These
# rename Verovio's copies. Source/NotationEngine.cpp is the one file that sees
# Verovio's headers, and is built here for that reason; the rest of StageRig
# talks to it in plain strings (Source/NotationEngine.h).
target_compile_definitions(StageRigNotationLib PRIVATE
    NO_HUMDRUM_SUPPORT NO_PAE_SUPPORT NO_ABC_SUPPORT NO_GABC_SUPPORT NO_DARMS_SUPPORT NO_RUNTIME
    pugi=stagerig_vrv_pugi Tunings=stagerig_vrv_Tunings)
target_include_directories(StageRigNotationLib SYSTEM PRIVATE "${_qjs}")
target_link_libraries(StageRigNotationLib PUBLIC StageRigScriptLib)
set_target_properties(StageRigNotationLib PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)
target_compile_options(StageRigNotationLib PRIVATE -w)
# Where its fonts are while running from the build folder; an installed copy finds them in share/stagerig/notation.
set_source_files_properties(Source/Notation.cpp PROPERTIES COMPILE_DEFINITIONS "STAGERIG_NOTATION_DATA=\"${_vrv}/data\"")

# Ableton Link: tempo and beat shared over the network, header-only, GPLv2+ (see external/link/LICENSE.md).
include(${CMAKE_CURRENT_SOURCE_DIR}/external/link/AbletonLinkConfig.cmake)

target_link_libraries(StageRig PRIVATE
    StageRigNotationLib
    sfizz::sfizz
    ClapHeaders
    StageRigAssets
    Ableton::Link
    ${CMAKE_DL_LIBS}
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_midi_ci
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_cryptography
    juce::juce_data_structures
    juce::juce_dsp
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_osc
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

# The link-time optimisation on every core: GCC does it on one unless told,
# and StageRig's link took two and a half minutes that way. The same result.
target_link_options(StageRig PRIVATE $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:GNU>>:-flto=auto>)

#------------------------------------------------------------------------------
# stagerig-plugin-host: one plugin per process
juce_add_gui_app(StageRigPluginHost
    PRODUCT_NAME "stagerig-plugin-host"
    COMPANY_NAME "dguedry"
    VERSION ${PROJECT_VERSION})

target_sources(StageRigPluginHost PRIVATE
    Source/PluginHostProcess/PluginHostMain.cpp
    Source/FileHandleLimit.cpp
    Source/ClapPluginFormat.cpp
    Source/SamplerPluginFormat.cpp
    Source/VoiceEffects.cpp
    Source/SfzSynth.cpp
    Source/DecentSampler.cpp
    Source/Ipc/Protocol.cpp)

target_include_directories(StageRigPluginHost PRIVATE Source
    external/JUCE/modules/juce_audio_processors_headless/format_types/VST3_SDK)

target_compile_definitions(StageRigPluginHost PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_LV2=1
    JUCE_PLUGINHOST_LADSPA=1
    JUCE_PLUGINHOST_VST=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

target_link_libraries(StageRigPluginHost PRIVATE
    sfizz::sfizz
    ClapHeaders
    StageRigAssets
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)
target_link_options(StageRigPluginHost PRIVATE $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:GNU>>:-flto=auto>)

add_dependencies(StageRig StageRigPluginHost)

# Put the helper next to the main executable so it is found at runtime.
#
# Done when the HELPER relinks, not only when StageRig does: a change to the
# host alone used to leave the stale copy in place, so the app kept launching
# an old helper while the new one sat unused in its own artefacts directory --
# and every test of the new code was silently running the old one.
# StageRig's own post-build copy is kept for the first build, when its
# directory may not exist yet when the helper is linked.
add_custom_command(TARGET StageRigPluginHost POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:StageRig>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:StageRigPluginHost> $<TARGET_FILE_DIR:StageRig>/stagerig-plugin-host
    COMMENT "Copying stagerig-plugin-host next to StageRig")
add_custom_command(TARGET StageRig POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:StageRigPluginHost> $<TARGET_FILE_DIR:StageRig>/stagerig-plugin-host
    COMMENT "Copying stagerig-plugin-host next to StageRig")

#------------------------------------------------------------------------------
# Tests
enable_testing()
juce_add_console_app(ModelTest PRODUCT_NAME "ModelTest")
target_sources(ModelTest PRIVATE Tests/ModelTest.cpp Source/ClapPluginFormat.cpp Source/Charts.cpp Source/Model.cpp Source/ControlMaps.cpp Source/MappingSuggestions.cpp Source/QrCode.cpp)
target_include_directories(ModelTest PRIVATE Source)
target_compile_definitions(ModelTest PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_PLUGINHOST_VST3=0 JUCE_PLUGINHOST_LV2=0 JUCE_PLUGINHOST_LADSPA=0 JUCE_PLUGINHOST_VST=0)
target_link_libraries(ModelTest PRIVATE
    ClapHeaders
    juce::juce_core juce::juce_data_structures juce::juce_events
    juce::juce_audio_processors
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME ModelTest COMMAND ModelTest)

juce_add_console_app(LibraryTest PRODUCT_NAME "LibraryTest")
target_sources(LibraryTest PRIVATE Tests/LibraryTest.cpp Source/Library.cpp Source/UpdateCheck.cpp Source/PluginRatings.cpp Source/SoundsPacks.cpp Source/PluginId.cpp Source/PluginInstall.cpp Source/ClapPluginFormat.cpp Source/Charts.cpp Source/Model.cpp Source/ControlMaps.cpp Source/MappingSuggestions.cpp Source/QrCode.cpp)
target_include_directories(LibraryTest PRIVATE Source)
target_compile_definitions(LibraryTest PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=1 JUCE_LOAD_CURL_SYMBOLS_LAZILY=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_PLUGINHOST_VST3=0 JUCE_PLUGINHOST_LV2=0 JUCE_PLUGINHOST_LADSPA=0 JUCE_PLUGINHOST_VST=0)
target_link_libraries(LibraryTest PRIVATE
    ClapHeaders
    juce::juce_core juce::juce_cryptography juce::juce_data_structures juce::juce_events
    juce::juce_audio_processors
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME LibraryTest COMMAND LibraryTest)


juce_add_console_app(RemoteTest PRODUCT_NAME "RemoteTest")
target_sources(RemoteTest PRIVATE Tests/RemoteTest.cpp Source/Notation.cpp Source/NotationPaint.cpp
    Source/TabPages.cpp Source/Recorder.cpp Source/Stretch.cpp Source/MidiFx.cpp Source/RemoteServer.cpp Source/LowLatency.cpp Source/DeviceReservation.cpp Source/Charts.cpp Source/Hotspot.cpp Source/QrCode.cpp Source/PluginView.cpp Source/PluginView.cpp Source/QrCode.cpp Source/Model.cpp Source/ClapPluginFormat.cpp Source/PluginHost.cpp Source/VoiceEffects.cpp Source/SoundsPacks.cpp Source/PluginId.cpp Source/PluginScanner.cpp Source/PluginIcons.cpp Source/MappingSuggestions.cpp Source/Ipc/Protocol.cpp Source/RemotePlugin.cpp Source/Engine.cpp Source/ChordFollow.cpp Source/SongPlayer.cpp Source/GmSynth.cpp Source/MidiEditor.cpp Source/GmMixer.cpp Source/MidiOuts.cpp Source/Midi2Inputs.cpp Source/PropertyExchange.cpp Source/ControlMaps.cpp Source/Surfaces.cpp)
target_include_directories(RemoteTest PRIVATE Source)
target_compile_definitions(RemoteTest PRIVATE
    STAGERIG_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/Tests/data"
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=1 JUCE_JACK=0 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=1 JUCE_PLUGINHOST_LADSPA=1 JUCE_PLUGINHOST_VST=0)
target_link_libraries(RemoteTest PRIVATE
    StageRigNotationLib
    ClapHeaders Ableton::Link
    StageRigAssets
    juce::juce_audio_basics juce::juce_audio_devices juce::juce_midi_ci juce::juce_audio_formats
    juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp
    juce::juce_core juce::juce_data_structures juce::juce_events
    juce::juce_graphics juce::juce_gui_basics juce::juce_gui_extra
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_test(NAME RemoteTest COMMAND RemoteTest)

juce_add_console_app(EngineTest PRODUCT_NAME "EngineTest")
target_sources(EngineTest PRIVATE Tests/EngineTest.cpp Source/OscControl.cpp Source/SongFiles.cpp Source/SongFileWindows.cpp Source/PluginWatch.cpp Source/PluginId.cpp Source/Charts.cpp Source/TempoDetect.cpp Source/Recorder.cpp Source/Stretch.cpp Source/MidiFx.cpp Source/QrCode.cpp Source/LowLatency.cpp Source/DeviceReservation.cpp Source/Model.cpp Source/ClapPluginFormat.cpp Source/PluginHost.cpp Source/SoundsPacks.cpp Source/PluginScanner.cpp Source/PluginIcons.cpp Source/MappingSuggestions.cpp Source/Ipc/Protocol.cpp Source/RemotePlugin.cpp Source/Engine.cpp Source/ChordFollow.cpp Source/Loudness.cpp Source/SongPlayer.cpp Source/GmSynth.cpp Source/SfzSynth.cpp Source/SoundFiles.cpp Source/SoundIndex.cpp Source/DecentSampler.cpp Source/SamplerPluginFormat.cpp Source/VoiceEffects.cpp Source/MidiEditor.cpp Source/GmMixer.cpp Source/MidiOuts.cpp Source/Midi2Inputs.cpp Source/PropertyExchange.cpp Source/ControlMaps.cpp Source/Surfaces.cpp)
target_include_directories(EngineTest PRIVATE Source)
target_compile_definitions(EngineTest PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=1 JUCE_JACK=0 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=1 JUCE_PLUGINHOST_LADSPA=1 JUCE_PLUGINHOST_VST=0)
target_link_libraries(EngineTest PRIVATE
    sfizz::sfizz
    ClapHeaders Ableton::Link
    juce::juce_audio_basics juce::juce_audio_devices juce::juce_midi_ci juce::juce_audio_formats
    juce::juce_audio_processors juce::juce_audio_utils juce::juce_dsp
    juce::juce_core juce::juce_data_structures juce::juce_events
    juce::juce_graphics juce::juce_gui_basics juce::juce_gui_extra juce::juce_osc
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
add_dependencies(EngineTest StageRigPluginHost)

# A CLAP note effect of our own (notes an octave up), for the slot MIDI-chain
# check: nothing installed can be relied on to be a MIDI processor.
add_library(StageRigTestNoteEffect MODULE Tests/TestNoteEffect.cpp)
target_link_libraries(StageRigTestNoteEffect PRIVATE ClapHeaders)
set_target_properties(StageRigTestNoteEffect PROPERTIES PREFIX "" SUFFIX ".clap"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-plugins")
add_dependencies(EngineTest StageRigTestNoteEffect)
target_compile_definitions(EngineTest PRIVATE STAGERIG_TEST_NOTE_EFFECT="$<TARGET_FILE:StageRigTestNoteEffect>")
# ...and a slow audio effect, for the checks of many effects at once.
add_library(StageRigTestSlowEffect MODULE Tests/TestSlowEffect.cpp)
target_link_libraries(StageRigTestSlowEffect PRIVATE ClapHeaders)
set_target_properties(StageRigTestSlowEffect PROPERTIES PREFIX "" SUFFIX ".clap"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-plugins")
add_dependencies(EngineTest StageRigTestSlowEffect)
target_compile_definitions(EngineTest PRIVATE STAGERIG_TEST_SLOW_EFFECT="$<TARGET_FILE:StageRigTestSlowEffect>")
add_test(NAME EngineTest COMMAND EngineTest)
# Without an LV2 instrument to play (Calf Monosynth) the engine test has nothing
# to drive: it exits 77 and counts as skipped, so a distribution build without
# Calf among its build dependencies still passes.
set_tests_properties(EngineTest PROPERTIES ENVIRONMENT "STAGERIG_PLUGIN_HOST=$<TARGET_FILE:StageRigPluginHost>" SKIP_RETURN_CODE 77)

#------------------------------------------------------------------------------
# Install: `cmake --install build --prefix ~/.local` (or /usr/local) puts the two
# binaries side by side (StageRig finds its helper next to itself), plus the
# launcher entry and icon.
install(TARGETS StageRig StageRigPluginHost RUNTIME DESTINATION bin)
install(FILES Resources/io.github.dguedry.StageRig.desktop DESTINATION share/applications)
install(FILES Resources/io.github.dguedry.StageRig.metainfo.xml DESTINATION share/metainfo)
install(FILES docs/StageRig.1 docs/stagerig-plugin-host.1 DESTINATION share/man/man1)
# Lets the logged-in user reach a Komplete Kontrol MK1's lights and knobs (hidraw).
install(FILES Resources/70-stagerig-komplete-kontrol.rules DESTINATION lib/udev/rules.d)
# Lets StageRig keep the processor out of deep sleep while it runs (LowLatency.cpp, holdProcessorAwake).
install(FILES Resources/70-stagerig-processor-awake.rules DESTINATION lib/udev/rules.d)
# The built-in phrases for the Phrase effect (StageRig finds them in share/stagerig beside its bin).
install(DIRECTORY Resources/phrases/ DESTINATION share/stagerig/phrases FILES_MATCHING PATTERN "*.mid")
# The fonts Verovio draws written music with (MusicXML charts): the two it always loads, and its text metrics.
install(DIRECTORY external/verovio/data/Bravura external/verovio/data/Leipzig external/verovio/data/text DESTINATION share/stagerig/notation)
install(FILES external/verovio/data/Bravura.xml external/verovio/data/Leipzig.xml DESTINATION share/stagerig/notation)
install(FILES Resources/stagerig.svg DESTINATION share/icons/hicolor/scalable/apps)
foreach(size 16 24 32 48 64 128 256 512)
    install(FILES Resources/stagerig-${size}.png DESTINATION share/icons/hicolor/${size}x${size}/apps RENAME stagerig.png)
endforeach()

#------------------------------------------------------------------------------
# Packages: `cpack -G DEB` / `cpack -G RPM` in the build dir (the GitHub workflow
# does both and attaches them to releases). Linked libraries are picked up
# automatically; the X11/GL libraries JUCE opens at runtime with dlopen are listed
# by hand.
set(CPACK_PACKAGE_NAME "stagerig")
set(CPACK_PACKAGE_VENDOR "dguedry")
set(CPACK_PACKAGE_CONTACT "Donnie Guedry <dguedry@gmail.com>")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/dguedry/stagerig")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Live-performance plugin host for Linux")
set(CPACK_PACKAGE_DESCRIPTION "StageRig is a live-performance MIDI-to-plugin host: 128 programs per keyboard selected by MIDI Program Change, VST3/LV2/LADSPA instruments and effects with splits and velocity layers, MIDI learn, every plugin in its own process, low-latency PipeWire/JACK audio.")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_STRIP_FILES ON)
set(CPACK_PACKAGE_FILE_NAME "stagerig-${PROJECT_VERSION}-${CMAKE_SYSTEM_PROCESSOR}")

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libx11-6, libxext6, libxrandr2, libxinerama1, libxcursor1, libgl1, libcurl4t64 | libcurl4")
# What the tablet's plugin screen (x11vnc, websockify, novnc, xdotool), PDF charts (poppler-utils) and the
# General MIDI player (libfluidsynth3, a soundfont) need: recommended, so apt brings them unless told not to.
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "pipewire-jack | libjack0 | libjack-jackd2-0, pipewire-alsa | pulseaudio-utils, x11vnc, websockify, novnc, xdotool, poppler-utils, libfluidsynth3, fluid-soundfont-gm")
set(CPACK_DEBIAN_PACKAGE_SUGGESTS "calf-plugins, yabridge")

set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-or-later")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Multimedia")
set(CPACK_RPM_PACKAGE_URL "${CPACK_PACKAGE_HOMEPAGE_URL}")
set(CPACK_RPM_PACKAGE_REQUIRES "libX11, libXext, libXrandr, libXinerama, libXcursor, mesa-libGL, libcurl")
set(CPACK_RPM_PACKAGE_SUGGESTS "pipewire-jack-audio-connection-kit, lv2-calf-plugins, x11vnc, python3-websockify, novnc, xdotool, poppler-utils, fluidsynth-libs, fluid-soundfont-gm")
# the icon and applications dirs belong to the filesystem/hicolor packages
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
    "/usr/share/applications" "/usr/share/icons" "/usr/share/icons/hicolor"
    "/usr/share/icons/hicolor/scalable" "/usr/share/icons/hicolor/scalable/apps"
    "/usr/lib/udev" "/usr/lib/udev/rules.d")
foreach(size 16 24 32 48 64 128 256 512)
    list(APPEND CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
         "/usr/share/icons/hicolor/${size}x${size}" "/usr/share/icons/hicolor/${size}x${size}/apps")
endforeach()

include(CPack)

juce_add_console_app(PresetTest PRODUCT_NAME "PresetTest")
target_sources(PresetTest PRIVATE Tests/PresetTest.cpp Source/ControlMaps.cpp Source/Model.cpp Source/ClapPluginFormat.cpp Source/MappingSuggestions.cpp Source/QrCode.cpp)
target_include_directories(PresetTest PRIVATE Source)
target_compile_definitions(PresetTest PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_LV2=1 JUCE_PLUGINHOST_LADSPA=0 JUCE_PLUGINHOST_VST=0)
target_link_libraries(PresetTest PRIVATE
    ClapHeaders
    juce::juce_audio_processors juce::juce_audio_utils
    juce::juce_core juce::juce_data_structures juce::juce_events
    juce::juce_graphics juce::juce_gui_basics juce::juce_gui_extra
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
