cmake_minimum_required(VERSION 3.24)
project(FreeBirth VERSION 1.0.0 LANGUAGES C CXX)
# CMake and native bundle version fields use the numeric version.
set(FREEBIRTH_PRERELEASE "-rc.1")
set(FREEBIRTH_RELEASE_VERSION "${PROJECT_VERSION}${FREEBIRTH_PRERELEASE}")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
include(FetchContent)
add_library(engine src/audio/Engine.cpp src/transport/Clock.cpp src/instruments/acid/Acid.cpp src/instruments/drums/Drums.cpp src/instruments/drums/Sample.cpp)
target_sources(engine PRIVATE src/midi/Presets.cpp src/midi/Output.cpp src/midi/Player.cpp src/midi/SequenceFile.cpp src/effects/Rack.cpp src/effects/Bus.cpp src/project/Project.cpp src/project/AtomicFile.cpp src/export/Wave.cpp)
target_include_directories(engine PUBLIC src)
target_compile_definitions(engine PUBLIC FREEBIRTH_VERSION="${FREEBIRTH_RELEASE_VERSION}")
FetchContent_Declare(json SOURCE_SUBDIR single_include
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.11.3
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406)
FetchContent_MakeAvailable(json)
target_include_directories(engine SYSTEM PRIVATE ${json_SOURCE_DIR}/single_include)

option(BUILD_APP "Build the JUCE desktop application" ON)
if(BUILD_APP)
    FetchContent_Declare(JUCE
        URL https://codeload.github.com/juce-framework/JUCE/tar.gz/refs/tags/8.0.6
        URL_HASH SHA256=95752f8e8b37d802b4c10182bc757de7d88f0c8899e879afa8798589be306a11)
    FetchContent_MakeAvailable(JUCE)
    juce_add_gui_app(FreeBirth ICON_BIG packaging/FreeBirth.svg PRODUCT_NAME "FreeBirth" BUNDLE_ID "local.freebirth.standalone")
    target_sources(FreeBirth PRIVATE src/ui/TimingCheck.cpp src/ui/OutputSplit.cpp src/ui/RouteLibrary.cpp src/ui/RollView.cpp src/ui/Sampler.cpp src/app/Main.cpp src/ui/Panel.cpp src/ui/LiveView.cpp src/ui/SoundView.cpp src/ui/PlayView.cpp src/ui/Guide.cpp src/ui/Workspace.cpp src/ui/Performance.cpp src/ui/TimelineView.cpp src/ui/DrumGrid.cpp src/audio/Device.cpp)
    target_compile_definitions(FreeBirth PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=0 JUCE_USE_FLAC=0 JUCE_USE_OGGVORBIS=0)
    target_link_libraries(FreeBirth PRIVATE engine juce::juce_audio_utils)
endif()

if(BUILD_TESTING)
    # Header only. Bypass upstream CMake 3.0 policies, removed in CMake 4.
    FetchContent_Declare(doctest
        SOURCE_SUBDIR doctest
        URL https://codeload.github.com/doctest/doctest/tar.gz/refs/tags/v2.4.11
        URL_HASH SHA256=632ed2c05a7f53fa961381497bf8069093f0d6628c5f26286161fbd32a560186)
    FetchContent_MakeAvailable(doctest)
    add_executable(engine_tests tests/main.cpp tests/unit/Loopback.cpp tests/unit/Presets.cpp tests/audio/Output.cpp tests/audio/Poly.cpp tests/unit/Roll.cpp tests/audio/Sampler.cpp tests/unit/Project.cpp tests/unit/Clock.cpp tests/unit/PatternEditor.cpp tests/audio/Engine.cpp tests/audio/Acid.cpp tests/audio/Drums.cpp tests/audio/Performance.cpp tests/audio/Song.cpp tests/audio/Live.cpp tests/audio/Sound.cpp tests/audio/Playing.cpp)
    target_link_libraries(engine_tests PRIVATE engine)
    target_include_directories(engine_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
    add_test(NAME engine_tests COMMAND engine_tests)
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
    add_test(NAME engine_profile COMMAND engine_profile "${CMAKE_BINARY_DIR}/profile.csv")
endif()
