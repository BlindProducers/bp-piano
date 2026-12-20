cmake_minimum_required(VERSION 3.25)
if(APPLE OR CMAKE_HOST_APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "" FORCE)
endif()
project(BPPiano VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
if(APPLE)
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(entry macmain)
elseif(WIN32)
    set(entry dllmain)
else()
    message(FATAL_ERROR "BP Piano supports macOS and Windows builds.")
endif()
add_subdirectory(JUCE)
juce_add_binary_data(Models SOURCES data/Modes.bin)
file(GLOB factory_files CONFIGURE_DEPENDS "presets/*.bppreset")
juce_add_binary_data(FactoryPresets NAMESPACE FactoryData HEADER_NAME FactoryData.h SOURCES ${factory_files})
set(VST3_SDK "" CACHE PATH "Optional local Steinberg VST3 SDK root")
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_CREATE_MODULE_INFO OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
if(NOT VST3_SDK)
    include(FetchContent)
    FetchContent_Declare(steinberg
        GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
        GIT_TAG v3.8.0_build_66
        GIT_SHALLOW TRUE
        GIT_SUBMODULES base cmake pluginterfaces public.sdk
        GIT_SUBMODULES_RECURSE FALSE)
    FetchContent_MakeAvailable(steinberg)
    set(VST3_SDK "${steinberg_SOURCE_DIR}")
else()
    add_subdirectory("${VST3_SDK}" sdk EXCLUDE_FROM_ALL)
endif()
add_library(model STATIC src/Piano.cpp)
target_include_directories(model PUBLIC src)
target_link_libraries(model PRIVATE Models)
if(NOT MSVC)
    target_compile_options(model PRIVATE -O3 -ffp-contract=fast -Wall -Wextra)
endif()

smtg_add_vst3plugin(BPPiano PACKAGE_NAME "BP Piano" SOURCES_LIST src/Plugin.cpp src/Editor.cpp
    "${VST3_SDK}/public.sdk/source/main/${entry}.cpp"
    "${VST3_SDK}/public.sdk/source/vst/vstsinglecomponenteffect.cpp")
smtg_target_configure_version_file(BPPiano)
target_link_libraries(BPPiano PRIVATE model FactoryPresets sdk juce::juce_gui_basics juce::juce_audio_basics)
target_compile_definitions(BPPiano PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=0)
if(APPLE)
    target_link_options(BPPiano PRIVATE -Wl,-dead_strip -Wl,-x)
    smtg_target_set_bundle(BPPiano BUNDLE_IDENTIFIER "com.blindproducers.bppiano.juce" COMPANY_NAME "Blind Producers")
    set_target_properties(BPPiano PROPERTIES MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/src/Info.plist.in")
    set(resources "$<TARGET_BUNDLE_DIR:BPPiano>/Contents/Resources")
    set(graphics "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/modules/juce_graphics")
    set_property(TARGET BPPiano APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE.txt")
    add_custom_command(TARGET BPPiano POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${resources}"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE.txt" "${resources}/NOTICE.txt"
        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/LICENSE.md" "${resources}/JUCE-LICENSE.md"
        COMMAND ${CMAKE_COMMAND} -E copy "${graphics}/fonts/harfbuzz/COPYING" "${resources}/HarfBuzz.txt"
        COMMAND ${CMAKE_COMMAND} -E copy "${graphics}/unicode/sheenbidi/LICENSE" "${resources}/SheenBidi.txt"
        COMMAND codesign --force -s - "$<TARGET_BUNDLE_DIR:BPPiano>"
        COMMAND $<TARGET_FILE:moduleinfotool> -create -version ${PROJECT_VERSION} -path "$<TARGET_BUNDLE_DIR:BPPiano>" -output "$<TARGET_BUNDLE_DIR:BPPiano>/Contents/Resources/moduleinfo.json"
        COMMAND codesign --force -s - "$<TARGET_BUNDLE_DIR:BPPiano>" VERBATIM)
    add_executable(host tests/host.cpp
        "${VST3_SDK}/public.sdk/source/common/memorystream.cpp"
        "${VST3_SDK}/public.sdk/source/vst/hosting/module_mac.mm"
        "${VST3_SDK}/public.sdk/source/vst/hosting/plugprovider.cpp")
    set_source_files_properties("${VST3_SDK}/public.sdk/source/vst/hosting/module_mac.mm" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(host PRIVATE sdk_hosting "-framework Foundation")
    target_include_directories(host PRIVATE src)

    add_executable(editor_test tests/editor.mm
        "${VST3_SDK}/public.sdk/source/common/memorystream.cpp"
        "${VST3_SDK}/public.sdk/source/vst/hosting/module_mac.mm"
        "${VST3_SDK}/public.sdk/source/vst/hosting/plugprovider.cpp")
    target_link_libraries(editor_test PRIVATE sdk_hosting "-framework AppKit")
    target_include_directories(editor_test PRIVATE src)
    set_source_files_properties(tests/editor.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()
add_executable(render tests/render.cpp)
target_link_libraries(render PRIVATE model)
