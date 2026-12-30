cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
set(CMAKE_CXX_VISIBILITY_PRESET hidden)

project(DiscordRichPresence VERSION 1.0.0)

file(GLOB_RECURSE SOURCES 
    src/*.cpp
)

add_library(${PROJECT_NAME} SHARED ${SOURCES})

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Please define GEODE_SDK environment variable to point to Geode")
else()
    message(STATUS "Found Geode: $ENV{GEODE_SDK}")
endif()

target_include_directories(${PROJECT_NAME} PRIVATE src/)

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

CPMAddPackage("https://git.eclipse.menu/EclipseMenu/discord-presence.git#0d7d32e0ef")

target_link_libraries(${PROJECT_NAME} discord-rpc)

setup_geode_mod(${PROJECT_NAME} EXTERNALS ninxout.champions:1.0.0-alpha.1)
CPMAddPackage(NAME lodepng GITHUB_REPOSITORY lvandeve/lodepng
    GIT_TAG 0578571cf6c37ac59df9a8a3796d7bdb4eeeaa0e DOWNLOAD_ONLY YES)
target_sources(${PROJECT_NAME} PRIVATE ${lodepng_SOURCE_DIR}/lodepng.cpp)
target_include_directories(${PROJECT_NAME} PRIVATE ${lodepng_SOURCE_DIR})
target_compile_definitions(${PROJECT_NAME} PRIVATE LODEPNG_NO_COMPILE_DISK LODEPNG_NO_COMPILE_DECODER)
