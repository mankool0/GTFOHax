# Test-only DLL for the two-instance setup in this folder (see README.md).
# Deliberately not part of the main CMakeLists.txt, so it can't end up in a mod build.
cmake_minimum_required(VERSION 3.31)
set(REPO ${CMAKE_CURRENT_SOURCE_DIR}/../..)
if(NOT CMAKE_HOST_WIN32)
    set(CMAKE_TOOLCHAIN_FILE "${REPO}/mingw-toolchain.cmake" CACHE PATH "Path to toolchain file")
endif()
project(GTFODevHarness LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_subdirectory(${REPO}/kiero/minhook minhook)

if(MSVC)
    set(APPDATA ${REPO}/GTFOHax/appdata/msvc)
else()
    set(APPDATA ${REPO}/GTFOHax/appdata/gcc)
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(API_INC ${CMAKE_CURRENT_BINARY_DIR}/game_api.inc)
add_custom_command(
    OUTPUT ${API_INC}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/harness/gen_game_api.py
        ${CMAKE_CURRENT_SOURCE_DIR}/harness/harness.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/harness/features.h
        ${CMAKE_CURRENT_SOURCE_DIR}/harness/melee.h
        ${CMAKE_CURRENT_SOURCE_DIR}/harness/strength.h ${APPDATA} ${API_INC}
    DEPENDS harness/harness.cpp harness/features.h harness/melee.h harness/strength.h harness/gen_game_api.py
)

add_library(harness SHARED harness/harness.cpp ${API_INC})
target_include_directories(harness PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${APPDATA}
    ${REPO}/kiero/minhook/include
)
target_link_libraries(harness PRIVATE minhook)
if(MSVC)
    target_compile_options(harness PRIVATE /w /bigobj /utf-8)
else()
    target_compile_options(harness PRIVATE -fpermissive -w -O1 -fmax-errors=10)
    target_link_options(harness PRIVATE -static -static-libgcc -static-libstdc++ -s)
endif()
# The generator expression keeps Visual Studio from adding a folder per configuration
set_target_properties(harness PROPERTIES OUTPUT_NAME gtfo_dev_harness PREFIX "" SUFFIX ".dll"
    RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_CURRENT_BINARY_DIR}>)
