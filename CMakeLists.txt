cmake_minimum_required(VERSION 3.22)

# Must be set before project() so it applies to every target.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(DDPlugins VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if(WIN32)
    # Windows builds use clang-cl (-DCMAKE_CXX_COMPILER=clang-cl, lld-link, llvm-lib; see the windows job in
    # .github/workflows/build.yml): the DSP uses Clang vector extensions that MSVC's cl.exe doesn't have.
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "On Windows configure with -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl")
    endif()
    # The C++ runtime is linked in, so the plug-ins load without the Visual C++ Redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # JUCE 9's SSE4.1 / AVX2 WebP kernels don't compile with clang-cl: a "target" pragma over every function
    # reaches <intrin.h>, which then clashes with clang's own _xend. Nothing here loads WebP images, so WebP is
    # off: for the plug-ins, and (through the environment, which JUCE's nested configure inherits) for juceaide,
    # the helper JUCE builds while configuring.
    add_compile_definitions(JUCE_USE_WEBP=0)
    set(ENV{CFLAGS} "$ENV{CFLAGS} -DJUCE_USE_WEBP=0")
    set(ENV{CXXFLAGS} "$ENV{CXXFLAGS} -DJUCE_USE_WEBP=0")
endif()

option(DD_BUILD_HARNESS "Build the offline QA harness for every plugin" ON)

# JUCE is pinned here for every plugin in the repo. To reuse a local checkout:
#   cmake -B build -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.4
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

include(cmake/DDPlugin.cmake)

# Shared modules (see CLAUDE.md for what lives where)
juce_add_module(modules/dd_dsp)
juce_add_module(modules/dd_core)
juce_add_module(modules/dd_gui)
juce_add_module(modules/dd_take)

# dd_gui's typeface (Instrument Sans, SIL Open Font License: modules/dd_gui/fonts/OFL.txt).
juce_add_binary_data(dd_fonts
    HEADER_NAME DDFonts.h
    NAMESPACE   DDFonts
    SOURCES     modules/dd_gui/fonts/InstrumentSans-Regular.ttf
                modules/dd_gui/fonts/InstrumentSans-Medium.ttf
                modules/dd_gui/fonts/InstrumentSans-SemiBold.ttf
                modules/dd_gui/fonts/InstrumentSans-Bold.ttf)
set_target_properties(dd_fonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

option(DD_BUILD_TESTS "Build the shared-module unit tests" ON)
if(DD_BUILD_TESTS)
    add_subdirectory(tools/tests)
endif()

# Every folder in plugins/ with a CMakeLists.txt is a plugin.
file(GLOB DD_PLUGIN_DIRS LIST_DIRECTORIES true "${CMAKE_CURRENT_SOURCE_DIR}/plugins/*")
foreach(dir ${DD_PLUGIN_DIRS})
    if(EXISTS "${dir}/CMakeLists.txt")
        add_subdirectory("${dir}")
    endif()
endforeach()
