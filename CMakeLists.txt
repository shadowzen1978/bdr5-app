cmake_minimum_required(VERSION 3.22)

project(BDR5Manager VERSION 0.2.0 LANGUAGES C CXX)

include(FetchContent)
include(CTest)

option(BDR5_BUILD_JUCE_APP "Build the JUCE desktop application shell" OFF)

add_library(bdr5_core STATIC
    src/app/FullBackupSession.cpp
    src/app/PanelDumpReceiver.cpp
    src/app/TransferTrace.cpp
    src/domain/MemoryImage.cpp
    src/files/AtomicFile.cpp
    src/files/Dr5xArchive.cpp
    src/files/LegacyFile.cpp
    src/files/Sha256.cpp
    src/files/SysExFile.cpp
    src/protocol/Dr5Dump.cpp
    src/protocol/ReadSession.cpp
    src/protocol/RolandSysEx.cpp
    src/protocol/SysExStreamParser.cpp
    src/transport/SimulatedMidiTransport.cpp
    src/transport/SimulatedDr5.cpp
)

target_include_directories(bdr5_core PUBLIC src)
target_compile_features(bdr5_core PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(bdr5_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(bdr5_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(bdr5_cli src/app/CliMain.cpp)
target_link_libraries(bdr5_cli PRIVATE bdr5_core)
target_compile_features(bdr5_cli PRIVATE cxx_std_20)

if(BUILD_TESTING)
    add_executable(bdr5_tests tests/TestMain.cpp)
    target_link_libraries(bdr5_tests PRIVATE bdr5_core)
    target_compile_features(bdr5_tests PRIVATE cxx_std_20)
    target_compile_definitions(bdr5_tests PRIVATE
        BDR5_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    add_test(NAME bdr5_tests COMMAND bdr5_tests)
endif()

if(BDR5_BUILD_JUCE_APP)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    juce_add_gui_app(bdr5_app
        PRODUCT_NAME "BDR5 Manager"
        COMPANY_NAME "BDR5"
        BUNDLE_ID "com.bdr5.manager"
    )

    target_sources(bdr5_app PRIVATE
        src/transport/JuceMidiTransport.cpp
        src/ui/Main.cpp
    )
    target_compile_features(bdr5_app PRIVATE cxx_std_20)
    target_link_libraries(bdr5_app PRIVATE
        bdr5_core
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_core
        juce::juce_data_structures
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
    )
    target_compile_definitions(bdr5_app PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
    )
endif()
