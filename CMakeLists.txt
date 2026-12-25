# Empyrean: the additive ambient synth with 20,000 partials per voice, on the GPU (docs/PLAN.md). The code keeps
# the folder's working name (namespace additiv, ADDITIV_ options and variables), as Noctuary's keeps `ambient`.
#
# Layout:
#   Core/          the engine (static library AdditivCore): the GPU cloud (CUDA), the instrument around it, and the
#                  modules copied from Noctuary (tuning, conductor, effects); no JUCE
#   Tools/probe    probe: real-time measurements, the listening comparisons, the motion scenes
#   Tools/render   empy_render: the instrument offline, for a night without a window
#   Tests/         additiv_selftest
#   Plugin/        JUCE VST3 + Standalone
#
# Built with CUDA 13.4 for the RTX 5090 (Blackwell, sm_120); the presets select CUDA 13.4 by its folder, whatever
# CUDA_PATH or the nvcc on the PATH say. Windows only for now; no macOS path (user, 11.10.2026).
cmake_minimum_required(VERSION 3.30)
project(Empyrean VERSION 1.6.0 LANGUAGES C CXX CUDA)

# The family's layout (01.10.2026): build/<preset>, bin/<preset>, dist/, work/ -- cmake/Family.cmake (the same file in
# every repository of the family), CMakePresets.json and build.ps1.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/Family.cmake)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CUDA_STANDARD 20)
set(CMAKE_CUDA_STANDARD_REQUIRED ON)
if(NOT DEFINED CMAKE_CUDA_ARCHITECTURES)
    set(CMAKE_CUDA_ARCHITECTURES 120)
endif()
add_compile_definitions(ADDITIV_VERSION="${PROJECT_VERSION}")

option(ADDITIV_BUILD_TOOLS "Build probe, empy_render and the tests" ON)
option(ADDITIV_BUILD_PLUGIN "Build the JUCE plugin (VST3 + Standalone)" ON)
option(ADDITIV_AVX2 "Build the C++ of the core with AVX2 + FMA (the effects' vector paths)" ON)
option(ADDITIV_STATIC_RUNTIME "Link the MSVC runtime statically (the release: no redistributable, no DLL beside the program)" OFF)
if(ADDITIV_STATIC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
set(ADDITIV_JUCE_TAG "9.0.1" CACHE STRING "JUCE git tag to fetch when no local checkout is found")
if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)
endif()

find_package(CUDAToolkit 13.4 REQUIRED)

# Noctuary's near layer (29.11.2026): its scheduler, its voice, the Near Source's models, the filters and the bank,
# copied byte for byte into Core/near (Tools/family/sync_near.py; namespace ambient), built with Noctuary's flags.
# Core/near/NearShim.cpp stands in for the three things of Noctuary's Params.cpp the voice links against.
add_library(AmbientNear STATIC
    Core/near/src/Voice.cpp
    Core/near/src/Sources.cpp
    Core/near/src/SourcesNear.cpp
    Core/near/src/Filter.cpp
    Core/near/src/ZPlane.cpp
    Core/near/src/Modulation.cpp
    Core/near/src/Tuning.cpp
    Core/near/src/CycleTable.cpp
    Core/near/src/Cosmos.cpp
    Core/near/src/Clock.cpp
    Core/near/NearShim.cpp)
target_include_directories(AmbientNear PUBLIC Core/near)
target_compile_definitions(AmbientNear PRIVATE _CRT_SECURE_NO_WARNINGS)
target_compile_options(AmbientNear PRIVATE /W4 /permissive- /utf-8)
if(ADDITIV_AVX2)   # Noctuary's AMBIENT_AVX2: the phasor banks' eight lanes. The define is public, so the core's two
    # readers of these headers (Params.cpp, NearLayer.cpp, built with AVX2 too) see the same inline code.
    target_compile_options(AmbientNear PRIVATE /arch:AVX2)
    target_compile_definitions(AmbientNear PUBLIC AMBIENT_AVX=1)
endif()
set_target_properties(AmbientNear PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The engine: the GPU cloud (kernels, shapes, landscapes, motions), the instrument (Engine), and Noctuary's tuning,
# conductor and effects. Pictures through the Windows Imaging Component; FLAC through dr_flac, vendored from
# Noctuary's ThirdParty/dr_libs (public domain or MIT-0).
add_library(AdditivCore STATIC
    Core/src/Cloud.cu
    Core/src/gpu/Voices.cu
    Core/src/gpu/Hall.cu
    Core/src/gpu/Life.cu
    Core/src/gpu/Weather.cu
    Core/src/gpu/Dream.cu
    Core/src/gpu/Bloom.cu
    Core/src/gpu/Agents.cu
    Core/src/gpu/Rooms.cu
    Core/src/gpu/Night.cu
    Core/src/gpu/Space.cu
    Core/src/gpu/Spectral.cu
    Core/src/gpu/Reservoir.cu
    Core/src/Shapes.cpp
    Core/src/Landscape.cpp
    Core/src/Motion.cpp
    Core/src/Params.cpp
    Core/src/Tuning.cpp
    Core/src/Effects.cpp
    Core/src/Scene.cpp
    Core/src/Balance.cpp
    Core/src/Image.cpp
    Core/src/Limiter.cpp
    Core/src/Modulation.cpp
    Core/src/Presets.cpp
    Core/src/Morph.cpp
    Core/src/Journeys.cpp
    Core/src/Handover.cpp
    Core/src/Sea.cpp
    Core/src/Pinna.cpp
    Core/src/NightDirector.cpp
    Core/src/PresetMap.cpp
    Core/src/Route.cpp
    Core/src/Describe.cpp
    Core/src/Find.cpp
    Core/src/Search.cpp
    Core/src/Focus.cpp
    Core/src/Sun.cpp
    Core/src/NearLayer.cpp
    Core/src/Engine.cpp)
target_include_directories(AdditivCore PUBLIC Core/include PRIVATE ThirdParty/dr_libs)
target_compile_definitions(AdditivCore PRIVATE $<$<COMPILE_LANGUAGE:CXX>:_WIN32_WINNT=0x0A00 UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS>)
target_compile_options(AdditivCore PRIVATE
    $<$<COMPILE_LANGUAGE:CUDA>:-lineinfo --Werror cross-execution-space-call -Xcompiler=/wd4211>
    $<$<AND:$<COMPILE_LANGUAGE:CXX>,$<BOOL:${ADDITIV_AVX2}>>:/arch:AVX2>
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive->)
target_link_libraries(AdditivCore PUBLIC AmbientNear CUDA::cudart_static windowscodecs ole32 avrt)
set_target_properties(AdditivCore PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(ADDITIV_BUILD_TOOLS)
    enable_testing()
    family_doccheck()   # every entity documented (cmake/Family.cmake, 01.10.2026)

    # probe: real-time measurements, the listening comparisons and the motion scenes.
    add_executable(probe Tools/probe/main.cpp)
    target_compile_definitions(probe PRIVATE _WIN32_WINNT=0x0A00 UNICODE _UNICODE)
    target_compile_options(probe PRIVATE /W4 /permissive-)
    target_link_libraries(probe PRIVATE AdditivCore avrt winmm)
    family_bin(probe)

    # empy_render: the instrument offline -- the conductor alone for minutes or hours, or a chord.
    add_executable(empy_render Tools/render/main.cpp)
    target_compile_options(empy_render PRIVATE /W4 /permissive-)
    target_compile_definitions(empy_render PRIVATE _CRT_SECURE_NO_WARNINGS)   # JamSim.h's fopen and sscanf
    target_link_libraries(empy_render PRIVATE AdditivCore)
    # An Engine lives on main's stack in the tools and the self-test; with its modulators (Lenia's field
    # among them) forty of them in one frame passed Windows' 1 MB: 8 MB, as the family's Linux builds have.
    target_link_options(empy_render PRIVATE /STACK:8388608)
    family_bin(empy_render)

    # additiv_brain_audit: the conductors, the foundation and the figures without the card (Engine::auditConductor),
    # for Tools/presets/music_audit.py.
    add_executable(additiv_brain_audit Tools/render/brain_audit.cpp)
    target_compile_options(additiv_brain_audit PRIVATE /W4 /permissive-)
    target_compile_definitions(additiv_brain_audit PRIVATE _CRT_SECURE_NO_WARNINGS)   # JamSim.h's fopen and sscanf
    target_link_libraries(additiv_brain_audit PRIVATE AdditivCore)
    target_link_options(additiv_brain_audit PRIVATE /STACK:8388608)
    family_bin(additiv_brain_audit)

    # additiv_night: the night director's night as a table, for Tools/presets/night_plot.py (no card, no sound).
    add_executable(additiv_night Tools/render/night.cpp)
    target_compile_options(additiv_night PRIVATE /W4 /permissive-)
    target_link_libraries(additiv_night PRIVATE AdditivCore)
    family_bin(additiv_night)

    # additiv_presets: every factory preset's level, for make_presets.py to bring the bank to one level.
    add_executable(additiv_presets Tools/presets/main.cpp)
    target_compile_options(additiv_presets PRIVATE /W4 /permissive-)
    target_link_libraries(additiv_presets PRIVATE AdditivCore)
    target_link_options(additiv_presets PRIVATE /STACK:8388608)
    family_bin(additiv_presets)

    add_executable(additiv_selftest Tests/selftest.cpp)
    target_compile_options(additiv_selftest PRIVATE /W4 /permissive-)
    target_link_libraries(additiv_selftest PRIVATE AdditivCore)
    # A hundred tests, each block with an Engine in main's frame (MSVC keeps them apart): 8 MB ran out at
    # Phase 34 (0xC00000FD before the first test); 32 MB. The newer tests hold theirs on the heap.
    target_link_options(additiv_selftest PRIVATE /STACK:33554432)
    add_test(NAME selftest COMMAND additiv_selftest)
    add_test(NAME probe COMMAND probe selftest)
    # The music audit (Tools/presets/music_audit.py, 20.11.2026): the conductors and the figures of 200 presets for an
    # hour each, without the card (additiv_brain_audit), against Tests/golden/music_audit.json. Labelled slow: about
    # five minutes on eight processes; `ctest -LE slow` leaves it out.
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME music_audit COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/presets/music_audit.py"
                 --check "${CMAKE_SOURCE_DIR}/Tests/golden/music_audit.json" --exe "$<TARGET_FILE:additiv_brain_audit>"
                 --tsv "${CMAKE_BINARY_DIR}/music_audit/check.tsv")
        set_tests_properties(music_audit PROPERTIES LABELS "slow" TIMEOUT 1800)
        # The checked-in copy of the bank's measures against the measurement, where both are there (A7, 20.11.2026).
        add_test(NAME descriptors COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/presets/descriptors.py" --check)
        # The conductor is generated from the family's one source (plan A1, 20.11.2026): Tools/family/ClusterBrain.h.in,
        # copied from Noctuary, its home of record. The copy in Core must be what Tools/family/sync_brain.py writes.
        add_test(NAME brain_in_sync COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/sync_brain.py"
                 --check "${CMAKE_SOURCE_DIR}/Core/include/additiv/ClusterBrain.h" --product additiv)
        # What the family shares (24.12.2026): the files Tools/family/sync_shared.py copies from their one home, and the
        # values of Constants.h (sample rate, reference pitch, pi), written nowhere else. A second each.
        add_test(NAME shared_in_sync COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/sync_shared.py"
                 --check)
        add_test(NAME constants_once COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/check_constants.py")
        # Noctuary's near layer (29.11.2026): Core/near must be Noctuary's files byte for byte (Tools/family/sync_near.py),
        # checked where Noctuary's repository stands beside this one (the family's working folder).
        if(EXISTS "${CMAKE_SOURCE_DIR}/../AmbientSynth/Core/src/Voice.cpp")
            add_test(NAME near_in_sync COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/family/sync_near.py" --check)
        endif()
        # The journeys' glides (plan D2, 20.11.2026): no two neighbours of one scale on roots a tritone apart, and few
        # neighbour pairs measured as broken (Tools/presets/journey_bad_pairs.tsv). No card, no program.
        add_test(NAME journeys COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/presets/journey_transitions.py"
                 --check)
        # New events a minute (plan B4, 20.11.2026): on synthetic signals a re-strike in a ringing tail must not count,
        # a new pitch and a repetition after silence must, a beating pad and a noise bed must not. No card, no program.
        add_test(NAME event_density COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/Tools/presets/event_density.py"
                 --check)
    endif()
endif()

# The plugin. JUCE from ThirdParty/JUCE, else from the sibling Phosphene's checkout, else fetched (cmake/Family.cmake).
# Nothing under Core/ includes JUCE.
if(ADDITIV_BUILD_PLUGIN)
    family_juce(${ADDITIV_JUCE_TAG})
    add_subdirectory(Plugin)
    # Empyrean Journeys: the journeys rendered into WAV, FLAC, Ogg Vorbis or MP3, faster than real time (16.10.2026),
    # on the family's render app (Tools/renderapp/RenderKit.h).
    add_subdirectory(Tools/renderapp)
    # Tracktion's pluginval (unpacked into ThirdParty/pluginval or the sibling Ephemeris's, not in the repository) at its
    # highest strictness, where it is there -- as in Totality.
    if(ADDITIV_BUILD_TOOLS)
        set(ADDITIV_PLUGINVAL "${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/pluginval/pluginval.exe")
        if(NOT EXISTS "${ADDITIV_PLUGINVAL}")
            set(ADDITIV_PLUGINVAL "${CMAKE_CURRENT_SOURCE_DIR}/../BerlinSchoolGenerator/ThirdParty/pluginval/pluginval.exe")
        endif()
        if(EXISTS "${ADDITIV_PLUGINVAL}")
            add_test(NAME pluginval COMMAND "${ADDITIV_PLUGINVAL}" --strictness-level 10 --timeout-ms 900000
                     --validate "$<TARGET_FILE_DIR:Empyrean_VST3>/../..")
            set_tests_properties(pluginval PROPERTIES LABELS "audio;slow")
        endif()
        # Every page fits the window's usual size (1280 x 860) without scrolling: the standalone measures them
        # (ADDITIV_LAYOUT), writes what each needs at a few sizes into layout.txt and quits with the number that scroll.
        add_test(NAME layout COMMAND "$<TARGET_FILE:Empyrean_Standalone>")
        set_tests_properties(layout PROPERTIES LABELS "gui" ENVIRONMENT "ADDITIV_LAYOUT=${CMAKE_CURRENT_BINARY_DIR}/layout.txt" TIMEOUT 120)
    endif()
endif()
