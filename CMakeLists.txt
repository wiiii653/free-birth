cmake_minimum_required(VERSION 3.24)
project(Natterjack VERSION 1.2.0 LANGUAGES C CXX)
# CMake and native bundle version fields use the numeric version.
set(NATTERJACK_PRERELEASE "-dev")
set(NATTERJACK_RELEASE_VERSION "${PROJECT_VERSION}${NATTERJACK_PRERELEASE}")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Link the Visual C++ runtime into Windows builds. The portable archive has no
# installer, and a clean Windows system does not include the runtime DLLs.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(NATTERJACK_WERROR "Treat warnings as errors in first-party code" OFF)
option(NATTERJACK_FUZZ "Build Clang libFuzzer targets under tests/fuzz" OFF)
set(NATTERJACK_SANITIZE "" CACHE STRING
    "Comma-separated sanitizers for first-party code (for example address,undefined or thread)")

# Warning flags are GCC/Clang only for now; MSVC /W4 has not been verified in
# Windows CI. -Wconversion stays off. Sanitizer options apply to first-party
# sources and test processes, not to JUCE, doctest or json.

if(NATTERJACK_FUZZ)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "NATTERJACK_FUZZ requires Clang (libFuzzer).")
    endif()
    if(NATTERJACK_SANITIZE AND NOT NATTERJACK_SANITIZE STREQUAL "address,undefined")
        message(FATAL_ERROR "NATTERJACK_FUZZ requires NATTERJACK_SANITIZE=address,undefined.")
    endif()
    set(NATTERJACK_SANITIZE "address,undefined" CACHE STRING
        "Comma-separated sanitizers for first-party code (for example address,undefined or thread)" FORCE)
endif()

if(NATTERJACK_SANITIZE)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "NATTERJACK_SANITIZE requires GCC or Clang")
    endif()
    string(REPLACE "," ";" _natterjack_sanitizers "${NATTERJACK_SANITIZE}")
    foreach(_sanitizer IN LISTS _natterjack_sanitizers)
        if(NOT _sanitizer MATCHES "^[a-z][a-z-]*$")
            message(FATAL_ERROR "Invalid NATTERJACK_SANITIZE entry: '${_sanitizer}'")
        endif()
    endforeach()
endif()

function(natterjack_target_defaults target)
    set(_natterjack_options)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        list(APPEND _natterjack_options -Wall -Wextra -Wshadow)
        if(NATTERJACK_WERROR)
            list(APPEND _natterjack_options -Werror)
        endif()
    endif()
    if(NATTERJACK_SANITIZE)
        list(APPEND _natterjack_options
            -fsanitize=${NATTERJACK_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    endif()
    if(ARGN)
        # JUCE module sources are compiled into the app target. Apply the
        # first-party flags only to our own translation units.
        if(_natterjack_options)
            set_property(SOURCE ${ARGN} APPEND PROPERTY COMPILE_OPTIONS ${_natterjack_options})
        endif()
    elseif(_natterjack_options)
        target_compile_options(${target} PRIVATE ${_natterjack_options})
    endif()
    if(NATTERJACK_SANITIZE)
        target_link_options(${target} PRIVATE -fsanitize=${NATTERJACK_SANITIZE})
    endif()
endfunction()

function(natterjack_test_environment test)
    if(NATTERJACK_SANITIZE MATCHES "address")
        set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
            "ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=1")
    endif()
    if(NATTERJACK_SANITIZE MATCHES "undefined")
        set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
            "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1")
    endif()
    if(NATTERJACK_SANITIZE MATCHES "thread")
        set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT "TSAN_OPTIONS=halt_on_error=1")
    endif()
endfunction()

include(CTest)
if(NATTERJACK_FUZZ AND BUILD_TESTING)
    message(FATAL_ERROR "NATTERJACK_FUZZ builds only the fuzz targets; configure with -DBUILD_TESTING=OFF.")
endif()
include(FetchContent)
add_library(engine src/audio/Engine.cpp src/transport/Clock.cpp src/instruments/acid/Acid.cpp src/instruments/acid/Chip.cpp src/instruments/drums/Drums.cpp src/instruments/drums/Sample.cpp)
target_sources(engine PRIVATE src/midi/Presets.cpp src/midi/Output.cpp src/midi/Player.cpp src/midi/SequenceFile.cpp src/midi/Worker.cpp src/midi/Ports.cpp src/effects/Rack.cpp src/effects/Sends.cpp src/effects/Bus.cpp src/effects/Crunch.cpp src/project/Project.cpp src/project/Migrate.cpp src/project/AtomicFile.cpp src/project/Settings.cpp src/export/Wave.cpp)
target_include_directories(engine PUBLIC src)
target_compile_definitions(engine PUBLIC NATTERJACK_VERSION="${NATTERJACK_RELEASE_VERSION}")
natterjack_target_defaults(engine)
if(NATTERJACK_FUZZ)
    target_compile_options(engine PRIVATE -fsanitize=fuzzer-no-link)
    target_compile_definitions(engine PRIVATE _GLIBCXX_ASSERTIONS)
endif()
FetchContent_Declare(json SOURCE_SUBDIR single_include
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406)
FetchContent_MakeAvailable(json)
target_include_directories(engine SYSTEM PRIVATE ${json_SOURCE_DIR}/single_include)
file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/projects" NATTERJACK_FIXTURE_DIR)
file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/corpus" NATTERJACK_FUZZ_CORPUS_DIR)
set(NATTERJACK_FUZZ_MAX_LEN_PROJECT 524288 CACHE STRING "Max input size for fuzz_project")
set(NATTERJACK_FUZZ_MAX_LEN_KIT 65536 CACHE STRING "Max input size for fuzz_kit")
set(NATTERJACK_FUZZ_MAX_LEN_WAV 131072 CACHE STRING "Max input size for fuzz_wav")
set(NATTERJACK_FUZZ_MAX_LEN_MIDI 131072 CACHE STRING "Max input size for fuzz_midi")
set(NATTERJACK_FUZZ_MAX_LEN_ROUTING 32768 CACHE STRING "Max input size for fuzz_routing")
function(natterjack_check_fuzz_seed target limit path)
    if(NOT EXISTS "${path}" OR IS_DIRECTORY "${path}")
        return()
    endif()
    file(SIZE "${path}" _natterjack_seed_size)
    if(_natterjack_seed_size GREATER ${limit})
        string(TOUPPER "${target}" _natterjack_target_upper)
        message(FATAL_ERROR
            "Committed fuzz seed ${path} is ${_natterjack_seed_size} bytes, larger than "
            "-max_len=${limit} for ${target}; libFuzzer would truncate it. "
            "Raise NATTERJACK_FUZZ_MAX_LEN_${_natterjack_target_upper} in CMake and tests/fuzz/run.sh.")
    endif()
endfunction()
function(natterjack_check_fuzz_globs target limit)
    file(GLOB _natterjack_seeds LIST_DIRECTORIES false ${ARGN})
    foreach(_natterjack_seed IN LISTS _natterjack_seeds)
        natterjack_check_fuzz_seed("${target}" "${limit}" "${_natterjack_seed}")
    endforeach()
endfunction()
natterjack_check_fuzz_globs(project ${NATTERJACK_FUZZ_MAX_LEN_PROJECT}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/corpus/project/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/projects/*.fbproj")
natterjack_check_fuzz_globs(kit ${NATTERJACK_FUZZ_MAX_LEN_KIT}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/corpus/kit/*")
natterjack_check_fuzz_globs(wav ${NATTERJACK_FUZZ_MAX_LEN_WAV}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/corpus/wav/*"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/projects/FreeBirth Samples/*.wav")
natterjack_check_fuzz_globs(midi ${NATTERJACK_FUZZ_MAX_LEN_MIDI}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/corpus/midi/*")
natterjack_check_fuzz_globs(routing ${NATTERJACK_FUZZ_MAX_LEN_ROUTING}
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/fuzz/corpus/routing/*")

option(BUILD_APP "Build the JUCE desktop application" ON)
if(NATTERJACK_FUZZ AND BUILD_APP)
    message(FATAL_ERROR "NATTERJACK_FUZZ builds only the fuzz targets; configure with -DBUILD_APP=OFF.")
endif()
if(BUILD_APP)
    FetchContent_Declare(JUCE
        URL https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.6
        URL_HASH SHA256=95752f8e8b37d802b4c10182bc757de7d88f0c8899e879afa8798589be306a11)
    FetchContent_MakeAvailable(JUCE)
    juce_add_gui_app(Natterjack
        ICON_BIG packaging/Natterjack.svg
        ICON_SMALL packaging/icons/Natterjack-32.png
        PRODUCT_NAME "Natterjack" BUNDLE_ID "local.natterjack.standalone")
    if(APPLE)
        # The generated ICNS from two images lacks intermediate sizes; ship our
        # own complete iconset built from the same SVG artwork.
        get_target_property(_natterjack_icon_dir Natterjack JUCE_GENERATED_SOURCES_DIRECTORY)
        if(_natterjack_icon_dir)
            configure_file(packaging/Natterjack.icns "${_natterjack_icon_dir}/Icon.icns" COPYONLY)
        endif()
    endif()
    set(NATTERJACK_UI_SOURCES src/ui/HeaderPanel.cpp src/ui/TransportPanel.cpp src/ui/ProjectPanel.cpp src/ui/PatternBankPanel.cpp src/ui/MixerPanel.cpp src/ui/FooterPanel.cpp src/ui/SynthVoicePanel.cpp src/ui/SynthPatternPanel.cpp src/ui/TrackControls.cpp src/ui/DrumPanel.cpp src/ui/ProjectFiles.cpp src/ui/TimingCheck.cpp src/ui/OutputSplit.cpp src/ui/RouteLibrary.cpp src/ui/RollView.cpp src/ui/Sampler.cpp src/ui/Panel.cpp src/ui/LiveView.cpp src/ui/SoundView.cpp src/ui/PlayView.cpp src/ui/Guide.cpp src/ui/Workspace.cpp src/ui/Performance.cpp src/ui/TimelineView.cpp src/ui/DrumGrid.cpp src/ui/ChipView.cpp src/audio/Device.cpp)
    add_library(natterjack_ui STATIC ${NATTERJACK_UI_SOURCES})
    target_compile_definitions(natterjack_ui PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=0 JUCE_USE_FLAC=0 JUCE_USE_OGGVORBIS=0
        JUCE_STANDALONE_APPLICATION=1)
    # JUCE modules are compiled here once. Pass on their definitions and headers,
    # not the modules, so the app and ui_tests see the same class layouts.
    target_link_libraries(natterjack_ui PRIVATE juce::juce_audio_utils PUBLIC engine)
    target_compile_definitions(natterjack_ui INTERFACE
        $<TARGET_PROPERTY:natterjack_ui,COMPILE_DEFINITIONS>)
    target_include_directories(natterjack_ui SYSTEM INTERFACE
        $<TARGET_PROPERTY:natterjack_ui,INCLUDE_DIRECTORIES>)
    natterjack_target_defaults(natterjack_ui ${NATTERJACK_UI_SOURCES})
    target_sources(Natterjack PRIVATE src/app/Main.cpp)
    target_link_libraries(Natterjack PRIVATE natterjack_ui)
    natterjack_target_defaults(Natterjack src/app/Main.cpp)
endif()

if(NATTERJACK_FUZZ)
    foreach(_name project kit wav midi routing)
        add_executable(fuzz_${_name} tests/fuzz/fuzz_${_name}.cpp)
        target_link_libraries(fuzz_${_name} PRIVATE engine)
        target_include_directories(fuzz_${_name} SYSTEM PRIVATE ${json_SOURCE_DIR}/single_include)
        target_compile_definitions(fuzz_${_name} PRIVATE NATTERJACK_FUZZ=1 _GLIBCXX_ASSERTIONS)
        target_compile_definitions(fuzz_${_name} PRIVATE NATTERJACK_FIXTURE_DIR="${NATTERJACK_FIXTURE_DIR}")
        natterjack_target_defaults(fuzz_${_name})
        target_compile_options(fuzz_${_name} PRIVATE -fsanitize=fuzzer)
        target_link_options(fuzz_${_name} PRIVATE -fsanitize=fuzzer)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(fuzz_${_name} PRIVATE "-Wno-#warnings")
        endif()
    endforeach()
endif()

if(BUILD_TESTING)
    # Header only. Bypass upstream CMake 3.0 policies, removed in CMake 4.
    FetchContent_Declare(doctest
        SOURCE_SUBDIR doctest
        URL https://codeload.github.com/doctest/doctest/tar.gz/refs/tags/v2.4.11
        URL_HASH SHA256=632ed2c05a7f53fa961381497bf8069093f0d6628c5f26286161fbd32a560186)
    FetchContent_MakeAvailable(doctest)
    add_executable(engine_tests tests/main.cpp tests/unit/Loopback.cpp tests/unit/Presets.cpp tests/audio/Output.cpp tests/audio/MidiWorkers.cpp tests/audio/Poly.cpp tests/unit/Roll.cpp tests/unit/Settings.cpp tests/audio/Sampler.cpp tests/unit/Project.cpp tests/unit/Export.cpp tests/unit/Clock.cpp tests/unit/PatternEditor.cpp tests/unit/Locks.cpp tests/audio/Engine.cpp tests/audio/Acid.cpp tests/audio/Drums.cpp tests/audio/Performance.cpp tests/audio/Locks.cpp tests/audio/Song.cpp tests/audio/Live.cpp tests/audio/Sound.cpp tests/audio/Chip.cpp tests/audio/Playing.cpp tests/audio/Sends.cpp tests/audio/Crunch.cpp tests/audio/Publication.cpp tests/unit/RenderIdentity.cpp tests/fuzz/fuzz_project.cpp tests/fuzz/fuzz_kit.cpp tests/fuzz/fuzz_wav.cpp tests/fuzz/fuzz_midi.cpp tests/fuzz/fuzz_routing.cpp tests/fuzz/Replay.cpp)
    target_link_libraries(engine_tests PRIVATE engine)
    target_include_directories(engine_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR} ${json_SOURCE_DIR}/single_include)
    target_compile_definitions(engine_tests PRIVATE NATTERJACK_FIXTURE_DIR="${NATTERJACK_FIXTURE_DIR}")
    target_compile_definitions(engine_tests PRIVATE NATTERJACK_FUZZ_CORPUS_DIR="${NATTERJACK_FUZZ_CORPUS_DIR}")
    target_include_directories(engine_tests PRIVATE tests/fuzz)
    natterjack_target_defaults(engine_tests)
    if(MSVC)
        # Tests keep Engine locals on the heap; leave room for test frames too.
        target_link_options(engine_tests PRIVATE /STACK:4194304)
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # doctest 2.4.11 always includes <ciso646> under Clang. Newer standard
        # libraries flag that header with #warning in C++20.
        target_compile_options(engine_tests PRIVATE "-Wno-#warnings")
    endif()
    add_test(NAME engine_tests COMMAND engine_tests)
    natterjack_test_environment(engine_tests)
    if(TARGET natterjack_ui)
        set(NATTERJACK_UI_TEST_SOURCES tests/ui/main.cpp tests/ui/UiStyle.cpp tests/ui/Components.cpp tests/ui/EditorComponents.cpp tests/ui/ProjectFiles.cpp tests/ui/Assembled.cpp tests/ui/LayoutTests.cpp tests/ui/TextFit.cpp tests/ui/Responsive.cpp tests/ui/Accessibility.cpp)
        add_executable(ui_tests ${NATTERJACK_UI_TEST_SOURCES})
        target_link_libraries(ui_tests PRIVATE natterjack_ui)
        target_include_directories(ui_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(ui_tests PRIVATE "-Wno-#warnings")
        endif()
        natterjack_target_defaults(ui_tests ${NATTERJACK_UI_TEST_SOURCES})
        if(MSVC)
            target_link_options(ui_tests PRIVATE /STACK:4194304)
        endif()
        add_test(NAME ui_tests COMMAND ui_tests)
        natterjack_test_environment(ui_tests)
    endif()
endif()

if(BUILD_TESTING)
    add_executable(engine_profile tests/audio/Profile.cpp)
    target_link_libraries(engine_profile PRIVATE engine)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_definitions(engine_profile PRIVATE FB_WRAP=1)
        foreach(symbol malloc calloc realloc free pthread_mutex_lock pthread_mutex_trylock)
            target_link_options(engine_profile PRIVATE "LINKER:--wrap=${symbol}")
        endforeach()
    endif()
    natterjack_target_defaults(engine_profile)
    if(MSVC)
        target_link_options(engine_profile PRIVATE /STACK:4194304)
    endif()
    add_test(NAME engine_profile COMMAND engine_profile "${CMAKE_BINARY_DIR}/profile.csv")
    natterjack_test_environment(engine_profile)
endif()

if(BUILD_TESTING)
    add_executable(engine_threads tests/audio/Threads.cpp)
    target_link_libraries(engine_threads PRIVATE engine)
    natterjack_target_defaults(engine_threads)
    if(MSVC)
        target_link_options(engine_threads PRIVATE /STACK:4194304)
    endif()
    add_test(NAME engine_threads COMMAND engine_threads)
    set_tests_properties(engine_threads PROPERTIES TIMEOUT 120)
    natterjack_test_environment(engine_threads)
endif()

if(BUILD_TESTING)
    # Renderer for packaging/demo_pack.py. Built with the tests so CI compiles it.
    add_executable(demo_pack packaging/demo_pack.cpp)
    target_link_libraries(demo_pack PRIVATE engine)
    natterjack_target_defaults(demo_pack)
endif()
