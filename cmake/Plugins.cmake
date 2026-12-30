target_sources(amapplication PRIVATE src/application/PluginHost.cpp src/application/PluginHost.h)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    # Only Steinberg's MIT-licensed interfaces, with the include layout used by the SDK.
    FetchContent_Declare(vst3_interfaces
        URL https://codeload.github.com/steinbergmedia/vst3_pluginterfaces/tar.gz/refs/tags/v3.8.0_build_66
        URL_HASH SHA256=c922f0a35f2c093dfcb24ccd95282e70d00cc2de42fc0c8ac1577398ffe7b6d4
        SOURCE_DIR "${FETCHCONTENT_BASE_DIR}/vst3/pluginterfaces"
        SOURCE_SUBDIR headers-only
    )
    FetchContent_MakeAvailable(vst3_interfaces)
    target_sources(amapplication PRIVATE src/application/plugins/VstEffect.cpp)
    target_include_directories(amapplication SYSTEM PRIVATE "${vst3_interfaces_SOURCE_DIR}/..")
    target_link_libraries(amapplication PRIVATE
        "-framework AudioToolbox" "-framework AudioUnit" "-framework CoreFoundation")
endif()
