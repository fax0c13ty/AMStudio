cmake_minimum_required(VERSION 3.19)
project(AMStudio VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg Multimedia Network)

qt_standard_project_setup()

add_library(amcore STATIC
    src/core/Project.cpp src/core/Project.h
    src/core/Engine.cpp src/core/Engine.h src/core/Dsp.h src/core/SpscQueue.h
)
target_include_directories(amcore PUBLIC src)
set_target_properties(amcore PROPERTIES AUTOMOC OFF AUTOUIC OFF)

add_library(amapplication STATIC
    src/application/Session.cpp src/application/Session.h src/application/Language.h
    src/application/ProjectFile.cpp src/application/ProjectFile.h
    src/application/AudioOutput.cpp src/application/AudioOutput.h
    src/application/Inputs.cpp src/application/Inputs.h
    src/application/Export.cpp src/application/Export.h
    src/application/mcp/McpTransport.cpp src/application/mcp/McpTransport.h
    src/application/mcp/McpServer.cpp src/application/mcp/McpServer.h
    src/application/mcp/MusicTools.cpp src/application/mcp/MusicTools.h
)
target_compile_definitions(amapplication PUBLIC AMSTUDIO_VERSION="${PROJECT_VERSION}")
target_link_libraries(amapplication PUBLIC amcore Qt6::Gui Qt6::Network PRIVATE Qt6::Multimedia)
include(cmake/Plugins.cmake)
if(APPLE)
    target_link_libraries(amapplication PRIVATE "-framework CoreMIDI")
endif()

add_library(amui STATIC
    src/ui/MainWindow.cpp src/ui/MainWindow.h src/ui/MainWindow.ui
    src/ui/ProjectHub.cpp src/ui/ProjectHub.h
    src/ui/ExportDialog.cpp src/ui/ExportDialog.h
    src/ui/InputDialog.cpp src/ui/InputDialog.h
    src/ui/McpDialog.cpp src/ui/McpDialog.h
    src/ui/EasyWorkspace.cpp src/ui/EasyWorkspace.h
    src/ui/panels/BeatEditor.cpp src/ui/panels/BeatEditor.h
    src/ui/panels/MixConsole.cpp src/ui/panels/MixConsole.h
    src/ui/panels/AutomationEditor.cpp src/ui/panels/AutomationEditor.h
    src/ui/theme/Theme.cpp src/ui/theme/Theme.h src/ui/theme/Icons.cpp src/ui/theme/Icons.h
    src/ui/widgets/Controls.cpp src/ui/widgets/Controls.h
    src/ui/panels/TopTransportBar.cpp src/ui/panels/TopTransportBar.h
    src/ui/panels/BrowserPanel.cpp src/ui/panels/BrowserPanel.h
    src/ui/panels/ChannelRackWindow.cpp src/ui/panels/ChannelRackWindow.h
    src/ui/panels/PianoRollWindow.cpp src/ui/panels/PianoRollWindow.h
    src/ui/panels/PlaylistWindow.cpp src/ui/panels/PlaylistWindow.h
    src/ui/panels/MixerWindow.cpp src/ui/panels/MixerWindow.h
)
target_link_libraries(amui PUBLIC amapplication Qt6::Widgets PRIVATE Qt6::Svg)

function(am_resources target)
    qt_add_resources(${target} "studio" PREFIX "/" FILES
        assets/AMStudio.svg assets/down.svg
        assets/fonts/Inter.ttf assets/fonts/JetBrainsMono.ttf
        assets/fonts/Inter-OFL.txt assets/fonts/JetBrainsMono-OFL.txt
        docs/MCP.md
    )
    if(NOT target STREQUAL "Guide")
        qt_add_resources(${target} "lesson" PREFIX "/" FILES
            docs/FirstTrack-RU.pdf docs/FirstTrack.ams
        )
    endif()
endfunction()

qt_add_executable(AMStudio WIN32 MACOSX_BUNDLE src/main.cpp)
am_resources(AMStudio)
target_link_libraries(AMStudio PRIVATE amui)
if(APPLE)
    target_sources(AMStudio PRIVATE assets/AMStudio.icns)
    if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        set(vst_license "${vst3_interfaces_SOURCE_DIR}/LICENSE.txt")
        target_sources(AMStudio PRIVATE "${vst_license}")
        set_source_files_properties("${vst_license}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources/Steinberg)
    endif()
    set_source_files_properties(assets/AMStudio.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(AMStudio PROPERTIES MACOSX_BUNDLE_ICON_FILE AMStudio.icns
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in"
        MACOSX_BUNDLE_GUI_IDENTIFIER "studio.amstudio.desktop")
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(Guide EXCLUDE_FROM_ALL docs/Guide.cpp)
    am_resources(Guide)
    target_link_libraries(Guide PRIVATE amui Qt6::Test)
    qt_add_executable(StudioTests tests/StudioTests.cpp)
    am_resources(StudioTests)
    target_link_libraries(StudioTests PRIVATE amui Qt6::Test)
    add_test(NAME StudioTests COMMAND StudioTests -platform offscreen)
    set_tests_properties(StudioTests PROPERTIES TIMEOUT 30)
    if(UNIX)
        qt_add_executable(McpTests tests/McpTests.cpp)
        am_resources(McpTests)
        target_link_libraries(McpTests PRIVATE amui Qt6::Test)
        add_test(NAME McpTests COMMAND McpTests -platform offscreen)
        set_tests_properties(McpTests PROPERTIES TIMEOUT 30)
    endif()
    foreach(test ExportTests PluginTests)
        qt_add_executable(${test} tests/${test}.cpp)
        target_link_libraries(${test} PRIVATE amapplication Qt6::Test)
        add_test(NAME ${test} COMMAND ${test} -platform offscreen)
        set_tests_properties(${test} PROPERTIES TIMEOUT 60)
    endforeach()
    if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        add_library(TestGain MODULE tests/TestGain.cpp)
        target_include_directories(TestGain SYSTEM PRIVATE "${vst3_interfaces_SOURCE_DIR}/..")
        set_target_properties(TestGain PROPERTIES BUNDLE TRUE BUNDLE_EXTENSION vst3 AUTOMOC OFF AUTOUIC OFF)
        add_dependencies(PluginTests TestGain)
        target_compile_definitions(PluginTests PRIVATE TEST_GAIN_PATH="$<TARGET_BUNDLE_DIR:TestGain>")
    endif()
endif()

install(TARGETS AMStudio
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET AMStudio
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
