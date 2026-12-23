cmake_minimum_required(VERSION 3.24)
project(ViseCaliber LANGUAGES CXX)

set(VISE_SDK_INCLUDE_DIR "" CACHE PATH
    "Optional path to VISE sdk/include when building outside an installed VISE CMake package")

# Prefer an installed VISE CMake package when CMAKE_PREFIX_PATH is provided;
# fall back to a VISE checkout beside this folder (../VISE/sdk/include).
if(NOT TARGET vise::sdk_cpp)
    find_package(VISE 0.1 CONFIG QUIET)
endif()

if(NOT TARGET vise::sdk_cpp)
    if(VISE_SDK_INCLUDE_DIR STREQUAL "")
        get_filename_component(_repo_sdk_include "${CMAKE_CURRENT_SOURCE_DIR}/../VISE/sdk/include" ABSOLUTE)
        if(EXISTS "${_repo_sdk_include}/vise.hpp" AND EXISTS "${_repo_sdk_include}/vise_game.hpp")
            set(VISE_SDK_INCLUDE_DIR "${_repo_sdk_include}")
        endif()
    endif()

    if(NOT EXISTS "${VISE_SDK_INCLUDE_DIR}/vise.hpp" OR NOT EXISTS "${VISE_SDK_INCLUDE_DIR}/vise_game.hpp")
        message(FATAL_ERROR
            "Could not locate VISE SDK headers (vise.hpp + vise_game.hpp). "
            "Pass -DCMAKE_PREFIX_PATH=<sdk-prefix> or -DVISE_SDK_INCLUDE_DIR=<path/to/sdk/include>.")
    endif()

    add_library(vise_sdk_local INTERFACE)
    target_include_directories(vise_sdk_local INTERFACE "${VISE_SDK_INCLUDE_DIR}")
    target_compile_features(vise_sdk_local INTERFACE cxx_std_20)
    add_library(vise::sdk_cpp ALIAS vise_sdk_local)
endif()

add_library(vise_caliber MODULE src/plugin.cpp)
target_link_libraries(vise_caliber PRIVATE vise::sdk_cpp)
target_compile_features(vise_caliber PRIVATE cxx_std_20)
if(WIN32)
    set(_plugin_suffix ".asi")
else()
    set(_plugin_suffix ".so")
endif()

set_target_properties(vise_caliber PROPERTIES
    OUTPUT_NAME "vise-caliber"
    CXX_EXTENSIONS OFF
    PREFIX ""
    SUFFIX "${_plugin_suffix}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/modules"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/modules"
)

if(MSVC)
    target_compile_options(vise_caliber PRIVATE /W4 /WX /permissive-)
else()
    target_compile_options(vise_caliber PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(MSVC)
    set_property(TARGET vise_caliber PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
endif()

enable_testing()
add_executable(caliber_tests tests/caliber_tests.cpp)
target_compile_features(caliber_tests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(caliber_tests PRIVATE /W4 /WX /permissive-)
endif()
add_test(NAME caliber_tests COMMAND caliber_tests "${CMAKE_CURRENT_SOURCE_DIR}/plugins/vise-caliber.ini")

if(WIN32)
    add_executable(plugin_smoke tests/plugin_smoke.cpp)
    target_link_libraries(plugin_smoke PRIVATE vise::sdk_cpp)
    add_custom_command(TARGET vise_caliber POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/plugins/vise-caliber.ini" "$<TARGET_FILE_DIR:vise_caliber>/vise-caliber.ini")
    add_test(NAME plugin_smoke COMMAND plugin_smoke "$<TARGET_FILE:vise_caliber>")
endif()
