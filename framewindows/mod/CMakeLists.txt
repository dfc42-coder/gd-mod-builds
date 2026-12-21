cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (CMAKE_SYSTEM_NAME STREQUAL "iOS" OR IOS)
    set(CMAKE_OSX_ARCHITECTURES "arm64")
elseif (CMAKE_HOST_APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(FrameWindows VERSION 1.0.0)

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS src/*.cpp)

add_library(${PROJECT_NAME} SHARED ${SOURCES})

# Embedded gd-sim from Pathfinder (used by optional in-mod auto pathfinder).
add_subdirectory(../../pathfinder/mod/gd-sim ${CMAKE_CURRENT_BINARY_DIR}/gd-sim)
target_include_directories(${PROJECT_NAME} PRIVATE ../../pathfinder/mod/gd-sim/include)
target_link_libraries(${PROJECT_NAME} gd-sim)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

CPMAddPackage("gh:maxnut/GDReplayFormat#2a0ca3c")
target_link_libraries(${PROJECT_NAME} libGDR)

# Broader macro import formats: Silicate (.slc) + legacy GDR converter (.gdr).
include(FetchContent)
FetchContent_Declare(
    slc_repo
    GIT_REPOSITORY https://git.puppy.lgbt/silicate/slc.git
    GIT_TAG main
)
FetchContent_GetProperties(slc_repo)
if(NOT slc_repo_POPULATED)
    FetchContent_Populate(slc_repo)
endif()
target_include_directories(${PROJECT_NAME} PRIVATE ${slc_repo_SOURCE_DIR}/include)

CPMAddPackage(
    NAME GDRconverter
    GITHUB_REPOSITORY maxnut/GDR-converter
    GIT_TAG main
    EXCLUDE_FROM_ALL YES
    OPTIONS "BUILD_TESTING OFF"
)
target_link_libraries(${PROJECT_NAME} GDRconverter)
if ("$ENV{ENI_DEV_BUILD}" STREQUAL "1")
    target_compile_options(${PROJECT_NAME} PRIVATE -O1 -g0)
endif()
setup_geode_mod(${PROJECT_NAME})